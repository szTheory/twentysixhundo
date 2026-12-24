#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#define TWX_TEST_SOURCE_SHA256 TWX_CARTRIDGE_2K_SOURCE_SHA256

enum {
    ROM_2K_SIZE = 2048,
    ROM_4K_SIZE = 4096,
    STARTUP_CLOCKS = 51,
    CONTINUATION_CLOCKS = 48,
    TOTAL_SPLIT_CLOCKS = 51,
    TAP_TEST_COUNT = 5
};

/* Original project-authored guest. Its expected behavior follows the literal
 * LDA/STA instruction sequence and the MOS reset-vector sequence: after seven
 * reset cycles, it writes COLUBK=$3E and RIOT RAM[$80]=$5A. This fixture is a
 * model test, not a physical power-on or hardware-accuracy claim. Local test
 * use follows project authorship; redistribution rights are reserved. */
static void build_guest(uint8_t *image,
                        size_t image_size,
                        uint8_t ram_marker,
                        uint8_t background_color)
{
    const uint8_t program[] = {
        0xa9u, background_color, /* F000: LDA #color */
        0x85u, 0x09u,            /* F002: STA COLUBK */
        0xa9u, ram_marker,       /* F004: LDA #marker */
        0x85u, 0x80u,            /* F006: STA RIOT RAM[$80] */
        0x4cu, 0x08u, 0xf0u      /* F008: JMP $F008 */
    };

    memset(image, 0xeau, image_size);
    memcpy(image, program, sizeof(program));
    image[image_size - 4u] = 0x00u;
    image[image_size - 3u] = 0xf0u;
}

