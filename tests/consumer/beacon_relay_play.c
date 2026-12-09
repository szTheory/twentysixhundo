#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/beacon_relay/route_model.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define CAPTURE_CHANNELS (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
#define FRAME_CROP_SAMPLES ((uint64_t)TWX_BEACON_CROP_WIDTH * \
                            TWX_BEACON_CROP_HEIGHT)

typedef struct beacon_runner {
    twx_machine *machine;
    twx_beacon_state model;
    twx_input frame_input;
    uint8_t board_id;
    uint64_t now;
    uint64_t reported_boundaries;
    uint64_t raw_falls;
    uint64_t last_fall_clock;
    unsigned high_sync_lines;
    int previous_sync;
    int raw_frame;
    unsigned raw_row;
    uint64_t frame_crop_samples;
    uint64_t frame_audio_samples;
    uint64_t frame_raster_mismatches;
    uint64_t frame_audio_mismatches;
    int frame_coverage_checked;
    uint64_t complete_crop_frames;
    uint64_t total_crop_samples;
    uint64_t total_pcm_samples;
    uint64_t active_pcm_windows;
    uint64_t quiet_pcm_windows;
    unsigned route_frames;
    unsigned route_checkpoints;
    unsigned first_x;
    unsigned first_y;
    uint64_t first_audio_sample;
    uint8_t first_actual;
    uint8_t first_expected;
    uint8_t first_flags;
    uint8_t first_audio_actual[2];
    uint8_t first_audio_expected[2];
    uint8_t last_event;
    int failed;
} beacon_runner;

static twx_av_sample capture_samples[TWX_BEACON_CHUNK_CC];

static int fail(beacon_runner *runner, const char *message)
{
    if (runner != NULL) {
        runner->failed = 1;
        (void)fprintf(stderr, "BEACON_NATIVE_ROUTE_FAIL: board=%s %s\n",
                      twx_beacon_boards[runner->board_id].name, message);
    } else {
        (void)fprintf(stderr, "BEACON_NATIVE_ROUTE_FAIL: %s\n", message);
    }
    return 1;
}



static int read_image(const char *path, uint8_t *image, size_t extent)
{
    FILE *stream = fopen(path, "rb");
    size_t offset = 0u;
    int ok = 1;
    int extra;

    if (stream == NULL) {
        return 0;
    }
    while (offset < extent) {
        const size_t count = fread(image + offset, 1u, extent - offset, stream);
        if (count == 0u) {
            ok = 0;
            break;
        }
        offset += count;
    }
    if (ok) {
        extra = fgetc(stream);
        if (extra != EOF || ferror(stream) != 0) {
            ok = 0;
        }
    }
    if (fclose(stream) != 0) {
        ok = 0;
    }
    return ok;
}

static twx_input input_from(uint8_t buttons, int reset)
{
    twx_input input = {false, false, false, false, false, false, false};
    input.joystick_left = (buttons & TWX_BEACON_INPUT_LEFT) != 0u;
    input.joystick_right = (buttons & TWX_BEACON_INPUT_RIGHT) != 0u;
    input.joystick_fire = (buttons & TWX_BEACON_INPUT_FIRE) != 0u;
    input.console_reset = reset != 0;
    return input;
}

static uint8_t model_buttons(const twx_input *input)
{
    uint8_t buttons = 0u;
    if (input->joystick_left) {
        buttons |= TWX_BEACON_INPUT_LEFT;
    }
    if (input->joystick_right) {
        buttons |= TWX_BEACON_INPUT_RIGHT;
    }
    if (input->joystick_fire) {
        buttons |= TWX_BEACON_INPUT_FIRE;
    }
    return buttons;
}

static int check_guest_state(beacon_runner *runner)
{
    static const uint8_t check_order[TWX_BEACON_CELL_COUNT] = {
        TWX_BEACON_CELL_MARKER,
        TWX_BEACON_CELL_MODE,
        TWX_BEACON_CELL_CURSOR,
        TWX_BEACON_CELL_COLLECTED,
        TWX_BEACON_CELL_TARGET,
        TWX_BEACON_CELL_CUE,
        TWX_BEACON_CELL_PREV,
    };
    uint8_t ram[TWX_BEACON_CELL_COUNT];
    uint8_t index;

    if (twx_machine_read_riot_ram(runner->machine, 0u, ram, sizeof(ram)) !=
        TWX_OK) {
        return fail(runner, "HARNESS_FAILURE: public RIOT RAM read was refused");
    }
    for (index = 0u; index < TWX_BEACON_CELL_COUNT; ++index) {
        const uint8_t cell = check_order[index];
        const uint8_t expected = twx_beacon_ram_cell(&runner->model, cell);
        if (ram[cell] != expected) {
            const char *kind = cell == TWX_BEACON_CELL_MARKER
                ? "BANK_MISMATCH"
                : (cell == TWX_BEACON_CELL_TARGET ? "TARGET_MISMATCH"
                                                   : "STATE_MISMATCH");
            runner->failed = 1;
            (void)fprintf(stderr,
                          "%s: board=%s frame=%d cell=%u expected=0x%02x actual=0x%02x\n",
                          kind, twx_beacon_boards[runner->board_id].name,
                          runner->raw_frame, (unsigned)cell,
                          (unsigned)expected, (unsigned)ram[cell]);
            return 1;
        }
    }
    return 0;
}



