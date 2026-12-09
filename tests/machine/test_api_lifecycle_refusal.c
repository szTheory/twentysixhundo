#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#define ROM_SIZE 4096u
#define FOLLOWUP_CLOCKS 96u
#define TAP_TEST_COUNT 8u

static void build_probe(uint8_t image[ROM_SIZE], uint8_t marker, size_t nops)
{
    size_t index = 0u;
    size_t i;
    uint16_t loop_address;

    memset(image, 0xeau, ROM_SIZE);
    for (i = 0u; i < nops; ++i) {
        image[index++] = 0xeau;
    }
    image[index++] = 0xa9u;
    image[index++] = marker;
    image[index++] = 0x85u;
    image[index++] = 0x80u;
    loop_address = (uint16_t)(0xf000u + index);
    image[index++] = 0x4cu;
    image[index++] = (uint8_t)(loop_address & 0xffu);
    image[index] = (uint8_t)(loop_address >> 8);
    image[0xffcu] = (uint8_t)((0xf000u + nops) & 0xffu);
    image[0xffdu] = (uint8_t)((0xf000u + nops) >> 8);
}

static bool begin_machine(twx_machine **machine,
                          const uint8_t image[ROM_SIZE])
{
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) != TWX_OK ||
        *machine == NULL) {
        return false;
    }
    if (twx_machine_load_cartridge(*machine, TWX_CART_UNBANKED_4K, image,
                                   ROM_SIZE) != TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
        return false;
    }
    return true;
}

static bool advance_plain(twx_machine *machine,
                          uint64_t clocks,
                          twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    return twx_machine_advance(machine, &input, clocks, &output, result) ==
           TWX_OK;
}

static bool advance_capture(twx_machine *machine,
                            uint64_t clocks,
                            twx_av_sample *samples,
                            size_t capacity,
                            twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, capacity, (uint32_t)TWX_CAPTURE_VIDEO
    };
    return twx_machine_advance(machine, &input, clocks, &output, result) ==
           TWX_OK;
}

static bool same_result(const twx_advance_result *left,
                        const twx_advance_result *right)
{
    return left->requested_color_clocks == right->requested_color_clocks &&
           left->consumed_color_clocks == right->consumed_color_clocks &&
           left->guest_color_clock_after == right->guest_color_clock_after &&
           left->stop_reason == right->stop_reason &&
           left->valid_channels == right->valid_channels &&
           left->samples_written == right->samples_written &&
           left->observed_frame_boundaries ==
               right->observed_frame_boundaries;
}

static bool refused_load_preserves_continuation(
    twx_cartridge_id cartridge,
    const uint8_t *bytes,
    size_t size,
    twx_status expected_status,
    bool force_wrong_expectation)
{
    uint8_t image[ROM_SIZE];
    uint8_t left_ram[8];
    uint8_t right_ram[8];
    twx_av_sample left_samples[FOLLOWUP_CLOCKS];
    twx_av_sample right_samples[FOLLOWUP_CLOCKS];
    twx_advance_result left_result;
    twx_advance_result right_result;
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    twx_status actual_status;
    bool ok;

    build_probe(image, 0x2au, 0u);
    if (!begin_machine(&subject, image) || !begin_machine(&control, image)) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return false;
    }
    ok = advance_plain(subject, 57u, &left_result) &&
         advance_plain(control, 57u, &right_result);
    actual_status = twx_machine_load_cartridge(subject, cartridge, bytes, size);
    if (force_wrong_expectation) {
        expected_status = TWX_OK;
    }
    if (actual_status != expected_status) {
        (void)printf("# refusal status actual=%d expected=%d\n",
                     (int)actual_status, (int)expected_status);
        ok = false;
    }
    ok = ok && advance_capture(subject, FOLLOWUP_CLOCKS, left_samples,
                               FOLLOWUP_CLOCKS, &left_result) &&
         advance_capture(control, FOLLOWUP_CLOCKS, right_samples,
                         FOLLOWUP_CLOCKS, &right_result) &&
         same_result(&left_result, &right_result) &&
         memcmp(left_samples, right_samples, sizeof(left_samples)) == 0 &&
         twx_machine_read_riot_ram(subject, 0u, left_ram, sizeof(left_ram)) ==
             TWX_OK &&
         twx_machine_read_riot_ram(control, 0u, right_ram,
                                   sizeof(right_ram)) == TWX_OK &&
         memcmp(left_ram, right_ram, sizeof(left_ram)) == 0;
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_invalid_replacement_preserves_continuation(bool wrong)
{
    uint8_t candidate[ROM_SIZE];
    build_probe(candidate, 0x71u, 3u);
    return refused_load_preserves_continuation(
        (twx_cartridge_id)99, candidate, ROM_SIZE,
        TWX_UNSUPPORTED_CARTRIDGE, wrong);
}

