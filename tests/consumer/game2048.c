#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/game2048_expectations.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(TWX_CONSUMER_PATHS_RELOCATED) || \
    TWX_CONSUMER_PATHS_RELOCATED != 1
#error "the admitted-game consumer must build outside the project source/build tree"
#endif

static int report_failure(const char *reason, const char *detail)
{
    (void)fprintf(stderr, "%s: %s\n", reason, detail);
    return 1;
}

static uint8_t *read_exact_image(const char *path,
                                size_t expected_size,
                                const char *description)
{
    FILE *image_file = fopen(path, "rb");
    uint8_t *image;
    size_t read_count;
    int trailing_byte;

    if (image_file == NULL) {
        (void)report_failure("CONTENT_INPUT_FAILURE",
                             "admitted image could not be opened");
        return NULL;
    }
    image = (uint8_t *)malloc(expected_size);
    if (image == NULL) {
        (void)fclose(image_file);
        (void)report_failure("HARNESS_FAILURE",
                             "could not allocate admitted image buffer");
        return NULL;
    }
    read_count = fread(image, 1u, expected_size, image_file);
    trailing_byte = fgetc(image_file);
    if (fclose(image_file) != 0 ||
        read_count != expected_size || trailing_byte != EOF) {
        free(image);
        (void)fprintf(stderr,
                      "CONTENT_INPUT_FAILURE: %s image must be exactly %zu bytes\n",
                      description, expected_size);
        return NULL;
    }
    return image;
}

static twx_machine *create_game2048_machine(const char *image_path)
{
    uint8_t *image = read_exact_image(image_path, TWX_GAME2048_IMAGE_SIZE,
                                      "admitted game");
    twx_machine *machine = NULL;
    twx_status status;

    if (image == NULL) {
        return NULL;
    }
    status = twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine);
    if (status != TWX_OK || machine == NULL) {
        memset(image, 0, TWX_GAME2048_IMAGE_SIZE);
        free(image);
        (void)report_failure("HARNESS_FAILURE",
                             "NTSC Color machine creation failed");
        return NULL;
    }
    status = twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_2K,
                                        image, TWX_GAME2048_IMAGE_SIZE);
    memset(image, 0, TWX_GAME2048_IMAGE_SIZE);
    free(image);
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        (void)report_failure("HARNESS_FAILURE",
                             "explicit unbanked 2 KiB load failed");
        return NULL;
    }
    if (twx_machine_reset(machine) != TWX_OK) {
        twx_machine_destroy(machine);
        (void)report_failure("HARNESS_FAILURE",
                             "normal host reset failed after content load");
        return NULL;
    }
    return machine;
}

static int check_title_memory(const twx_machine *machine,
                              const uint8_t expected_cells[
                                  TWX_GAME2048_TITLE_CELL_COUNT],
                              const char *mismatch_kind)
{
    uint8_t cells[TWX_GAME2048_TITLE_CELL_COUNT];
    uint8_t state = 0xffu;
    uint8_t pointers[TWX_GAME2048_TITLE_POINTER_BYTE_COUNT];
    uint8_t scores[TWX_GAME2048_TITLE_SCORE_BYTE_COUNT];
    size_t offset;

    if (twx_machine_read_riot_ram(machine, TWX_GAME2048_TITLE_RAM_OFFSET,
                                  cells, sizeof(cells)) != TWX_OK ||
        twx_machine_read_riot_ram(machine,
                                  TWX_GAME2048_TITLE_GAME_STATE_OFFSET,
                                  &state, 1u) != TWX_OK ||
        twx_machine_read_riot_ram(machine,
                                  TWX_GAME2048_TITLE_POINTERS_OFFSET,
                                  pointers, sizeof(pointers)) != TWX_OK ||
        twx_machine_read_riot_ram(machine,
                                  TWX_GAME2048_TITLE_SCORE_OFFSET,
                                  scores, sizeof(scores)) != TWX_OK) {
        return report_failure("HARNESS_FAILURE",
                              "public RIOT RAM read failed");
    }
    for (offset = 0u; offset < sizeof(cells); offset++) {
        if (cells[offset] != expected_cells[offset]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: %s CellTable[%zu] actual=0x%02X expected=0x%02X\n",
                          mismatch_kind, offset,
                          (unsigned int)cells[offset],
                          (unsigned int)expected_cells[offset]);
            return 1;
        }
    }
    if (state != TWX_GAME2048_TITLE_GAME_STATE_VALUE) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: %s GameState actual=0x%02X expected=0x%02X\n",
                      mismatch_kind, (unsigned int)state,
                      TWX_GAME2048_TITLE_GAME_STATE_VALUE);
        return 1;
    }
    for (offset = 0u; offset < sizeof(pointers); offset++) {
        if (pointers[offset] != TWX_GAME2048_TITLE_POINTER_RAM[offset]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: %s graphics pointer byte %zu actual=0x%02X expected=0x%02X\n",
                          mismatch_kind, offset,
                          (unsigned int)pointers[offset],
                          (unsigned int)TWX_GAME2048_TITLE_POINTER_RAM[offset]);
            return 1;
        }
    }
    for (offset = 0u; offset < sizeof(scores); offset++) {
        if (scores[offset] != TWX_GAME2048_TITLE_SCORE_RAM[offset]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: %s P0ScoreBCD[%zu] actual=0x%02X expected=0x%02X\n",
                          mismatch_kind, offset,
                          (unsigned int)scores[offset],
                          (unsigned int)TWX_GAME2048_TITLE_SCORE_RAM[offset]);
            return 1;
        }
    }
    return 0;
}