static int check_complete_crop(beacon_runner *runner)
{
    const uint64_t expected_crop = FRAME_CROP_SAMPLES;
    if (runner->frame_crop_samples != expected_crop ||
        runner->frame_audio_samples != TWX_BEACON_AUDIO_WINDOW_CC) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "MISSING_OUTPUT: board=%s frame=%d crop=%" PRIu64 "/%" PRIu64
                      " pcm=%" PRIu64 "/%u\n",
                      twx_beacon_boards[runner->board_id].name,
                      runner->raw_frame, runner->frame_crop_samples,
                      expected_crop, runner->frame_audio_samples,
                      (unsigned)TWX_BEACON_AUDIO_WINDOW_CC);
        return 1;
    }
    if (runner->frame_raster_mismatches != 0u) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "RASTER_MISMATCH: board=%s frame=%d x=%u y=%u actual=0x%02x flags=0x%02x expected=0x%02x total=%" PRIu64 "\n",
                      twx_beacon_boards[runner->board_id].name,
                      runner->raw_frame, runner->first_x, runner->first_y,
                      (unsigned)runner->first_actual,
                      (unsigned)runner->first_flags,
                      (unsigned)runner->first_expected,
                      runner->frame_raster_mismatches);
        return 1;
    }
    if (runner->frame_audio_mismatches != 0u) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "AUDIO_MISMATCH: board=%s frame=%d sample=%" PRIu64
                      " actual=%u/%u expected=%u/%u mismatches=%" PRIu64 "\n",
                      twx_beacon_boards[runner->board_id].name,
                      runner->raw_frame, runner->first_audio_sample,
                      (unsigned)runner->first_audio_actual[0],
                      (unsigned)runner->first_audio_actual[1],
                      (unsigned)runner->first_audio_expected[0],
                      (unsigned)runner->first_audio_expected[1],
                      runner->frame_audio_mismatches);
        return 1;
    }
    runner->frame_coverage_checked = 1;
    ++runner->complete_crop_frames;
    runner->total_crop_samples += runner->frame_crop_samples;
    runner->total_pcm_samples += runner->frame_audio_samples;
    return 0;
}

static int begin_guest_frame(beacon_runner *runner, uint64_t clock)
{
    const int completed_frame = runner->raw_frame;
    if (runner->raw_frame >= 0 &&
        clock - runner->last_fall_clock != TWX_BEACON_FRAME_CC) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "FRAME_MISMATCH: board=%s frame=%d expected_span=%u actual_span=%" PRIu64 "\n",
                      twx_beacon_boards[runner->board_id].name,
                      runner->raw_frame + 1,
                      (unsigned)TWX_BEACON_FRAME_CC,
                      clock - runner->last_fall_clock);
        return 1;
    }
    {
        const twx_beacon_input model_input = {
            model_buttons(&runner->frame_input),
            (uint8_t)(runner->frame_input.console_reset ? 1u : 0u)};
        runner->last_event = twx_beacon_step(&runner->model, model_input);
    }
    if (check_guest_state(runner) != 0) {
        return 1;
    }
    if (completed_frame >= 0 && !runner->frame_coverage_checked &&
        check_complete_crop(runner) != 0) {
        return 1;
    }
    ++runner->raw_falls;
    runner->last_fall_clock = clock;
    ++runner->raw_frame;
    runner->raw_row = 0u;
    runner->frame_crop_samples = 0u;
    runner->frame_audio_samples = 0u;
    runner->frame_raster_mismatches = 0u;
    runner->frame_audio_mismatches = 0u;
    runner->frame_coverage_checked = 0;
    return 0;
}