static bool test_invalid_image_boundaries_preserve_continuation(void)
{
    uint8_t candidate[ROM_SIZE];
    build_probe(candidate, 0x71u, 3u);
    return twx_machine_load_cartridge(NULL, TWX_CART_UNBANKED_4K,
                                      candidate, ROM_SIZE) ==
               TWX_INVALID_ARGUMENT &&
           refused_load_preserves_continuation(
               TWX_CART_UNBANKED_4K, candidate, 0u,
               TWX_INVALID_IMAGE_SIZE, false) &&
           refused_load_preserves_continuation(
               TWX_CART_UNBANKED_4K, candidate, ROM_SIZE - 1u,
               TWX_INVALID_IMAGE_SIZE, false) &&
           refused_load_preserves_continuation(
               TWX_CART_UNBANKED_4K, candidate, ROM_SIZE + 1u,
               TWX_INVALID_IMAGE_SIZE, false) &&
           refused_load_preserves_continuation(
               TWX_CART_UNBANKED_4K, NULL, ROM_SIZE,
               TWX_INVALID_ARGUMENT, false);
}

static bool test_copy_replacement_and_reset(void)
{
    uint8_t original[ROM_SIZE];
    uint8_t replacement[ROM_SIZE];
    uint8_t reference[ROM_SIZE];
    uint8_t subject_ram[1];
    uint8_t reference_ram[1];
    twx_av_sample subject_samples[192];
    twx_av_sample reference_samples[192];
    twx_advance_result subject_result;
    twx_advance_result reference_result;
    twx_machine *subject = NULL;
    twx_machine *reference_machine = NULL;
    bool ok;

    build_probe(original, 0x13u, 0u);
    build_probe(replacement, 0x5cu, 5u);
    memcpy(reference, replacement, sizeof(reference));
    ok = begin_machine(&subject, original) &&
         begin_machine(&reference_machine, original) &&
         twx_machine_load_cartridge(subject, TWX_CART_UNBANKED_4K,
                                    replacement, ROM_SIZE) == TWX_OK &&
         twx_machine_load_cartridge(reference_machine, TWX_CART_UNBANKED_4K,
                                    reference, ROM_SIZE) == TWX_OK;
    memset(replacement, 0x00, sizeof(replacement));
    ok = ok && advance_capture(subject, 192u, subject_samples, 192u,
                               &subject_result) &&
         advance_capture(reference_machine, 192u, reference_samples, 192u,
                        &reference_result) &&
         same_result(&subject_result, &reference_result) &&
         memcmp(subject_samples, reference_samples,
                sizeof(subject_samples)) == 0 &&
         twx_machine_read_riot_ram(subject, 0u, subject_ram, 1u) == TWX_OK &&
         twx_machine_read_riot_ram(reference_machine, 0u, reference_ram, 1u) ==
             TWX_OK &&
         subject_ram[0] == 0x5cu && reference_ram[0] == 0x5cu &&
         twx_machine_load_cartridge(subject, TWX_CART_UNBANKED_4K,
                                    reference, ROM_SIZE) == TWX_OK &&
         twx_machine_load_cartridge(reference_machine, TWX_CART_UNBANKED_4K,
                                    reference, ROM_SIZE) == TWX_OK &&
         advance_capture(subject, 192u, subject_samples, 192u,
                         &subject_result) &&
         advance_capture(reference_machine, 192u, reference_samples, 192u,
                        &reference_result) &&
         same_result(&subject_result, &reference_result) &&
         memcmp(subject_samples, reference_samples,
                sizeof(subject_samples)) == 0 &&
         twx_machine_reset(subject) == TWX_OK &&
         twx_machine_reset(subject) == TWX_OK &&
         twx_machine_reset(reference_machine) == TWX_OK &&
         advance_capture(subject, 192u, subject_samples, 192u,
                         &subject_result) &&
         advance_capture(reference_machine, 192u, reference_samples, 192u,
                        &reference_result) &&
         same_result(&subject_result, &reference_result) &&
         memcmp(subject_samples, reference_samples,
                sizeof(subject_samples)) == 0;
    twx_machine_destroy(subject);
    twx_machine_destroy(reference_machine);
    return ok;
}

