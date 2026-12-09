#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

enum { ROM_SIZE = 4096, REQUEST_CLOCKS = 32, SAMPLE_COUNT = 33 };

typedef enum rejected_request {
    REJECT_NULL_INPUT,
    REJECT_NULL_OUTPUT,
    REJECT_NULL_RESULT,
    REJECT_ZERO_BUDGET,
    REJECT_OVER_BUDGET,
    REJECT_UNKNOWN_CHANNEL,
    REJECT_NULL_SPAN,
    REJECT_VIDEO_SHORT,
    REJECT_AUDIO_SHORT,
    REJECT_COMBINED_SHORT
} rejected_request;

static void build_loop(uint8_t image[ROM_SIZE])
{
    memset(image, 0xeau, ROM_SIZE);
    image[0] = 0x4cu; /* JMP $F000 keeps advancing without sync. */
    image[1] = 0x00u;
    image[2] = 0xf0u;
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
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

static bool advance_without_capture(twx_machine *machine, uint64_t clocks)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;

    return twx_machine_advance(machine, &input, clocks, &output, &result) ==
               TWX_OK &&
           result.requested_color_clocks == clocks &&
           result.consumed_color_clocks == clocks &&
           result.guest_color_clock_after == clocks &&
           result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result.valid_channels == 0u && result.samples_written == 0u;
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

static bool continue_equivalent(twx_machine *subject, twx_machine *control)
{
    const twx_input input = {0};
    twx_av_sample subject_samples[REQUEST_CLOCKS];
    twx_av_sample control_samples[REQUEST_CLOCKS];
    twx_output_buffers subject_output = {
        subject_samples, REQUEST_CLOCKS,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    twx_output_buffers control_output = {
        control_samples, REQUEST_CLOCKS,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    twx_advance_result subject_result;
    twx_advance_result control_result;

    memset(subject_samples, 0xa5, sizeof(subject_samples));
    memset(control_samples, 0xa5, sizeof(control_samples));
    return twx_machine_advance(subject, &input, REQUEST_CLOCKS,
                               &subject_output, &subject_result) == TWX_OK &&
           twx_machine_advance(control, &input, REQUEST_CLOCKS,
                               &control_output, &control_result) == TWX_OK &&
           same_result(&subject_result, &control_result) &&
           memcmp(subject_samples, control_samples,
                  sizeof(subject_samples)) == 0;
}

static bool run_rejected_request(rejected_request rejected,
                                 twx_status expected_status)
{
    uint8_t image[ROM_SIZE];
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    twx_av_sample samples[SAMPLE_COUNT];
    twx_av_sample sample_copy[SAMPLE_COUNT];
    twx_advance_result result;
    twx_advance_result result_copy;
    twx_input input = {0};
    twx_output_buffers output = {
        samples, REQUEST_CLOCKS,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    twx_output_buffers output_copy;
    uint64_t clocks = REQUEST_CLOCKS;
    const twx_input *input_pointer = &input;
    twx_output_buffers *output_pointer = &output;
    twx_advance_result *result_pointer = &result;
    bool ok;

    build_loop(image);
    if (!begin_machine(&subject, image) || !begin_machine(&control, image)) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return false;
    }
    ok = advance_without_capture(subject, 19u) &&
         advance_without_capture(control, 19u);
    memset(samples, 0xa5, sizeof(samples));
    memset(&result, 0xa5, sizeof(result));
    memcpy(sample_copy, samples, sizeof(samples));
    memcpy(&result_copy, &result, sizeof(result));

    switch (rejected) {
    case REJECT_NULL_INPUT:
        input_pointer = NULL;
        break;
    case REJECT_NULL_OUTPUT:
        output_pointer = NULL;
        break;
    case REJECT_NULL_RESULT:
        result_pointer = NULL;
        break;
    case REJECT_ZERO_BUDGET:
        clocks = 0u;
        break;
    case REJECT_OVER_BUDGET:
        clocks = (uint64_t)TWX_MAX_ADVANCE_COLOR_CLOCKS + 1u;
        break;
    case REJECT_UNKNOWN_CHANNEL:
        output.requested_channels = 0x80000000u;
        break;
    case REJECT_NULL_SPAN:
        output.samples = NULL;
        break;
    case REJECT_VIDEO_SHORT:
        output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
        output.capacity_color_clocks = REQUEST_CLOCKS - 1u;
        break;
    case REJECT_AUDIO_SHORT:
        output.requested_channels = (uint32_t)TWX_CAPTURE_AUDIO;
        output.capacity_color_clocks = REQUEST_CLOCKS - 1u;
        break;
    case REJECT_COMBINED_SHORT:
        output.capacity_color_clocks = REQUEST_CLOCKS - 1u;
        break;
    }
    output_copy = output;
    ok = ok && twx_machine_advance(subject, input_pointer, clocks,
                                   output_pointer, result_pointer) ==
                   expected_status &&
         memcmp(samples, sample_copy, sizeof(samples)) == 0 &&
         memcmp(&output, &output_copy, sizeof(output)) == 0 &&
         (result_pointer == NULL ||
          memcmp(&result, &result_copy, sizeof(result)) == 0) &&
         continue_equivalent(subject, control);

    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_exact_capture_capacities(void)
{
    static const uint32_t masks[] = {
        0u, (uint32_t)TWX_CAPTURE_VIDEO, (uint32_t)TWX_CAPTURE_AUDIO,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    uint8_t image[ROM_SIZE];
    size_t mask_index;
    bool ok = true;

    build_loop(image);
    for (mask_index = 0u; mask_index < sizeof(masks) / sizeof(masks[0]);
         mask_index++) {
        twx_machine *machine = NULL;
        twx_av_sample samples[SAMPLE_COUNT];
        twx_advance_result result;
        const twx_input input = {0};
        const uint32_t mask = masks[mask_index];
        twx_output_buffers output = {
            mask == 0u ? NULL : samples,
            mask == 0u ? 0u : REQUEST_CLOCKS,
            mask
        };

        memset(samples, 0xa5, sizeof(samples));
        ok = begin_machine(&machine, image) &&
             twx_machine_advance(machine, &input, REQUEST_CLOCKS, &output,
                                 &result) == TWX_OK &&
             result.requested_color_clocks == REQUEST_CLOCKS &&
             result.consumed_color_clocks == REQUEST_CLOCKS &&
             result.guest_color_clock_after == REQUEST_CLOCKS &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             result.valid_channels == mask &&
             result.samples_written == (mask == 0u ? 0u : REQUEST_CLOCKS) &&
             result.observed_frame_boundaries == 0u;
        if (ok && mask != 0u) {
            size_t index;
            for (index = 0u; index < REQUEST_CLOCKS; index++) {
                if (((mask & (uint32_t)TWX_CAPTURE_VIDEO) == 0u &&
                     (samples[index].color_code != 0u ||
                      samples[index].video_flags != 0u)) ||
                    ((mask & (uint32_t)TWX_CAPTURE_AUDIO) == 0u &&
                     (samples[index].audio_channel_0 != 0u ||
                      samples[index].audio_channel_1 != 0u))) {
                    ok = false;
                    break;
                }
            }
            ok = ok && samples[REQUEST_CLOCKS].color_code == 0xa5u &&
                 samples[REQUEST_CLOCKS].video_flags == 0xa5u &&
                 samples[REQUEST_CLOCKS].audio_channel_0 == 0xa5u &&
                 samples[REQUEST_CLOCKS].audio_channel_1 == 0xa5u;
        }
        twx_machine_destroy(machine);
        if (!ok) {
            return false;
        }
    }
    return ok;
}

static bool rejected_load_preserves_continuation(twx_status status,
                                                 twx_cartridge_id board,
                                                 const uint8_t *bytes,
                                                 size_t size)
{
    uint8_t image[ROM_SIZE];
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    bool ok;

    build_loop(image);
    if (!begin_machine(&subject, image) || !begin_machine(&control, image)) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return false;
    }
    ok = advance_without_capture(subject, 23u) &&
         advance_without_capture(control, 23u) &&
         twx_machine_load_cartridge(subject, board, bytes, size) == status &&
         continue_equivalent(subject, control);
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_invalid_content_enums_and_ram_preserve_state(void)
{
    uint8_t image[ROM_SIZE];
    uint8_t oversized[ROM_SIZE + 1u];
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    twx_machine *created = NULL;
    twx_machine *created_copy;
    twx_profile_info profile;
    twx_profile_info profile_copy;
    uint8_t byte = 0xa5u;
    bool ok;

    build_loop(image);
    memset(oversized, 0x5a, sizeof(oversized));
    ok = begin_machine(&created, image);
    created_copy = created;
    ok = ok && rejected_load_preserves_continuation(
             TWX_INVALID_IMAGE_SIZE, TWX_CART_UNBANKED_4K, image, 0u) &&
         rejected_load_preserves_continuation(
             TWX_INVALID_IMAGE_SIZE, TWX_CART_UNBANKED_4K, image,
             ROM_SIZE - 1u) &&
         rejected_load_preserves_continuation(
             TWX_INVALID_IMAGE_SIZE, TWX_CART_UNBANKED_4K, oversized,
             sizeof(oversized)) &&
         rejected_load_preserves_continuation(
             TWX_UNSUPPORTED_CARTRIDGE,
             (twx_cartridge_id)99, image,
             ROM_SIZE) &&
         twx_machine_create((twx_profile_id)99, &created) ==
             TWX_UNSUPPORTED_PROFILE &&
         created == created_copy;

    memset(&profile, 0xa5, sizeof(profile));
    memcpy(&profile_copy, &profile, sizeof(profile));
    ok = ok && twx_profile_get((twx_profile_id)99, &profile) ==
                   TWX_UNSUPPORTED_PROFILE &&
         memcmp(&profile, &profile_copy, sizeof(profile)) == 0;

    if (ok && begin_machine(&subject, image) && begin_machine(&control, image)) {
        ok = advance_without_capture(subject, 23u) &&
             advance_without_capture(control, 23u) &&
             twx_machine_read_riot_ram(subject, 129u, &byte, 1u) ==
                 TWX_INVALID_ARGUMENT &&
             byte == 0xa5u &&
             twx_machine_read_riot_ram(subject, 127u, &byte, 2u) ==
                 TWX_INVALID_ARGUMENT &&
             byte == 0xa5u &&
             twx_machine_read_riot_ram(subject, 0u, NULL, 1u) ==
                 TWX_INVALID_ARGUMENT &&
             continue_equivalent(subject, control);
    } else {
        ok = false;
    }
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    twx_machine_destroy(created);
    return ok;
}

static bool test_cumulative_clock_overflow_refuses_without_mutation(void)
{
    uint8_t image[ROM_SIZE];
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    twx_av_sample samples[SAMPLE_COUNT];
    twx_advance_result result;
    twx_advance_result result_copy;
    twx_input input = {0};
    twx_output_buffers output = {
        samples, REQUEST_CLOCKS,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    const uint64_t near_limit = UINT64_MAX - REQUEST_CLOCKS + 1u;
    const twx_av_sample sentinel = {0xa5u, 0xa5u, 0xa5u, 0xa5u};
    size_t sample_index;
    bool ok;

    build_loop(image);
    if (!begin_machine(&subject, image) || !begin_machine(&control, image)) {
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        return false;
    }
    ok = advance_without_capture(subject, 19u) &&
         advance_without_capture(control, 19u);
    subject->guest_color_clock = near_limit;
    control->guest_color_clock = near_limit;
    memset(samples, 0xa5, sizeof(samples));
    memset(&result, 0xa5, sizeof(result));
    memcpy(&result_copy, &result, sizeof(result));
    ok = ok && twx_machine_advance(subject, &input, REQUEST_CLOCKS,
                                   &output, &result) == TWX_ADVANCE_LIMIT &&
         subject->guest_color_clock == near_limit &&
         subject->cpu_cycle_count == control->cpu_cycle_count &&
         memcmp(&result, &result_copy, sizeof(result)) == 0;
    for (sample_index = 0u; sample_index < SAMPLE_COUNT; sample_index++) {
        if (memcmp(&samples[sample_index], &sentinel, sizeof(sentinel)) != 0) {
            ok = false;
            break;
        }
    }
    /* Restore the test-only clock seam identically, then compare public
     * continuation; all other state remained under the public API. */
    subject->guest_color_clock = 0u;
    control->guest_color_clock = 0u;
    subject->cpu_divider_phase = 0u;
    control->cpu_divider_phase = 0u;
    ok = ok && continue_equivalent(subject, control);
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_null_machine_handles_preserve_storage(void)
{
    uint8_t image[ROM_SIZE];
    uint8_t byte = 0xa5u;
    twx_av_sample samples[SAMPLE_COUNT];
    twx_advance_result result;
    twx_advance_result result_copy;
    twx_input input = {0};
    twx_output_buffers output = {
        samples, REQUEST_CLOCKS, (uint32_t)TWX_CAPTURE_VIDEO
    };
    bool ok;

    build_loop(image);
    memset(samples, 0xa5, sizeof(samples));
    memset(&result, 0xa5, sizeof(result));
    memcpy(&result_copy, &result, sizeof(result));
    ok = twx_machine_advance(NULL, &input, REQUEST_CLOCKS, &output,
                             &result) == TWX_INVALID_ARGUMENT &&
         twx_machine_load_cartridge(NULL, TWX_CART_UNBANKED_4K, image,
                                    ROM_SIZE) == TWX_INVALID_ARGUMENT &&
         twx_machine_reset(NULL) == TWX_INVALID_ARGUMENT &&
         twx_machine_read_riot_ram(NULL, 0u, &byte, 1u) ==
             TWX_INVALID_ARGUMENT &&
         byte == 0xa5u &&
         memcmp(&result, &result_copy, sizeof(result)) == 0;
    twx_machine_destroy(NULL);
    return ok;
}

static void tap_result(unsigned number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
    if (!passed) {
        (void)printf("# ORACLE_MISMATCH: %s\n", name);
    }
}

int main(void)
{
    const bool hostile =
        run_rejected_request(REJECT_NULL_INPUT, TWX_INVALID_ARGUMENT) &&
        run_rejected_request(REJECT_NULL_OUTPUT, TWX_INVALID_ARGUMENT) &&
        run_rejected_request(REJECT_NULL_RESULT, TWX_INVALID_ARGUMENT) &&
        run_rejected_request(REJECT_ZERO_BUDGET, TWX_INVALID_ARGUMENT) &&
        run_rejected_request(REJECT_OVER_BUDGET, TWX_ADVANCE_LIMIT) &&
        run_rejected_request(REJECT_UNKNOWN_CHANNEL, TWX_INVALID_ARGUMENT) &&
        run_rejected_request(REJECT_NULL_SPAN, TWX_INVALID_ARGUMENT) &&
        run_rejected_request(REJECT_VIDEO_SHORT, TWX_OUTPUT_TOO_SMALL) &&
        run_rejected_request(REJECT_AUDIO_SHORT, TWX_OUTPUT_TOO_SMALL) &&
        run_rejected_request(REJECT_COMBINED_SHORT, TWX_OUTPUT_TOO_SMALL);
    const bool capacities = test_exact_capture_capacities();
    const bool content = test_invalid_content_enums_and_ram_preserve_state();
    const bool overflow =
        test_cumulative_clock_overflow_refuses_without_mutation();
    const bool null_handles = test_null_machine_handles_preserve_storage();
    const unsigned failures = (!hostile ? 1u : 0u) +
                              (!capacities ? 1u : 0u) +
                              (!content ? 1u : 0u) +
                              (!overflow ? 1u : 0u) +
                              (!null_handles ? 1u : 0u);

    (void)puts("1..5");
    tap_result(1u, "hostile_advance_refusals_preserve_continuation", hostile);
    tap_result(2u, "exact_audio_video_and_combined_capacities", capacities);
    tap_result(3u, "invalid_content_enums_and_ram_ranges", content);
    tap_result(4u, "cumulative_clock_overflow_refuses_before_mutation",
               overflow);
    tap_result(5u, "null_machine_handles_preserve_caller_storage",
               null_handles);
    return failures == 0u ? 0 : 1;
}