static int check_sample(beacon_runner *runner, uint64_t clock,
                        const twx_av_sample *sample)
{
    const unsigned h = (unsigned)(clock % TWX_BEACON_CLOCKS_PER_LINE);
    const int sync = (sample->video_flags & TWX_VIDEO_VSYNC) != 0u;

    if (runner->raw_frame >= 0 && h == 0u) {
        ++runner->raw_row;
    }
    if (h == 0u && sync) {
        ++runner->high_sync_lines;
    }
    if (runner->previous_sync != 0 && !sync) {
        if (runner->high_sync_lines >= 3u) {
            if (begin_guest_frame(runner, clock) != 0) {
                return 1;
            }
        }
        runner->high_sync_lines = 0u;
    }
    if (!sync) {
        runner->high_sync_lines = 0u;
    }
    runner->previous_sync = sync;
    if (sample->color_code > 0x7fu || sample->audio_channel_0 > 15u ||
        sample->audio_channel_1 > 15u) {
        return fail(runner, "HARNESS_FAILURE: public sample value exceeds its declared range");
    }
    if (runner->raw_frame < 0) {
        return 0;
    }
    if (runner->raw_row >= TWX_BEACON_CROP_ROW_FIRST &&
        runner->raw_row <= TWX_BEACON_CROP_ROW_LAST &&
        h >= TWX_BEACON_CROP_CLOCK_FIRST &&
        h <= TWX_BEACON_CROP_CLOCK_LAST) {
        const unsigned x = h - TWX_BEACON_CROP_CLOCK_FIRST;
        const unsigned y = runner->raw_row - TWX_BEACON_CROP_ROW_FIRST;
        const uint8_t expected = twx_beacon_color_at(&runner->model,
                                                      (int)x, (int)y);
        /* Crop x 0-7 are line clocks 68-75. A documented early HMOVE extends
         * HBLANK to 76 on a combed line, so those eight clocks may be flagged;
         * the frozen route model still requires black there. Only the flag
         * allowance changes, matching the 21-01 core lane rule. */
        const uint8_t video_flags = sample->video_flags;
        const uint8_t allowed_flags =
            x < 8u ? (uint8_t)TWX_VIDEO_HBLANK : 0u;
        if ((uint8_t)(video_flags & ~allowed_flags) != 0u ||
            sample->color_code != expected) {
            if (runner->frame_raster_mismatches == 0u) {
                runner->first_x = x;
                runner->first_y = y;
                runner->first_actual = sample->color_code;
                runner->first_expected = expected;
                runner->first_flags = sample->video_flags;
            }
            ++runner->frame_raster_mismatches;
        }
        ++runner->frame_crop_samples;
    }
    if (runner->raw_row >=
            TWX_BEACON_CROP_ROW_FIRST + TWX_BEACON_AUDIO_WINDOW_ROW &&
        runner->frame_audio_samples < TWX_BEACON_AUDIO_WINDOW_CC &&
        (runner->raw_row >
             TWX_BEACON_CROP_ROW_FIRST + TWX_BEACON_AUDIO_WINDOW_ROW ||
         h >= TWX_BEACON_CROP_CLOCK_FIRST)) {
        const uint8_t expected0 =
            twx_beacon_audio_at(&runner->model, clock, 0u);
        const uint8_t expected1 =
            twx_beacon_audio_at(&runner->model, clock, 1u);
        if (sample->audio_channel_0 != expected0 ||
            sample->audio_channel_1 != expected1) {
            if (runner->frame_audio_mismatches == 0u) {
                runner->first_audio_sample = runner->frame_audio_samples;
                runner->first_audio_actual[0] = sample->audio_channel_0;
                runner->first_audio_actual[1] = sample->audio_channel_1;
                runner->first_audio_expected[0] = expected0;
                runner->first_audio_expected[1] = expected1;
            }
            ++runner->frame_audio_mismatches;
        }
        ++runner->frame_audio_samples;
        if (runner->frame_audio_samples == TWX_BEACON_AUDIO_WINDOW_CC) {
            if (runner->model.cue_frames != 0u) {
                ++runner->active_pcm_windows;
            } else {
                ++runner->quiet_pcm_windows;
            }
        }
    }
    return 0;
}

static int advance_capture(beacon_runner *runner, const twx_input *input,
                           uint64_t clocks)
{
    const uint64_t global_cap = TWX_BEACON_BOOT_BUDGET_CC +
        (uint64_t)(TWX_BEACON_MAX_ROUTE_FRAMES + 1u) * TWX_BEACON_FRAME_CC;
    uint64_t remaining = clocks;

    while (remaining != 0u) {
        const uint32_t chunk = remaining < TWX_BEACON_CHUNK_CC
            ? (uint32_t)remaining : (uint32_t)TWX_BEACON_CHUNK_CC;
        twx_output_buffers output = {capture_samples,
                                     TWX_BEACON_CHUNK_CC,
                                     CAPTURE_CHANNELS};
        twx_advance_result result;
        const uint64_t before = runner->now;
        const uint64_t falls_before = runner->raw_falls;
        size_t index;

        if (chunk == 0u || chunk > TWX_BEACON_CHUNK_CC ||
            before > global_cap || chunk > global_cap - before) {
            return fail(runner, "NO_PROGRESS: global guest-clock cap exceeded");
        }
        memset(capture_samples, 0xA5, sizeof(capture_samples));
        memset(&result, 0, sizeof(result));
        if (twx_machine_advance(runner->machine, input, chunk, &output,
                                &result) != TWX_OK) {
            return fail(runner, "HARNESS_FAILURE: bounded public advance was refused");
        }
        if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
            runner->failed = 1;
            (void)fprintf(stderr,
                          "GUEST_STOP: board=%s frame=%d stop=%u consumed=%" PRIu64 "/%u\n",
                          twx_beacon_boards[runner->board_id].name,
                          runner->raw_frame, (unsigned)result.stop_reason,
                          result.consumed_color_clocks, chunk);
            return 1;
        }
        if (result.requested_color_clocks != chunk ||
            result.consumed_color_clocks != chunk ||
            result.guest_color_clock_after != before + chunk ||
            result.valid_channels != CAPTURE_CHANNELS ||
            result.samples_written != chunk ||
            result.guest_color_clock_after <= before) {
            return fail(runner, "NO_PROGRESS: bounded advance or complete capture extent differs from the request");
        }
        for (index = 0u; index < chunk; ++index) {
            if (check_sample(runner, before + index, &capture_samples[index]) != 0) {
                return 1;
            }
        }
        for (index = (size_t)chunk * sizeof(capture_samples[0]);
             index < sizeof(capture_samples); ++index) {
            if (((const unsigned char *)capture_samples)[index] != 0xA5u) {
                return fail(runner, "MISSING_OUTPUT: capture wrote beyond the requested sample prefix");
            }
        }
        if (result.observed_frame_boundaries > UINT64_MAX -
                runner->reported_boundaries) {
            return fail(runner, "HARNESS_FAILURE: frame-boundary count overflowed");
        }
        runner->reported_boundaries += result.observed_frame_boundaries;
        if (runner->reported_boundaries != runner->raw_falls) {
            runner->failed = 1;
            (void)fprintf(stderr,
                          "FRAME_MISMATCH: board=%s native=%" PRIu64 " raw=%" PRIu64 "\n",
                          twx_beacon_boards[runner->board_id].name,
                          runner->reported_boundaries, runner->raw_falls);
            return 1;
        }
        if (runner->raw_falls < falls_before ||
            runner->raw_falls - falls_before > 1u) {
            return fail(runner, "FRAME_MISMATCH: bounded chunk crossed an invalid number of qualified frame anchors");
        }
        runner->now += chunk;
        remaining -= chunk;
    }
    return 0;
}