static int advance_title_prefix(twx_machine *machine,
                                twx_av_sample *samples,
                                const char *mismatch_kind,
                                int announce)
{
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input = {0};
    uint8_t expected_cells[TWX_GAME2048_TITLE_CELL_COUNT];
    size_t index;
    twx_status status;

    memset(samples, 0xa5,
           (TWX_GAME2048_TITLE_PREFIX_CLOCKS + 1u) * sizeof(*samples));
    output.samples = samples;
    output.capacity_color_clocks = TWX_GAME2048_TITLE_PREFIX_CLOCKS;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
    memset(&result, 0xa5, sizeof(result));
    status = twx_machine_advance(machine, &input,
                                 TWX_GAME2048_TITLE_PREFIX_CLOCKS,
                                 &output, &result);
    if (status != TWX_OK ||
        result.requested_color_clocks != TWX_GAME2048_TITLE_PREFIX_CLOCKS ||
        result.consumed_color_clocks != TWX_GAME2048_TITLE_PREFIX_CLOCKS ||
        result.guest_color_clock_after != TWX_GAME2048_TITLE_PREFIX_CLOCKS ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        result.samples_written != TWX_GAME2048_TITLE_PREFIX_CLOCKS ||
        result.observed_frame_boundaries != 0u) {
        return report_failure("ORACLE_MISMATCH",
                              "title prefix time, stop, or output extent differs from the source-derived contract");
    }
    for (index = 0u; index < sizeof(samples[TWX_GAME2048_TITLE_PREFIX_CLOCKS]);
         index++) {
        if (((const uint8_t *)&samples[TWX_GAME2048_TITLE_PREFIX_CLOCKS])[
                index] != 0xa5u) {
            return report_failure("HARNESS_FAILURE",
                                  "bounded A/V capture wrote past its valid prefix");
        }
    }

    memcpy(expected_cells, TWX_GAME2048_TITLE_RAM, sizeof(expected_cells));
    if (mismatch_kind != NULL) {
        expected_cells[TWX_GAME2048_TITLE_MARKER_OFFSET] =
            TWX_GAME2048_TITLE_MARKER_VALUE + 1u;
    }
    if (check_title_memory(machine, expected_cells,
                           mismatch_kind == NULL ? "title RAM" : mismatch_kind)
        != 0) {
        return 1;
    }
    if (announce) {
        (void)printf(
            "GAME2048_PREFIX_PASS: %u CPU cycles/%u NTSC color clocks; title RAM, pointers, score, budget stop and captured prefix match\n",
            TWX_GAME2048_TITLE_PREFIX_CPU_CYCLES,
            TWX_GAME2048_TITLE_PREFIX_CLOCKS);
    }
    return 0;
}

