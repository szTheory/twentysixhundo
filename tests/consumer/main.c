#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/diagnostic_expectations.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef TWX_CONSUMER_PATHS_RELOCATED
#error "the consumer configure step must classify source/build relocation"
#endif

_Static_assert(TWX_API_VERSION == 1u, "native API version must remain 1");
_Static_assert(TWX_PROFILE_NTSC_DIAGNOSTIC == 0 &&
                   TWX_PROFILE_NTSC_COLOR == 1,
               "profile IDs must be appended without renumbering");
_Static_assert(TWX_CART_UNBANKED_4K == 0 && TWX_CART_UNBANKED_2K == 1,
               "cartridge IDs must be appended without renumbering");

static int fail(const char *message)
{
    (void)fprintf(stderr, "consumer assertion failed: %s\n", message);
    return 1;
}

static int read_fixture(const char *path,
                        uint8_t bytes[TWX_DIAG_FIXTURE_SIZE])
{
    FILE *input = fopen(path, "rb");
    size_t count;
    int trailing;

    if (input == NULL) {
        return fail("fixture could not be opened");
    }
    count = fread(bytes, 1u, TWX_DIAG_FIXTURE_SIZE, input);
    trailing = fgetc(input);
    (void)fclose(input);
    if (count != TWX_DIAG_FIXTURE_SIZE || trailing != EOF) {
        return fail("fixture must contain exactly 4096 bytes");
    }
    return 0;
}

static int check_result(const twx_advance_result *result,
                        uint64_t requested,
                        uint64_t consumed,
                        uint64_t guest_after,
                        twx_stop_reason reason)
{
    if (result->requested_color_clocks != requested ||
        result->consumed_color_clocks != consumed ||
        result->guest_color_clock_after != guest_after ||
        result->stop_reason != reason) {
        return fail("advance result does not report the truthful guest prefix");
    }
    return 0;
}

static int check_profile(const twx_profile_info *profile,
                         twx_profile_id expected_id,
                         const char *expected_name)
{
    const char *expected_observer =
        expected_id == TWX_PROFILE_NTSC_COLOR
            ? "three consecutive VSYNC-high h=0 samples"
            : "three complete lines";
    const char *expected_video =
        expected_id == TWX_PROFILE_NTSC_COLOR
            ? "raw seven-bit winning playfield/player/background compositor color code"
            : "raw seven-bit background color code";

    if (profile->id != expected_id ||
        profile->name == NULL ||
        strcmp(profile->name, expected_name) != 0) {
        return fail("named NTSC profile is missing");
    }
    if (profile->color_clocks_per_cpu_cycle_num != 3u ||
        profile->color_clocks_per_cpu_cycle_den != 1u ||
        profile->max_advance_color_clocks != 65536u) {
        return fail("profile clock ratio or exact budget cap is incorrect");
    }
    if (profile->board_and_tia == NULL ||
        strstr(profile->board_and_tia,
               "board is selected separately by load_cartridge") == NULL ||
        profile->raw_video == NULL ||
        strstr(profile->raw_video, "68 blank") == NULL ||
        strstr(profile->raw_video, expected_video) == NULL ||
        profile->frame_observer == NULL ||
        strstr(profile->frame_observer, expected_observer) == NULL ||
        strstr(profile->frame_observer, "VSYNC falling edge") == NULL ||
        (expected_id == TWX_PROFILE_NTSC_COLOR &&
         strstr(profile->frame_observer, "within one uninterrupted pulse") == NULL) ||
        profile->controller_topology == NULL ||
        strstr(profile->controller_topology, "SWCHA D7-D4") == NULL ||
        strstr(profile->controller_topology, "SWCHB D0/D1") == NULL ||
        profile->power_on_reset_policy == NULL ||
        strstr(profile->power_on_reset_policy, "RIOT port latches/DDRs") == NULL) {
        return fail("profile omits a required board, signal, or reset policy");
    }
    return 0;
}

static int check_unknown_profile_refusals(void)
{
    twx_profile_info descriptor;
    twx_profile_info descriptor_copy;
    twx_machine *machine = NULL;
    twx_machine *sentinel;

    memset(&descriptor, 0xa5, sizeof(descriptor));
    memcpy(&descriptor_copy, &descriptor, sizeof(descriptor));
    if (twx_profile_get((twx_profile_id)2, &descriptor) !=
            TWX_UNSUPPORTED_PROFILE ||
        memcmp(&descriptor, &descriptor_copy, sizeof(descriptor)) != 0 ||
        twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL) {
        twx_machine_destroy(machine);
        return fail("invalid profile changed its descriptor or failed setup");
    }
    sentinel = machine;
    if (twx_machine_create((twx_profile_id)2, &sentinel) !=
            TWX_UNSUPPORTED_PROFILE ||
        sentinel != machine) {
        twx_machine_destroy(machine);
        return fail("invalid profile replaced the output handle sentinel");
    }
    twx_machine_destroy(machine);
    return 0;
}

static twx_machine *create_loaded_machine(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    uint8_t caller_owned[TWX_DIAG_FIXTURE_SIZE];
    twx_machine *machine = NULL;
    twx_status status;

    memcpy(caller_owned, image, sizeof(caller_owned));
    status = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine);
    if (status != TWX_OK || machine == NULL) {
        (void)fail("twx_machine_create failed");
        return NULL;
    }
    status = twx_machine_load_cartridge(machine,
                                        TWX_CART_UNBANKED_4K,
                                        caller_owned,
                                        sizeof(caller_owned));
    memset(caller_owned, 0, sizeof(caller_owned));
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        (void)fail("4 KiB cartridge load failed");
        return NULL;
    }
    status = twx_machine_reset(machine);
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        (void)fail("native reset after cartridge load failed");
        return NULL;
    }
    return machine;
}

static int check_marker(const twx_machine *machine,
                        size_t offset,
                        uint8_t expected)
{
    uint8_t copied_ram[1] = {0u};

    if (twx_machine_read_riot_ram(machine, offset, copied_ram, 1u) != TWX_OK ||
        copied_ram[0] != expected) {
        return fail("reset-vector guest did not write the expected RIOT RAM byte");
    }
    copied_ram[0] ^= 0xffu;
    if (twx_machine_read_riot_ram(machine, offset, copied_ram, 1u) != TWX_OK ||
        copied_ram[0] != expected) {
        return fail("RIOT RAM read did not copy bytes into caller-owned storage");
    }
    return 0;
}

enum {
    TWX_2K_TRACER_IMAGE_SIZE = 2048,
    TWX_2K_TRACER_BUDGET = 36
};

static const uint8_t tracer_2k_program[] = {
    0xa9u, 0x5au,             /* F000: LDA #$5A */
    0x85u, 0x80u,             /* F002: STA $80 */
    0x4cu, 0x04u, 0xf0u       /* F004: JMP $F004 */
};
static const uint8_t tracer_reset_vector[] = {0x00u, 0xf0u};

static void build_tracer_image(uint8_t *image, size_t image_size)
{
    memset(image, 0xeau, image_size);
    memcpy(image, tracer_2k_program, sizeof(tracer_2k_program));
    memcpy(image + image_size - 4u, tracer_reset_vector,
           sizeof(tracer_reset_vector));
}

static int run_profile_tracer(twx_profile_id profile,
                              twx_cartridge_id board,
                              size_t image_size)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample samples[TWX_2K_TRACER_BUDGET + 1u];
    twx_machine *machine = NULL;
    twx_profile_info profile_info;
    const char *expected_name =
        profile == TWX_PROFILE_NTSC_COLOR
            ? "2600-ntsc-color-joystick-p0"
            : "2600-ntsc-linear4k-joystick-p0";
    twx_input input = {0};
    twx_output_buffers output;
    twx_advance_result result;
    twx_status status;

    build_tracer_image(image, image_size);
    status = twx_machine_create(profile, &machine);
    if (status != TWX_OK || machine == NULL) {
        return fail("installed profile tracer machine creation failed");
    }
    status = twx_profile_get(profile, &profile_info);
    if (status != TWX_OK ||
        check_profile(&profile_info, profile, expected_name) != 0) {
        twx_machine_destroy(machine);
        return fail("installed package returned an incorrect profile descriptor");
    }
    status = twx_machine_load_cartridge(machine,
                                        board,
                                        image,
                                        image_size);
    memset(image, 0, sizeof(image));
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("installed profile tracer cartridge load failed");
    }
    status = twx_machine_reset(machine);
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("installed profile tracer native reset failed");
    }

    memset(samples, 0xa5, sizeof(samples));
    output.samples = samples;
    output.capacity_color_clocks = TWX_2K_TRACER_BUDGET;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
    status = twx_machine_advance(machine, &input, TWX_2K_TRACER_BUDGET,
                                 &output, &result);
    if (status != TWX_OK ||
        result.requested_color_clocks != TWX_2K_TRACER_BUDGET ||
        result.consumed_color_clocks != TWX_2K_TRACER_BUDGET ||
        result.guest_color_clock_after != TWX_2K_TRACER_BUDGET ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        result.samples_written != TWX_2K_TRACER_BUDGET ||
        ((const uint8_t *)&samples[TWX_2K_TRACER_BUDGET])[0] != 0xa5u ||
        check_marker(machine, 0u, 0x5au) != 0) {
        twx_machine_destroy(machine);
        return fail("installed profile tracer did not produce its exact marker and prefix");
    }
    twx_machine_destroy(machine);
    (void)printf("PASS: installed %zu-byte board tracer for profile %d\n",
                 image_size, (int)profile);
    return 0;
}

static int run_2k_tracer(twx_profile_id profile)
{
    return run_profile_tracer(profile, TWX_CART_UNBANKED_2K,
                              TWX_2K_TRACER_IMAGE_SIZE);
}

static uint8_t expected_audio_level(size_t sample_index,
                                    size_t oscillator_start,
                                    size_t first_visible)
{
    const size_t transition = TWX_DIAG_AUDIO_TRANSITION_SPACING;

    if (sample_index < first_visible) {
        return 0u;
    }
    return ((sample_index - oscillator_start) / transition) % 2u == 0u
               ? 15u
               : 0u;
}

static int check_audio_profile_descriptions(void)
{
    twx_profile_info diagnostic;
    twx_profile_info color;

    if (twx_profile_get(TWX_PROFILE_NTSC_DIAGNOSTIC, &diagnostic) != TWX_OK ||
        twx_profile_get(TWX_PROFILE_NTSC_COLOR, &color) != TWX_OK ||
        diagnostic.board_and_tia == NULL || color.board_and_tia == NULL ||
        strstr(diagnostic.board_and_tia,
               "documented 16-control TIA audio generator") == NULL ||
        strstr(diagnostic.board_and_tia,
               "verified claim is mode 4 plus silent mode 0") == NULL ||
        strstr(color.board_and_tia,
               "documented 16-control TIA audio generator") == NULL ||
        strstr(diagnostic.board_and_tia, "modes 1, 4, and 8") != NULL ||
        strstr(color.board_and_tia, "modes 1, 4, and 8") != NULL ||
        strstr(diagnostic.board_and_tia, "all-ones poly4/poly9 seeds") != NULL ||
        strstr(color.board_and_tia, "all-ones poly4/poly9 seeds") != NULL) {
        return fail("installed audio profile descriptions do not state the "
                    "documented 16-control generator and its narrow verified "
                    "claim");
    }
    return 0;
}

static int run_audio_image(const uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                           int variant,
                           int test_number,
                           int tap_output)
{
    twx_av_sample samples[TWX_DIAG_AUDIO_CAPTURE_CLOCKS];
    twx_output_buffers output = {
        samples,
        TWX_DIAG_AUDIO_CAPTURE_CLOCKS,
        (uint32_t)TWX_CAPTURE_VIDEO | (uint32_t)TWX_CAPTURE_AUDIO
    };
    twx_advance_result result;
    twx_input input = {0};
    uint8_t marker_and_guard[2] = {0u, 0u};
    uint8_t input_values[2] = {0u, 0u};
    twx_status status;
    const size_t marker_offset = variant
                                     ? TWX_DIAG_AUDIO_VARIANT_MARKER_OFFSET
                                     : TWX_DIAG_AUDIO_MARKER_OFFSET;
    const uint8_t marker = variant ? TWX_DIAG_AUDIO_VARIANT_MARKER
                                   : TWX_DIAG_AUDIO_MARKER;
    const uint8_t raw_color = variant
                                  ? TWX_DIAG_AUDIO_VARIANT_RAW_COLOR
                                  : TWX_DIAG_AUDIO_RAW_COLOR;
    const size_t input_offset = variant
                                    ? TWX_DIAG_AUDIO_VARIANT_INPUT_OFFSET
                                    : TWX_DIAG_AUDIO_INPUT_OFFSET;
    const size_t fire_offset = variant
                                   ? TWX_DIAG_AUDIO_VARIANT_FIRE_OFFSET
                                   : TWX_DIAG_AUDIO_FIRE_OFFSET;
    const uint8_t expected_input =
        variant ? TWX_DIAG_AUDIO_VARIANT_INPUT_VALUE
                : TWX_DIAG_AUDIO_INPUT_VALUE;
    const uint8_t expected_fire =
        variant ? TWX_DIAG_AUDIO_VARIANT_FIRE_PRESSED_VALUE
                : TWX_DIAG_AUDIO_FIRE_PRESSED_VALUE;
    const size_t first_channel_0 = variant
                                       ? TWX_DIAG_AUDIO_VARIANT_CHANNEL_0_FIRST_HIGH
                                       : TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH;
    const size_t first_channel_1 = variant
                                       ? TWX_DIAG_AUDIO_VARIANT_CHANNEL_1_FIRST_HIGH
                                       : TWX_DIAG_AUDIO_BASE_CHANNEL_1_FIRST_HIGH;
    const size_t oscillator_start_0 = TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH;
    const size_t oscillator_start_1 = first_channel_1;
    twx_machine *machine;
    size_t index;

    if (tap_output) {
        (void)printf("# Audio model variant: %s\n",
                     variant ? "audio-variant" : "audio");
    }
    if (test_number == 1 && check_audio_profile_descriptions() != 0) {
        if (tap_output) {
            (void)printf("not ok %d - P3_audio_guest_base\n",
                         test_number);
        }
        return 1;
    }
    input.joystick_up = true;
    input.joystick_left = true;
    input.joystick_fire = true;
    machine = create_loaded_machine(image);
    if (machine == NULL) {
        if (tap_output) {
            (void)printf("not ok %d - P3_audio_guest_%s\n",
                         test_number, variant ? "variant" : "base");
        }
        return 1;
    }
    memset(samples, 0xa5, sizeof(samples));
    status = twx_machine_advance(machine, &input,
                                 TWX_DIAG_AUDIO_CAPTURE_CLOCKS, &output,
                                 &result);
    if (status != TWX_OK) {
        if (tap_output) {
            (void)printf("not ok %d - P3_audio_guest_%s\n",
                         test_number, variant ? "variant" : "base");
            (void)printf("# AUDIO_ASSERTION: expected TWX_OK for a supported audio request; actual status was %d\n",
                         (int)status);
        }
        twx_machine_destroy(machine);
        return 1;
    }

    if (result.requested_color_clocks != TWX_DIAG_AUDIO_CAPTURE_CLOCKS ||
        result.consumed_color_clocks != TWX_DIAG_AUDIO_CAPTURE_CLOCKS ||
        result.guest_color_clock_after != TWX_DIAG_AUDIO_CAPTURE_CLOCKS ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels !=
            ((uint32_t)TWX_CAPTURE_VIDEO | (uint32_t)TWX_CAPTURE_AUDIO) ||
        result.samples_written != TWX_DIAG_AUDIO_CAPTURE_CLOCKS ||
        twx_machine_read_riot_ram(machine, marker_offset, marker_and_guard,
                                  sizeof(marker_and_guard)) != TWX_OK ||
        marker_and_guard[0] != marker || marker_and_guard[1] != 0u ||
        twx_machine_read_riot_ram(machine, input_offset, input_values, 1u) !=
            TWX_OK ||
        twx_machine_read_riot_ram(machine, fire_offset, &input_values[1], 1u) !=
            TWX_OK ||
        input_values[0] != expected_input ||
        (input_values[1] & 0x80u) != expected_fire) {
        twx_machine_destroy(machine);
        return tap_output
                   ? (printf("not ok %d - P3_audio_guest_%s\n# AUDIO_ASSERTION: result extent, marker, or guest input observation is incorrect\n",
                              test_number, variant ? "variant" : "base"), 1)
                   : fail("audio guest result extent or marker is incorrect");
    }

    for (index = 0u; index < TWX_DIAG_AUDIO_CAPTURE_CLOCKS; index++) {
        const uint8_t expected_channel_0 = expected_audio_level(
            index, oscillator_start_0, first_channel_0);
        const uint8_t expected_channel_1 = expected_audio_level(
            index, oscillator_start_1, first_channel_1);
        const uint8_t expected_flags =
            index % TWX_DIAG_TIMER_COLOR_CLOCKS_PER_LINE <
                    TWX_DIAG_TIMER_HBLANK_CLOCKS
                ? (uint8_t)TWX_VIDEO_HBLANK
                : 0u;
        const uint8_t expected_color = index < 51u ? 0u : raw_color;

        if (samples[index].audio_channel_0 != expected_channel_0 ||
            samples[index].audio_channel_1 != expected_channel_1) {
            if (tap_output) {
                (void)printf("not ok %d - P3_audio_guest_%s\n# AUDIO_ASSERTION: sample %zu levels %u/%u expected %u/%u\n",
                             test_number, variant ? "variant" : "base",
                             index,
                             (unsigned int)samples[index].audio_channel_0,
                             (unsigned int)samples[index].audio_channel_1,
                             (unsigned int)expected_channel_0,
                             (unsigned int)expected_channel_1);
            } else {
                (void)fprintf(stderr,
                              "AUDIO_ASSERTION: sample %zu levels %u/%u expected %u/%u\n",
                              index,
                              (unsigned int)samples[index].audio_channel_0,
                              (unsigned int)samples[index].audio_channel_1,
                              (unsigned int)expected_channel_0,
                              (unsigned int)expected_channel_1);
            }
            twx_machine_destroy(machine);
            return 1;
        }
        if (samples[index].color_code != expected_color ||
            samples[index].video_flags != expected_flags) {
            twx_machine_destroy(machine);
            return tap_output
                       ? (printf("not ok %d - P3_audio_guest_%s\n# AUDIO_ASSERTION: video field mismatch at sample %zu\n",
                                  test_number, variant ? "variant" : "base",
                                  index), 1)
                       : fail("audio request changed independent raw video samples");
        }
    }
    twx_machine_destroy(machine);
    if (tap_output) {
        (void)printf("ok %d - P3_audio_guest_%s\n",
                     test_number, variant ? "variant" : "base");
    }
    return 0;
}