static int advance_until(beacon_runner *runner, uint64_t target,
                         const twx_input *input)
{
    if (target < runner->now) {
        return fail(runner, "ORACLE_MISMATCH: alignment target is behind guest time");
    }
    return advance_capture(runner, input, target - runner->now);
}

static int run_play_frame(beacon_runner *runner, uint8_t buttons, int reset,
                          int count_for_route)
{
    const twx_input neutral = input_from(0u, 0);
    const twx_input input = input_from(buttons, reset);
    uint64_t target;
    uint64_t frame_start;

    if (runner->raw_frame < 0) {
        return fail(runner, "HARNESS_FAILURE: no qualified frame anchor before gameplay");
    }
    if (count_for_route) {
        ++runner->route_frames;
        if (runner->route_frames > TWX_BEACON_MAX_ROUTE_FRAMES) {
            return fail(runner, "ORACLE_MISMATCH: bounded route frame budget exceeded");
        }
    }
    target = runner->last_fall_clock + TWX_BEACON_FRAME_CC - 1u;
    if (advance_until(runner, target, &neutral) != 0) {
        return 1;
    }
    if (runner->now != target) {
        return fail(runner, "HARNESS_FAILURE: frame-input boundary was not exact");
    }
    runner->frame_input = input;
    frame_start = target + 1u;
    if (advance_capture(runner, &input, TWX_BEACON_FRAME_CC) != 0) {
        return 1;
    }
    if (runner->last_fall_clock != frame_start ||
        runner->now != frame_start + TWX_BEACON_FRAME_CC - 1u) {
        return fail(runner, "ORACLE_MISMATCH: input was not aligned before the next guest frame sample");
    }
    if (check_guest_state(runner) != 0) {
        return 1;
    }
    if (!runner->frame_coverage_checked && check_complete_crop(runner) != 0) {
        return 1;
    }
    return 0;
}

static int expect_event(beacon_runner *runner, uint8_t expected,
                        const char *description)
{
    if (runner->last_event != expected) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: board=%s event=%s expected=%u actual=%u\n",
                      twx_beacon_boards[runner->board_id].name, description,
                      (unsigned)expected, (unsigned)runner->last_event);
        return 1;
    }
    return 0;
}