static int observe_first_color_vsync_pulse(twx_machine *machine,
                                           const char *case_name)
{
    enum {
        COLOR_VSYNC_RISE_DELAY = 15,
        COLOR_VSYNC_HIGH_CLOCKS = 486,
        COLOR_VSYNC_FIRST_WSYNC_SAMPLE = 9
    };
    const size_t resumed_strobe_samples[] = {24u, 252u, 480u};
    const twx_input input = {0};
    twx_av_sample samples[COLOR_VSYNC_HIGH_CLOCKS + 1u];
    twx_output_buffers output = {
        samples, COLOR_VSYNC_HIGH_CLOCKS,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    twx_advance_result result;
    twx_status status;
    size_t index;

    status = twx_machine_advance(machine, &input, COLOR_VSYNC_RISE_DELAY,
                                 &(twx_output_buffers){NULL, 0u, 0u}, &result);
    if (status != TWX_OK ||
        result.requested_color_clocks != COLOR_VSYNC_RISE_DELAY ||
        result.consumed_color_clocks != COLOR_VSYNC_RISE_DELAY ||
        result.guest_color_clock_after !=
            TWX_GAME2048_TITLE_PREFIX_CLOCKS + COLOR_VSYNC_RISE_DELAY ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.samples_written != 0u || result.observed_frame_boundaries != 0u) {
        return report_failure("HARNESS_FAILURE",
                              "could not advance to the source-derived h=210 rise phase");
    }

    memset(samples, 0xa5, sizeof(samples));
    memset(&result, 0xa5, sizeof(result));
    status = twx_machine_advance(machine, &input, COLOR_VSYNC_HIGH_CLOCKS,
                                 &output, &result);
    if (status != TWX_OK ||
        result.requested_color_clocks != COLOR_VSYNC_HIGH_CLOCKS ||
        result.consumed_color_clocks != COLOR_VSYNC_HIGH_CLOCKS ||
        result.guest_color_clock_after !=
            TWX_GAME2048_TITLE_PREFIX_CLOCKS + COLOR_VSYNC_RISE_DELAY +
                COLOR_VSYNC_HIGH_CLOCKS ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != output.requested_channels ||
        result.samples_written != COLOR_VSYNC_HIGH_CLOCKS) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color source pulse extent differs: status=%d consumed=%llu samples=%zu\n",
                      (int)status,
                      (unsigned long long)result.consumed_color_clocks,
                      result.samples_written);
        return 1;
    }
    for (index = 0u; index < COLOR_VSYNC_HIGH_CLOCKS; index++) {
        if ((samples[index].video_flags & TWX_VIDEO_VSYNC) == 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color source VSYNC pulse was low at sample %zu, expected h=210 through h=11\n",
                          index);
            return 1;
        }
    }
    if ((samples[COLOR_VSYNC_FIRST_WSYNC_SAMPLE].video_flags &
         TWX_VIDEO_VSYNC) == 0u ||
        (samples[resumed_strobe_samples[0]].video_flags & TWX_VIDEO_VSYNC) ==
            0u ||
        (samples[resumed_strobe_samples[1]].video_flags & TWX_VIDEO_VSYNC) ==
            0u ||
        (samples[resumed_strobe_samples[2]].video_flags & TWX_VIDEO_VSYNC) ==
            0u ||
        (samples[COLOR_VSYNC_HIGH_CLOCKS - 1u].video_flags &
         TWX_VIDEO_VSYNC) == 0u) {
        return report_failure("ORACLE_MISMATCH",
                              "Color source pulse missed the h=219 WSYNC, resumed h=6, or final h=11 sample phase");
    }
    if (result.observed_frame_boundaries != 1u) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color source VSYNC pulse observed %llu falling-edge boundaries, expected one\n",
                      (unsigned long long)result.observed_frame_boundaries);
        return 1;
    }
    for (index = 0u; index < sizeof(samples[COLOR_VSYNC_HIGH_CLOCKS]); index++) {
        if (((const uint8_t *)&samples[COLOR_VSYNC_HIGH_CLOCKS])[index] !=
            0xa5u) {
        return report_failure("HARNESS_FAILURE",
                              "source VSYNC capture wrote beyond its 486-clock prefix");
        }
    }
    (void)printf(
        "GAME2048_VSYNC_PASS: %s observed source pulse h=210 to h=12 in 486 clocks with one falling boundary\n",
        case_name);
    return 0;
}