static int run_audio_case(const char *base_path, const char *variant_path)
{
    uint8_t base_image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t variant_image[TWX_DIAG_FIXTURE_SIZE];
    int failed = 0;

    (void)printf("1..2\n");
    if (read_fixture(base_path, base_image) != 0) {
        (void)printf("not ok 1 - P3_audio_guest_base\n# fixture input failed before guest execution\n");
        failed = 1;
    } else if (run_audio_image(base_image, 0, 1, 1) != 0) {
        failed = 1;
    }
    if (read_fixture(variant_path, variant_image) != 0) {
        (void)printf("not ok 2 - P3_audio_guest_variant\n# fixture input failed before guest execution\n");
        failed = 1;
    } else if (run_audio_image(variant_image, 1, 2, 1) != 0) {
        failed = 1;
    }
    return failed;
}

static int read_probe_image(const char *variant,
                            uint8_t bytes[TWX_DIAG_FIXTURE_SIZE])
{
    const char *probe_dir = getenv("TWX_DIAGNOSTIC_PROBE_DIR");
    char path[4096];
    int path_length;

    if (probe_dir == NULL || probe_dir[0] == '\0') {
        return fail("TWX_DIAGNOSTIC_PROBE_DIR is required for input probes");
    }
    path_length = snprintf(path, sizeof(path), "%s/%s.bin", probe_dir, variant);
    if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
        return fail("explicit input probe path is too long");
    }
    return read_fixture(path, bytes);
}

static int advance_input(twx_machine *machine,
                         const twx_input *input,
                         uint64_t budget,
                         twx_av_sample *samples,
                         size_t sample_capacity,
                         uint64_t expected_guest_after)
{
    twx_output_buffers output = {
        samples,
        sample_capacity,
        TWX_CAPTURE_VIDEO
    };
    twx_advance_result result;
    twx_status status = twx_machine_advance(machine,
                                            input,
                                            budget,
                                            &output,
                                            &result);

    if (status != TWX_OK ||
        check_result(&result,
                     budget,
                     budget,
                     expected_guest_after,
                     TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.valid_channels != TWX_CAPTURE_VIDEO ||
        result.samples_written != (size_t)budget) {
        return fail("input stage did not consume its exact bounded clock interval");
    }
    return 0;
}

static int input_observation_mismatch(int tap_output,
                                      const char *case_name,
                                      const char *observation,
                                      uint8_t actual,
                                      uint8_t expected)
{
    if (tap_output) {
        (void)printf("not ok 1 - %s\n", case_name);
        (void)printf("# ORACLE_MISMATCH: %s actual=0x%02X expected=0x%02X\n",
                     observation,
                     (unsigned int)actual,
                     (unsigned int)expected);
    } else {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: %s %s actual=0x%02X expected=0x%02X\n",
                      case_name,
                      observation,
                      (unsigned int)actual,
                      (unsigned int)expected);
    }
    return 1;
}

static int color_observed(const twx_av_sample *samples, uint8_t color)
{
    size_t index;

    for (index = 0u; index < TWX_DIAG_INPUT_CAPTURE_CLOCKS; index++) {
        if (samples[index].color_code == color) {
            return 1;
        }
    }
    return 0;
}

static int check_input_observation(
    const twx_machine *machine,
    const twx_av_sample *samples,
    const char *case_name,
    int tap_output,
    uint8_t expected_direction,
    uint8_t expected_direction_marker,
    uint8_t expected_fire_bit,
    uint8_t expected_fire_marker,
    uint8_t expected_p1_directions,
    uint8_t expected_p1_fire_bit,
    uint8_t expected_color)
{
    uint8_t observed[6] = {0u, 0u, 0u, 0u, 0u, 0u};

    if (twx_machine_read_riot_ram(machine,
                                  TWX_DIAG_INPUT_RAM_OFFSET,
                                  observed,
                                  sizeof(observed)) != TWX_OK) {
        return fail("input guest RAM could not be copied through the public API");
    }
    if ((observed[0] & 0xf0u) != expected_direction) {
        return input_observation_mismatch(tap_output,
                                          case_name,
                                          "P0 SWCHA mask",
                                          (uint8_t)(observed[0] & 0xf0u),
                                          expected_direction);
    }
    if (observed[1] != expected_direction_marker) {
        return input_observation_mismatch(tap_output,
                                          case_name,
                                          "direction guest marker",
                                          observed[1],
                                          expected_direction_marker);
    }
    if ((observed[2] & 0x80u) != expected_fire_bit) {
        return input_observation_mismatch(tap_output,
                                          case_name,
                                          "P0 INPT4 bit 7",
                                          (uint8_t)(observed[2] & 0x80u),
                                          expected_fire_bit);
    }
    if (observed[3] != expected_fire_marker) {
        return input_observation_mismatch(tap_output,
                                          case_name,
                                          "fire guest marker",
                                          observed[3],
                                          expected_fire_marker);
    }
    if ((observed[4] & 0x0fu) != expected_p1_directions) {
        return input_observation_mismatch(tap_output,
                                          case_name,
                                          "unconnected P1 SWCHA nibble",
                                          (uint8_t)(observed[4] & 0x0fu),
                                          expected_p1_directions);
    }
    if ((observed[5] & 0x80u) != expected_p1_fire_bit) {
        return input_observation_mismatch(tap_output,
                                          case_name,
                                          "unconnected INPT5 bit 7",
                                          (uint8_t)(observed[5] & 0x80u),
                                          expected_p1_fire_bit);
    }
    if (!color_observed(samples, expected_color)) {
        return input_observation_mismatch(tap_output,
                                          case_name,
                                          "guest-derived raw COLUBK color",
                                          samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS - 1u]
                                              .color_code,
                                          expected_color);
    }
    return 0;
}

static int run_input_stage(
    twx_machine *machine,
    const twx_input *input,
    twx_av_sample samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS],
    uint64_t *guest_clock,
    const char *case_name,
    int tap_output,
    uint8_t expected_direction,
    uint8_t expected_direction_marker,
    uint8_t expected_fire_bit,
    uint8_t expected_fire_marker,
    uint8_t expected_color)
{
    *guest_clock += TWX_DIAG_INPUT_CAPTURE_CLOCKS;
    if (advance_input(machine,
                      input,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      *guest_clock) != 0) {
        return 1;
    }
    return check_input_observation(machine,
                                   samples,
                                   case_name,
                                   tap_output,
                                   expected_direction,
                                   expected_direction_marker,
                                   expected_fire_bit,
                                   expected_fire_marker,
                                   TWX_DIAG_INPUT_P1_DIRECTIONS_RELEASED,
                                   TWX_DIAG_INPUT_P1_FIRE_RELEASED_BIT,
                                   expected_color);
}

typedef enum {
    TWX_INPUT_UP,
    TWX_INPUT_DOWN,
    TWX_INPUT_LEFT,
    TWX_INPUT_RIGHT
} twx_direction_case;

static void set_direction(twx_input *input,
                          twx_direction_case direction,
                          bool pressed)
{
    if (direction == TWX_INPUT_UP) {
        input->joystick_up = pressed;
    } else if (direction == TWX_INPUT_DOWN) {
        input->joystick_down = pressed;
    } else if (direction == TWX_INPUT_LEFT) {
        input->joystick_left = pressed;
    } else {
        input->joystick_right = pressed;
    }
}

static int run_input_directions_case(int tap_output)
{
    static const struct {
        const char *name;
        twx_direction_case direction;
        uint8_t mask;
        uint8_t marker;
        uint8_t color;
    } controls[] = {
        {"up", TWX_INPUT_UP, TWX_DIAG_INPUT_UP_MASK,
         TWX_DIAG_INPUT_UP_MARKER, TWX_DIAG_INPUT_UP_RAW_COLOR},
        {"down", TWX_INPUT_DOWN, TWX_DIAG_INPUT_DOWN_MASK,
         TWX_DIAG_INPUT_DOWN_MARKER, TWX_DIAG_INPUT_DOWN_RAW_COLOR},
        {"left", TWX_INPUT_LEFT, TWX_DIAG_INPUT_LEFT_MASK,
         TWX_DIAG_INPUT_LEFT_MARKER, TWX_DIAG_INPUT_LEFT_RAW_COLOR},
        {"right", TWX_INPUT_RIGHT, TWX_DIAG_INPUT_RIGHT_MASK,
         TWX_DIAG_INPUT_RIGHT_MARKER, TWX_DIAG_INPUT_RIGHT_RAW_COLOR}
    };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_input input = {false, false, false, false, false, false, false};
    twx_machine *machine;
    uint64_t guest_clock = 0u;
    size_t index;

    if (tap_output) {
        (void)printf("1..1\n");
    }
    if (read_probe_image("input", image) != 0) {
        return 1;
    }
    machine = create_loaded_machine(image);
    if (machine == NULL) {
        return 1;
    }
    if (run_input_stage(machine, &input, samples, &guest_clock,
                        "P2_input_directions", tap_output,
                        TWX_DIAG_INPUT_RELEASED_MASK,
                        TWX_DIAG_INPUT_RELEASED_MARKER,
                        TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                        TWX_DIAG_INPUT_FIRE_RELEASED_MARKER,
                        TWX_DIAG_INPUT_FIRE_RELEASED_RAW_COLOR) != 0) {
        twx_machine_destroy(machine);
        return 1;
    }

    for (index = 0u; index < sizeof(controls) / sizeof(controls[0]); index++) {
        size_t stage;
        for (stage = 0u; stage < 3u; stage++) {
            const bool pressed = stage != 2u;
            const uint8_t mask = pressed ? controls[index].mask
                                         : TWX_DIAG_INPUT_RELEASED_MASK;
            const uint8_t marker = pressed ? controls[index].marker
                                           : TWX_DIAG_INPUT_RELEASED_MARKER;
            const uint8_t color = pressed ? controls[index].color
                                          : TWX_DIAG_INPUT_RELEASED_RAW_COLOR;
            set_direction(&input, controls[index].direction, pressed);
            if (run_input_stage(machine, &input, samples, &guest_clock,
                                "P2_input_directions", tap_output,
                                mask, marker,
                                TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                                TWX_DIAG_INPUT_FIRE_RELEASED_MARKER,
                                color) != 0) {
                twx_machine_destroy(machine);
                return 1;
            }
        }
    }

    input.joystick_up = true;
    input.joystick_left = true;
    for (index = 0u; index < 2u; index++) {
        const bool pressed = index == 0u;
        input.joystick_up = pressed;
        input.joystick_left = pressed;
        if (run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_directions", tap_output,
                            pressed ? TWX_DIAG_INPUT_UP_LEFT_MASK
                                    : TWX_DIAG_INPUT_RELEASED_MASK,
                            pressed ? TWX_DIAG_INPUT_UP_LEFT_MARKER
                                    : TWX_DIAG_INPUT_RELEASED_MARKER,
                            TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                            TWX_DIAG_INPUT_FIRE_RELEASED_MARKER,
                            pressed ? TWX_DIAG_INPUT_UP_LEFT_RAW_COLOR
                                    : TWX_DIAG_INPUT_RELEASED_RAW_COLOR) != 0) {
            twx_machine_destroy(machine);
            return 1;
        }
    }

    twx_machine_destroy(machine);
    if (tap_output) {
        (void)printf("ok 1 - P2_input_directions\n");
    } else {
        (void)printf("PASS: P2_input_directions\n");
    }
    return 0;
}

static int run_input_fire_case(int tap_output)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_input input = {false, false, false, false, false, false, false};
    twx_machine *machine;
    uint64_t guest_clock = 0u;
    size_t stage;

    if (tap_output) {
        (void)printf("1..1\n");
    }
    if (read_probe_image("input-variant", image) != 0) {
        return 1;
    }
    machine = create_loaded_machine(image);
    if (machine == NULL) {
        return 1;
    }
    for (stage = 0u; stage < 4u; stage++) {
        const bool pressed = stage == 1u || stage == 2u;
        const uint8_t fire_bit = pressed ? TWX_DIAG_INPUT_FIRE_PRESSED_BIT
                                         : TWX_DIAG_INPUT_FIRE_RELEASED_BIT;
        const uint8_t marker = pressed ? TWX_DIAG_INPUT_FIRE_PRESSED_MARKER
                                        : TWX_DIAG_INPUT_FIRE_RELEASED_MARKER;
        const uint8_t color = pressed ? TWX_DIAG_INPUT_FIRE_PRESSED_RAW_COLOR
                                      : TWX_DIAG_INPUT_FIRE_RELEASED_RAW_COLOR;
        input.joystick_fire = pressed;
        if (run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_fire", tap_output,
                            TWX_DIAG_INPUT_RELEASED_MASK,
                            TWX_DIAG_INPUT_RELEASED_MARKER,
                            fire_bit, marker, color) != 0) {
            twx_machine_destroy(machine);
            return 1;
        }
    }
    twx_machine_destroy(machine);
    if (tap_output) {
        (void)printf("ok 1 - P2_input_fire\n");
    } else {
        (void)printf("PASS: P2_input_fire\n");
    }
    return 0;
}