static twx_machine *machine_with_image(twx_profile_id profile,
                                       twx_cartridge_id board,
                                       const uint8_t *image,
                                       size_t size)
{
    twx_machine *machine = NULL;

    if (twx_machine_create(profile, &machine) != TWX_OK || machine == NULL) {
        twx_machine_destroy(machine);
        return NULL;
    }
    if (twx_machine_load_cartridge(machine, board, image, size) != TWX_OK) {
        twx_machine_destroy(machine);
        return NULL;
    }
    return machine;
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

static bool advance_plain(twx_machine *machine,
                          const twx_input *input,
                          uint64_t budget,
                          uint64_t expected_guest_after,
                          twx_advance_result *result)
{
    twx_output_buffers output = {NULL, 0u, 0u};

    return twx_machine_advance(machine, input, budget, &output, result) ==
               TWX_OK &&
           result->requested_color_clocks == budget &&
           result->consumed_color_clocks == budget &&
           result->guest_color_clock_after == expected_guest_after &&
           result->stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result->valid_channels == 0u && result->samples_written == 0u;
}

static bool advance_capture(twx_machine *machine,
                            const twx_input *input,
                            uint64_t budget,
                            uint64_t expected_guest_after,
                            twx_av_sample *samples,
                            size_t capacity,
                            twx_advance_result *result)
{
    twx_output_buffers output = {
        samples, capacity,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };

    return twx_machine_advance(machine, input, budget, &output, result) ==
               TWX_OK &&
           result->requested_color_clocks == budget &&
           result->consumed_color_clocks == budget &&
           result->guest_color_clock_after == expected_guest_after &&
           result->stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result->valid_channels ==
               (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) &&
           result->samples_written == (size_t)budget;
}

static bool sample_is_canary(const twx_av_sample *sample)
{
    return sample->color_code == 0xa5u && sample->video_flags == 0xa5u &&
           sample->audio_channel_0 == 0xa5u &&
           sample->audio_channel_1 == 0xa5u;
}

static bool read_guest_marker(const twx_machine *machine, uint8_t *marker)
{
    return twx_machine_read_riot_ram(machine, 0u, marker, 1u) == TWX_OK;
}

static bool test_profile_seeds_and_guest_startup(uint8_t expected_marker)
{
    uint8_t image[ROM_2K_SIZE];
    uint8_t ram[TWX_RIOT_RAM_SIZE];
    twx_av_sample samples[STARTUP_CLOCKS + 1u];
    twx_advance_result result;
    twx_profile_info rejected_profile;
    twx_profile_info rejected_copy;
    twx_machine *machine = NULL;
    twx_machine *sentinel;
    const twx_input input = {0};
    uint8_t observed_marker = 0u;
    bool ok;

    memset(&rejected_profile, 0xa5, sizeof(rejected_profile));
    memcpy(&rejected_copy, &rejected_profile, sizeof(rejected_copy));
    ok = twx_profile_get((twx_profile_id)3, &rejected_profile) ==
             TWX_UNSUPPORTED_PROFILE &&
         memcmp(&rejected_profile, &rejected_copy,
                sizeof(rejected_profile)) == 0 &&
         twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) == TWX_OK &&
         machine != NULL;
    if (!ok) {
        twx_machine_destroy(machine);
        return false;
    }
    sentinel = machine;
    ok = twx_machine_create((twx_profile_id)3, &sentinel) ==
             TWX_UNSUPPORTED_PROFILE &&
         sentinel == machine && machine->accumulator == 0u &&
         machine->x_register == 0u && machine->y_register == 0u &&
         machine->status == 0x24u && machine->stack_pointer == 0u &&
         machine->cpu_stage == TWX_CPU_RESET && machine->reset_phase == 0u &&
         machine->guest_color_clock == 0u && machine->cpu_divider_phase == 0u &&
         machine->input_snapshot.joystick_up == false &&
         machine->input_snapshot.joystick_down == false &&
         machine->input_snapshot.joystick_left == false &&
         machine->input_snapshot.joystick_right == false &&
         machine->input_snapshot.joystick_fire == false &&
         machine->input_snapshot.console_reset == false &&
         machine->input_snapshot.console_select == false;
    memset(ram, 0xa5, sizeof(ram));
    ok = ok && twx_machine_read_riot_ram(machine, 0u, ram, sizeof(ram)) ==
                   TWX_OK;
    for (size_t index = 0u; ok && index < sizeof(ram); ++index) {
        ok = ram[index] == 0u;
    }
    for (size_t index = 0u; ok && index < sizeof(machine->tia_registers);
         ++index) {
        ok = machine->tia_registers[index] == 0u;
    }

    build_guest(image, sizeof(image), 0x5au, 0x3eu);
    ok = ok && twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_2K,
                                          image, sizeof(image)) == TWX_OK &&
         machine->cartridge_board == TWX_CART_UNBANKED_2K &&
         machine->cartridge_size == ROM_2K_SIZE &&
         machine->cartridge_mask == 0x07ffu &&
         twx_machine_reset(machine) == TWX_OK &&
         machine->cartridge_board == TWX_CART_UNBANKED_2K &&
         machine->cartridge_mask == 0x07ffu;
    memset(image, 0, sizeof(image));
    memset(samples, 0xa5, sizeof(samples));
    ok = ok && advance_capture(machine, &input, STARTUP_CLOCKS,
                               STARTUP_CLOCKS, samples, STARTUP_CLOCKS,
                               &result) &&
         sample_is_canary(&samples[STARTUP_CLOCKS]) &&
         machine->tia_registers[0x09u] == 0x3eu &&
         read_guest_marker(machine, &observed_marker) &&
         (observed_marker == expected_marker);
    if (!ok && machine != NULL && read_guest_marker(machine, &observed_marker) &&
        observed_marker != expected_marker) {
        (void)printf("# ORACLE_MISMATCH: guest startup marker expected=%02X actual=%02X\n",
                     expected_marker, observed_marker);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool trace_is(const twx_machine *machine,
                     size_t index,
                     uint64_t cycle,
                     uint16_t address,
                     uint8_t value)
{
    twx_bus_trace_record record;

    return twx_test_trace_get(machine, index, &record) &&
           record.cycle == cycle && record.address == address &&
           record.value == value && record.device == TWX_BUS_CARTRIDGE &&
           !record.write;
}

static bool test_masks_and_reset_vector(void)
{
    uint8_t image_2k[ROM_2K_SIZE];
    uint8_t image_4k[ROM_4K_SIZE];
    twx_machine *machine_2k = NULL;
    twx_machine *machine_4k = NULL;
    twx_advance_result result;
    const twx_input input = {0};
    bool ok = true;

    for (size_t index = 0u; index < sizeof(image_2k); ++index) {
        image_2k[index] = (uint8_t)((index * 29u + 17u) & 0xffu);
    }
    image_2k[0x7fcu] = 0x00u;
    image_2k[0x7fdu] = 0xf0u;
    image_2k[0x000u] = 0x12u;
    image_2k[0x7ffu] = 0x7bu;
    machine_2k = machine_with_image(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                    TWX_CART_UNBANKED_2K,
                                    image_2k, sizeof(image_2k));
    ok = machine_2k != NULL &&
         machine_2k->cartridge_mask == 0x07ffu &&
         machine_2k->cartridge_size == ROM_2K_SIZE &&
         machine_2k->cartridge_board == TWX_CART_UNBANKED_2K &&
         machine_2k->cartridge[0x800u] == 0u &&
         twx_bus_read(machine_2k, 0x1000u) == image_2k[0x000u] &&
         twx_bus_read(machine_2k, 0x1800u) == image_2k[0x000u] &&
         twx_bus_read(machine_2k, 0x3000u) == image_2k[0x000u] &&
         twx_bus_read(machine_2k, 0x17ffu) == image_2k[0x7ffu] &&
         twx_bus_read(machine_2k, 0x1fffu) == image_2k[0x7ffu];
    if (ok) {
        twx_test_trace_clear(machine_2k);
        ok = twx_machine_advance(machine_2k, &input, 21u,
                                 &(twx_output_buffers){NULL, 0u, 0u},
                                 &result) == TWX_OK &&
             result.requested_color_clocks == 21u &&
             result.consumed_color_clocks == 21u &&
             result.guest_color_clock_after == 21u &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             machine_2k->program_counter == 0xf000u &&
             twx_test_trace_count(machine_2k) == 7u &&
             trace_is(machine_2k, 5u, 6u, 0x1ffcu, 0x00u) &&
             trace_is(machine_2k, 6u, 7u, 0x1ffdu, 0xf0u);
    }

    build_guest(image_4k, sizeof(image_4k), 0x6cu, 0x29u);
    image_4k[0x000u] = 0x42u;
    image_4k[0x800u] = 0xb3u;
    machine_4k = machine_with_image(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                    TWX_CART_UNBANKED_4K,
                                    image_4k, sizeof(image_4k));
    ok = ok && machine_4k != NULL &&
         machine_4k->cartridge_mask == 0x0fffu &&
         machine_4k->cartridge_size == ROM_4K_SIZE &&
         machine_4k->cartridge_board == TWX_CART_UNBANKED_4K &&
         twx_bus_read(machine_4k, 0x1000u) == image_4k[0x000u] &&
         twx_bus_read(machine_4k, 0x1800u) == image_4k[0x800u];
    twx_machine_destroy(machine_2k);
    twx_machine_destroy(machine_4k);
    return ok;
}

typedef struct refused_load_case {
    twx_cartridge_id board;
    const uint8_t *bytes;
    size_t size;
    twx_status expected_status;
} refused_load_case;

static bool refusal_preserves_pair(const refused_load_case *request)
{
    uint8_t current[ROM_2K_SIZE];
    uint8_t input_copy[ROM_4K_SIZE + 1u];
    twx_av_sample subject_samples[CONTINUATION_CLOCKS + 1u];
    twx_av_sample control_samples[CONTINUATION_CLOCKS + 1u];
    uint8_t subject_ram[TWX_RIOT_RAM_SIZE];
    uint8_t control_ram[TWX_RIOT_RAM_SIZE];
    twx_advance_result subject_result;
    twx_advance_result control_result;
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    const twx_input logical_input = {
        false, false, false, true, true, false, false
    };
    bool source_unchanged = true;
    bool ok;

    build_guest(current, sizeof(current), 0x5au, 0x3eu);
    subject = machine_with_image(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                 TWX_CART_UNBANKED_2K,
                                 current, sizeof(current));
    control = machine_with_image(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                 TWX_CART_UNBANKED_2K,
                                 current, sizeof(current));
    ok = subject != NULL && control != NULL &&
         advance_plain(subject, &logical_input, 18u, 18u, &subject_result) &&
         advance_plain(control, &logical_input, 18u, 18u, &control_result) &&
         same_result(&subject_result, &control_result) &&
         memcmp(subject, control, sizeof(*subject)) == 0;
    if (!ok) {
        goto done;
    }

    if (request->bytes != NULL && request->size <= sizeof(input_copy)) {
        memcpy(input_copy, request->bytes, request->size);
    } else if (request->bytes != NULL) {
        memcpy(input_copy, request->bytes, sizeof(input_copy));
    }
    ok = twx_machine_load_cartridge(subject, request->board, request->bytes,
                                    request->size) ==
             request->expected_status &&
         memcmp(subject, control, sizeof(*subject)) == 0 &&
         memcmp(&subject->input_snapshot, &logical_input,
                sizeof(logical_input)) == 0;
    if (request->bytes != NULL) {
        const size_t compare_size = request->size <= sizeof(input_copy)
                                        ? request->size
                                        : sizeof(input_copy);
        source_unchanged = memcmp(input_copy, request->bytes,
                                  compare_size) == 0;
    }
    memset(subject_samples, 0xa5, sizeof(subject_samples));
    memset(control_samples, 0xa5, sizeof(control_samples));
    ok = ok && source_unchanged &&
         advance_capture(subject, &logical_input, CONTINUATION_CLOCKS,
                         18u + CONTINUATION_CLOCKS, subject_samples,
                         CONTINUATION_CLOCKS, &subject_result) &&
         advance_capture(control, &logical_input, CONTINUATION_CLOCKS,
                         18u + CONTINUATION_CLOCKS, control_samples,
                         CONTINUATION_CLOCKS, &control_result) &&
         same_result(&subject_result, &control_result) &&
         memcmp(subject_samples, control_samples,
                CONTINUATION_CLOCKS * sizeof(subject_samples[0])) == 0 &&
         sample_is_canary(&subject_samples[CONTINUATION_CLOCKS]) &&
         sample_is_canary(&control_samples[CONTINUATION_CLOCKS]) &&
         twx_machine_read_riot_ram(subject, 0u, subject_ram,
                                   sizeof(subject_ram)) == TWX_OK &&
         twx_machine_read_riot_ram(control, 0u, control_ram,
                                   sizeof(control_ram)) == TWX_OK &&
         memcmp(subject_ram, control_ram, sizeof(subject_ram)) == 0 &&
         subject_ram[0] == 0x5au &&
         subject->tia_registers[0x09u] == 0x3eu;

done:
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_refused_loads_preserve_continuation(void)
{
    uint8_t candidates[ROM_4K_SIZE + 1u];
    refused_load_case requests[] = {
        {TWX_CART_UNBANKED_2K, candidates, ROM_2K_SIZE - 1u,
         TWX_INVALID_IMAGE_SIZE},
        {TWX_CART_UNBANKED_2K, candidates, ROM_2K_SIZE + 1u,
         TWX_INVALID_IMAGE_SIZE},
        {TWX_CART_UNBANKED_4K, candidates, ROM_2K_SIZE,
         TWX_INVALID_IMAGE_SIZE},
        {TWX_CART_UNBANKED_2K, candidates, ROM_4K_SIZE,
         TWX_INVALID_IMAGE_SIZE},
        {TWX_CART_UNBANKED_2K, candidates, SIZE_MAX,
         TWX_INVALID_IMAGE_SIZE},
        {TWX_CART_UNBANKED_2K, NULL, ROM_2K_SIZE, TWX_INVALID_ARGUMENT},
        {(twx_cartridge_id)99, candidates, ROM_2K_SIZE,
         TWX_UNSUPPORTED_CARTRIDGE}
    };

    build_guest(candidates, sizeof(candidates), 0x71u, 0x2au);
    for (size_t index = 0u;
         index < sizeof(requests) / sizeof(requests[0]); ++index) {
        if (!refusal_preserves_pair(&requests[index])) {
            (void)printf("# refusal case %zu changed the paired session\n",
                         index);
            return false;
        }
    }
    return twx_machine_load_cartridge(NULL, TWX_CART_UNBANKED_2K,
                                      candidates, ROM_2K_SIZE) ==
           TWX_INVALID_ARGUMENT;
}

static bool cross_board_replacement(twx_cartridge_id initial_board,
                                    size_t initial_size,
                                    twx_cartridge_id replacement_board,
                                    size_t replacement_size)
{
    uint8_t initial_image[ROM_4K_SIZE];
    uint8_t replacement_image[ROM_4K_SIZE];
    uint8_t reference_image[ROM_4K_SIZE];
    uint8_t subject_marker = 0u;
    uint8_t control_marker = 0u;
    twx_av_sample subject_samples[STARTUP_CLOCKS + 1u];
    twx_av_sample control_samples[STARTUP_CLOCKS + 1u];
    twx_advance_result subject_result;
    twx_advance_result control_result;
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    const twx_input input = {false, false, false, false, false, true, false};
    twx_status load_status;
    bool allocation_not_attempted;
    bool ok;
    const uint16_t replacement_mask =
        replacement_board == TWX_CART_UNBANKED_2K ? 0x07ffu : 0x0fffu;

    build_guest(initial_image, initial_size, 0x13u, 0x18u);
    build_guest(replacement_image, replacement_size, 0x5cu, 0x3eu);
    memcpy(reference_image, replacement_image, replacement_size);
    subject = machine_with_image(TWX_PROFILE_NTSC_COLOR, initial_board,
                                 initial_image, initial_size);
    control = machine_with_image(TWX_PROFILE_NTSC_COLOR, initial_board,
                                 initial_image, initial_size);
    ok = subject != NULL && control != NULL &&
         advance_plain(subject, &input, 19u, 19u, &subject_result) &&
         advance_plain(control, &input, 19u, 19u, &control_result) &&
         same_result(&subject_result, &control_result);
    if (!ok) {
        goto done;
    }

    twx_test_fail_next_cartridge_allocation();
    load_status = twx_machine_load_cartridge(subject, replacement_board,
                                             replacement_image,
                                             replacement_size);
    allocation_not_attempted =
        twx_test_cartridge_allocation_failure_pending();
    twx_test_clear_cartridge_allocation_failure();
    ok = load_status == TWX_OK && allocation_not_attempted &&
         twx_machine_load_cartridge(control, replacement_board,
                                    reference_image,
                                    replacement_size) == TWX_OK;
    memset(replacement_image, 0, sizeof(replacement_image));
    ok = ok && subject->cartridge_board == replacement_board &&
         control->cartridge_board == replacement_board &&
         subject->cartridge_size == replacement_size &&
         subject->cartridge_mask == replacement_mask &&
         subject->guest_color_clock == 0u && control->guest_color_clock == 0u &&
         subject->cpu_stage == TWX_CPU_RESET && control->cpu_stage == TWX_CPU_RESET &&
         memcmp(subject->cartridge, control->cartridge,
                sizeof(subject->cartridge)) == 0 &&
         twx_machine_reset(subject) == TWX_OK &&
         twx_machine_reset(control) == TWX_OK &&
         subject->cartridge_board == replacement_board &&
         subject->cartridge_mask == replacement_mask &&
         memcmp(subject, control, sizeof(*subject)) == 0;
    memset(subject_samples, 0xa5, sizeof(subject_samples));
    memset(control_samples, 0xa5, sizeof(control_samples));
    ok = ok && advance_capture(subject, &(twx_input){0}, STARTUP_CLOCKS,
                               STARTUP_CLOCKS, subject_samples,
                               STARTUP_CLOCKS, &subject_result) &&
         advance_capture(control, &(twx_input){0}, STARTUP_CLOCKS,
                         STARTUP_CLOCKS, control_samples,
                         STARTUP_CLOCKS, &control_result) &&
         same_result(&subject_result, &control_result) &&
         memcmp(subject_samples, control_samples,
                STARTUP_CLOCKS * sizeof(subject_samples[0])) == 0 &&
         sample_is_canary(&subject_samples[STARTUP_CLOCKS]) &&
         sample_is_canary(&control_samples[STARTUP_CLOCKS]) &&
         read_guest_marker(subject, &subject_marker) &&
         read_guest_marker(control, &control_marker) &&
         subject_marker == 0x5cu && control_marker == 0x5cu &&
         subject->tia_registers[0x09u] == 0x3eu &&
         memcmp(subject, control, sizeof(*subject)) == 0;

done:
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_cross_board_copy_reset_and_no_allocation(void)
{
    return cross_board_replacement(TWX_CART_UNBANKED_2K, ROM_2K_SIZE,
                                   TWX_CART_UNBANKED_4K, ROM_4K_SIZE) &&
           cross_board_replacement(TWX_CART_UNBANKED_4K, ROM_4K_SIZE,
                                   TWX_CART_UNBANKED_2K, ROM_2K_SIZE);
}

static bool test_split_calls_and_interleaved_instances(void)
{
    uint8_t image_2k[ROM_2K_SIZE];
    uint8_t image_4k[ROM_4K_SIZE];
    twx_av_sample split_samples[TOTAL_SPLIT_CLOCKS + 1u];
    twx_av_sample whole_samples[TOTAL_SPLIT_CLOCKS + 1u];
    twx_av_sample interleaved_2k[TOTAL_SPLIT_CLOCKS + 1u];
    twx_av_sample interleaved_4k[TOTAL_SPLIT_CLOCKS + 1u];
    twx_av_sample baseline_2k[TOTAL_SPLIT_CLOCKS + 1u];
    twx_av_sample baseline_4k[TOTAL_SPLIT_CLOCKS + 1u];
    twx_advance_result split_result;
    twx_advance_result whole_result;
    twx_advance_result result_2k;
    twx_advance_result result_4k;
    twx_advance_result baseline_result_2k;
    twx_advance_result baseline_result_4k;
    twx_machine *split_machine = NULL;
    twx_machine *whole_machine = NULL;
    twx_machine *machine_2k = NULL;
    twx_machine *machine_4k = NULL;
    twx_machine *baseline_machine_2k = NULL;
    twx_machine *baseline_machine_4k = NULL;
    const twx_input input_2k = {false, false, false, true, true, false, false};
    const twx_input input_4k = {false, true, false, false, false, true, false};
    uint8_t marker_2k = 0u;
    uint8_t marker_4k = 0u;
    bool ok;

    build_guest(image_2k, sizeof(image_2k), 0x31u, 0x12u);
    build_guest(image_4k, sizeof(image_4k), 0x68u, 0x34u);
    split_machine = machine_with_image(TWX_PROFILE_NTSC_COLOR,
                                       TWX_CART_UNBANKED_2K,
                                       image_2k, sizeof(image_2k));
    whole_machine = machine_with_image(TWX_PROFILE_NTSC_COLOR,
                                       TWX_CART_UNBANKED_2K,
                                       image_2k, sizeof(image_2k));
    ok = split_machine != NULL && whole_machine != NULL;
    memset(split_samples, 0xa5, sizeof(split_samples));
    memset(whole_samples, 0xa5, sizeof(whole_samples));
    ok = ok && advance_capture(whole_machine, &input_2k, TOTAL_SPLIT_CLOCKS,
                               TOTAL_SPLIT_CLOCKS, whole_samples,
                               TOTAL_SPLIT_CLOCKS, &whole_result) &&
         advance_capture(split_machine, &input_2k, 17u, 17u, split_samples,
                         17u, &split_result) &&
         advance_capture(split_machine, &input_2k, 34u, TOTAL_SPLIT_CLOCKS,
                         &split_samples[17], 34u, &split_result) &&
         memcmp(split_samples, whole_samples,
                TOTAL_SPLIT_CLOCKS * sizeof(split_samples[0])) == 0 &&
         sample_is_canary(&split_samples[TOTAL_SPLIT_CLOCKS]) &&
         sample_is_canary(&whole_samples[TOTAL_SPLIT_CLOCKS]) &&
         read_guest_marker(split_machine, &marker_2k) && marker_2k == 0x31u &&
         split_machine->tia_registers[0x09u] == 0x12u;
    twx_machine_destroy(split_machine);
    twx_machine_destroy(whole_machine);
    if (!ok) {
        return false;
    }

    machine_2k = machine_with_image(TWX_PROFILE_NTSC_COLOR,
                                    TWX_CART_UNBANKED_2K,
                                    image_2k, sizeof(image_2k));
    baseline_machine_2k = machine_with_image(TWX_PROFILE_NTSC_COLOR,
                                             TWX_CART_UNBANKED_2K,
                                             image_2k, sizeof(image_2k));
    machine_4k = machine_with_image(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                    TWX_CART_UNBANKED_4K,
                                    image_4k, sizeof(image_4k));
    baseline_machine_4k = machine_with_image(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                             TWX_CART_UNBANKED_4K,
                                             image_4k, sizeof(image_4k));
    ok = machine_2k != NULL && baseline_machine_2k != NULL &&
         machine_4k != NULL && baseline_machine_4k != NULL;
    memset(interleaved_2k, 0xa5, sizeof(interleaved_2k));
    memset(interleaved_4k, 0xa5, sizeof(interleaved_4k));
    memset(baseline_2k, 0xa5, sizeof(baseline_2k));
    memset(baseline_4k, 0xa5, sizeof(baseline_4k));
    ok = ok && advance_capture(machine_2k, &input_2k, 19u, 19u,
                               interleaved_2k, 19u, &result_2k) &&
         advance_capture(machine_4k, &input_4k, 23u, 23u,
                         interleaved_4k, 23u, &result_4k) &&
         advance_capture(machine_2k, &input_2k, 32u, TOTAL_SPLIT_CLOCKS,
                         &interleaved_2k[19], 32u, &result_2k) &&
         advance_capture(machine_4k, &input_4k, 28u, TOTAL_SPLIT_CLOCKS,
                         &interleaved_4k[23], 28u, &result_4k) &&
         advance_capture(baseline_machine_2k, &input_2k, TOTAL_SPLIT_CLOCKS,
                         TOTAL_SPLIT_CLOCKS, baseline_2k,
                         TOTAL_SPLIT_CLOCKS, &baseline_result_2k) &&
         advance_capture(baseline_machine_4k, &input_4k, TOTAL_SPLIT_CLOCKS,
                         TOTAL_SPLIT_CLOCKS, baseline_4k,
                         TOTAL_SPLIT_CLOCKS, &baseline_result_4k) &&
         memcmp(interleaved_2k, baseline_2k,
                TOTAL_SPLIT_CLOCKS * sizeof(interleaved_2k[0])) == 0 &&
         memcmp(interleaved_4k, baseline_4k,
                TOTAL_SPLIT_CLOCKS * sizeof(interleaved_4k[0])) == 0 &&
         sample_is_canary(&interleaved_2k[TOTAL_SPLIT_CLOCKS]) &&
         sample_is_canary(&interleaved_4k[TOTAL_SPLIT_CLOCKS]) &&
         sample_is_canary(&baseline_2k[TOTAL_SPLIT_CLOCKS]) &&
         sample_is_canary(&baseline_4k[TOTAL_SPLIT_CLOCKS]) &&
         read_guest_marker(machine_2k, &marker_2k) && marker_2k == 0x31u &&
         read_guest_marker(machine_4k, &marker_4k) && marker_4k == 0x68u &&
         machine_2k->tia_registers[0x09u] == 0x12u &&
         machine_4k->tia_registers[0x09u] == 0x34u;
    twx_machine_destroy(machine_2k);
    twx_machine_destroy(machine_4k);
    twx_machine_destroy(baseline_machine_2k);
    twx_machine_destroy(baseline_machine_4k);
    return ok;
}

static void tap_result(unsigned int number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
    if (!passed) {
        (void)printf("# ORACLE_MISMATCH: %s\n", name);
    }
}

int main(int argc, char **argv)
{
    const bool wrong_marker = argc == 2 &&
                              strcmp(argv[1], "--wrong-marker") == 0;
    if (wrong_marker) {
        const bool passed = test_profile_seeds_and_guest_startup(0x5bu);
        (void)puts("1..1");
        tap_result(1u, "wrong_guest_marker_is_detected", passed);
        if (passed) {
            (void)puts("# ORACLE_MISMATCH: wrong marker control was not detected");
        }
        return passed ? 0 : 1;
    }

    const bool seeds = test_profile_seeds_and_guest_startup(0x5au);
    const bool mapping = test_masks_and_reset_vector();
    const bool refusals = test_refused_loads_preserve_continuation();
    const bool replacement = test_cross_board_copy_reset_and_no_allocation();
    const bool timing = test_split_calls_and_interleaved_instances();
    const unsigned int failed = (!seeds ? 1u : 0u) +
                                (!mapping ? 1u : 0u) +
                                (!refusals ? 1u : 0u) +
                                (!replacement ? 1u : 0u) +
                                (!timing ? 1u : 0u);

    (void)printf("1..%u\n", TAP_TEST_COUNT);
    (void)printf("# source-sha256: %s\n", TWX_TEST_SOURCE_SHA256);
    tap_result(1u, "model_seeds_and_guest_startup_are_separate", seeds);
    tap_result(2u, "two_kib_mask_vector_and_four_kib_compatibility", mapping);
    tap_result(3u, "refused_loads_preserve_pair_and_caller_storage", refusals);
    tap_result(4u, "cross_board_replacement_copies_and_resets_without_allocation",
               replacement);
    tap_result(5u, "split_budgets_and_interleaved_instances_are_exact", timing);
    return failed == 0u ? 0 : 1;
}