static int run_game2048_prefix(const char *image_path,
                               const char *mismatch_kind)
{
    twx_machine *machine = create_game2048_machine(image_path);
    twx_av_sample *samples;
    int result;

    if (machine == NULL) {
        return 1;
    }
    samples = (twx_av_sample *)malloc(
        (TWX_GAME2048_TITLE_PREFIX_CLOCKS + 1u) * sizeof(*samples));
    if (samples == NULL) {
        twx_machine_destroy(machine);
        return report_failure("HARNESS_FAILURE",
                              "could not allocate bounded A/V capture");
    }
    result = advance_title_prefix(machine, samples, mismatch_kind, 1);
    if (result == 0) {
        result = observe_first_color_vsync_pulse(machine, "normal reset");
    }
    if (result == 0 && twx_machine_reset(machine) != TWX_OK) {
        result = report_failure("HARNESS_FAILURE",
                                "Color machine reset after source pulse failed");
    }
    if (result == 0) {
        result = advance_title_prefix(machine, samples, NULL, 0);
    }
    if (result == 0) {
        result = observe_first_color_vsync_pulse(machine, "native reset");
    }
    free(samples);
    twx_machine_destroy(machine);
    return result;
}

static int advance_one_clock(twx_machine *machine,
                             const twx_input *input,
                             twx_av_sample *sample,
                             uint64_t expected_guest_after)
{
    twx_output_buffers output = {sample, 1u,
                                 TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_advance_result result;
    twx_status status = twx_machine_advance(machine, input, 1u,
                                             &output, &result);

    if (status != TWX_OK || result.requested_color_clocks != 1u ||
        result.consumed_color_clocks != 1u ||
        result.guest_color_clock_after != expected_guest_after ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        result.samples_written != 1u ||
        result.observed_frame_boundaries != 0u) {
        return report_failure("ORACLE_MISMATCH",
                              "one-clock continuation lost exact progress or output extent");
    }
    return 0;
}

static int run_split_interleaved_prefix(const char *image_path)
{
    twx_machine *baseline = create_game2048_machine(image_path);
    twx_machine *left = create_game2048_machine(image_path);
    twx_machine *right = create_game2048_machine(image_path);
    const size_t sample_count = TWX_GAME2048_TITLE_PREFIX_CLOCKS;
    const size_t allocation_count = sample_count + 1u;
    twx_av_sample *baseline_samples = NULL;
    twx_av_sample *left_samples = NULL;
    twx_av_sample *right_samples = NULL;
    uint8_t expected_cells[TWX_GAME2048_TITLE_CELL_COUNT];
    size_t clock;
    int answer = 1;

    if (baseline == NULL || left == NULL || right == NULL) {
        goto done;
    }
    baseline_samples = (twx_av_sample *)malloc(
        allocation_count * sizeof(*baseline_samples));
    left_samples = (twx_av_sample *)malloc(
        allocation_count * sizeof(*left_samples));
    right_samples = (twx_av_sample *)malloc(
        allocation_count * sizeof(*right_samples));
    if (baseline_samples == NULL || left_samples == NULL ||
        right_samples == NULL) {
        (void)report_failure("HARNESS_FAILURE",
                             "could not allocate split-prefix captures");
        goto done;
    }
    if (advance_title_prefix(baseline, baseline_samples, NULL, 0) != 0) {
        goto done;
    }
    memset(left_samples, 0xa5, allocation_count * sizeof(*left_samples));
    memset(right_samples, 0xa5, allocation_count * sizeof(*right_samples));
    for (clock = 0u; clock < sample_count; clock++) {
        twx_input left_input = {0};
        twx_input right_input = {0};

        left_input.joystick_up = (clock & 1u) != 0u;
        left_input.joystick_fire = (clock & 2u) != 0u;
        right_input.joystick_right = (clock & 1u) == 0u;
        right_input.console_select = (clock & 4u) != 0u;
        if (advance_one_clock(left, &left_input, &left_samples[clock],
                              (uint64_t)clock + 1u) != 0 ||
            advance_one_clock(right, &right_input, &right_samples[clock],
                              (uint64_t)clock + 1u) != 0) {
            goto done;
        }
        if (memcmp(&left_samples[clock], &baseline_samples[clock],
                   sizeof(left_samples[clock])) != 0 ||
            memcmp(&right_samples[clock], &baseline_samples[clock],
                   sizeof(right_samples[clock])) != 0) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: split/interleaved raw A/V differs at color clock %zu\n",
                          clock);
            goto done;
        }
    }
    for (clock = 0u; clock < sizeof(left_samples[sample_count]); clock++) {
        if (((const uint8_t *)&left_samples[sample_count])[clock] != 0xa5u ||
            ((const uint8_t *)&right_samples[sample_count])[clock] != 0xa5u) {
            (void)report_failure("HARNESS_FAILURE",
                                 "split capture wrote beyond its valid prefix");
            goto done;
        }
    }
    memcpy(expected_cells, TWX_GAME2048_TITLE_RAM, sizeof(expected_cells));
    if (check_title_memory(left, expected_cells, "split title RAM") != 0 ||
        check_title_memory(right, expected_cells,
                           "interleaved title RAM") != 0) {
        goto done;
    }
    (void)printf(
        "GAME2048_SPLIT_PASS: two interleaved instances match the continuous prefix across 5,439 one-clock calls\n");
    answer = 0;