static int run_input_control(const char *control)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_input input = {false, false, false, false, false, false, false};
    twx_machine *machine;
    uint64_t guest_clock = 0u;
    const int is_fire = strcmp(control, "wrong-oracle") == 0;

    if (read_probe_image(is_fire ? "input-variant" : "input", image) != 0) {
        return 1;
    }
    machine = create_loaded_machine(image);
    if (machine == NULL) {
        return 1;
    }

    if (strcmp(control, "wrong-button") == 0) {
        input.joystick_down = true;
        if (run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_control wrong-button", 0,
                            TWX_DIAG_INPUT_UP_MASK,
                            TWX_DIAG_INPUT_UP_MARKER,
                            TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                            TWX_DIAG_INPUT_FIRE_RELEASED_MARKER,
                            TWX_DIAG_INPUT_UP_RAW_COLOR) == 0) {
            twx_machine_destroy(machine);
            return fail("wrong-button control unexpectedly matched the oracle");
        }
    } else if (strcmp(control, "inverted-polarity") == 0) {
        input.joystick_up = true;
        if (run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_control inverted-polarity", 0,
                            TWX_DIAG_INPUT_RELEASED_MASK,
                            TWX_DIAG_INPUT_RELEASED_MARKER,
                            TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                            TWX_DIAG_INPUT_FIRE_RELEASED_MARKER,
                            TWX_DIAG_INPUT_UP_RAW_COLOR) == 0) {
            twx_machine_destroy(machine);
            return fail("inverted-polarity control unexpectedly matched the oracle");
        }
    } else if (strcmp(control, "omitted-release") == 0) {
        input.joystick_up = true;
        if (run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_control omitted-release", 0,
                            TWX_DIAG_INPUT_UP_MASK,
                            TWX_DIAG_INPUT_UP_MARKER,
                            TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                            TWX_DIAG_INPUT_FIRE_RELEASED_MARKER,
                            TWX_DIAG_INPUT_UP_RAW_COLOR) != 0 ||
            run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_control omitted-release", 0,
                            TWX_DIAG_INPUT_RELEASED_MASK,
                            TWX_DIAG_INPUT_RELEASED_MARKER,
                            TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                            TWX_DIAG_INPUT_FIRE_RELEASED_MARKER,
                            TWX_DIAG_INPUT_RELEASED_RAW_COLOR) == 0) {
            twx_machine_destroy(machine);
            return fail("omitted-release control did not produce its expected mismatch");
        }
    } else if (strcmp(control, "wrong-oracle") == 0) {
        input.joystick_fire = true;
        if (run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_control wrong-oracle", 0,
                            TWX_DIAG_INPUT_RELEASED_MASK,
                            TWX_DIAG_INPUT_RELEASED_MARKER,
                            TWX_DIAG_INPUT_FIRE_PRESSED_BIT,
                            0x20u,
                            TWX_DIAG_INPUT_FIRE_PRESSED_RAW_COLOR) == 0) {
            twx_machine_destroy(machine);
            return fail("wrong-oracle control unexpectedly matched the oracle");
        }
    } else if (strcmp(control, "wrong-port") == 0) {
        input.joystick_up = true;
        input.joystick_fire = true;
        if (run_input_stage(machine, &input, samples, &guest_clock,
                            "P2_input_control wrong-port", 0,
                            TWX_DIAG_INPUT_UP_MASK,
                            TWX_DIAG_INPUT_UP_MARKER,
                            TWX_DIAG_INPUT_FIRE_PRESSED_BIT,
                            TWX_DIAG_INPUT_FIRE_PRESSED_MARKER,
                            TWX_DIAG_INPUT_UP_RAW_COLOR) != 0 ||
            check_input_observation(machine,
                                    samples,
                                    "P2_input_control wrong-port",
                                    0,
                                    TWX_DIAG_INPUT_UP_MASK,
                                    TWX_DIAG_INPUT_UP_MARKER,
                                    TWX_DIAG_INPUT_FIRE_PRESSED_BIT,
                                    TWX_DIAG_INPUT_FIRE_PRESSED_MARKER,
                                    0x0eu,
                                    0x00u,
                                    TWX_DIAG_INPUT_UP_RAW_COLOR) == 0) {
            twx_machine_destroy(machine);
            return fail("wrong-port control did not produce its expected mismatch");
        }
    } else {
        twx_machine_destroy(machine);
        return fail("unknown input control");
    }
    twx_machine_destroy(machine);
    return 1;
}

static int samples_equal(const twx_av_sample *left,
                         const twx_av_sample *right,
                         size_t count)
{
    size_t index;

    for (index = 0u; index < count; index++) {
        if (left[index].color_code != right[index].color_code ||
            left[index].video_flags != right[index].video_flags ||
            left[index].audio_channel_0 != right[index].audio_channel_0 ||
            left[index].audio_channel_1 != right[index].audio_channel_1) {
            return 0;
        }
    }
    return 1;
}

static int advance_input_at(twx_machine *machine,
                            const twx_input *input,
                            uint64_t budget,
                            twx_av_sample samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS],
                            uint64_t starting_clock)
{
    if (starting_clock > TWX_DIAG_INPUT_CAPTURE_CLOCKS ||
        budget > TWX_DIAG_INPUT_CAPTURE_CLOCKS - starting_clock) {
        return fail("snapshot sample interval exceeds its bounded buffer");
    }
    return advance_input(machine,
                         input,
                         budget,
                         samples + (size_t)starting_clock,
                         TWX_DIAG_INPUT_CAPTURE_CLOCKS - (size_t)starting_clock,
                         starting_clock + budget);
}

static int read_input_ram(const twx_machine *machine, uint8_t bytes[6])
{
    return twx_machine_read_riot_ram(machine,
                                     TWX_DIAG_INPUT_RAM_OFFSET,
                                     bytes,
                                     6u) == TWX_OK
               ? 0
               : fail("snapshot guest RAM could not be read");
}

static int check_direction_mask(const twx_machine *machine,
                                uint8_t expected,
                                const char *stage)
{
    uint8_t value = 0u;

    if (twx_machine_read_riot_ram(machine,
                                  TWX_DIAG_INPUT_RAM_OFFSET,
                                  &value,
                                  1u) != TWX_OK) {
        return fail("snapshot direction RAM could not be read");
    }
    if ((value & 0xf0u) != expected) {
        return input_observation_mismatch(0,
                                          "P2_input_snapshot",
                                          stage,
                                          (uint8_t)(value & 0xf0u),
                                          expected);
    }
    return 0;
}

static int run_input_edge_case(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_av_sample before_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample on_edge_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_input released = {false, false, false, false, false, false, false};
    twx_input up = {true, false, false, false, false, false, false};
    twx_input down = {false, true, false, false, false, false, false};
    twx_machine *before_edge = create_loaded_machine(image);
    twx_machine *on_edge = create_loaded_machine(image);
    uint8_t before_ram[6];
    uint8_t on_edge_ram[6];
    int answer = 1;

    if (before_edge == NULL || on_edge == NULL) {
        goto done;
    }

    /* The authored first SWCHA data read is at guest clock 48. Change input
     * two ticks before that read on one machine and one tick before on the
     * other; both snapshots must be visible to the bus read at clock 48. */
    if (advance_input_at(before_edge, &released, 46u, before_samples, 0u) != 0 ||
        advance_input_at(before_edge, &up, 2u, before_samples, 46u) != 0 ||
        advance_input_at(on_edge, &released, 47u, on_edge_samples, 0u) != 0 ||
        advance_input_at(on_edge, &up, 1u, on_edge_samples, 47u) != 0) {
        goto done;
    }

    /* Change again on the first tick after the clock-48 input read. The
     * in-flight LDA must retain the up value through its clock-72 RAM store;
     * the next polling read at clock 213 must then observe down. */
    if (advance_input_at(before_edge, &down, 3u, before_samples, 48u) != 0 ||
        advance_input_at(on_edge, &down, 3u, on_edge_samples, 48u) != 0 ||
        advance_input_at(before_edge, &down, 21u, before_samples, 51u) != 0 ||
        advance_input_at(on_edge, &down, 21u, on_edge_samples, 51u) != 0 ||
        check_direction_mask(before_edge,
                             TWX_DIAG_INPUT_UP_MASK,
                             "post-edge RAM value") != 0 ||
        check_direction_mask(on_edge,
                             TWX_DIAG_INPUT_UP_MASK,
                             "post-edge RAM value") != 0) {
        goto done;
    }
    if (advance_input_at(before_edge, &down, 141u, before_samples, 72u) != 0 ||
        advance_input_at(on_edge, &down, 141u, on_edge_samples, 72u) != 0 ||
        advance_input_at(before_edge, &down, 24u, before_samples, 213u) != 0 ||
        advance_input_at(on_edge, &down, 24u, on_edge_samples, 213u) != 0 ||
        check_direction_mask(before_edge,
                             TWX_DIAG_INPUT_DOWN_MASK,
                             "next-poll RAM value") != 0 ||
        check_direction_mask(on_edge,
                             TWX_DIAG_INPUT_DOWN_MASK,
                             "next-poll RAM value") != 0 ||
        !samples_equal(before_samples, on_edge_samples, 237u) ||
        read_input_ram(before_edge, before_ram) != 0 ||
        read_input_ram(on_edge, on_edge_ram) != 0 ||
        memcmp(before_ram, on_edge_ram, sizeof(before_ram)) != 0) {
        goto done;
    }
    answer = 0;

done:
    twx_machine_destroy(on_edge);
    twx_machine_destroy(before_edge);
    return answer;
}

static int run_input_split_case(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_av_sample whole_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample split_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample transition_whole_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample transition_split_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_input up = {true, false, false, false, false, false, false};
    twx_input released = {false, false, false, false, false, false, false};
    twx_machine *whole = create_loaded_machine(image);
    twx_machine *split = create_loaded_machine(image);
    twx_machine *transition_whole = create_loaded_machine(image);
    twx_machine *transition_split = create_loaded_machine(image);
    uint8_t whole_ram[6];
    uint8_t split_ram[6];
    uint8_t transition_whole_ram[6];
    uint8_t transition_split_ram[6];
    int answer = 1;

    if (whole == NULL || split == NULL || transition_whole == NULL ||
        transition_split == NULL) {
        goto done;
    }
    if (advance_input(whole,
                      &up,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      whole_samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS) != 0 ||
        advance_input_at(split, &up, 1u, split_samples, 0u) != 0 ||
        advance_input_at(split, &up, 2u, split_samples, 1u) != 0 ||
        advance_input_at(split, &up, 3u, split_samples, 3u) != 0 ||
        advance_input_at(split,
                         &up,
                         TWX_DIAG_INPUT_CAPTURE_CLOCKS - 6u,
                         split_samples,
                         6u) != 0 ||
        !samples_equal(whole_samples,
                       split_samples,
                       TWX_DIAG_INPUT_CAPTURE_CLOCKS) ||
        read_input_ram(whole, whole_ram) != 0 ||
        read_input_ram(split, split_ram) != 0 ||
        memcmp(whole_ram, split_ram, sizeof(whole_ram)) != 0) {
        goto done;
    }

    /* Both schedules change from released to up at absolute guest clock 47;
     * only their positive call partition differs around the sourced clock-48
     * SWCHA read. */
    if (advance_input_at(transition_whole,
                         &released,
                         47u,
                         transition_whole_samples,
                         0u) != 0 ||
        advance_input_at(transition_whole,
                         &up,
                         TWX_DIAG_INPUT_CAPTURE_CLOCKS - 47u,
                         transition_whole_samples,
                         47u) != 0 ||
        advance_input_at(transition_split,
                         &released,
                         46u,
                         transition_split_samples,
                         0u) != 0 ||
        advance_input_at(transition_split,
                         &released,
                         1u,
                         transition_split_samples,
                         46u) != 0 ||
        advance_input_at(transition_split,
                         &up,
                         1u,
                         transition_split_samples,
                         47u) != 0 ||
        advance_input_at(transition_split,
                         &up,
                         2u,
                         transition_split_samples,
                         48u) != 0 ||
        advance_input_at(transition_split,
                         &up,
                         TWX_DIAG_INPUT_CAPTURE_CLOCKS - 50u,
                         transition_split_samples,
                         50u) != 0 ||
        !samples_equal(transition_whole_samples,
                       transition_split_samples,
                       TWX_DIAG_INPUT_CAPTURE_CLOCKS) ||
        read_input_ram(transition_whole, transition_whole_ram) != 0 ||
        read_input_ram(transition_split, transition_split_ram) != 0 ||
        memcmp(transition_whole_ram,
               transition_split_ram,
               sizeof(transition_whole_ram)) != 0) {
        goto done;
    }
    answer = 0;

done:
    twx_machine_destroy(transition_split);
    twx_machine_destroy(transition_whole);
    twx_machine_destroy(split);
    twx_machine_destroy(whole);
    return answer;
}