static int run_frozen_route(beacon_runner *runner)
{
    const twx_beacon_board_contract *board =
        &twx_beacon_boards[runner->board_id];
    const twx_beacon_route_leg *legs;
    const size_t leg_count = runner->board_id == TWX_BEACON_BOARD_F6_16K
        ? sizeof(twx_beacon_f6_route) / sizeof(twx_beacon_f6_route[0])
        : sizeof(twx_beacon_f4_route) / sizeof(twx_beacon_f4_route[0]);
    unsigned leg;
    unsigned pulse;

    legs = runner->board_id == TWX_BEACON_BOARD_F6_16K
        ? twx_beacon_f6_route : twx_beacon_f4_route;
    runner->route_frames = 0u;
    runner->route_checkpoints = 0u;
    if (!twx_beacon_route_valid(runner->board_id) ||
        leg_count != board->target_count) {
        return fail(runner, "HARNESS_FAILURE: frozen independent route is invalid");
    }
    if (run_play_frame(runner, 0u, 0, 1) != 0 ||
        expect_event(runner, TWX_BEACON_EVENT_NONE, "title idle") != 0) {
        return 1;
    }
    if (run_play_frame(runner, TWX_BEACON_INPUT_FIRE, 0, 1) != 0) {
        return 1;
    }
    if (expect_event(runner, TWX_BEACON_EVENT_START, "fresh title start") != 0) {
        return 1;
    }
    if (runner->model.mode != TWX_BEACON_MODE_ACTIVE ||
        runner->model.target != board->targets[0] ||
        runner->model.marker != board->markers[0]) {
        return fail(runner, "fresh game did not start at the first bank-owned target");
    }
    for (leg = 0u; leg < leg_count; ++leg) {
        const twx_beacon_route_leg route_leg = legs[leg];
        for (pulse = 0u; pulse < route_leg.pulses; ++pulse) {
            const uint8_t event_expected =
                pulse + 1u == route_leg.pulses
                    ? (route_leg.checkpoint == board->target_count
                           ? TWX_BEACON_EVENT_COMPLETE
                           : TWX_BEACON_EVENT_COLLECT)
                    : TWX_BEACON_EVENT_NONE;
            const uint8_t direction = route_leg.direction;
            if (run_play_frame(runner, direction, 0, 1) != 0 ||
                expect_event(runner, event_expected, "frozen target route") != 0) {
                return 1;
            }
            if (event_expected == TWX_BEACON_EVENT_COLLECT ||
                event_expected == TWX_BEACON_EVENT_COMPLETE) {
                ++runner->route_checkpoints;
                if (runner->model.collected != route_leg.checkpoint ||
                    runner->model.cue_frames != TWX_BEACON_CUE_FRAMES) {
                    return fail(runner, "collection checkpoint or six-frame cue state differs from the frozen model");
                }
            }
            if (run_play_frame(runner, 0u, 0, 1) != 0 ||
                expect_event(runner, TWX_BEACON_EVENT_NONE, "direction release") != 0) {
                return 1;
            }
            if (leg == 0u && pulse + 1u == route_leg.pulses) {
                unsigned cue_tail;
                for (cue_tail = 0u; cue_tail < 5u; ++cue_tail) {
                    if (run_play_frame(runner, 0u, 0, 1) != 0 ||
                        expect_event(runner, TWX_BEACON_EVENT_NONE,
                                     "cue tail") != 0) {
                        return 1;
                    }
                }
                if (runner->model.cue_frames != 0u) {
                    return fail(runner, "six-frame cue did not reach its quiet tail");
                }
            }
        }
        if (runner->model.collected != route_leg.checkpoint ||
            runner->model.mode != (route_leg.checkpoint == board->target_count
                                      ? TWX_BEACON_MODE_COMPLETE
                                      : TWX_BEACON_MODE_ACTIVE)) {
            return fail(runner, "stage, bank marker, or completion did not advance together");
        }
    }
    if (runner->route_checkpoints != board->target_count ||
        runner->model.mode != TWX_BEACON_MODE_COMPLETE ||
        runner->model.target != 0xFFu ||
        runner->model.marker != board->markers[board->target_count - 1u]) {
        return fail(runner, "full route did not reach its bank-owned terminal state");
    }
    /* The release frame after the final collection left five cue frames.  Mix
     * fresh, held, released and re-pressed controls while the terminal screen
     * remains fixed and the cue reaches silence. */
    {
        static const uint8_t terminal_inputs[5] = {
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
            0u,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT,
        };
        size_t index;
        for (index = 0u; index < sizeof(terminal_inputs); ++index) {
            if (run_play_frame(runner, terminal_inputs[index], 0, 1) != 0 ||
                expect_event(runner, TWX_BEACON_EVENT_NONE,
                             "terminal hold input") != 0 ||
                runner->model.mode != TWX_BEACON_MODE_COMPLETE ||
                runner->model.cursor != board->targets[board->target_count - 1u] ||
                runner->model.collected != board->target_count) {
                return fail(runner, "Space and direction input changed the completed route");
            }
        }
    }
    if (runner->model.cue_frames != 0u || runner->quiet_pcm_windows == 0u) {
        return fail(runner, "terminal cue or PCM quiet tail was not observed");
    }
    if (run_play_frame(runner, 0u, 1, 1) != 0 ||
        expect_event(runner, TWX_BEACON_EVENT_RESET, "terminal guest Reset") != 0 ||
        runner->model.mode != TWX_BEACON_MODE_TITLE ||
        runner->model.cursor != 0u || runner->model.collected != 0u ||
        runner->model.cue_frames != 0u) {
        return fail(runner, "terminal guest Reset did not restore the title state");
    }
    if (runner->route_checkpoints != board->target_count ||
        runner->route_frames > TWX_BEACON_MAX_ROUTE_FRAMES ||
        runner->complete_crop_frames == 0u || runner->active_pcm_windows == 0u ||
        runner->quiet_pcm_windows == 0u || runner->raw_falls < 2u) {
        return fail(runner, "route checkpoint, frame, or audio coverage was incomplete");
    }
    return 0;
}