done:
    free(right_samples);
    free(left_samples);
    free(baseline_samples);
    twx_machine_destroy(right);
    twx_machine_destroy(left);
    twx_machine_destroy(baseline);
    return answer;
}

static int load_image_file(twx_machine *machine,
                           twx_cartridge_id board,
                           const char *path,
                           size_t size,
                           const char *description)
{
    uint8_t *image = read_exact_image(path, size, description);
    twx_status status;

    if (image == NULL) {
        return 1;
    }
    status = twx_machine_load_cartridge(machine, board, image, size);
    memset(image, 0, size);
    free(image);
    if (status != TWX_OK) {
        return report_failure("HARNESS_FAILURE",
                              "explicit replacement cartridge load failed");
    }
    return 0;
}

static int reset_and_observe_title(twx_machine *machine,
                                   const char *case_name)
{
    twx_av_sample *samples;
    int result;

    if (twx_machine_reset(machine) != TWX_OK) {
        return report_failure("HARNESS_FAILURE",
                              "normal reset after replacement failed");
    }
    samples = (twx_av_sample *)malloc(
        (TWX_GAME2048_TITLE_PREFIX_CLOCKS + 1u) * sizeof(*samples));
    if (samples == NULL) {
        return report_failure("HARNESS_FAILURE",
                              "could not allocate replacement capture");
    }
    result = advance_title_prefix(machine, samples, NULL, 0);
    if (result == 0) {
        result = observe_first_color_vsync_pulse(machine, case_name);
    }
    free(samples);
    if (result == 0) {
        (void)printf("GAME2048_REPLACEMENT_PASS: %s\n", case_name);
    }
    return result;
}

static twx_machine *create_color_machine(void)
{
    twx_machine *machine = NULL;

    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK ||
        machine == NULL) {
        (void)report_failure("HARNESS_FAILURE",
                             "NTSC Color machine creation failed");
        return NULL;
    }
    return machine;
}

static int run_replacement_directions(const char *game_path,
                                      const char *diagnostic_path)
{
    twx_machine *two_k_machine = create_game2048_machine(game_path);
    twx_machine *four_k_machine = NULL;
    int answer = 1;

    if (two_k_machine == NULL ||
        load_image_file(two_k_machine, TWX_CART_UNBANKED_4K,
                        diagnostic_path, 4096u, "diagnostic 4 KiB") != 0 ||
        load_image_file(two_k_machine, TWX_CART_UNBANKED_2K,
                        game_path, TWX_GAME2048_IMAGE_SIZE,
                        "admitted game") != 0 ||
        load_image_file(two_k_machine, TWX_CART_UNBANKED_2K,
                        game_path, TWX_GAME2048_IMAGE_SIZE,
                        "same-board admitted game") != 0 ||
        reset_and_observe_title(two_k_machine, "2 KiB to 4 KiB to 2 KiB") != 0) {
        goto done;
    }

    four_k_machine = create_color_machine();
    if (four_k_machine == NULL ||
        load_image_file(four_k_machine, TWX_CART_UNBANKED_4K,
                        diagnostic_path, 4096u, "diagnostic 4 KiB") != 0 ||
        load_image_file(four_k_machine, TWX_CART_UNBANKED_2K,
                        game_path, TWX_GAME2048_IMAGE_SIZE,
                        "admitted game") != 0 ||
        load_image_file(four_k_machine, TWX_CART_UNBANKED_2K,
                        game_path, TWX_GAME2048_IMAGE_SIZE,
                        "same-board admitted game") != 0 ||
        reset_and_observe_title(four_k_machine, "4 KiB to 2 KiB") != 0) {
        goto done;
    }
    answer = 0;

done:
    twx_machine_destroy(four_k_machine);
    twx_machine_destroy(two_k_machine);
    return answer;
}