static int run_input_interleave_case(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_av_sample interleaved_up[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample interleaved_down[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample isolated_up[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample isolated_down[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_input up = {true, false, false, false, false, false, false};
    twx_input down = {false, true, false, false, false, false, false};
    twx_machine *machine_up = create_loaded_machine(image);
    twx_machine *machine_down = create_loaded_machine(image);
    twx_machine *baseline_up = create_loaded_machine(image);
    twx_machine *baseline_down = create_loaded_machine(image);
    uint8_t ram_a[6];
    uint8_t ram_b[6];
    uint8_t ram_c[6];
    uint8_t ram_d[6];
    int answer = 1;

    if (machine_up == NULL || machine_down == NULL || baseline_up == NULL ||
        baseline_down == NULL) {
        goto done;
    }
    if (advance_input_at(machine_up, &up, 120u, interleaved_up, 0u) != 0 ||
        advance_input_at(machine_down, &down, 120u, interleaved_down, 0u) != 0 ||
        advance_input_at(machine_up, &up, 120u, interleaved_up, 120u) != 0 ||
        advance_input_at(machine_down, &down, 120u, interleaved_down, 120u) != 0 ||
        advance_input(baseline_up,
                      &up,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      isolated_up,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS) != 0 ||
        advance_input(baseline_down,
                      &down,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      isolated_down,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS) != 0 ||
        !samples_equal(interleaved_up,
                       isolated_up,
                       TWX_DIAG_INPUT_CAPTURE_CLOCKS) ||
        !samples_equal(interleaved_down,
                       isolated_down,
                       TWX_DIAG_INPUT_CAPTURE_CLOCKS) ||
        read_input_ram(machine_up, ram_a) != 0 ||
        read_input_ram(baseline_up, ram_b) != 0 ||
        read_input_ram(machine_down, ram_c) != 0 ||
        read_input_ram(baseline_down, ram_d) != 0 ||
        memcmp(ram_a, ram_b, sizeof(ram_a)) != 0 ||
        memcmp(ram_c, ram_d, sizeof(ram_c)) != 0) {
        goto done;
    }
    answer = 0;

done:
    twx_machine_destroy(baseline_down);
    twx_machine_destroy(baseline_up);
    twx_machine_destroy(machine_down);
    twx_machine_destroy(machine_up);
    return answer;
}

static int run_input_refusal_case(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_av_sample refused_prefix[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample control_prefix[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample refused_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample control_samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample sentinel_samples[3];
    twx_input released = {false, false, false, false, false, false, false};
    twx_input changed = {true, true, true, true, true, true, true};
    twx_machine *refused = create_loaded_machine(image);
    twx_machine *control = create_loaded_machine(image);
    twx_output_buffers output;
    twx_advance_result result;
    twx_status status;
    size_t index;
    int answer = 1;

    if (refused == NULL || control == NULL) {
        goto done;
    }
    if (advance_input(refused, &released, 46u, refused_prefix,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 46u) != 0 ||
        advance_input(control, &released, 46u, control_prefix,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 46u) != 0) {
        goto done;
    }

    memset(sentinel_samples, 0xa5, sizeof(sentinel_samples));
    result.requested_color_clocks = 777u;
    result.consumed_color_clocks = 888u;
    result.guest_color_clock_after = 999u;
    result.stop_reason = TWX_STOP_GUEST_FAULT;
    result.valid_channels = 123u;
    result.samples_written = 456u;
    result.observed_frame_boundaries = 321u;
    output.samples = sentinel_samples;
    output.capacity_color_clocks = 1u;
    output.requested_channels = TWX_CAPTURE_VIDEO;
    status = twx_machine_advance(refused, &changed, 2u, &output, &result);
    if (status != TWX_OUTPUT_TOO_SMALL ||
        result.requested_color_clocks != 777u ||
        result.consumed_color_clocks != 888u ||
        result.guest_color_clock_after != 999u ||
        result.stop_reason != TWX_STOP_GUEST_FAULT ||
        result.valid_channels != 123u || result.samples_written != 456u ||
        result.observed_frame_boundaries != 321u) {
        (void)fail("short-output refusal changed status postconditions or result");
        goto done;
    }
    for (index = 0u; index < sizeof(sentinel_samples); index++) {
        if (((const uint8_t *)sentinel_samples)[index] != 0xa5u) {
            (void)fail("short-output refusal wrote to caller samples");
            goto done;
        }
    }

    if (advance_input(refused, &released, 2u, refused_samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 48u) != 0 ||
        advance_input(control, &released, 2u, control_samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 48u) != 0 ||
        !samples_equal(refused_samples, control_samples, 2u)) {
        (void)fail("short-output refusal changed the following guest continuation");
        goto done;
    }
    if (advance_input(refused, &released, 24u, refused_samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 72u) != 0 ||
        advance_input(control, &released, 24u, control_samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 72u) != 0 ||
        !samples_equal(refused_samples, control_samples, 24u) ||
        check_direction_mask(refused,
                             TWX_DIAG_INPUT_RELEASED_MASK,
                             "short-output continuation") != 0) {
        (void)fail("short-output refusal altered the next sampled input or RAM");
        goto done;
    }

    result.requested_color_clocks = 777u;
    result.consumed_color_clocks = 888u;
    result.guest_color_clock_after = 999u;
    result.stop_reason = TWX_STOP_GUEST_FAULT;
    result.valid_channels = 123u;
    result.samples_written = 456u;
    result.observed_frame_boundaries = 321u;
    memset(sentinel_samples, 0x5a, sizeof(sentinel_samples));
    output.samples = sentinel_samples;
    output.capacity_color_clocks = 3u;
    status = twx_machine_advance(refused, &changed, 0u, &output, &result);
    if (status != TWX_INVALID_ARGUMENT ||
        result.requested_color_clocks != 777u ||
        result.consumed_color_clocks != 888u ||
        result.guest_color_clock_after != 999u ||
        result.stop_reason != TWX_STOP_GUEST_FAULT ||
        result.valid_channels != 123u || result.samples_written != 456u ||
        result.observed_frame_boundaries != 321u) {
        (void)fail("zero-budget refusal changed status postconditions or result");
        goto done;
    }
    for (index = 0u; index < sizeof(sentinel_samples); index++) {
        if (((const uint8_t *)sentinel_samples)[index] != 0x5au) {
            (void)fail("zero-budget refusal wrote to caller samples");
            goto done;
        }
    }
    if (advance_input(refused, &released, 1u, refused_samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 73u) != 0 ||
        advance_input(control, &released, 1u, control_samples,
                      TWX_DIAG_INPUT_CAPTURE_CLOCKS, 73u) != 0 ||
        refused_samples[0].color_code != control_samples[0].color_code ||
        refused_samples[0].video_flags != control_samples[0].video_flags ||
        check_direction_mask(refused,
                             TWX_DIAG_INPUT_RELEASED_MASK,
                             "zero-budget continuation") != 0) {
        (void)fail("zero-budget refusal changed the next guest continuation");
        goto done;
    }
    answer = 0;

done:
    twx_machine_destroy(control);
    twx_machine_destroy(refused);
    return answer;
}

static int run_input_cap_case(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_input input = {false, false, false, false, true, false, false};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    twx_machine *machine = create_loaded_machine(image);
    twx_status status;

    if (machine == NULL) {
        return 1;
    }
    status = twx_machine_advance(machine,
                                 &input,
                                 65536u,
                                 &output,
                                 &result);
    if (status != TWX_OK || result.requested_color_clocks != 65536u ||
        result.consumed_color_clocks != 65536u ||
        result.guest_color_clock_after != 65536u ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != 0u || result.samples_written != 0u) {
        twx_machine_destroy(machine);
        return fail("input snapshot at the public cap did not consume exact guest time");
    }
    twx_machine_destroy(machine);
    return 0;
}

static int run_input_snapshot_case(int tap_output)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    int result;

    if (tap_output) {
        (void)printf("1..1\n");
    }
    if (read_probe_image("input", image) != 0) {
        return 1;
    }
    result = run_input_edge_case(image) || run_input_split_case(image) ||
             run_input_interleave_case(image) ||
             run_input_refusal_case(image) || run_input_cap_case(image);
    if (result != 0) {
        return 1;
    }
    if (tap_output) {
        (void)printf("ok 1 - P2_input_snapshot\n");
    } else {
        (void)printf("PASS: P2_input_snapshot\n");
    }
    return 0;
}

static int console_oracle_mismatch(int tap_output,
                                   unsigned int test_number,
                                   const char *test_name,
                                   const char *observation,
                                   uint8_t actual,
                                   uint8_t expected)
{
    if (tap_output) {
        (void)printf("not ok %u - %s\n", test_number, test_name);
        (void)printf("# ORACLE_MISMATCH: %s actual=0x%02X expected=0x%02X\n",
                     observation,
                     (unsigned int)actual,
                     (unsigned int)expected);
    } else {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: %s actual=0x%02X expected=0x%02X\n",
                      observation,
                      (unsigned int)actual,
                      (unsigned int)expected);
    }
    return 1;
}

static int check_console_states_for_image(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE],
    int variant,
    int tap_output,
    unsigned int test_number,
    const char *test_name)
{
    static const uint8_t switch_masks[] = {0x03u, 0x02u, 0x01u, 0x00u};
    static const bool reset_levels[] = {false, true, false, true};
    static const bool select_levels[] = {false, false, true, true};
    const size_t mask_offset = variant ? TWX_DIAG_CONSOLE_VARIANT_MASK_OFFSET
                                       : TWX_DIAG_CONSOLE_MASK_OFFSET;
    const size_t marker_offset = variant
                                     ? TWX_DIAG_CONSOLE_VARIANT_MARKER_OFFSET
                                     : TWX_DIAG_CONSOLE_MARKER_OFFSET;
    const size_t sentinel_offset =
        variant ? TWX_DIAG_CONSOLE_VARIANT_SENTINEL_OFFSET
                : TWX_DIAG_CONSOLE_SENTINEL_OFFSET;
    const uint8_t sentinel = variant ? TWX_DIAG_CONSOLE_VARIANT_SENTINEL
                                     : TWX_DIAG_CONSOLE_SENTINEL;
    const uint8_t marker_base =
        variant ? TWX_DIAG_CONSOLE_VARIANT_MARKER_BASE
                : TWX_DIAG_CONSOLE_MARKER_BASE;
    size_t index;

    for (index = 0u; index < sizeof(switch_masks); index++) {
        twx_av_sample samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
        twx_input input = {false, false, false, false, false,
                           reset_levels[index], select_levels[index]};
        twx_machine *machine = create_loaded_machine(image);
        uint8_t observed[2] = {0u, 0u};
        uint8_t observed_sentinel = 0u;
        const uint8_t expected_marker =
            (uint8_t)(marker_base + switch_masks[index]);

        if (machine == NULL) {
            return 1;
        }
        if (advance_input(machine,
                          &input,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                          samples,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) != 0 ||
            twx_machine_read_riot_ram(machine,
                                      mask_offset,
                                      observed,
                                      sizeof(observed)) != TWX_OK ||
            twx_machine_read_riot_ram(machine,
                                      sentinel_offset,
                                      &observed_sentinel,
                                      1u) != TWX_OK) {
            twx_machine_destroy(machine);
            return 1;
        }
        if ((observed[0] & 0x03u) != switch_masks[index]) {
            twx_machine_destroy(machine);
            return console_oracle_mismatch(
                tap_output,
                test_number,
                test_name,
                variant ? "console-variant SWCHB mask" : "console SWCHB mask",
                (uint8_t)(observed[0] & 0x03u),
                switch_masks[index]);
        }
        if (observed[1] != expected_marker) {
            twx_machine_destroy(machine);
            return console_oracle_mismatch(
                tap_output,
                test_number,
                test_name,
                variant ? "console-variant guest marker" : "console guest marker",
                observed[1],
                expected_marker);
        }
        if (observed_sentinel != sentinel) {
            twx_machine_destroy(machine);
            return console_oracle_mismatch(
                tap_output,
                test_number,
                test_name,
                variant ? "console-variant sentinel" : "console sentinel",
                observed_sentinel,
                sentinel);
        }
        if (samples[150u].color_code != (uint8_t)(expected_marker >> 1)) {
            const uint8_t color = samples[150u].color_code;
            twx_machine_destroy(machine);
            return console_oracle_mismatch(
                tap_output,
                test_number,
                test_name,
                variant ? "console-variant raw COLUBK" : "console raw COLUBK",
                color,
                (uint8_t)(expected_marker >> 1));
        }
        twx_machine_destroy(machine);
    }
    return 0;
}

static int run_console_switch_assertions(int tap_output)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t variant_image[TWX_DIAG_FIXTURE_SIZE];

    if (read_probe_image("console", image) != 0 ||
        read_probe_image("console-variant", variant_image) != 0) {
        return 1;
    }
    if (check_console_states_for_image(image, 0, tap_output, 1u,
                                       "P2_console_switches") != 0 ||
        check_console_states_for_image(variant_image, 1, tap_output, 1u,
                                       "P2_console_switches") != 0) {
        return 1;
    }
    return 0;
}

static int advance_console_at(
    twx_machine *machine,
    const twx_input *input,
    uint64_t budget,
    twx_av_sample samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS],
    uint64_t starting_clock)
{
    if (starting_clock > TWX_DIAG_CONSOLE_CAPTURE_CLOCKS ||
        budget > TWX_DIAG_CONSOLE_CAPTURE_CLOCKS - starting_clock) {
        return fail("console schedule exceeds its bounded sample storage");
    }
    return advance_input(machine,
                         input,
                         budget,
                         samples + (size_t)starting_clock,
                         TWX_DIAG_CONSOLE_CAPTURE_CLOCKS -
                             (size_t)starting_clock,
                         starting_clock + budget);
}

static int read_console_ram(const twx_machine *machine,
                            uint8_t ram[TWX_DIAG_RIOT_RAM_SIZE])
{
    return twx_machine_read_riot_ram(machine, 0u, ram,
                                     TWX_DIAG_RIOT_RAM_SIZE) ==
                   TWX_OK
               ? 0
               : fail("console lifecycle RAM observation failed");
}

static int console_refusal_mismatch(int tap_output, const char *observation)
{
    if (tap_output) {
        (void)printf("not ok 3 - P2_console_refusal\n");
        (void)printf("# ORACLE_MISMATCH: %s\n", observation);
    } else {
        (void)fprintf(stderr, "ORACLE_MISMATCH: %s\n", observation);
    }
    return 1;
}

static int run_console_refusal_assertions(int tap_output)
{
    static const size_t invalid_sizes[] = {0u, 4095u, 4097u};
    static const twx_status invalid_statuses[] = {
        TWX_INVALID_IMAGE_SIZE,
        TWX_INVALID_IMAGE_SIZE,
        TWX_INVALID_IMAGE_SIZE
    };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t replacement[TWX_DIAG_FIXTURE_SIZE];
    uint8_t oversized[TWX_DIAG_FIXTURE_SIZE + 1u];
    uint8_t session_ram[TWX_DIAG_RIOT_RAM_SIZE];
    uint8_t control_ram[TWX_DIAG_RIOT_RAM_SIZE];
    twx_av_sample session_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample control_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample sentinel_samples[3];
    twx_input reset_pressed = {false, false, false, false, false, true, false};
    twx_input refused_switches = {false, false, false, false, false, false, true};
    twx_machine *session = NULL;
    twx_machine *control = NULL;
    twx_output_buffers output;
    twx_advance_result result;
    twx_status status;
    uint64_t starting_clock = 0u;
    size_t index;
    int answer = 1;

    if (read_probe_image("console", image) != 0 ||
        read_probe_image("console-variant", replacement) != 0) {
        return 1;
    }
    memcpy(oversized, replacement, sizeof(replacement));
    oversized[TWX_DIAG_FIXTURE_SIZE] = 0u;
    session = create_loaded_machine(image);
    control = create_loaded_machine(image);
    if (session == NULL || control == NULL ||
        advance_console_at(session, &reset_pressed, 130u, session_samples,
                           starting_clock) != 0 ||
        advance_console_at(control, &reset_pressed, 130u, control_samples,
                           starting_clock) != 0 ||
        !samples_equal(session_samples, control_samples, 130u)) {
        goto failed;
    }
    starting_clock = 130u;

    for (index = 0u; index < sizeof(invalid_sizes) / sizeof(invalid_sizes[0]);
         index++) {
        const size_t rejected_size = invalid_sizes[index];
        const uint8_t *bytes = rejected_size == 4097u ? oversized : replacement;

        status = twx_machine_load_cartridge(session, TWX_CART_UNBANKED_4K,
                                            bytes, rejected_size);
        if (status != invalid_statuses[index]) {
            goto failed;
        }
        if (advance_console_at(session, &reset_pressed, 40u, session_samples,
                               starting_clock) != 0 ||
            advance_console_at(control, &reset_pressed, 40u, control_samples,
                               starting_clock) != 0) {
            goto failed;
        }
        starting_clock += 40u;
        if (!samples_equal(session_samples, control_samples,
                           (size_t)starting_clock) ||
            read_console_ram(session, session_ram) != 0 ||
            read_console_ram(control, control_ram) != 0 ||
            memcmp(session_ram, control_ram, sizeof(session_ram)) != 0) {
            goto failed;
        }
    }

    status = twx_machine_load_cartridge(session,
                                        (twx_cartridge_id)99,
                                        replacement,
                                        sizeof(replacement));
    if (status != TWX_UNSUPPORTED_CARTRIDGE ||
        advance_console_at(session, &reset_pressed, 40u, session_samples,
                           starting_clock) != 0 ||
        advance_console_at(control, &reset_pressed, 40u, control_samples,
                           starting_clock) != 0) {
        goto failed;
    }
    starting_clock += 40u;
    if (!samples_equal(session_samples, control_samples,
                       (size_t)starting_clock) ||
        read_console_ram(session, session_ram) != 0 ||
        read_console_ram(control, control_ram) != 0 ||
        memcmp(session_ram, control_ram, sizeof(session_ram)) != 0) {
        goto failed;
    }

    memset(sentinel_samples, 0xa5, sizeof(sentinel_samples));
    result.requested_color_clocks = 777u;
    result.consumed_color_clocks = 888u;
    result.guest_color_clock_after = 999u;
    result.stop_reason = TWX_STOP_GUEST_FAULT;
    result.valid_channels = 123u;
    result.samples_written = 456u;
    result.observed_frame_boundaries = 321u;
    output.samples = sentinel_samples;
    output.capacity_color_clocks = 1u;
    output.requested_channels = TWX_CAPTURE_VIDEO;
    status = twx_machine_advance(session, &refused_switches, 2u,
                                 &output, &result);
    if (status != TWX_OUTPUT_TOO_SMALL ||
        result.requested_color_clocks != 777u ||
        result.consumed_color_clocks != 888u ||
        result.guest_color_clock_after != 999u ||
        result.stop_reason != TWX_STOP_GUEST_FAULT ||
        result.valid_channels != 123u || result.samples_written != 456u ||
        result.observed_frame_boundaries != 321u) {
        goto failed;
    }
    for (index = 0u; index < sizeof(sentinel_samples); index++) {
        if (((const uint8_t *)sentinel_samples)[index] != 0xa5u) {
            goto failed;
        }
    }

    if (advance_console_at(session, &reset_pressed, 50u, session_samples,
                           starting_clock) != 0 ||
        advance_console_at(control, &reset_pressed, 50u, control_samples,
                           starting_clock) != 0) {
        goto failed;
    }
    starting_clock += 50u;
    if (!samples_equal(session_samples, control_samples,
                       (size_t)starting_clock) ||
        read_console_ram(session, session_ram) != 0 ||
        read_console_ram(control, control_ram) != 0 ||
        memcmp(session_ram, control_ram, sizeof(session_ram)) != 0) {
        goto failed;
    }

    answer = 0;
    goto done;

failed:
    answer = console_refusal_mismatch(
        tap_output,
        "a rejected replacement or advance changed console guest continuation, output sentinels, result fields, or RAM");

done:
    twx_machine_destroy(control);
    twx_machine_destroy(session);
    return answer;
}

static int console_control_mismatch(const char *name,
                                    const char *observation,
                                    uint8_t actual,
                                    uint8_t expected)
{
    (void)fprintf(stderr,
                  "ORACLE_MISMATCH: %s control %s actual=0x%02X expected=0x%02X\n",
                  name, observation, (unsigned int)actual,
                  (unsigned int)expected);
    return 1;
}

static int run_console_control(const char *name)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t observed[2] = {0u, 0u};
    uint8_t sentinel = 0u;
    twx_av_sample samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_input reset_pressed = {false, false, false, false, false, true, false};
    twx_input select_pressed = {false, false, false, false, false, false, true};
    twx_machine *machine;
    uint8_t expected_mask;

    if (read_probe_image("console", image) != 0) {
        return 1;
    }
    machine = create_loaded_machine(image);
    if (machine == NULL) {
        return 1;
    }
    if (strcmp(name, "wrong-switch") == 0) {
        if (advance_input(machine, &select_pressed,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS, samples,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) != 0 ||
            twx_machine_read_riot_ram(machine,
                                      TWX_DIAG_CONSOLE_MASK_OFFSET,
                                      observed, sizeof(observed)) != TWX_OK) {
            twx_machine_destroy(machine);
            return 1;
        }
        expected_mask = TWX_DIAG_CONSOLE_RESET_MASK;
        if ((observed[0] & 0x03u) != expected_mask) {
            twx_machine_destroy(machine);
            return console_control_mismatch(
                name, "SWCHB mapping", (uint8_t)(observed[0] & 0x03u),
                expected_mask);
        }
    } else if (strcmp(name, "omitted-release") == 0) {
        if (advance_input(machine, &reset_pressed, 75u, samples,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS, 75u) != 0 ||
            advance_input(machine, &reset_pressed,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS, samples,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                          75u + TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) != 0 ||
            twx_machine_read_riot_ram(machine,
                                      TWX_DIAG_CONSOLE_MASK_OFFSET,
                                      observed, sizeof(observed)) != TWX_OK) {
            twx_machine_destroy(machine);
            return 1;
        }
        expected_mask = TWX_DIAG_CONSOLE_RELEASED_MASK;
        if ((observed[0] & 0x03u) != expected_mask) {
            twx_machine_destroy(machine);
            return console_control_mismatch(
                name, "released SWCHB mask",
                (uint8_t)(observed[0] & 0x03u), expected_mask);
        }
    } else if (strcmp(name, "host-reset") == 0) {
        if (advance_input(machine, &reset_pressed, 150u, samples,
                          TWX_DIAG_CONSOLE_CAPTURE_CLOCKS, 150u) != 0 ||
            twx_machine_read_riot_ram(machine,
                                      TWX_DIAG_CONSOLE_SENTINEL_OFFSET,
                                      &sentinel, 1u) != TWX_OK ||
            sentinel != TWX_DIAG_CONSOLE_SENTINEL ||
            twx_machine_reset(machine) != TWX_OK ||
            twx_machine_read_riot_ram(machine,
                                      TWX_DIAG_CONSOLE_SENTINEL_OFFSET,
                                      &sentinel, 1u) != TWX_OK) {
            twx_machine_destroy(machine);
            return 1;
        }
        if (sentinel != TWX_DIAG_CONSOLE_SENTINEL) {
            twx_machine_destroy(machine);
            return console_control_mismatch(
                name, "guest sentinel after native reset", sentinel,
                TWX_DIAG_CONSOLE_SENTINEL);
        }
    } else {
        twx_machine_destroy(machine);
        return fail("unknown console negative control");
    }

    twx_machine_destroy(machine);
    return 0;
}