static bool test_profile_and_create_refusals(void)
{
    twx_machine *sentinel = (twx_machine *)(uintptr_t)1u;
    twx_machine *empty_machine = NULL;
    twx_profile_info info;
    twx_profile_info before;
    uint8_t ram_before = 0xffu;
    uint8_t ram_after = 0xffu;
    bool ok;

    memset(&info, 0xa5, sizeof(info));
    memcpy(&before, &info, sizeof(before));
    twx_machine_destroy(NULL);
    ok = twx_machine_create((twx_profile_id)99, &sentinel) ==
               TWX_UNSUPPORTED_PROFILE &&
           sentinel == (twx_machine *)(uintptr_t)1u &&
           twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, NULL) ==
               TWX_INVALID_ARGUMENT &&
           twx_profile_get((twx_profile_id)99, &info) ==
               TWX_UNSUPPORTED_PROFILE &&
           memcmp(&info, &before, sizeof(info)) == 0 &&
           twx_profile_get(TWX_PROFILE_NTSC_DIAGNOSTIC, NULL) ==
               TWX_INVALID_ARGUMENT;
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &empty_machine) !=
        TWX_OK) {
        return false;
    }
    ok = ok &&
         twx_machine_read_riot_ram(empty_machine, 0u, &ram_before, 1u) ==
             TWX_OK &&
         twx_machine_reset(empty_machine) == TWX_NO_CARTRIDGE &&
         twx_machine_read_riot_ram(empty_machine, 0u, &ram_after, 1u) ==
             TWX_OK &&
         ram_before == 0u && ram_after == ram_before;
    twx_machine_destroy(empty_machine);
    return ok;
}

static bool test_create_allocation_failure_preserves_handle(void)
{
    twx_machine *sentinel = (twx_machine *)(uintptr_t)1u;
    twx_status status;

    twx_test_fail_next_machine_allocation();
    status = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &sentinel);
    if (twx_test_machine_allocation_failure_pending()) {
        twx_test_clear_machine_allocation_failure();
        return false;
    }
    return status == TWX_OUT_OF_MEMORY &&
           sentinel == (twx_machine *)(uintptr_t)1u;
}

static bool test_valid_replacement_needs_no_allocation(void)
{
    uint8_t original[ROM_SIZE];
    uint8_t replacement[ROM_SIZE];
    uint8_t subject_ram[1];
    uint8_t control_ram[1];
    twx_av_sample subject_samples[144];
    twx_av_sample control_samples[144];
    twx_advance_result subject_result;
    twx_advance_result control_result;
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    twx_status subject_status;
    bool allocation_not_attempted;
    bool ok;

    build_probe(original, 0x12u, 0u);
    build_probe(replacement, 0x59u, 4u);
    ok = begin_machine(&subject, original) &&
         begin_machine(&control, original);
    if (!ok) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return false;
    }
    twx_test_fail_next_cartridge_allocation();
    subject_status = twx_machine_load_cartridge(
        subject, TWX_CART_UNBANKED_4K, replacement, ROM_SIZE);
    allocation_not_attempted =
        twx_test_cartridge_allocation_failure_pending();
    twx_test_clear_cartridge_allocation_failure();
    ok = subject_status == TWX_OK && allocation_not_attempted &&
         twx_machine_load_cartridge(control, TWX_CART_UNBANKED_4K,
                                    replacement, ROM_SIZE) == TWX_OK &&
         advance_capture(subject, 144u, subject_samples, 144u,
                         &subject_result) &&
         advance_capture(control, 144u, control_samples, 144u,
                         &control_result) &&
         same_result(&subject_result, &control_result) &&
         memcmp(subject_samples, control_samples,
                sizeof(subject_samples)) == 0 &&
         twx_machine_read_riot_ram(subject, 0u, subject_ram, 1u) == TWX_OK &&
         twx_machine_read_riot_ram(control, 0u, control_ram, 1u) == TWX_OK &&
         subject_ram[0] == 0x59u && control_ram[0] == 0x59u;
    if (!ok) {
        (void)printf("# replacement status=%d allocation_not_attempted=%d\n",
                     (int)subject_status, allocation_not_attempted ? 1 : 0);
    }
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_interleaved_instances_are_independent(void)
{
    static const size_t chunks[] = {1u, 7u, 2u, 19u, 3u, 5u, 11u};
    enum { TOTAL_CLOCKS = 288 };
    uint8_t image_a[ROM_SIZE];
    uint8_t image_b[ROM_SIZE];
    uint8_t ram_a[1];
    uint8_t ram_b[1];
    uint8_t baseline_ram_a[1];
    uint8_t baseline_ram_b[1];
    twx_av_sample samples_a[TOTAL_CLOCKS];
    twx_av_sample samples_b[TOTAL_CLOCKS];
    twx_av_sample baseline_a[TOTAL_CLOCKS];
    twx_av_sample baseline_b[TOTAL_CLOCKS];
    twx_advance_result result_a;
    twx_advance_result result_b;
    twx_advance_result baseline_result_a;
    twx_advance_result baseline_result_b;
    twx_machine *machine_a = NULL;
    twx_machine *machine_b = NULL;
    twx_machine *baseline_machine_a = NULL;
    twx_machine *baseline_machine_b = NULL;
    size_t offset = 0u;
    size_t chunk_index = 0u;
    bool ok;

    build_probe(image_a, 0x31u, 0u);
    build_probe(image_b, 0x68u, 9u);
    ok = begin_machine(&machine_a, image_a) &&
         begin_machine(&machine_b, image_b) &&
         begin_machine(&baseline_machine_a, image_a) &&
         begin_machine(&baseline_machine_b, image_b);
    while (ok && offset < TOTAL_CLOCKS) {
        size_t clocks = chunks[chunk_index %
                               (sizeof(chunks) / sizeof(chunks[0]))];
        if (clocks > TOTAL_CLOCKS - offset) {
            clocks = TOTAL_CLOCKS - offset;
        }
        ok = advance_capture(machine_a, clocks, &samples_a[offset], clocks,
                             &result_a) &&
             advance_capture(machine_b, clocks, &samples_b[offset], clocks,
                             &result_b);
        offset += clocks;
        chunk_index++;
    }
    ok = ok && advance_capture(baseline_machine_a, TOTAL_CLOCKS, baseline_a,
                               TOTAL_CLOCKS, &baseline_result_a) &&
         advance_capture(baseline_machine_b, TOTAL_CLOCKS, baseline_b,
                         TOTAL_CLOCKS, &baseline_result_b) &&
         result_a.guest_color_clock_after == TOTAL_CLOCKS &&
         result_b.guest_color_clock_after == TOTAL_CLOCKS &&
         baseline_result_a.guest_color_clock_after == TOTAL_CLOCKS &&
         baseline_result_b.guest_color_clock_after == TOTAL_CLOCKS &&
         memcmp(samples_a, baseline_a, sizeof(samples_a)) == 0 &&
         memcmp(samples_b, baseline_b, sizeof(samples_b)) == 0 &&
         twx_machine_read_riot_ram(machine_a, 0u, ram_a, 1u) == TWX_OK &&
         twx_machine_read_riot_ram(machine_b, 0u, ram_b, 1u) == TWX_OK &&
         twx_machine_read_riot_ram(baseline_machine_a, 0u, baseline_ram_a,
                                   1u) == TWX_OK &&
         twx_machine_read_riot_ram(baseline_machine_b, 0u, baseline_ram_b,
                                   1u) == TWX_OK &&
         ram_a[0] == baseline_ram_a[0] &&
         ram_b[0] == baseline_ram_b[0] &&
         ram_a[0] == 0x31u && ram_b[0] == 0x68u;
    twx_machine_destroy(machine_a);
    twx_machine_destroy(machine_b);
    twx_machine_destroy(baseline_machine_a);
    twx_machine_destroy(baseline_machine_b);
    return ok;
}