static int boot_and_anchor(beacon_runner *runner)
{
    const twx_input neutral = input_from(0u, 0);
    twx_beacon_boot(&runner->model, runner->board_id);
    runner->frame_input = neutral;
    runner->raw_frame = -1;
    while (runner->now < TWX_BEACON_BOOT_BUDGET_CC &&
           runner->complete_crop_frames == 0u) {
        const uint64_t left = TWX_BEACON_BOOT_BUDGET_CC - runner->now;
        const uint64_t chunk = left < TWX_BEACON_CHUNK_CC
            ? left : TWX_BEACON_CHUNK_CC;
        if (advance_capture(runner, &neutral, chunk) != 0) {
            return 1;
        }
    }
    if (runner->raw_falls < 2u ||
        runner->model.mode != TWX_BEACON_MODE_TITLE ||
        runner->model.target != 0xFFu || runner->model.collected != 0u ||
        runner->complete_crop_frames == 0u) {
        return fail(runner, "NO_PROGRESS: reset-vector boot did not reach a complete neutral title crop within its budget");
    }
    return check_guest_state(runner);
}

static int run_board(uint8_t board_id, const char *path)
{
    uint8_t image[TWX_BEACON_F4_BANKS * TWX_BEACON_BANK_SIZE];
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const size_t extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    const size_t expected_extent = board_id == TWX_BEACON_BOARD_F6_16K
        ? (size_t)TWX_BEACON_F6_BANKS * TWX_BEACON_BANK_SIZE
        : (size_t)TWX_BEACON_F4_BANKS * TWX_BEACON_BANK_SIZE;
    const twx_cartridge_id cartridge = board_id == TWX_BEACON_BOARD_F6_16K
        ? TWX_CART_BANKED_F6_16K : TWX_CART_BANKED_F4_32K;
    const unsigned expected_frames = board_id == TWX_BEACON_BOARD_F6_16K
        ? 49u : 75u;
    beacon_runner runner;
    int ok = 0;

    memset(&runner, 0, sizeof(runner));
    runner.board_id = board_id;
    runner.raw_frame = -1;
    twx_beacon_boot(&runner.model, board_id);
    if (extent != expected_extent || extent != (board_id == TWX_BEACON_BOARD_F6_16K
            ? 16384u : 32768u)) {
        return fail(&runner, "HARNESS_FAILURE: board contract does not match the explicit image extent");
    }
    if (!read_image(path, image, extent)) {
        (void)fprintf(stderr,
                      "CONTENT_INPUT_FAILURE: board=%s image read/close failed or extent differs from %zu bytes\n",
                      board->name, extent);
        return 1;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &runner.machine) != TWX_OK ||
        runner.machine == NULL) {
        twx_machine_destroy(runner.machine);
        return fail(&runner, "HARNESS_FAILURE: fresh NTSC Color machine creation failed");
    }
    if (twx_machine_load_cartridge(runner.machine, cartridge, image, extent) !=
        TWX_OK) {
        (void)fprintf(stderr,
                      "CONTENT_INPUT_FAILURE: board=%s explicit native cartridge load was refused\n",
                      board->name);
        twx_machine_destroy(runner.machine);
        return 1;
    }
    if (boot_and_anchor(&runner) == 0 && run_frozen_route(&runner) == 0 &&
        runner.route_checkpoints == board->target_count &&
        runner.route_frames == expected_frames &&
        runner.complete_crop_frames > 0u && runner.active_pcm_windows >= 6u &&
        runner.quiet_pcm_windows > 0u && runner.raw_falls >= 2u) {
        ok = 1;
    }
    twx_machine_destroy(runner.machine);
    if (!ok && !runner.failed) {
        (void)fprintf(stderr,
                      "MISSING_OUTPUT: board=%s route/checkpoint/crop/PCM coverage incomplete frames=%u expected_frames=%u checkpoints=%u crops=%" PRIu64 " cue=%" PRIu64 " quiet=%" PRIu64 "\n",
                      board->name, runner.route_frames, expected_frames,
                      runner.route_checkpoints, runner.complete_crop_frames,
                      runner.active_pcm_windows, runner.quiet_pcm_windows);
    }
    return ok ? 0 : 1;
}

static int write_image_exclusive(const char *path, const uint8_t *image,
                                 size_t extent)
{
    FILE *stream = fopen(path, "wbx");
    int ok = 1;

    if (stream == NULL) {
        return 0;
    }
    if (fwrite(image, 1u, extent, stream) != extent || fflush(stream) != 0) {
        ok = 0;
    }
    if (fclose(stream) != 0) {
        ok = 0;
    }
    if (!ok) {
        (void)remove(path);
    }
    return ok;
}