enum { TWX_REFUSAL_MAX_BUDGET = 128 };

static int same_advance_result(const twx_advance_result *left,
                              const twx_advance_result *right)
{
    return left->requested_color_clocks == right->requested_color_clocks &&
           left->consumed_color_clocks == right->consumed_color_clocks &&
           left->guest_color_clock_after == right->guest_color_clock_after &&
           left->stop_reason == right->stop_reason &&
           left->valid_channels == right->valid_channels &&
           left->samples_written == right->samples_written &&
           left->observed_frame_boundaries == right->observed_frame_boundaries;
}

static int advance_refusal_pair(twx_machine *subject,
                                twx_machine *control,
                                uint64_t budget,
                                uint64_t guest_after,
                                const char *case_name)
{
    twx_av_sample subject_samples[TWX_REFUSAL_MAX_BUDGET + 1u];
    twx_av_sample control_samples[TWX_REFUSAL_MAX_BUDGET + 1u];
    twx_output_buffers subject_output = {
        subject_samples, (size_t)budget,
        TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
    };
    twx_output_buffers control_output = {
        control_samples, (size_t)budget,
        TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
    };
    twx_advance_result subject_result;
    twx_advance_result control_result;
    uint8_t subject_ram[128];
    uint8_t control_ram[128];
    twx_input input = {0};

    if (budget == 0u || budget > TWX_REFUSAL_MAX_BUDGET) {
        return report_failure("HARNESS_FAILURE",
                              "paired continuation budget is outside its local buffer");
    }
    memset(subject_samples, 0xa5, sizeof(subject_samples));
    memset(control_samples, 0xa5, sizeof(control_samples));
    if (twx_machine_advance(subject, &input, budget, &subject_output,
                            &subject_result) != TWX_OK ||
        twx_machine_advance(control, &input, budget, &control_output,
                            &control_result) != TWX_OK ||
        subject_result.requested_color_clocks != budget ||
        control_result.requested_color_clocks != budget ||
        subject_result.consumed_color_clocks != budget ||
        control_result.consumed_color_clocks != budget ||
        subject_result.guest_color_clock_after != guest_after ||
        control_result.guest_color_clock_after != guest_after ||
        subject_result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        control_result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        subject_result.valid_channels !=
            (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        control_result.valid_channels !=
            (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        subject_result.samples_written != (size_t)budget ||
        control_result.samples_written != (size_t)budget ||
        subject_result.observed_frame_boundaries != 0u ||
        control_result.observed_frame_boundaries != 0u ||
        !same_advance_result(&subject_result, &control_result) ||
        memcmp(subject_samples, control_samples,
               (size_t)budget * sizeof(subject_samples[0])) != 0 ||
        memcmp(&subject_samples[budget], &control_samples[budget],
               sizeof(subject_samples[budget])) != 0 ||
        memcmp(&subject_samples[budget], &(twx_av_sample){
                   (uint8_t)0xa5u, (uint8_t)0xa5u,
                   (uint8_t)0xa5u, (uint8_t)0xa5u
               }, sizeof(subject_samples[budget])) != 0 ||
        memcmp(&control_samples[budget], &(twx_av_sample){
                   (uint8_t)0xa5u, (uint8_t)0xa5u,
                   (uint8_t)0xa5u, (uint8_t)0xa5u
               }, sizeof(control_samples[budget])) != 0 ||
        twx_machine_read_riot_ram(subject, 0u, subject_ram,
                                  sizeof(subject_ram)) != TWX_OK ||
        twx_machine_read_riot_ram(control, 0u, control_ram,
                                  sizeof(control_ram)) != TWX_OK ||
        memcmp(subject_ram, control_ram, sizeof(subject_ram)) != 0) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: paired public continuation after %s refusal differs\n",
                      case_name);
        return 1;
    }
    return 0;
}