static void tap_result(unsigned int number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
}

int main(int argc, char **argv)
{
    const bool wrong = argc == 2 &&
                       strcmp(argv[1], "--wrong-expectation") == 0;
    const bool replacement = test_invalid_replacement_preserves_continuation(wrong);
    const bool sizes = test_invalid_image_boundaries_preserve_continuation();
    const bool copy_reset = test_copy_replacement_and_reset();
    const bool profile = test_profile_and_create_refusals();
    const bool allocation_failure =
        test_create_allocation_failure_preserves_handle();
    const bool no_alloc = test_valid_replacement_needs_no_allocation();
    const bool interleaved = test_interleaved_instances_are_independent();
    const bool null_destroy = (twx_machine_destroy(NULL), true);
    const unsigned int failed = (!replacement ? 1u : 0u) +
                                (!sizes ? 1u : 0u) +
                                (!copy_reset ? 1u : 0u) +
                                (!profile ? 1u : 0u) +
                                (!allocation_failure ? 1u : 0u) +
                                (!no_alloc ? 1u : 0u) +
                                (!interleaved ? 1u : 0u) +
                                (!null_destroy ? 1u : 0u);

    if (wrong && !replacement) {
        (void)puts("# ORACLE_MISMATCH: wrong refusal expectation was rejected");
    }
    (void)printf("1..%u\n", TAP_TEST_COUNT);
    tap_result(1u, "invalid_replacement_preserves_continuation", replacement);
    tap_result(2u, "invalid_image_sizes_and_null_bytes_preserve_state", sizes);
    tap_result(3u, "replacement_copies_content_and_reset_restarts_boot", copy_reset);
    tap_result(4u, "invalid_profile_preserves_outputs_and_create_handle", profile);
    tap_result(5u, "create_allocation_failure_preserves_output_handle",
               allocation_failure);
    tap_result(6u, "valid_replacement_commits_without_allocation", no_alloc);
    tap_result(7u, "interleaved_instances_match_independent_baselines", interleaved);
    tap_result(8u, "destroy_null_is_safe", null_destroy);
    return failed == 0u ? 0 : 1;
}