static int console_lifecycle_mismatch(int tap_output, const char *observation)
{
    if (tap_output) {
        (void)printf("not ok 2 - P2_console_vs_restart\n");
        (void)printf("# ORACLE_MISMATCH: %s\n", observation);
    } else {
        (void)fprintf(stderr, "ORACLE_MISMATCH: %s\n", observation);
    }
    return 1;
}

static int run_console_lifecycle_assertions(int tap_output)
{
    static const twx_input schedule[] = {
        {false, false, false, false, false, true, false},
        {false, false, false, false, false, true, false},
        {false, false, false, false, false, false, true},
        {false, false, false, false, false, true, true},
        {false, false, false, false, false, false, false}
    };
    static const uint64_t budgets[] = {130u, 75u, 75u, 75u, 80u};
    static const uint8_t expected_masks[] = {0x02u, 0x02u, 0x01u, 0x00u,
                                             0x03u};
    static const uint8_t marker_bases[] = {
        TWX_DIAG_CONSOLE_MARKER_BASE,
        TWX_DIAG_CONSOLE_MARKER_BASE,
        TWX_DIAG_CONSOLE_MARKER_BASE,
        TWX_DIAG_CONSOLE_MARKER_BASE,
        TWX_DIAG_CONSOLE_MARKER_BASE
    };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t replacement[TWX_DIAG_FIXTURE_SIZE];
    uint8_t session_ram[TWX_DIAG_RIOT_RAM_SIZE];
    uint8_t control_ram[TWX_DIAG_RIOT_RAM_SIZE];
    uint8_t zero_ram[TWX_DIAG_RIOT_RAM_SIZE];
    twx_av_sample session_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample saved_session_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS];
    twx_av_sample reset_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample fresh_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample saved_reset_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS];
    twx_av_sample replacement_samples[TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample replacement_control_samples[
        TWX_DIAG_CONSOLE_CAPTURE_CLOCKS] = {{0}};
    twx_input released = {false, false, false, false, false, false, false};
    twx_input reset_pressed = {false, false, false, false, false, true, false};
    twx_machine *session = NULL;
    twx_machine *fresh = NULL;
    twx_machine *replacement_control = NULL;
    uint64_t starting_clock = 0u;
    size_t index;
    int switch_mismatch = 0;

    if (read_probe_image("console", image) != 0 ||
        read_probe_image("console-variant", replacement) != 0) {
        return 1;
    }
    session = create_loaded_machine(image);
    if (session == NULL) {
        return 1;
    }

    for (index = 0u; index < sizeof(budgets) / sizeof(budgets[0]); index++) {
        uint8_t observed[2] = {0u, 0u};
        uint8_t sentinel = 0u;
        uint8_t expected_marker =
            (uint8_t)(marker_bases[index] + expected_masks[index]);

        if (advance_console_at(session,
                               &schedule[index],
                               budgets[index],
                               session_samples,
                               starting_clock) != 0) {
            goto failed;
        }
        starting_clock += budgets[index];
        if (twx_machine_read_riot_ram(session,
                                      TWX_DIAG_CONSOLE_MASK_OFFSET,
                                      observed,
                                      sizeof(observed)) != TWX_OK ||
            twx_machine_read_riot_ram(session,
                                      TWX_DIAG_CONSOLE_SENTINEL_OFFSET,
                                      &sentinel,
                                      1u) != TWX_OK) {
            goto failed;
        }
        if ((observed[0] & 0x03u) != expected_masks[index] ||
            observed[1] != expected_marker ||
            sentinel != TWX_DIAG_CONSOLE_SENTINEL) {
            switch_mismatch = 1;
        }
    }

    /* Make the last accepted host snapshot pressed, then restart before the
     * next guest read. The following explicit release must match a fresh boot. */
    if (advance_console_at(session,
                           &reset_pressed,
                           1u,
                           session_samples,
                           starting_clock) != 0) {
        goto failed;
    }
    starting_clock++;
    memcpy(saved_session_samples, session_samples, sizeof(session_samples));
    if (twx_machine_reset(session) != TWX_OK || read_console_ram(session,
                                                                 session_ram) !=
                                                  0) {
        goto failed;
    }
    memset(zero_ram, 0, sizeof(zero_ram));
    if (memcmp(session_ram, zero_ram, sizeof(zero_ram)) != 0) {
        switch_mismatch = 1;
    }
    if (memcmp(session_samples,
               saved_session_samples,
               sizeof(session_samples)) != 0) {
        switch_mismatch = 1;
    }

    fresh = create_loaded_machine(image);
    replacement_control = create_loaded_machine(replacement);
    if (fresh == NULL || replacement_control == NULL ||
        advance_input(session,
                      &released,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      reset_samples,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) != 0 ||
        advance_input(fresh,
                      &released,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      fresh_samples,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) != 0 ||
        !samples_equal(reset_samples,
                       fresh_samples,
                       TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) ||
        read_console_ram(session, session_ram) != 0 ||
        read_console_ram(fresh, control_ram) != 0 ||
        memcmp(session_ram, control_ram, sizeof(session_ram)) != 0) {
        goto failed;
    }

    memcpy(saved_reset_samples, reset_samples, sizeof(reset_samples));
    if (twx_machine_load_cartridge(session,
                                   TWX_CART_UNBANKED_4K,
                                   replacement,
                                   sizeof(replacement)) != TWX_OK) {
        goto failed;
    }
    memset(replacement, 0, sizeof(replacement));
    if (memcmp(reset_samples,
               saved_reset_samples,
               sizeof(reset_samples)) != 0 ||
        read_console_ram(session, session_ram) != 0 ||
        memcmp(session_ram, zero_ram, sizeof(session_ram)) != 0 ||
        advance_input(session,
                      &released,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      replacement_samples,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) != 0 ||
        advance_input(replacement_control,
                      &released,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      replacement_control_samples,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS,
                      TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) != 0 ||
        !samples_equal(replacement_samples,
                       replacement_control_samples,
                       TWX_DIAG_CONSOLE_CAPTURE_CLOCKS) ||
        read_console_ram(session, session_ram) != 0 ||
        read_console_ram(replacement_control, control_ram) != 0 ||
        memcmp(session_ram, control_ram, sizeof(session_ram)) != 0) {
        goto failed;
    }

    twx_machine_destroy(replacement_control);
    twx_machine_destroy(fresh);
    twx_machine_destroy(session);
    if (switch_mismatch != 0) {
        return console_lifecycle_mismatch(
            tap_output,
            "guest Reset/Select did not preserve and report their active-low state during ordinary time progression");
    }
    return 0;

failed:
    twx_machine_destroy(replacement_control);
    twx_machine_destroy(fresh);
    twx_machine_destroy(session);
    return console_lifecycle_mismatch(
        tap_output,
        "native restart or replacement differs from its deterministic fresh-session control");
}