static int prepare_target_image(uint8_t board_id, const char *bank_text,
                                const char *source_path,
                                const char *output_path)
{
    uint8_t image[TWX_BEACON_F4_BANKS * TWX_BEACON_BANK_SIZE];
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    size_t extent;
    unsigned bank_index = 0u;
    size_t marker_offset;
    size_t target_offset;
    uint8_t expected;
    uint8_t replacement;

    if (bank_text == NULL || bank_text[0] < '0' || bank_text[0] > '9' ||
        bank_text[1] != '\0') {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: bank ordinal must be one decimal digit\n");
        return 2;
    }
    bank_index = (unsigned)(bank_text[0] - '0');
    if (board == NULL || bank_index >= board->bank_count) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: explicit board or bank ordinal is out of range\n");
        return 2;
    }
    extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    if (extent != (board_id == TWX_BEACON_BOARD_F6_16K ? 16384u : 32768u)) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: explicit board extent differs from its fixed contract\n");
        return 2;
    }
    if (!read_image(source_path, image, extent)) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: admitted image extent differs from %zu bytes\n",
                      extent);
        return 2;
    }
    marker_offset = (size_t)bank_index * TWX_BEACON_BANK_SIZE + 0xF00u;
    target_offset = marker_offset + 1u;
    expected = board->targets[bank_index];
    if (image[marker_offset] != board->markers[bank_index] ||
        image[target_offset] != expected || expected >= TWX_BEACON_CELLS) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: bank %u marker/target differs from the frozen route contract\n",
                      bank_index);
        return 2;
    }
    replacement = (uint8_t)((expected + 1u) & 0x0Fu);
    image[target_offset] = replacement;
    if (!write_image_exclusive(output_path, image, extent)) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: exclusive mutation image creation failed\n");
        return 2;
    }
    (void)printf("BEACON_PREPARE_PASS: board=%s bank=%u expected=0x%02x actual=0x%02x extent=%zu\n",
                 board->name, bank_index, (unsigned)expected,
                 (unsigned)replacement, extent);
    return 0;
}

static int find_first_transition_call(const uint8_t *bank_image,
                                      uint8_t board_id)
{
    uint8_t anchor[16] = {
        0xE6u, 0x82u, 0xA9u, 0x06u, 0x85u, 0x85u, 0xA5u, 0x82u,
        0xC9u, 0x00u, 0xF0u, 0x06u, 0x20u, 0xB0u, 0xF0u, 0x4Cu,
    };
    int found = -1;
    unsigned matches = 0u;
    size_t offset;

    anchor[9] = board_id == TWX_BEACON_BOARD_F6_16K ? 0x04u : 0x08u;
    for (offset = 0u; offset + sizeof(anchor) <= 0xF00u; ++offset) {
        if (memcmp(bank_image + offset, anchor, sizeof(anchor)) == 0) {
            found = (int)offset;
            ++matches;
        }
    }
    return matches == 1u ? found : -1;
}

static int prepare_transition_image(const char *operation,
                                    uint8_t board_id,
                                    const char *source_path,
                                    const char *output_path)
{
    uint8_t image[TWX_BEACON_F4_BANKS * TWX_BEACON_BANK_SIZE];
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    size_t extent;
    unsigned bank_index;
    unsigned destination_bank;
    int anchor_offset = -1;
    size_t bank0_call;
    size_t pad_offset;
    size_t bank_offset;
    uint8_t trampoline[10];
    int redirect;

    if (board == NULL ||
        (strcmp(operation, "redirect") != 0 &&
         strcmp(operation, "missing") != 0)) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: closed transition operation or board is invalid\n");
        return 2;
    }
    redirect = strcmp(operation, "redirect") == 0;
    extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    if (extent != (board_id == TWX_BEACON_BOARD_F6_16K ? 16384u : 32768u) ||
        !read_image(source_path, image, extent)) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: admitted image extent differs from its fixed board contract\n");
        return 2;
    }
    if (image[0xA0u] != 0xA6u || image[0xA1u] != 0x82u ||
        image[0xA2u] != 0xBDu || image[0xA3u] !=
            (board_id == TWX_BEACON_BOARD_F6_16K ? 0xF6u : 0xF4u) ||
        image[0xA4u] != 0x1Fu || image[0xA5u] != 0x60u) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: explicit board hotspot entry differs from the admitted layout\n");
        return 2;
    }
    for (bank_index = 0u; bank_index < board->bank_count; ++bank_index) {
        const size_t start = (size_t)bank_index * TWX_BEACON_BANK_SIZE;
        int bank_anchor;
        size_t pad_index;
        if (image[start + 0xF00u] != board->markers[bank_index] ||
            image[start + 0xF01u] != board->targets[bank_index]) {
            (void)fprintf(stderr,
                          "BEACON_PREPARE_FAILURE: bank %u marker/target differs from the frozen route contract\n",
                          bank_index);
            return 2;
        }
        bank_anchor = find_first_transition_call(image + start, board_id);
        if (bank_anchor < 0 ||
            (anchor_offset >= 0 && bank_anchor != anchor_offset)) {
            (void)fprintf(stderr,
                          "BEACON_PREPARE_FAILURE: first collection transition anchor is missing, duplicated, or moved in bank %u\n",
                          bank_index);
            return 2;
        }
        anchor_offset = bank_anchor;
        for (pad_index = 0u; pad_index < 10u; ++pad_index) {
            if (image[start + 0xA6u + pad_index] != 0xEAu) {
                (void)fprintf(stderr,
                              "BEACON_PREPARE_FAILURE: transition trampoline pad differs in bank %u\n",
                              bank_index);
                return 2;
            }
        }
    }
    if (anchor_offset < 0) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: first collection transition anchor was not found\n");
        return 2;
    }
    bank0_call = (size_t)anchor_offset + 12u;
    if (image[bank0_call] != 0x20u || image[bank0_call + 1u] != 0xB0u ||
        image[bank0_call + 2u] != 0xF0u) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: first collection call does not target EnterStage\n");
        return 2;
    }
    destination_bank = redirect ? 2u : 0u;
    pad_offset = 0xA6u;
    trampoline[0] = 0xA2u; /* LDX #2 */
    trampoline[1] = 0x02u;
    trampoline[2] = 0xBDu; /* LDA absolute,X */
    trampoline[3] = redirect ?
        (board_id == TWX_BEACON_BOARD_F6_16K ? 0xF6u : 0xF4u) : 0x00u;
    trampoline[4] = redirect ? 0x1Fu : 0x10u;
    trampoline[5] = 0x4Cu; /* JMP EnterStage+3 */
    trampoline[6] = 0xB3u;
    trampoline[7] = 0xF0u;
    trampoline[8] = 0xEAu;
    trampoline[9] = 0xEAu;

    image[bank0_call + 1u] = 0xA6u;
    for (bank_index = 0u; bank_index <= destination_bank; ++bank_index) {
        if (bank_index != 0u && bank_index != destination_bank) {
            continue;
        }
        bank_offset = (size_t)bank_index * TWX_BEACON_BANK_SIZE + pad_offset;
        memcpy(image + bank_offset, trampoline, sizeof(trampoline));
    }
    if (!write_image_exclusive(output_path, image, extent)) {
        (void)fprintf(stderr,
                      "BEACON_PREPARE_FAILURE: exclusive transition image creation failed\n");
        return 2;
    }
    if (redirect) {
        (void)printf("BEACON_PREPARE_PASS: board=%s operation=transition-redirect banks=0,2 extent=%zu\n",
                     board->name, extent);
    } else {
        (void)printf("BEACON_PREPARE_PASS: board=%s operation=transition-missing banks=0 extent=%zu\n",
                     board->name, extent);
    }
    return 0;
}