static int run_refusal_continuations(const char *image_path)
{
    twx_machine *subject = create_game2048_machine(image_path);
    twx_machine *control = create_game2048_machine(image_path);
    uint8_t invalid_image[TWX_GAME2048_IMAGE_SIZE + 2u];
    uint8_t invalid_image_before[sizeof(invalid_image)];
    twx_profile_info profile_descriptor;
    twx_profile_info profile_descriptor_before;
    twx_machine *output_handle;
    twx_av_sample refused_samples[3];
    twx_av_sample refused_samples_before[sizeof(refused_samples) /
                                         sizeof(refused_samples[0])];
    twx_output_buffers refused_output;
    twx_advance_result refused_result;
    twx_advance_result refused_result_before;
    twx_input input = {0};
    twx_status status;
    int answer = 1;

    if (subject == NULL || control == NULL) {
        goto done;
    }
    if (advance_refusal_pair(subject, control, 97u, 97u,
                             "initial control") != 0) {
        goto done;
    }

    memset(invalid_image, 0xa5, sizeof(invalid_image));
    invalid_image[sizeof(invalid_image) - 1u] = 0x5au;
    memcpy(invalid_image_before, invalid_image, sizeof(invalid_image));
    status = twx_machine_load_cartridge(subject, TWX_CART_UNBANKED_2K,
                                        invalid_image,
                                        sizeof(invalid_image) - 1u);
    if (status != TWX_INVALID_IMAGE_SIZE ||
        memcmp(invalid_image, invalid_image_before,
               sizeof(invalid_image)) != 0 ||
        advance_refusal_pair(subject, control, 101u, 198u,
                             "invalid-image") != 0) {
        (void)report_failure("REFUSAL_FAILURE",
                             "invalid image did not preserve input canary and paired continuation");
        goto done;
    }

    memset(&profile_descriptor, 0xa5, sizeof(profile_descriptor));
    memcpy(&profile_descriptor_before, &profile_descriptor,
           sizeof(profile_descriptor));
    output_handle = subject;
    if (twx_profile_get((twx_profile_id)3, &profile_descriptor) !=
            TWX_UNSUPPORTED_PROFILE ||
        memcmp(&profile_descriptor, &profile_descriptor_before,
               sizeof(profile_descriptor)) != 0 ||
        twx_machine_create((twx_profile_id)3, &output_handle) !=
            TWX_UNSUPPORTED_PROFILE ||
        output_handle != subject ||
        advance_refusal_pair(subject, control, 79u, 277u,
                             "invalid-profile") != 0) {
        (void)report_failure("REFUSAL_FAILURE",
                             "invalid profile did not preserve public outputs and paired continuation");
        goto done;
    }

    memset(refused_samples, 0xa5, sizeof(refused_samples));
    memcpy(refused_samples_before, refused_samples, sizeof(refused_samples));
    refused_output.samples = refused_samples;
    refused_output.capacity_color_clocks = 1u;
    refused_output.requested_channels = TWX_CAPTURE_VIDEO;
    memset(&refused_result, 0xa5, sizeof(refused_result));
    memcpy(&refused_result_before, &refused_result,
           sizeof(refused_result));
    status = twx_machine_advance(subject, &input, 2u,
                                 &refused_output, &refused_result);
    if (status != TWX_OUTPUT_TOO_SMALL ||
        memcmp(refused_samples, refused_samples_before,
               sizeof(refused_samples)) != 0 ||
        memcmp(&refused_result, &refused_result_before,
               sizeof(refused_result)) != 0 ||
        advance_refusal_pair(subject, control, 1u, 278u,
                             "short-output") != 0) {
        (void)report_failure("REFUSAL_FAILURE",
                             "short output did not preserve caller canaries and paired continuation");
        goto done;
    }
    (void)printf(
        "GAME2048_REFUSAL_PASS: invalid image, profile and output requests preserved public state and caller canaries\n");
    answer = 0;

done:
    twx_machine_destroy(control);
    twx_machine_destroy(subject);
    return answer;
}

static int run_lifecycle_suite(const char *game_path,
                               const char *diagnostic_path)
{
    if (run_split_interleaved_prefix(game_path) != 0 ||
        run_replacement_directions(game_path, diagnostic_path) != 0 ||
        run_refusal_continuations(game_path) != 0) {
        return 1;
    }
    return 0;
}