static int run_fixture_case(const char *path,
                            const char *label,
                            size_t ram_offset,
                            uint8_t expected_marker,
                            uint8_t expected_raw_color,
                            int installed_case)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample exact_samples[TWX_DIAG_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample split_samples[TWX_DIAG_CAPTURE_CLOCKS] = {{0}};
    twx_av_sample refused_samples[TWX_DIAG_CAPTURE_CLOCKS];
    twx_advance_result result;
    twx_advance_result refused_result;
    twx_profile_info profile;
    twx_output_buffers output;
    twx_input input = {false, false, false, false, false, false, false};
    twx_machine *exact_machine = NULL;
    twx_machine *split_machine = NULL;
    twx_machine *no_capture_machine = NULL;
    twx_status status;
    size_t index;
    int answer = 1;

    if (read_fixture(path, image) != 0) {
        return 1;
    }
    if (installed_case) {
        status = twx_profile_get(TWX_PROFILE_NTSC_DIAGNOSTIC, &profile);
        if (status != TWX_OK ||
            check_profile(&profile, TWX_PROFILE_NTSC_DIAGNOSTIC,
                          "2600-ntsc-linear4k-joystick-p0") != 0 ||
            check_unknown_profile_refusals() != 0) {
            return fail("installed package did not expose the selected profile");
        }
    }

    exact_machine = create_loaded_machine(image);
    split_machine = create_loaded_machine(image);
    no_capture_machine = create_loaded_machine(image);
    if (exact_machine == NULL || split_machine == NULL ||
        no_capture_machine == NULL) {
        goto done;
    }

    output.samples = exact_samples;
    output.capacity_color_clocks = TWX_DIAG_CAPTURE_CLOCKS;
    output.requested_channels = TWX_CAPTURE_VIDEO;
    status = twx_machine_advance(exact_machine,
                                 &input,
                                 TWX_DIAG_CAPTURE_CLOCKS,
                                 &output,
                                 &result);
    if (status != TWX_OK ||
        check_result(&result,
                     TWX_DIAG_CAPTURE_CLOCKS,
                     TWX_DIAG_CAPTURE_CLOCKS,
                     TWX_DIAG_CAPTURE_CLOCKS,
                     TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.valid_channels != TWX_CAPTURE_VIDEO ||
        result.samples_written != TWX_DIAG_CAPTURE_CLOCKS) {
        (void)fail("normal boot did not consume and capture the exact requested time");
        goto done;
    }
    if (check_marker(exact_machine, ram_offset, expected_marker) != 0) {
        goto done;
    }
    if (exact_samples[0].color_code != 0u ||
        (exact_samples[0].video_flags & TWX_VIDEO_HBLANK) == 0u ||
        exact_samples[TWX_DIAG_RAW_COLOR_SAMPLE].color_code !=
            expected_raw_color ||
        (exact_samples[TWX_DIAG_RAW_COLOR_SAMPLE].video_flags &
         TWX_VIDEO_HBLANK) != 0u) {
        (void)fail("raw raster does not match the variant's timed TIA write");
        goto done;
    }

    output.samples = split_samples;
    output.capacity_color_clocks = 68u;
    output.requested_channels = TWX_CAPTURE_VIDEO;
    status = twx_machine_advance(split_machine, &input, 68u, &output, &result);
    if (status != TWX_OK ||
        check_result(&result, 68u, 68u, 68u, TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.samples_written != 68u) {
        (void)fail("first split advance did not stop at exactly 68 clocks");
        goto done;
    }
    output.samples = split_samples + 68u;
    output.capacity_color_clocks = 32u;
    status = twx_machine_advance(split_machine, &input, 32u, &output, &result);
    if (status != TWX_OK ||
        check_result(&result, 32u, 32u, 100u, TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.samples_written != 32u ||
        !samples_equal(exact_samples, split_samples, TWX_DIAG_CAPTURE_CLOCKS)) {
        (void)fail("split-clock raster differs from the exact 100-clock call");
        goto done;
    }
    if (check_marker(split_machine, ram_offset, expected_marker) != 0) {
        goto done;
    }

    output.samples = NULL;
    output.capacity_color_clocks = 0u;
    output.requested_channels = 0u;
    status = twx_machine_advance(no_capture_machine,
                                 &input,
                                 TWX_DIAG_CAPTURE_CLOCKS,
                                 &output,
                                 &result);
    if (status != TWX_OK ||
        check_result(&result,
                     TWX_DIAG_CAPTURE_CLOCKS,
                     TWX_DIAG_CAPTURE_CLOCKS,
                     TWX_DIAG_CAPTURE_CLOCKS,
                     TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.valid_channels != 0u || result.samples_written != 0u ||
        check_marker(no_capture_machine, ram_offset, expected_marker) != 0) {
        (void)fail("zero-channel advance did not progress without sample storage");
        goto done;
    }

    memset(refused_samples, 0xa5, sizeof(refused_samples));
    refused_result.requested_color_clocks = 777u;
    refused_result.consumed_color_clocks = 888u;
    refused_result.guest_color_clock_after = 999u;
    refused_result.stop_reason = TWX_STOP_GUEST_FAULT;
    refused_result.valid_channels = 123u;
    refused_result.samples_written = 456u;
    refused_result.observed_frame_boundaries = 321u;
    output.samples = refused_samples;
    output.capacity_color_clocks = TWX_DIAG_CAPTURE_CLOCKS;
    output.requested_channels = TWX_CAPTURE_VIDEO | (1u << 9);
    status = twx_machine_advance(exact_machine,
                                 &input,
                                 TWX_DIAG_CAPTURE_CLOCKS,
                                 &output,
                                 &refused_result);
    if (status != TWX_INVALID_ARGUMENT ||
        refused_result.requested_color_clocks != 777u ||
        refused_result.consumed_color_clocks != 888u ||
        refused_result.guest_color_clock_after != 999u ||
        refused_result.stop_reason != TWX_STOP_GUEST_FAULT ||
        refused_result.valid_channels != 123u ||
        refused_result.samples_written != 456u ||
        refused_result.observed_frame_boundaries != 321u) {
        (void)fail("unknown output-mask bits changed the result or returned success");
        goto done;
    }
    for (index = 0u; index < sizeof(refused_samples); index++) {
        if (((const uint8_t *)refused_samples)[index] != 0xa5u) {
            (void)fail("unknown output-mask refusal wrote to caller output");
            goto done;
        }
    }
    output.samples = split_samples;
    output.capacity_color_clocks = 1u;
    output.requested_channels = TWX_CAPTURE_VIDEO;
    status = twx_machine_advance(exact_machine,
                                 &input,
                                 1u,
                                 &output,
                                 &result);
    if (status != TWX_OK ||
        check_result(&result, 1u, 1u, 101u, TWX_STOP_BUDGET_EXHAUSTED) != 0) {
        (void)fail("unknown output-mask refusal changed guest time");
        goto done;
    }

    if (installed_case) {
        uint8_t replacement[TWX_DIAG_FIXTURE_SIZE];

        memcpy(replacement, image, sizeof(replacement));
        replacement[0x100u] = 0x02u; /* deliberately unsupported opcode */
        replacement[0xffcu] = 0x00u;
        replacement[0xffdu] = 0xf1u;
        status = twx_machine_load_cartridge(exact_machine,
                                            TWX_CART_UNBANKED_4K,
                                            replacement,
                                            sizeof(replacement));
        memset(replacement, 0, sizeof(replacement));
        if (status != TWX_OK) {
            (void)fail("replacement cartridge load failed");
            goto done;
        }
        output.samples = split_samples;
        output.capacity_color_clocks = TWX_DIAG_CAPTURE_CLOCKS;
        output.requested_channels = TWX_CAPTURE_VIDEO;
        status = twx_machine_advance(exact_machine,
                                     &input,
                                     TWX_DIAG_CAPTURE_CLOCKS,
                                     &output,
                                     &result);
        if (status != TWX_OK ||
            result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
            result.consumed_color_clocks == 0u ||
            result.consumed_color_clocks >= TWX_DIAG_CAPTURE_CLOCKS ||
            result.guest_color_clock_after != result.consumed_color_clocks ||
            result.samples_written != result.consumed_color_clocks) {
            (void)fail("replacement guest did not stop with a truthful output prefix");
            goto done;
        }
    }

    answer = 0;
    (void)printf("PASS: %s (%s)\n",
                 label,
                 installed_case ? "installed lifecycle" : "guest boot");

done:
    twx_machine_destroy(no_capture_machine);
    twx_machine_destroy(split_machine);
    twx_machine_destroy(exact_machine);
    return answer;
}

static int riot_ports_mismatch(int tap_output,
                               int test_number,
                               const char *variant,
                               const char *observation,
                               size_t offset,
                               uint8_t actual,
                               uint8_t expected)
{
    if (tap_output) {
        (void)printf("not ok %d - P2_riot_ram_ports_%s\n", test_number,
                     variant);
        (void)printf("# ORACLE_MISMATCH: %s offset=0x%02X actual=0x%02X expected=0x%02X\n",
                     observation, (unsigned int)offset,
                     (unsigned int)actual, (unsigned int)expected);
    } else {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: %s %s offset=0x%02X actual=0x%02X expected=0x%02X\n",
                      variant, observation, (unsigned int)offset,
                      (unsigned int)actual, (unsigned int)expected);
    }
    return 1;
}

static int advance_riot_ports(twx_machine *machine,
                              const twx_input *input,
                              uint64_t budget,
                              uint64_t expected_guest_after)
{
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    const twx_status status = twx_machine_advance(machine, input, budget,
                                                  &output, &result);

    if (status != TWX_OK ||
        check_result(&result, budget, budget, expected_guest_after,
                     TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.valid_channels != 0u || result.samples_written != 0u) {
        return fail("RIOT guest did not complete its exact bounded interval");
    }
    return 0;
}

static int check_riot_ports_ram(const twx_machine *machine,
                                const char *variant,
                                int tap_output,
                                int test_number,
                                uint8_t pattern_base)
{
    uint8_t actual[TWX_DIAG_RIOT_RAM_SIZE];
    size_t index;

    if (twx_machine_read_riot_ram(machine, 0u, actual, sizeof(actual)) !=
        TWX_OK) {
        return fail("RIOT alias guest RAM could not be copied through the public API");
    }
    for (index = 0u; index < sizeof(actual); index++) {
        const uint8_t expected = (uint8_t)(pattern_base +
            (uint8_t)(index * TWX_DIAG_RIOT_PORTS_PATTERN_STEP));
        if (actual[index] != expected) {
            return riot_ports_mismatch(tap_output, test_number, variant,
                                       "RAM mirror readback", index,
                                       actual[index], expected);
        }
    }
    return 0;
}

static int check_riot_port_markers(const twx_machine *machine,
                                   const char *variant,
                                   int tap_output,
                                   int test_number,
                                   uint8_t switch_value,
                                   uint8_t switch_output_value,
                                   int wrong_ddr)
{
    uint8_t actual[TWX_DIAG_RIOT_RAM_SIZE];
    uint8_t expected[11] = {
        TWX_DIAG_RIOT_PORT_A_INPUT_VALUE,
        0u,
        TWX_DIAG_RIOT_PORT_A_MIXED_VALUE,
        TWX_DIAG_RIOT_PORT_A_MIXED_DDR,
        TWX_DIAG_RIOT_PORT_A_OUTPUT_VALUE,
        TWX_DIAG_RIOT_PORT_A_OUTPUT_DDR,
        switch_value,
        TWX_DIAG_RIOT_PORT_B_DDR_INPUT,
        switch_output_value,
        TWX_DIAG_RIOT_PORT_B_DDR_OUTPUT,
        switch_value
    };
    static const size_t offsets[11] = {
        TWX_DIAG_RIOT_PORT_A_INPUT_OFFSET,
        TWX_DIAG_RIOT_PORT_A_INPUT_DDR_OFFSET,
        TWX_DIAG_RIOT_PORT_A_MIXED_OFFSET,
        TWX_DIAG_RIOT_PORT_A_MIXED_DDR_OFFSET,
        TWX_DIAG_RIOT_PORT_A_OUTPUT_OFFSET,
        TWX_DIAG_RIOT_PORT_A_OUTPUT_DDR_OFFSET,
        TWX_DIAG_RIOT_PORT_B_INPUT_OFFSET,
        TWX_DIAG_RIOT_PORT_B_INPUT_DDR_OFFSET,
        TWX_DIAG_RIOT_PORT_B_OUTPUT_OFFSET,
        TWX_DIAG_RIOT_PORT_B_OUTPUT_DDR_OFFSET,
        TWX_DIAG_RIOT_PORT_B_RELEASED_OFFSET
    };
    size_t index;

    if (twx_machine_read_riot_ram(machine, 0u, actual, sizeof(actual)) !=
        TWX_OK) {
        return fail("RIOT port guest RAM could not be copied through the public API");
    }
    if (wrong_ddr) {
        expected[3] = (uint8_t)(expected[3] ^ 0x01u);
    }
    for (index = 0u; index < 11u; index++) {
        if (actual[offsets[index]] != expected[index]) {
            return riot_ports_mismatch(tap_output, test_number, variant,
                                       "RIOT data/direction readback",
                                       offsets[index], actual[offsets[index]],
                                       expected[index]);
        }
    }
    return 0;
}

static int run_riot_ports_image(const uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                                const char *variant,
                                int tap_output,
                                int test_number,
                                uint8_t pattern_base,
                                int wrong_ddr)
{
    static const uint8_t switch_values[] = {
        TWX_DIAG_RIOT_PORT_B_RESET_VALUE,
        TWX_DIAG_RIOT_PORT_B_SELECT_VALUE,
        TWX_DIAG_RIOT_PORT_B_BOTH_VALUE
    };
    static const uint8_t switch_output_values[] = {
        TWX_DIAG_RIOT_PORT_B_RESET_OUTPUT_VALUE,
        TWX_DIAG_RIOT_PORT_B_SELECT_OUTPUT_VALUE,
        TWX_DIAG_RIOT_PORT_B_BOTH_OUTPUT_VALUE
    };
    twx_input input = {0};
    twx_machine *machine = create_loaded_machine(image);
    uint64_t guest_after = 0u;
    size_t state;
    int answer = 1;

    if (machine == NULL) {
        return 1;
    }
    if (advance_riot_ports(machine, &input,
                           TWX_DIAG_RIOT_PORTS_RAM_BUDGET,
                           TWX_DIAG_RIOT_PORTS_RAM_BUDGET) != 0 ||
        check_riot_ports_ram(machine, variant, tap_output, test_number,
                             pattern_base) != 0) {
        goto done;
    }
    guest_after = TWX_DIAG_RIOT_PORTS_RAM_BUDGET;

    input.joystick_up = true;
    input.joystick_right = true;
    for (state = 0u; state < sizeof(switch_values); state++) {
        input.console_reset = state != 1u;
        input.console_select = state != 0u;
        guest_after += TWX_DIAG_RIOT_PORTS_STAGE_BUDGET;
        if (advance_riot_ports(machine, &input,
                               TWX_DIAG_RIOT_PORTS_STAGE_BUDGET,
                               guest_after) != 0 ||
            check_riot_port_markers(machine, variant, tap_output,
                                    test_number, switch_values[state],
                                    switch_output_values[state], wrong_ddr) != 0) {
            goto done;
        }
    }
    answer = 0;
    if (tap_output) {
        (void)printf("ok %d - P2_riot_ram_ports_%s\n", test_number, variant);
    }

done:
    twx_machine_destroy(machine);
    return answer;
}

static int run_riot_ports_case(int tap_output, int wrong_ddr)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t variant_image[TWX_DIAG_FIXTURE_SIZE];
    int failed = 0;

    if (read_probe_image("riot-ports", image) != 0 ||
        read_probe_image("riot-ports-variant", variant_image) != 0) {
        return 1;
    }
    if (tap_output) {
        (void)printf("1..2\n");
    }
    if (run_riot_ports_image(image, "base", tap_output, 1,
                             TWX_DIAG_RIOT_PORTS_PATTERN_BASE,
                             wrong_ddr) != 0) {
        failed = 1;
    }
    if (run_riot_ports_image(variant_image, "variant", tap_output, 2,
                             TWX_DIAG_RIOT_PORTS_VARIANT_PATTERN_BASE,
                             wrong_ddr) != 0) {
        failed = 1;
    }
    return failed;
}

static int timer_observation_mismatch(int tap_output,
                                     int test_number,
                                     const char *test_name,
                                     size_t offset,
                                     uint8_t actual,
                                     uint8_t expected)
{
    if (tap_output) {
        (void)printf("not ok %d - %s\n", test_number, test_name);
        (void)printf("# ORACLE_MISMATCH: timer RAM offset=0x%02X actual=0x%02X expected=0x%02X\n",
                     (unsigned int)offset,
                     (unsigned int)actual,
                     (unsigned int)expected);
    } else {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: %s timer RAM offset=0x%02X actual=0x%02X expected=0x%02X\n",
                      test_name, (unsigned int)offset,
                      (unsigned int)actual, (unsigned int)expected);
    }
    return 1;
}

static int run_timer_image(const uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                           const char *variant,
                           uint8_t ram[TWX_DIAG_RIOT_RAM_SIZE])
{
    twx_input input = {0};
    twx_av_sample samples[TWX_DIAG_TIMER_CAPTURE_CLOCKS];
    twx_output_buffers output = {
        samples, TWX_DIAG_TIMER_CAPTURE_CLOCKS, TWX_CAPTURE_VIDEO
    };
    twx_advance_result result;
    twx_machine *machine = create_loaded_machine(image);
    size_t index;
    int answer = 1;

    if (machine == NULL) {
        return 1;
    }
    if (twx_machine_advance(machine, &input,
                            TWX_DIAG_TIMER_CAPTURE_CLOCKS,
                            &output, &result) != TWX_OK ||
        check_result(&result, TWX_DIAG_TIMER_CAPTURE_CLOCKS,
                     TWX_DIAG_TIMER_CAPTURE_CLOCKS,
                     TWX_DIAG_TIMER_CAPTURE_CLOCKS,
                     TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.valid_channels != (uint32_t)TWX_CAPTURE_VIDEO ||
        result.samples_written != TWX_DIAG_TIMER_CAPTURE_CLOCKS) {
        (void)fail("timer guest did not return the exact bounded raw-video extent");
        goto done;
    }
    for (index = 0u; index < TWX_DIAG_TIMER_CAPTURE_CLOCKS; index++) {
        const uint8_t expected_flags =
            (index % TWX_DIAG_TIMER_COLOR_CLOCKS_PER_LINE) <
                    TWX_DIAG_TIMER_HBLANK_CLOCKS
                ? (uint8_t)TWX_VIDEO_HBLANK
                : 0u;
        if (samples[index].color_code != 0u ||
            samples[index].video_flags != expected_flags ||
            samples[index].audio_channel_0 != 0u ||
            samples[index].audio_channel_1 != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: timer raw output %s sample=%zu\n",
                          variant, index);
            goto done;
        }
    }
    if (twx_machine_read_riot_ram(machine, 0u, ram,
                                  TWX_DIAG_RIOT_RAM_SIZE) != TWX_OK) {
        (void)fail("timer guest RAM could not be copied through the public API");
        goto done;
    }
    answer = 0;

done:
    twx_machine_destroy(machine);
    return answer;
}

static int check_timer_sequence(int tap_output,
                                int test_number,
                                const char *test_name,
                                const uint8_t ram[TWX_DIAG_RIOT_RAM_SIZE],
                                size_t offset,
                                uint8_t boot_marker)
{
    static const uint8_t expected[5] = {
        TWX_DIAG_TIMER_UNDERFLOW_VALUE,
        TWX_DIAG_TIMER_FLAG_SET,
        TWX_DIAG_TIMER_FLAG_SET,
        TWX_DIAG_TIMER_POST_UNDERFLOW_21,
        TWX_DIAG_TIMER_FLAG_CLEAR
    };
    size_t index;

    if (ram[TWX_DIAG_TIMER_BOOT_MARKER_OFFSET] != boot_marker) {
        return timer_observation_mismatch(
            tap_output, test_number, test_name,
            TWX_DIAG_TIMER_BOOT_MARKER_OFFSET,
            ram[TWX_DIAG_TIMER_BOOT_MARKER_OFFSET], boot_marker);
    }
    for (index = 0u; index < 5u; index++) {
        const bool status_read = index == 1u || index == 2u || index == 4u;
        const uint8_t actual = status_read
                                   ? (uint8_t)(ram[offset + index] & 0x80u)
                                   : ram[offset + index];
        if (actual != expected[index]) {
            return timer_observation_mismatch(
                tap_output, test_number,
                status_read ? "P2_timer_flags" : test_name,
                offset + index, actual, expected[index]);
        }
    }
    return 0;
}

static int run_timer_case(int tap_output)
{
    uint8_t base_image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t variant_image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t base_ram[TWX_DIAG_RIOT_RAM_SIZE];
    uint8_t variant_ram[TWX_DIAG_RIOT_RAM_SIZE];
    const struct {
        const char *name;
        const uint8_t *ram;
        size_t offset;
        uint8_t marker;
    } sequences[] = {
        {"P2_timer_divisors_P1", base_ram,
         TWX_DIAG_TIMER_DIV1_OFFSET, TWX_DIAG_TIMER_BASE_BOOT_MARKER},
        {"P2_timer_divisors_P8", base_ram,
         TWX_DIAG_TIMER_DIV8_OFFSET, TWX_DIAG_TIMER_BASE_BOOT_MARKER},
        {"P2_timer_divisors_P64", variant_ram,
         TWX_DIAG_TIMER_DIV64_OFFSET, TWX_DIAG_TIMER_VARIANT_BOOT_MARKER},
        {"P2_timer_divisors_P1024", variant_ram,
         TWX_DIAG_TIMER_DIV1024_OFFSET, TWX_DIAG_TIMER_VARIANT_BOOT_MARKER}
    };
    size_t sequence_index;
    int failed = 0;

    if (read_probe_image("riot-timer", base_image) != 0 ||
        read_probe_image("riot-timer-variant", variant_image) != 0 ||
        run_timer_image(base_image, "base", base_ram) != 0 ||
        run_timer_image(variant_image, "variant", variant_ram) != 0) {
        return 1;
    }
    if (tap_output) {
        (void)printf("1..5\n");
    }
    for (sequence_index = 0u;
         sequence_index < sizeof(sequences) / sizeof(sequences[0]);
         sequence_index++) {
        if (check_timer_sequence(
                tap_output, (int)sequence_index + 1,
                sequences[sequence_index].name,
                sequences[sequence_index].ram,
                sequences[sequence_index].offset,
                sequences[sequence_index].marker) != 0) {
            failed = 1;
        } else if (tap_output) {
            (void)printf("ok %zu - %s\n", sequence_index + 1u,
                         sequences[sequence_index].name);
        }
    }
    if (variant_ram[TWX_DIAG_TIMER_WRITE_FLAG_OFFSET] !=
            TWX_DIAG_TIMER_FLAG_SET ||
        variant_ram[TWX_DIAG_TIMER_WRITE_CLEAR_OFFSET] !=
            TWX_DIAG_TIMER_FLAG_CLEAR) {
        const bool initial_flag_wrong =
            variant_ram[TWX_DIAG_TIMER_WRITE_FLAG_OFFSET] !=
            TWX_DIAG_TIMER_FLAG_SET;
        failed = 1;
        (void)timer_observation_mismatch(
            tap_output, 5, "P2_timer_flags_write_clear",
            initial_flag_wrong ? TWX_DIAG_TIMER_WRITE_FLAG_OFFSET
                               : TWX_DIAG_TIMER_WRITE_CLEAR_OFFSET,
            initial_flag_wrong
                ? variant_ram[TWX_DIAG_TIMER_WRITE_FLAG_OFFSET]
                : variant_ram[TWX_DIAG_TIMER_WRITE_CLEAR_OFFSET],
            initial_flag_wrong ? TWX_DIAG_TIMER_FLAG_SET
                               : TWX_DIAG_TIMER_FLAG_CLEAR);
    } else if (tap_output) {
        (void)printf("ok 5 - P2_timer_flags_write_clear\n");
    }
    return failed;
}

static int wsync_observation_mismatch(int tap_output,
                                     int test_number,
                                     const char *test_name,
                                     const char *observation,
                                     uint32_t actual,
                                     uint32_t expected)
{
    if (tap_output) {
        (void)printf("not ok %d - %s\n", test_number, test_name);
        (void)printf("# ORACLE_MISMATCH: WSYNC %s actual=0x%X expected=0x%X\n",
                     observation, (unsigned int)actual,
                     (unsigned int)expected);
    } else {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: WSYNC %s %s actual=0x%X expected=0x%X\n",
                      test_name, observation, (unsigned int)actual,
                      (unsigned int)expected);
    }
    return 1;
}

typedef enum wsync_control {
    WSYNC_CONTROL_NONE,
    WSYNC_CONTROL_SHIFTED_COLOR,
    WSYNC_CONTROL_WRONG_VBLANK,
    WSYNC_CONTROL_WRONG_VSYNC,
    WSYNC_CONTROL_FROZEN_TIMER,
    WSYNC_CONTROL_UNMUTATED
} wsync_control;

static int advance_wsync_segment(
    twx_machine *machine,
    const twx_input *input,
    twx_av_sample samples[TWX_DIAG_WSYNC_CAPTURE_CLOCKS + 1u],
    uint64_t *start,
    uint64_t target,
    uint64_t *observed_boundaries)
{
    twx_output_buffers output;
    twx_advance_result result;
    const uint64_t budget = target - *start;

    if (budget == 0u) {
        return 0;
    }
    output.samples = samples + (size_t)*start;
    output.capacity_color_clocks =
        TWX_DIAG_WSYNC_CAPTURE_CLOCKS - (size_t)*start;
    output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
    if (twx_machine_advance(machine, input, budget, &output, &result) !=
            TWX_OK ||
        check_result(&result, budget, budget, target,
                     TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.valid_channels != (uint32_t)TWX_CAPTURE_VIDEO ||
        result.samples_written != (size_t)budget) {
        return fail("WSYNC split segment did not consume its exact sample span");
    }
    *observed_boundaries += result.observed_frame_boundaries;
    *start = target;
    return 0;
}

static int advance_wsync_segments(
    twx_machine *first,
    twx_machine *second,
    const twx_input *input,
    twx_av_sample first_samples[TWX_DIAG_WSYNC_CAPTURE_CLOCKS + 1u],
    twx_av_sample second_samples[TWX_DIAG_WSYNC_CAPTURE_CLOCKS + 1u],
    uint64_t *first_boundaries,
    uint64_t *second_boundaries)
{
    static const uint16_t edge_centers[] = {
        3u, 36u, 63u, 66u, 68u, 228u, 237u, 261u, 264u,
        375u, 378u, 456u, 504u, 519u, 534u, 543u, 912u,
        1140u, 1368u, 1464u, 1479u
    };
    static const int8_t first_offsets[] = {-3, 0, 1, 3};
    static const int8_t second_offsets[] = {-2, 0, 3};
    uint64_t first_start = 0u;
    uint64_t second_start = 0u;
    size_t edge_index;

    for (edge_index = 0u;
         edge_index < sizeof(edge_centers) / sizeof(edge_centers[0]);
         edge_index++) {
        size_t offset_index;

        for (offset_index = 0u;
             offset_index < sizeof(first_offsets) / sizeof(first_offsets[0]);
             offset_index++) {
            const int32_t point = (int32_t)edge_centers[edge_index] +
                                  first_offsets[offset_index];
            if (point > (int32_t)first_start &&
                advance_wsync_segment(
                    first, input, first_samples, &first_start,
                    (uint64_t)point, first_boundaries) != 0) {
                return 1;
            }
        }
        for (offset_index = 0u;
             offset_index < sizeof(second_offsets) /
                                sizeof(second_offsets[0]);
             offset_index++) {
            const int32_t point = (int32_t)edge_centers[edge_index] +
                                  second_offsets[offset_index];
            if (point > (int32_t)second_start &&
                advance_wsync_segment(
                    second, input, second_samples, &second_start,
                    (uint64_t)point, second_boundaries) != 0) {
                return 1;
            }
        }
    }
    if (advance_wsync_segment(first, input, first_samples, &first_start,
                              TWX_DIAG_WSYNC_CAPTURE_CLOCKS,
                              first_boundaries) != 0 ||
        advance_wsync_segment(second, input, second_samples, &second_start,
                              TWX_DIAG_WSYNC_CAPTURE_CLOCKS,
                              second_boundaries) != 0 ||
        first_start != TWX_DIAG_WSYNC_CAPTURE_CLOCKS ||
        second_start != TWX_DIAG_WSYNC_CAPTURE_CLOCKS) {
        return fail("WSYNC split schedule did not cover its exact budget");
    }
    return 0;
}

static int run_wsync_image(const uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                           const char *test_name,
                           int test_number,
                           int tap_output,
                           uint8_t expected_marker,
                           size_t second_color_clock,
                           wsync_control control,
                           unsigned *observed_controls)
{
    const twx_av_sample untouched = {0xa5u, 0xa5u, 0xa5u, 0xa5u};
    uint8_t whole_ram[TWX_DIAG_RIOT_RAM_SIZE];
    uint8_t split_ram[TWX_DIAG_RIOT_RAM_SIZE];
    uint8_t interleaved_ram[TWX_DIAG_RIOT_RAM_SIZE];
    twx_av_sample whole[TWX_DIAG_WSYNC_CAPTURE_CLOCKS + 1u];
    twx_av_sample split[TWX_DIAG_WSYNC_CAPTURE_CLOCKS + 1u];
    twx_av_sample interleaved[TWX_DIAG_WSYNC_CAPTURE_CLOCKS + 1u];
    twx_input input = {0};
    twx_output_buffers output = {
        whole, TWX_DIAG_WSYNC_CAPTURE_CLOCKS, TWX_CAPTURE_VIDEO
    };
    twx_advance_result result;
    twx_machine *whole_machine = NULL;
    twx_machine *split_machine = NULL;
    twx_machine *interleaved_machine = NULL;
    uint64_t split_boundaries = 0u;
    uint64_t interleaved_boundaries = 0u;
    size_t index;
    int answer = 1;

    if ((control == WSYNC_CONTROL_NONE) != (observed_controls == NULL)) {
        return fail("WSYNC timing control observation storage is inconsistent");
    }
    memset(whole, 0xa5, sizeof(whole));
    memset(split, 0xa5, sizeof(split));
    memset(interleaved, 0xa5, sizeof(interleaved));
    whole_machine = create_loaded_machine(image);
    split_machine = create_loaded_machine(image);
    interleaved_machine = create_loaded_machine(image);
    if (whole_machine == NULL || split_machine == NULL ||
        interleaved_machine == NULL) {
        goto done;
    }

    if (twx_machine_advance(whole_machine, &input,
                            TWX_DIAG_WSYNC_CAPTURE_CLOCKS,
                            &output, &result) != TWX_OK ||
        check_result(&result,
                     TWX_DIAG_WSYNC_CAPTURE_CLOCKS,
                     TWX_DIAG_WSYNC_CAPTURE_CLOCKS,
                     TWX_DIAG_WSYNC_CAPTURE_CLOCKS,
                     TWX_STOP_BUDGET_EXHAUSTED) != 0 ||
        result.valid_channels != (uint32_t)TWX_CAPTURE_VIDEO ||
        result.samples_written != TWX_DIAG_WSYNC_CAPTURE_CLOCKS ||
        result.observed_frame_boundaries !=
            TWX_DIAG_WSYNC_FRAME_BOUNDARIES ||
        advance_wsync_segments(split_machine, interleaved_machine, &input,
                               split, interleaved, &split_boundaries,
                               &interleaved_boundaries) != 0 ||
        split_boundaries != TWX_DIAG_WSYNC_FRAME_BOUNDARIES ||
        interleaved_boundaries != TWX_DIAG_WSYNC_FRAME_BOUNDARIES) {
        (void)fail("WSYNC guest did not return an exact bounded sample prefix");
        goto done;
    }
    if (whole[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].color_code !=
            untouched.color_code ||
        whole[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].video_flags !=
            untouched.video_flags ||
        whole[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].audio_channel_0 !=
            untouched.audio_channel_0 ||
        whole[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].audio_channel_1 !=
            untouched.audio_channel_1 ||
        split[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].color_code !=
            untouched.color_code ||
        split[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].video_flags !=
            untouched.video_flags ||
        split[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].audio_channel_0 !=
            untouched.audio_channel_0 ||
        split[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].audio_channel_1 !=
            untouched.audio_channel_1 ||
        interleaved[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].color_code !=
            untouched.color_code ||
        interleaved[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].video_flags !=
            untouched.video_flags ||
        interleaved[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].audio_channel_0 !=
            untouched.audio_channel_0 ||
        interleaved[TWX_DIAG_WSYNC_CAPTURE_CLOCKS].audio_channel_1 !=
            untouched.audio_channel_1) {
        (void)fail("WSYNC capture wrote beyond the requested sample span");
        goto done;
    }
    for (index = 0u; index < TWX_DIAG_WSYNC_CAPTURE_CLOCKS; index++) {
        const size_t oracle_second_color_clock =
            second_color_clock +
            (control == WSYNC_CONTROL_SHIFTED_COLOR ? 3u : 0u);
        const uint8_t expected_color =
            index >= oracle_second_color_clock
                ? TWX_DIAG_WSYNC_SECOND_COLOR
                : (index >= TWX_DIAG_WSYNC_FIRST_COLOR_CLOCK
                       ? TWX_DIAG_WSYNC_FIRST_COLOR
                       : 0u);
        uint8_t expected_flags =
            index % TWX_DIAG_TIMER_COLOR_CLOCKS_PER_LINE <
                    TWX_DIAG_TIMER_HBLANK_CLOCKS
                ? (uint8_t)TWX_VIDEO_HBLANK
                : 0u;
        char observation[64];

        if (index >= TWX_DIAG_WSYNC_VBLANK_START &&
            index < TWX_DIAG_WSYNC_VBLANK_END) {
            expected_flags = (uint8_t)(expected_flags | TWX_VIDEO_VBLANK);
        }
        if ((index >= TWX_DIAG_WSYNC_SHORT_VSYNC_START &&
             index < TWX_DIAG_WSYNC_SHORT_VSYNC_END) ||
            (index >= TWX_DIAG_WSYNC_VSYNC_START &&
             index < TWX_DIAG_WSYNC_VSYNC_END)) {
            expected_flags = (uint8_t)(expected_flags | TWX_VIDEO_VSYNC);
        }
        if (control == WSYNC_CONTROL_WRONG_VSYNC &&
            index == TWX_DIAG_WSYNC_VSYNC_START) {
            expected_flags =
                (uint8_t)(expected_flags & (uint8_t)~TWX_VIDEO_VSYNC);
        }
        if (control == WSYNC_CONTROL_WRONG_VBLANK &&
            index == TWX_DIAG_WSYNC_VBLANK_START) {
            expected_flags =
                (uint8_t)(expected_flags & (uint8_t)~TWX_VIDEO_VBLANK);
        }

        if (whole[index].color_code != expected_color) {
            if (control == WSYNC_CONTROL_SHIFTED_COLOR &&
                index == second_color_clock) {
                *observed_controls |=
                    1u << ((unsigned int)control - 1u);
                (void)printf("CONTROL_PASS: shifted-by-three-clock color oracle rejected at sample %zu\n",
                             index);
                answer = 0;
                goto done;
            }
            (void)snprintf(observation, sizeof(observation),
                           "raw color sample %zu", index);
            (void)wsync_observation_mismatch(
                tap_output, test_number, test_name,
                observation, whole[index].color_code, expected_color);
            goto done;
        }
        if (whole[index].video_flags != expected_flags) {
            if (control == WSYNC_CONTROL_WRONG_VBLANK &&
                index == TWX_DIAG_WSYNC_VBLANK_START) {
                *observed_controls |=
                    1u << ((unsigned int)control - 1u);
                (void)printf("CONTROL_PASS: wrong VBLANK expectation rejected at sample %zu\n",
                             index);
                answer = 0;
                goto done;
            }
            if (control == WSYNC_CONTROL_WRONG_VSYNC &&
                index == TWX_DIAG_WSYNC_VSYNC_START) {
                *observed_controls |=
                    1u << ((unsigned int)control - 1u);
                (void)printf("CONTROL_PASS: wrong VSYNC expectation rejected at sample %zu\n",
                             index);
                answer = 0;
                goto done;
            }
            (void)snprintf(observation, sizeof(observation),
                           "video flags sample %zu", index);
            (void)wsync_observation_mismatch(
                tap_output, test_number, test_name, observation,
                whole[index].video_flags, expected_flags);
            goto done;
        }
        if (whole[index].audio_channel_0 != 0u ||
            whole[index].audio_channel_1 != 0u) {
            (void)snprintf(observation, sizeof(observation),
                           "raw audio sample %zu", index);
            (void)wsync_observation_mismatch(
                tap_output, test_number, test_name, observation,
                whole[index].audio_channel_0 != 0u
                    ? whole[index].audio_channel_0
                    : whole[index].audio_channel_1,
                0u);
            goto done;
        }
        if (whole[index].color_code != split[index].color_code ||
            whole[index].video_flags != split[index].video_flags ||
            whole[index].audio_channel_0 != split[index].audio_channel_0 ||
            whole[index].audio_channel_1 != split[index].audio_channel_1 ||
            whole[index].color_code != interleaved[index].color_code ||
            whole[index].video_flags != interleaved[index].video_flags ||
            whole[index].audio_channel_0 != interleaved[index].audio_channel_0 ||
            whole[index].audio_channel_1 != interleaved[index].audio_channel_1) {
            (void)snprintf(observation, sizeof(observation),
                           "split output sample %zu", index);
            (void)wsync_observation_mismatch(
                tap_output, test_number, test_name, observation,
                split[index].color_code, whole[index].color_code);
            goto done;
        }
    }
    if (twx_machine_read_riot_ram(whole_machine, 0u, whole_ram,
                                  TWX_DIAG_RIOT_RAM_SIZE) != TWX_OK ||
        twx_machine_read_riot_ram(split_machine, 0u, split_ram,
                                  TWX_DIAG_RIOT_RAM_SIZE) != TWX_OK ||
        twx_machine_read_riot_ram(interleaved_machine, 0u, interleaved_ram,
                                  TWX_DIAG_RIOT_RAM_SIZE) != TWX_OK ||
        memcmp(whole_ram, split_ram, sizeof(whole_ram)) != 0 ||
        memcmp(whole_ram, interleaved_ram, sizeof(whole_ram)) != 0) {
        (void)fail("WSYNC split/interleaved continuation changed public guest RAM");
        goto done;
    }
    if (whole_ram[TWX_DIAG_WSYNC_BOOT_MARKER_OFFSET] != expected_marker) {
        (void)wsync_observation_mismatch(
            tap_output, test_number, test_name, "guest boot marker",
            whole_ram[TWX_DIAG_WSYNC_BOOT_MARKER_OFFSET], expected_marker);
        goto done;
    }
    if (whole_ram[TWX_DIAG_WSYNC_FIRST_TIMER_OFFSET] !=
        TWX_DIAG_WSYNC_TIMER_FIRST_VALUE) {
        (void)wsync_observation_mismatch(
            tap_output, test_number, test_name, "first timer read",
            whole_ram[TWX_DIAG_WSYNC_FIRST_TIMER_OFFSET],
            TWX_DIAG_WSYNC_TIMER_FIRST_VALUE);
        goto done;
    }
    if (whole_ram[TWX_DIAG_WSYNC_SECOND_TIMER_OFFSET] !=
        (control == WSYNC_CONTROL_FROZEN_TIMER
             ? TWX_DIAG_WSYNC_FROZEN_TIMER_BASE_VALUE
             : TWX_DIAG_WSYNC_TIMER_SECOND_VALUE)) {
        if (control == WSYNC_CONTROL_FROZEN_TIMER) {
            *observed_controls |=
                1u << ((unsigned int)control - 1u);
            (void)printf("CONTROL_PASS: frozen-timer oracle rejected at public RAM offset 0x%02X\n",
                         TWX_DIAG_WSYNC_SECOND_TIMER_OFFSET);
            answer = 0;
            goto done;
        }
        (void)wsync_observation_mismatch(
            tap_output, test_number, test_name, "post-RMW timer read",
            whole_ram[TWX_DIAG_WSYNC_SECOND_TIMER_OFFSET],
            TWX_DIAG_WSYNC_TIMER_SECOND_VALUE);
        goto done;
    }
    if (control != WSYNC_CONTROL_NONE) {
        *observed_controls |=
            1u << ((unsigned int)control - 1u);
        (void)printf("CONTROL_NOT_OBSERVED: timing control %u reached normal completion without its intended mismatch\n",
                     (unsigned int)control);
        goto done;
    }
    if (tap_output) {
        (void)printf("ok %d - %s\n", test_number, test_name);
    }
    answer = 0;

done:
    twx_machine_destroy(whole_machine);
    twx_machine_destroy(split_machine);
    twx_machine_destroy(interleaved_machine);
    return answer;
}

static int run_wsync_case(int tap_output)
{
    uint8_t base_image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t variant_image[TWX_DIAG_FIXTURE_SIZE];
    int failed = 0;

    if (read_probe_image("timed-wsync", base_image) != 0 ||
        read_probe_image("timed-wsync-variant", variant_image) != 0) {
        return 1;
    }
    if (tap_output) {
        (void)printf("1..3\n");
    }
    if (run_wsync_image(
            base_image, "P2_wsync_progress_base", 1, tap_output,
            TWX_DIAG_WSYNC_BASE_BOOT_MARKER,
            TWX_DIAG_WSYNC_SECOND_COLOR_BASE_CLOCK,
            WSYNC_CONTROL_NONE, NULL) != 0) {
        failed = 1;
    }
    if (run_wsync_image(
            variant_image, "P2_wsync_progress_variant", 2,
            tap_output, TWX_DIAG_WSYNC_VARIANT_BOOT_MARKER,
            TWX_DIAG_WSYNC_SECOND_COLOR_VARIANT_CLOCK,
            WSYNC_CONTROL_NONE, NULL) != 0) {
        failed = 1;
    }
    {
        uint8_t no_sync_image[TWX_DIAG_FIXTURE_SIZE];
        twx_av_sample *samples = (twx_av_sample *)malloc(
            (65536u + 1u) * sizeof(*samples));
        twx_machine *machine = NULL;
        twx_advance_result result;
        twx_input input = {0};
        twx_output_buffers output;
        const twx_av_sample sentinel = {0xa5u, 0xa5u, 0xa5u, 0xa5u};
        int ok = samples != NULL;

        if (ok) {
            memset(no_sync_image, 0xeau, sizeof(no_sync_image));
            no_sync_image[0] = 0x4cu; /* JMP $F000: never writes VSYNC. */
            no_sync_image[1] = 0x00u;
            no_sync_image[2] = 0xf0u;
            no_sync_image[0xffcu] = 0x00u;
            no_sync_image[0xffdu] = 0xf0u;
            machine = create_loaded_machine(no_sync_image);
            memset(samples, 0xa5, (65536u + 1u) * sizeof(*samples));
            output.samples = samples;
            output.capacity_color_clocks = 65536u;
            output.requested_channels =
                (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO);
            ok = machine != NULL &&
                 twx_machine_advance(machine, &input, 65536u, &output,
                                     &result) == TWX_OK &&
                 check_result(&result, 65536u, 65536u, 65536u,
                              TWX_STOP_BUDGET_EXHAUSTED) == 0 &&
                 result.valid_channels == output.requested_channels &&
                 result.samples_written == 65536u &&
                 result.observed_frame_boundaries == 0u &&
                 samples[0].video_flags == TWX_VIDEO_HBLANK &&
                 samples[67].video_flags == TWX_VIDEO_HBLANK &&
                 samples[68].video_flags == 0u &&
                 samples[65535].audio_channel_0 == 0u &&
                 samples[65535].audio_channel_1 == 0u &&
                 memcmp(&samples[65536], &sentinel, sizeof(sentinel)) == 0;
        }
        if (tap_output) {
            if (ok) {
                (void)puts("ok 3 - P2_sync_absent_installed_consumer");
            } else {
                (void)puts("not ok 3 - P2_sync_absent_installed_consumer");
            }
        }
        if (!ok) {
            (void)fail("installed no-sync guest did not return an exact 65536-clock audio/video prefix");
            failed = 1;
        }
        twx_machine_destroy(machine);
        free(samples);
    }
    return failed;
}

static int run_timing_controls_case(void)
{
    uint8_t base_image[TWX_DIAG_FIXTURE_SIZE];
    unsigned observed_controls = 0u;
    const unsigned expected_controls =
        (1u << (unsigned int)WSYNC_CONTROL_FROZEN_TIMER) - 1u;
    const unsigned ineffective_control_bit =
        1u << (unsigned int)(WSYNC_CONTROL_UNMUTATED - 1);

    if (run_wsync_case(0) != 0 ||
        read_probe_image("timed-wsync", base_image) != 0) {
        return 1;
    }
    if (run_wsync_image(
            base_image, "P2_timing_controls_shifted_color", 0, 0,
            TWX_DIAG_WSYNC_BASE_BOOT_MARKER,
            TWX_DIAG_WSYNC_SECOND_COLOR_BASE_CLOCK,
            WSYNC_CONTROL_SHIFTED_COLOR, &observed_controls) != 0 ||
        run_wsync_image(
            base_image, "P2_timing_controls_wrong_flags", 0, 0,
            TWX_DIAG_WSYNC_BASE_BOOT_MARKER,
            TWX_DIAG_WSYNC_SECOND_COLOR_BASE_CLOCK,
            WSYNC_CONTROL_WRONG_VBLANK, &observed_controls) != 0 ||
        run_wsync_image(
            base_image, "P2_timing_controls_wrong_vsync", 0, 0,
            TWX_DIAG_WSYNC_BASE_BOOT_MARKER,
            TWX_DIAG_WSYNC_SECOND_COLOR_BASE_CLOCK,
            WSYNC_CONTROL_WRONG_VSYNC, &observed_controls) != 0 ||
        run_wsync_image(
            base_image, "P2_timing_controls_frozen_timer", 0, 0,
            TWX_DIAG_WSYNC_BASE_BOOT_MARKER,
            TWX_DIAG_WSYNC_SECOND_COLOR_BASE_CLOCK,
            WSYNC_CONTROL_FROZEN_TIMER, &observed_controls) != 0) {
        return 1;
    }
    if (observed_controls != expected_controls) {
        return fail("timing controls did not observe all four intended mismatches");
    }
    if (run_wsync_image(
            base_image, "P2_timing_controls_unmutated", 0, 0,
            TWX_DIAG_WSYNC_BASE_BOOT_MARKER,
            TWX_DIAG_WSYNC_SECOND_COLOR_BASE_CLOCK,
            WSYNC_CONTROL_UNMUTATED, &observed_controls) == 0 ||
        observed_controls != (expected_controls | ineffective_control_bit)) {
        return fail("an ineffective timing control was not rejected at normal completion");
    }
    (void)printf("CONTROL_PASS: shifted-color wrong-vblank wrong-vsync frozen-timer all-four-observed; ineffective-control-rejected\n");
    return 0;
}

int main(int argc, char **argv)
{
    int installed_case;
    const char *case_name;

    if ((argc != 5 && argc != 6 && argc != 7) ||
        strcmp(argv[3], "--case") != 0 ||
        (strcmp(argv[4], "boot") != 0 &&
         strcmp(argv[4], "installed") != 0 &&
         strcmp(argv[4], "input") != 0 &&
         strcmp(argv[4], "directions") != 0 &&
         strcmp(argv[4], "fire") != 0 &&
         strcmp(argv[4], "input-control") != 0 &&
         strcmp(argv[4], "console") != 0 &&
         strcmp(argv[4], "console-control") != 0 &&
         strcmp(argv[4], "riot-ports") != 0 &&
         strcmp(argv[4], "timer") != 0 &&
         strcmp(argv[4], "timed") != 0 &&
         strcmp(argv[4], "audio") != 0) ||
        ((strcmp(argv[4], "input-control") == 0 ||
          strcmp(argv[4], "console-control") == 0) && argc != 6) ||
        (strcmp(argv[4], "timed") == 0 && argc == 6 &&
         strcmp(argv[5], "controls") != 0) ||
        (strcmp(argv[4], "audio") == 0 && argc != 7) ||
        (strcmp(argv[4], "input-control") != 0 &&
         strcmp(argv[4], "console-control") != 0 &&
         strcmp(argv[4], "riot-ports") != 0 &&
         strcmp(argv[4], "audio") != 0 &&
         !(strcmp(argv[4], "timed") == 0 && argc == 6) && argc != 5)) {
        return fail("usage: consumer <boot-image> <variant-image> --case boot|installed|input|directions|fire|console|riot-ports|timer|timed|audio [control or audio-image audio-variant-image]");
    }
    case_name = argv[4];
    installed_case = strcmp(case_name, "installed") == 0 ||
                     strcmp(case_name, "input") == 0 ||
                     strcmp(case_name, "directions") == 0 ||
                     strcmp(case_name, "fire") == 0 ||
                     strcmp(case_name, "input-control") == 0 ||
                     strcmp(case_name, "console") == 0 ||
                     strcmp(case_name, "console-control") == 0 ||
                     strcmp(case_name, "riot-ports") == 0 ||
                     strcmp(case_name, "timer") == 0 ||
                     strcmp(case_name, "timed") == 0 ||
                     strcmp(case_name, "audio") == 0;
    if (installed_case && !TWX_CONSUMER_PATHS_RELOCATED) {
        (void)fprintf(stderr,
                      "CONSUMER_NOT_RELOCATED: consumer source or build is inside the project tree\n");
        return fail("installed consumer did not run outside the source/build tree");
    }
    if (strcmp(case_name, "input-control") == 0) {
        return run_input_control(argv[5]);
    }
    if (strcmp(case_name, "console-control") == 0) {
        return run_console_control(argv[5]);
    }
    if (strcmp(case_name, "riot-ports") == 0) {
        if (argc == 6 && strcmp(argv[5], "wrong-ddr") != 0) {
            return fail("riot-ports optional mode must be wrong-ddr");
        }
        return run_riot_ports_case(1, argc == 6);
    }
    if (strcmp(case_name, "timer") == 0) {
        return run_timer_case(1);
    }
    if (strcmp(case_name, "timed") == 0) {
        if (argc == 6) {
            return run_timing_controls_case();
        }
        return run_wsync_case(1);
    }
    if (strcmp(case_name, "audio") == 0) {
        return run_audio_case(argv[5], argv[6]);
    }
    if (strcmp(case_name, "console") == 0) {
        int failed = 0;

        (void)printf("1..3\n");
        if (run_console_switch_assertions(1) != 0) {
            failed = 1;
        } else {
            (void)printf("ok 1 - P2_console_switches\n");
        }
        if (run_console_lifecycle_assertions(1) != 0) {
            failed = 1;
        } else {
            (void)printf("ok 2 - P2_console_vs_restart\n");
        }
        if (run_console_refusal_assertions(1) != 0) {
            failed = 1;
        } else {
            (void)printf("ok 3 - P2_console_refusal\n");
        }
        return failed;
    }
    if (strcmp(case_name, "input") == 0) {
        if (run_input_directions_case(0) != 0 ||
            run_input_fire_case(0) != 0 ||
            run_input_snapshot_case(0) != 0 ||
            run_console_switch_assertions(0) != 0 ||
            run_console_lifecycle_assertions(0) != 0) {
            return 1;
        }
        (void)printf("PASS: input_riot_raster\n");
        return 0;
    }
    if (strcmp(case_name, "directions") == 0) {
        return run_input_directions_case(1);
    }
    if (strcmp(case_name, "fire") == 0) {
        return run_input_fire_case(1);
    }
    if (run_fixture_case(argv[1],
                         "boot",
                         TWX_DIAG_BOOT_RAM_OFFSET,
                         TWX_DIAG_BOOT_MARKER,
                         TWX_DIAG_BOOT_RAW_COLOR,
                         installed_case) != 0 ||
        run_fixture_case(argv[2],
                         "boot-variant",
                         TWX_DIAG_VARIANT_RAM_OFFSET,
                         TWX_DIAG_VARIANT_MARKER,
                         TWX_DIAG_VARIANT_RAW_COLOR,
                         installed_case) != 0) {
        return 1;
    }
    if (run_input_directions_case(0) != 0 ||
        run_input_fire_case(0) != 0) {
        return 1;
    }
    if (installed_case && run_timer_case(0) != 0) {
        return 1;
    }
    if (installed_case && run_wsync_case(0) != 0) {
        return 1;
    }
    if (strcmp(case_name, "installed") == 0 &&
        (run_2k_tracer(TWX_PROFILE_NTSC_DIAGNOSTIC) != 0 ||
         run_2k_tracer(TWX_PROFILE_NTSC_COLOR) != 0 ||
         run_profile_tracer(TWX_PROFILE_NTSC_COLOR,
                            TWX_CART_UNBANKED_4K,
                            TWX_DIAG_FIXTURE_SIZE) != 0)) {
        return 1;
    }
    (void)printf("PASS: %s\n",
                 installed_case ? "relocated installed consumer"
                                : "guest boot progress");
    return 0;
}