int main(int argc, char **argv)
{
    uint8_t board_id;
    const twx_beacon_board_contract *board;

    if (argc == 6 && strcmp(argv[1], "--prepare-target") == 0) {
        if (strcmp(argv[2], "f6-16k") == 0) {
            board_id = TWX_BEACON_BOARD_F6_16K;
        } else if (strcmp(argv[2], "f4-32k") == 0) {
            board_id = TWX_BEACON_BOARD_F4_32K;
        } else {
            (void)fprintf(stderr,
                          "BEACON_PREPARE_FAILURE: unknown explicit board selector\n");
            return 2;
        }
        return prepare_target_image(board_id, argv[3], argv[4], argv[5]);
    }
    if (argc == 6 && strcmp(argv[1], "--prepare-transition") == 0) {
        if (strcmp(argv[3], "f6-16k") == 0) {
            board_id = TWX_BEACON_BOARD_F6_16K;
        } else if (strcmp(argv[3], "f4-32k") == 0) {
            board_id = TWX_BEACON_BOARD_F4_32K;
        } else {
            (void)fprintf(stderr,
                          "BEACON_PREPARE_FAILURE: unknown explicit board selector\n");
            return 2;
        }
        return prepare_transition_image(argv[2], board_id, argv[4], argv[5]);
    }

    if (argc != 3) {
        (void)fprintf(stderr,
                      "CONTENT_INPUT_FAILURE: usage: beacon_relay_play <f6-16k|f4-32k> <image>\n");
        return 2;
    }
    if (strcmp(argv[1], "f6-16k") == 0) {
        board_id = TWX_BEACON_BOARD_F6_16K;
    } else if (strcmp(argv[1], "f4-32k") == 0) {
        board_id = TWX_BEACON_BOARD_F4_32K;
    } else {
        (void)fprintf(stderr,
                      "CONTENT_INPUT_FAILURE: unknown explicit board selector\n");
        return 2;
    }
    board = twx_beacon_board(board_id);
    if (board == NULL || !twx_beacon_route_valid(board_id)) {
        (void)fprintf(stderr,
                      "HARNESS_FAILURE: board=%s independent route contract is invalid\n",
                      board == NULL ? "unknown" : board->name);
        return 2;
    }
    if (run_board(board_id, argv[2]) != 0) {
        return 1;
    }
    (void)printf("BEACON_NATIVE_ROUTE_PASS: board=%s stages=%u checkpoints=%u route_frames=%u\n",
                 board->name, (unsigned)board->target_count,
                 (unsigned)board->target_count,
                 board_id == TWX_BEACON_BOARD_F6_16K ? 49u : 75u);
    return 0;
}