static int run_no_progress_control(const char *image_path)
{
    twx_machine *machine = create_game2048_machine(image_path);
    twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    uint8_t marker = 0xffu;
    twx_status status;

    if (machine == NULL) {
        return 1;
    }
    status = twx_machine_advance(machine, &input, 3u, &output, &result);
    if (status != TWX_OK || result.requested_color_clocks != 3u ||
        result.consumed_color_clocks != 3u ||
        result.guest_color_clock_after != 3u ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != 0u || result.samples_written != 0u ||
        twx_machine_read_riot_ram(machine, TWX_GAME2048_TITLE_MARKER_OFFSET,
                                  &marker, 1u) != TWX_OK) {
        twx_machine_destroy(machine);
        return report_failure("HARNESS_FAILURE",
                              "short no-progress setup did not consume one CPU instruction boundary");
    }
    twx_machine_destroy(machine);
    if (marker == TWX_GAME2048_TITLE_MARKER_VALUE) {
        return report_failure("CONTROL_ACCEPTED",
                              "title marker appeared before its source-derived initialization boundary");
    }
    return report_failure("NO_PROGRESS",
                          "source-derived title marker is absent after the deliberate short budget");
}

static int run_missing_output_control(const char *image_path)
{
    twx_machine *machine = create_game2048_machine(image_path);
    twx_input input = {0};
    twx_av_sample output_canary;
    twx_av_sample output_canary_before;
    twx_output_buffers output = {
        &output_canary, 0u, TWX_CAPTURE_VIDEO
    };
    twx_advance_result result;
    twx_advance_result sentinel;
    uint8_t marker = 0xffu;
    twx_status status;

    if (machine == NULL) {
        return 1;
    }
    memset(&output_canary, 0xa5, sizeof(output_canary));
    memcpy(&output_canary_before, &output_canary, sizeof(output_canary));
    memset(&result, 0xa5, sizeof(result));
    memcpy(&sentinel, &result, sizeof(sentinel));
    status = twx_machine_advance(machine, &input,
                                 TWX_GAME2048_TITLE_PREFIX_CLOCKS,
                                 &output, &result);
    if (status != TWX_OUTPUT_TOO_SMALL ||
        memcmp(&result, &sentinel, sizeof(result)) != 0 ||
        memcmp(&output_canary, &output_canary_before,
               sizeof(output_canary)) != 0 ||
        twx_machine_read_riot_ram(machine, TWX_GAME2048_TITLE_MARKER_OFFSET,
                                  &marker, 1u) != TWX_OK) {
        twx_machine_destroy(machine);
        return report_failure("HARNESS_FAILURE",
                              "missing-output refusal changed result or could not be observed");
    }
    twx_machine_destroy(machine);
    if (marker != 0u) {
        return report_failure("HARNESS_FAILURE",
                              "missing-output refusal changed guest RAM");
    }
    return report_failure("MISSING_OUTPUT",
                          "acceptance requires a full caller-owned A/V capture span");
}

static int run_control(const char *image_path, const char *control)
{
    if (strcmp(control, "wrong-marker") == 0) {
        return run_game2048_prefix(image_path, "wrong-marker");
    }
    if (strcmp(control, "no-progress") == 0) {
        return run_no_progress_control(image_path);
    }
    if (strcmp(control, "missing-output") == 0) {
        return run_missing_output_control(image_path);
    }
    if (strcmp(control, "harness-failure") == 0) {
        (void)report_failure("HARNESS_FAILURE",
                             "deliberate harness-failure control");
        return 2;
    }
    return report_failure("HARNESS_FAILURE", "unknown game 2048 control");
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        return run_game2048_prefix(argv[1], NULL);
    }
    if (argc == 3) {
        if (run_game2048_prefix(argv[1], NULL) != 0) {
            return 1;
        }
        return run_lifecycle_suite(argv[1], argv[2]);
    }
    if (argc == 4 && strcmp(argv[2], "--control") == 0) {
        return run_control(argv[1], argv[3]);
    }
    (void)fprintf(stderr,
                  "HARNESS_FAILURE: usage: twx_game2048_consumer IMAGE [--control NAME]\n");
    return 2;
}
