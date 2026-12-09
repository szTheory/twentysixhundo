#include <twentysixhundo/twentysixhundo.h>

#include "internal/twx_internal.h"
#include "route_model.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define RAM_SIZE 128u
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
    uint64_t last_frame_span;
    int previous_sync;
    unsigned high_sync_lines;
    int raw_frame;
    unsigned raw_row;
    uint64_t frame_crop_samples;
    uint64_t frame_audio_samples;
    uint64_t frame_raster_mismatches;
    int frame_coverage_checked;
    int audio_register_check_pending;
    uint64_t complete_crop_frames;
    uint64_t total_crop_samples;
    uint64_t total_pcm_samples;
    uint64_t active_pcm_windows;
    uint64_t quiet_pcm_windows;
    unsigned route_frames;
    unsigned route_checkpoints;
    uint16_t raster_row_mismatches[TWX_BEACON_CROP_HEIGHT];
    uint8_t raster_first_x[TWX_BEACON_CROP_HEIGHT];
    uint8_t raster_first_actual[TWX_BEACON_CROP_HEIGHT];
    uint8_t raster_first_expected[TWX_BEACON_CROP_HEIGHT];
    uint8_t raster_first_flags[TWX_BEACON_CROP_HEIGHT];
    uint8_t row107_actual[TWX_BEACON_CROP_WIDTH];
    uint8_t row107_expected[TWX_BEACON_CROP_WIDTH];
    uint8_t row108_actual[TWX_BEACON_CROP_WIDTH];
    uint8_t row108_expected[TWX_BEACON_CROP_WIDTH];
    uint8_t row66_actual[TWX_BEACON_CROP_WIDTH];
    uint8_t row66_expected[TWX_BEACON_CROP_WIDTH];
    uint8_t row67_actual[TWX_BEACON_CROP_WIDTH];
    uint8_t row67_expected[TWX_BEACON_CROP_WIDTH];
    uint8_t title_heading_actual[18][TWX_BEACON_CROP_WIDTH];
    uint8_t title_heading_expected[18][TWX_BEACON_CROP_WIDTH];
    uint8_t title_start_actual[18][TWX_BEACON_CROP_WIDTH];
    uint8_t title_start_expected[18][TWX_BEACON_CROP_WIDTH];
    uint8_t complete_text_actual[18][TWX_BEACON_CROP_WIDTH];
    uint8_t complete_text_expected[18][TWX_BEACON_CROP_WIDTH];
    uint8_t active_hud_actual[7][21];
    uint8_t active_hud_expected[7][21];
    unsigned title_row_coverage[3];
    unsigned title_heading_coverage[18];
    unsigned title_start_coverage[18];
    uint8_t last_event;
    int title_row_only;
    int failed;
} beacon_runner;

static twx_av_sample capture_samples[TWX_BEACON_CHUNK_CC];

static int fail(beacon_runner *runner, const char *message)
{
    if (runner != NULL) {
        runner->failed = 1;
        (void)fprintf(stderr, "BEACON_ROUTE_FAIL board=%s: %s\n",
                      twx_beacon_boards[runner->board_id].name, message);
    } else {
        (void)fprintf(stderr, "BEACON_ROUTE_FAIL: %s\n", message);
    }
    return 1;
}

static int mismatch(beacon_runner *runner, const char *field,
                    unsigned expected, unsigned actual)
{
    runner->failed = 1;
    (void)fprintf(stderr,
                  "ORACLE_MISMATCH: board=%s %s expected=0x%02x actual=0x%02x\n",
                  twx_beacon_boards[runner->board_id].name, field,
                  expected, actual);
    return 1;
}

static int read_image(const char *path, uint8_t *image, size_t extent)
{
    FILE *stream;
    size_t offset = 0u;
    size_t count;
    int extra;

    stream = fopen(path, "rb");
    if (stream == NULL) {
        return 0;
    }
    while (offset < extent) {
        count = fread(image + offset, 1u, extent - offset, stream);
        if (count == 0u) {
            (void)fclose(stream);
            return 0;
        }
        offset += count;
    }
    extra = fgetc(stream);
    {
        const int exact_extent = extra == EOF && ferror(stream) == 0;
        const int close_ok = fclose(stream) == 0;
        if (!exact_extent || !close_ok) {
            return 0;
        }
    }
    return 1;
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
    uint8_t ram[RAM_SIZE];
    uint8_t cell;

    if (twx_machine_read_riot_ram(runner->machine, 0u, ram, sizeof(ram)) !=
        TWX_OK) {
        return fail(runner, "HARNESS_FAILURE: RIOT RAM read refused");
    }
    for (cell = 0u; cell < TWX_BEACON_CELL_COUNT; ++cell) {
        const uint8_t expected = twx_beacon_ram_cell(&runner->model, cell);
        if (ram[cell] != expected) {
            char field[48];
            (void)snprintf(field, sizeof(field), "guest RAM cell %u", cell);
            return mismatch(runner, field, expected, ram[cell]);
        }
    }
    return 0;
}

static int check_audio_registers(beacon_runner *runner)
{
    const twx_tia_audio_channel *channel0 =
        &runner->machine->tia_audio_channels[0];
    const twx_tia_audio_channel *channel1 =
        &runner->machine->tia_audio_channels[1];
    const uint8_t expected_volume = runner->model.cue_frames != 0u
        ? TWX_BEACON_AUDV0_CUE : TWX_BEACON_AUDV0_QUIET;

    if (channel0->effective_control != TWX_BEACON_AUDC0 ||
        channel0->effective_frequency != TWX_BEACON_AUDF0 ||
        channel0->effective_volume != expected_volume ||
        channel1->effective_control != 0u ||
        channel1->effective_frequency != 0u ||
        channel1->effective_volume != 0u) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "AUDIO_REGISTER_MISMATCH: board=%s cue=%u actual=%u/%u/%u,%u/%u/%u\n",
                      twx_beacon_boards[runner->board_id].name,
                      (unsigned)runner->model.cue_frames,
                      (unsigned)channel0->effective_control,
                      (unsigned)channel0->effective_frequency,
                      (unsigned)channel0->effective_volume,
                      (unsigned)channel1->effective_control,
                      (unsigned)channel1->effective_frequency,
                      (unsigned)channel1->effective_volume);
        return 1;
    }
    runner->audio_register_check_pending = 0;
    return 0;
}

static int check_complete_crop(beacon_runner *runner)
{
    if (runner->frame_crop_samples != FRAME_CROP_SAMPLES ||
        runner->frame_audio_samples != TWX_BEACON_AUDIO_WINDOW_CC) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "MISSING_OUTPUT: board=%s frame=%d crop=%" PRIu64 "/%" PRIu64
                      " pcm=%" PRIu64 "/%u\n",
                      twx_beacon_boards[runner->board_id].name,
                      runner->raw_frame, runner->frame_crop_samples,
                      FRAME_CROP_SAMPLES, runner->frame_audio_samples,
                      (unsigned)TWX_BEACON_AUDIO_WINDOW_CC);
        return 1;
    }
    if (runner->frame_raster_mismatches != 0u) {
        unsigned y;
        runner->failed = 1;
        (void)fprintf(stderr,
                      "RASTER_MISMATCH_SUMMARY: board=%s frame=%d total=%" PRIu64 "\n",
                      twx_beacon_boards[runner->board_id].name,
                      runner->raw_frame, runner->frame_raster_mismatches);
        for (y = 0u; y < TWX_BEACON_CROP_HEIGHT; ++y) {
            if (runner->raster_row_mismatches[y] != 0u) {
                (void)fprintf(stderr,
                              "RASTER_ROW_MISMATCH: y=%u count=%u first_x=%u actual=%02x flags=%u expected=%02x\n",
                              y, (unsigned)runner->raster_row_mismatches[y],
                              (unsigned)runner->raster_first_x[y],
                              (unsigned)runner->raster_first_actual[y],
                              (unsigned)runner->raster_first_flags[y],
                              (unsigned)runner->raster_first_expected[y]);
            }
        }
        for (y = 34u; y <= 40u; ++y) {
            unsigned x;
            if (runner->raster_row_mismatches[y] == 0u) continue;
            (void)fprintf(stderr, "RASTER_HUD_BITS: y=%u actual=", y);
            for (x = 0u; x < 21u; ++x) {
                (void)fputc(runner->active_hud_actual[y - 34u][x] ==
                                TWX_BEACON_CODE_SECONDARY ? '1' : '0', stderr);
            }
            (void)fprintf(stderr, " expected=");
            for (x = 0u; x < 21u; ++x) {
                (void)fputc(runner->active_hud_expected[y - 34u][x] ==
                                TWX_BEACON_CODE_SECONDARY ? '1' : '0', stderr);
            }
            (void)fputc('\n', stderr);
        }
        for (y = 62u; y < 80u; ++y) {
            unsigned x;
            if (runner->raster_row_mismatches[y] == 0u) continue;
            (void)fprintf(stderr, "RASTER_ROW_BITS: y=%u actual=", y);
            for (x = 0u; x < TWX_BEACON_CROP_WIDTH; ++x) {
                (void)fputc(runner->title_heading_actual[y - 62u][x] ==
                                TWX_BEACON_CODE_SECONDARY ? '1' : '0', stderr);
            }
            (void)fprintf(stderr, " expected=");
            for (x = 0u; x < TWX_BEACON_CROP_WIDTH; ++x) {
                (void)fputc(runner->title_heading_expected[y - 62u][x] ==
                                TWX_BEACON_CODE_SECONDARY ? '1' : '0', stderr);
            }
            (void)fputc('\n', stderr);
        }
        for (y = 101u; y < 119u; ++y) {
            unsigned x;
            if (runner->raster_row_mismatches[y] == 0u) continue;
            (void)fprintf(stderr, "RASTER_ROW_BITS: y=%u actual=", y);
            for (x = 0u; x < TWX_BEACON_CROP_WIDTH; ++x) {
                (void)fputc(runner->title_start_actual[y - 101u][x] ==
                                TWX_BEACON_CODE_SECONDARY ? '1' : '0', stderr);
            }
            (void)fprintf(stderr, " expected=");
            for (x = 0u; x < TWX_BEACON_CROP_WIDTH; ++x) {
                (void)fputc(runner->title_start_expected[y - 101u][x] ==
                                TWX_BEACON_CODE_SECONDARY ? '1' : '0', stderr);
            }
            (void)fputc('\n', stderr);
        }
        for (y = 74u; y <= 87u; ++y) {
            unsigned x;
            if (runner->raster_row_mismatches[y] == 0u) continue;
            (void)fprintf(stderr, "TERMINAL_RASTER: y=%u actual=", y);
            for (x = 28u; x <= 140u; ++x) {
                (void)fprintf(stderr, "%02x",
                    runner->complete_text_actual[y - 74u][x]);
            }
            (void)fprintf(stderr, " expected=");
            for (x = 28u; x <= 140u; ++x) {
                (void)fprintf(stderr, "%02x",
                    runner->complete_text_expected[y - 74u][x]);
            }
            (void)fputc('\n', stderr);
        }
        (void)fprintf(stderr, "RASTER_ROW_BITS: y=107 actual=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row107_actual[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fprintf(stderr, " expected=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row107_expected[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fputc('\n', stderr);
        (void)fprintf(stderr, "RASTER_ROW_BITS: y=108 actual=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row108_actual[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fprintf(stderr, " expected=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row108_expected[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fputc('\n', stderr);
        (void)fprintf(stderr, "RASTER_ROW_BITS: y=66 actual=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row66_actual[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fprintf(stderr, " expected=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row66_expected[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fputc('\n', stderr);
        (void)fprintf(stderr, "RASTER_ROW_BITS: y=67 actual=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row67_actual[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fprintf(stderr, " expected=");
        for (y = 0u; y < TWX_BEACON_CROP_WIDTH; ++y) {
            (void)fputc(runner->row67_expected[y] == TWX_BEACON_CODE_SECONDARY
                            ? '1' : '0', stderr);
        }
        (void)fputc('\n', stderr);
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
    if (runner->raw_frame >= 0) {
        const uint64_t span = clock - runner->last_fall_clock;
        if (span != TWX_BEACON_FRAME_CC) {
            runner->failed = 1;
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: board=%s frame span expected=%u actual=%" PRIu64 "\n",
                          twx_beacon_boards[runner->board_id].name,
                          (unsigned)TWX_BEACON_FRAME_CC, span);
            return 1;
        }
        runner->last_frame_span = span;
        if (!runner->frame_coverage_checked && check_complete_crop(runner) != 0) {
            return 1;
        }
    }
    ++runner->raw_falls;
    runner->last_fall_clock = clock;
    runner->raw_frame += 1;
    runner->raw_row = 0u;
    runner->frame_crop_samples = 0u;
    runner->frame_audio_samples = 0u;
    runner->frame_raster_mismatches = 0u;
    runner->frame_coverage_checked = 0;
    runner->audio_register_check_pending = 0;
    memset(runner->raster_row_mismatches, 0,
           sizeof(runner->raster_row_mismatches));
    {
        const twx_beacon_input model_input = {
            model_buttons(&runner->frame_input),
            (uint8_t)(runner->frame_input.console_reset ? 1u : 0u)};
        runner->last_event = twx_beacon_step(&runner->model, model_input);
    }
    return 0;
}

static int check_sample(beacon_runner *runner, uint64_t clock,
                        const twx_av_sample *sample)
{
    const unsigned h = (unsigned)(clock % TWX_BEACON_CLOCKS_PER_LINE);
    const int sync = (sample->video_flags & TWX_VIDEO_VSYNC) != 0u;
    int began_frame = 0;

    if (runner->raw_frame >= 0 && h == 0u) {
        ++runner->raw_row;
    }
    if (sync && h == 0u) {
        ++runner->high_sync_lines;
    }
    if (runner->previous_sync != 0 && !sync) {
        if (runner->high_sync_lines >= 3u) {
            if (begin_guest_frame(runner, clock) != 0) {
                return 1;
            }
            began_frame = 1;
        }
        runner->high_sync_lines = 0u;
    }
    if (!sync) {
        runner->high_sync_lines = 0u;
    }
    runner->previous_sync = sync;
    if (sample->color_code > 0x7fu || sample->audio_channel_0 > 15u ||
        sample->audio_channel_1 > 15u) {
        return fail(runner, "HARNESS_FAILURE: raw sample fields exceed their declared ranges");
    }
    if (sample->audio_channel_1 != 0u) {
        runner->failed = 1;
        (void)fprintf(stderr,
                      "AUDIO_MISMATCH: board=%s guest clock=%" PRIu64 " channel1=%u expected=0\n",
                      twx_beacon_boards[runner->board_id].name, clock,
                      (unsigned)sample->audio_channel_1);
        return 1;
    }
    if (began_frame && check_guest_state(runner) != 0) {
        return 1;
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
        /* A documented early HMOVE extends HBLANK to clock 76, so the first
         * eight crop clocks (x 0-7) may be flagged and blanked on a combed
         * line. No other flag is accepted, and the pixel oracle still
         * requires those clocks to render black. */
        const uint8_t allowed_flags =
            x < 8u ? (uint8_t)TWX_VIDEO_HBLANK : 0u;
        const uint8_t expected = twx_beacon_color_at(&runner->model,
                                                      (int)x, (int)y);
        if (runner->model.mode == TWX_BEACON_MODE_COMPLETE &&
            y >= 74u && y <= 91u && x >= 32u && x <= 140u &&
            sample->color_code != expected) {
            (void)fprintf(stderr,
                "TERMINAL_PIXEL cc=%" PRIu64 " y=%u x=%u actual=%02x expected=%02x "
                "p0=%u/%02x p1=%u/%02x grp=%02x/%02x "
                "color=%02x/%02x nusiz=%02x/%02x vblank=%02x\n",
                clock, y, x, (unsigned)sample->color_code, (unsigned)expected,
                (unsigned)runner->machine->tia_players[0].phase,
                (unsigned)runner->machine->tia_players[0].old_graphics,
                (unsigned)runner->machine->tia_players[1].phase,
                (unsigned)runner->machine->tia_players[1].old_graphics,
                (unsigned)runner->machine->tia_registers[0x1bu],
                (unsigned)runner->machine->tia_registers[0x1cu],
                (unsigned)runner->machine->tia_registers[0x06u],
                (unsigned)runner->machine->tia_registers[0x07u],
                (unsigned)runner->machine->tia_registers[0x04u],
                (unsigned)runner->machine->tia_registers[0x05u],
                (unsigned)runner->machine->tia_registers[0x01u]);
        }
        if (runner->model.mode == TWX_BEACON_MODE_COMPLETE &&
            y >= 74u && y <= 91u) {
            runner->complete_text_actual[y - 74u][x] = sample->color_code;
            runner->complete_text_expected[y - 74u][x] = expected;
        }
        const int inspect_raster = !runner->title_row_only ||
                                   (y >= 62u && y <= 79u) ||
                                   (y >= 101u && y <= 118u);
        if (runner->title_row_only && y >= 62u && y <= 79u) {
            ++runner->title_heading_coverage[y - 62u];
        }
        if (runner->title_row_only && y >= 107u && y <= 109u) {
            ++runner->title_row_coverage[y - 107u];
        }
        if (runner->title_row_only && y >= 101u && y <= 118u) {
            ++runner->title_start_coverage[y - 101u];
        }
        if (y == 107u) {
            runner->row107_actual[x] = sample->color_code;
            runner->row107_expected[x] = expected;
        }
        if (y >= 62u && y < 80u) {
            runner->title_heading_actual[y - 62u][x] = sample->color_code;
            runner->title_heading_expected[y - 62u][x] = expected;
        }
        if (y >= 101u && y < 119u) {
            runner->title_start_actual[y - 101u][x] = sample->color_code;
            runner->title_start_expected[y - 101u][x] = expected;
        }
        if (y >= 34u && y <= 40u && x >= 70u && x <= 90u) {
            runner->active_hud_actual[y - 34u][x - 70u] = sample->color_code;
            runner->active_hud_expected[y - 34u][x - 70u] = expected;
        }
        if (y == 66u) {
            runner->row66_actual[x] = sample->color_code;
            runner->row66_expected[x] = expected;
        }
        if (y == 67u) {
            runner->row67_actual[x] = sample->color_code;
            runner->row67_expected[x] = expected;
        }
        if (y == 108u) {
            runner->row108_actual[x] = sample->color_code;
            runner->row108_expected[x] = expected;
        }
        if (inspect_raster &&
            ((sample->video_flags & (uint8_t)~allowed_flags) != 0u ||
             sample->color_code != expected)) {
            if (runner->raster_row_mismatches[y] == 0u) {
                runner->raster_first_x[y] = (uint8_t)x;
                runner->raster_first_actual[y] = sample->color_code;
                runner->raster_first_flags[y] = sample->video_flags;
                runner->raster_first_expected[y] = expected;
            }
            if (runner->raster_row_mismatches[y] != UINT16_MAX) {
                ++runner->raster_row_mismatches[y];
            }
            ++runner->frame_raster_mismatches;
        }
        ++runner->frame_crop_samples;
    }
    if (runner->raw_row ==
            TWX_BEACON_CROP_ROW_FIRST + TWX_BEACON_AUDIO_WINDOW_ROW &&
        h == TWX_BEACON_CROP_CLOCK_FIRST) {
        runner->audio_register_check_pending = 1;
    }
    if (runner->audio_register_check_pending &&
        check_audio_registers(runner) != 0) {
        return 1;
    }
    if (runner->frame_audio_samples < TWX_BEACON_AUDIO_WINDOW_CC &&
        (runner->raw_row >
             TWX_BEACON_CROP_ROW_FIRST + TWX_BEACON_AUDIO_WINDOW_ROW ||
         (runner->raw_row ==
              TWX_BEACON_CROP_ROW_FIRST + TWX_BEACON_AUDIO_WINDOW_ROW &&
          h >= TWX_BEACON_CROP_CLOCK_FIRST))) {
        const uint8_t expected0 =
            twx_beacon_audio_at(&runner->model, clock, 0u);
        const uint8_t expected1 =
            twx_beacon_audio_at(&runner->model, clock, 1u);
        if (sample->audio_channel_0 != expected0 ||
            sample->audio_channel_1 != expected1) {
            runner->failed = 1;
            (void)fprintf(stderr,
                          "PCM_MISMATCH: board=%s frame=%d sample=%" PRIu64
                          " actual=%u/%u expected=%u/%u\n",
                          twx_beacon_boards[runner->board_id].name,
                          runner->raw_frame, runner->frame_audio_samples,
                          (unsigned)sample->audio_channel_0,
                          (unsigned)sample->audio_channel_1,
                          (unsigned)expected0, (unsigned)expected1);
            return 1;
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
    uint64_t remaining = clocks;

    while (remaining != 0u) {
        uint32_t chunk = remaining < TWX_BEACON_CHUNK_CC
            ? (uint32_t)remaining : TWX_BEACON_CHUNK_CC;
        twx_output_buffers output = {capture_samples,
                                     TWX_BEACON_CHUNK_CC,
                                     CAPTURE_CHANNELS};
        twx_advance_result result;
        const uint64_t before = runner->now;
        const uint64_t falls_before = runner->raw_falls;
        const unsigned char *tail;
        size_t index;

#ifdef TWX_TEST_TRACE
        twx_test_trace_clear(runner->machine);
#endif
        memset(capture_samples, 0xA5, sizeof(capture_samples));
        memset(&result, 0, sizeof(result));
        if (twx_machine_advance(runner->machine, input, chunk, &output,
                                &result) != TWX_OK) {
            return fail(runner, "HARNESS_FAILURE: bounded advance was refused");
        }
        if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            result.requested_color_clocks != chunk ||
            result.consumed_color_clocks != chunk ||
            result.guest_color_clock_after != before + chunk ||
            result.valid_channels != CAPTURE_CHANNELS ||
            result.samples_written != chunk || chunk == 0u ||
            result.guest_color_clock_after <= before) {
            return fail(runner, "MISSING_OUTPUT: bounded progress or complete capture extent is invalid");
        }
        for (index = 0u; index < chunk; ++index) {
            if (check_sample(runner, before + index, &capture_samples[index]) != 0) {
                return 1;
            }
        }
        tail = (const unsigned char *)(capture_samples + chunk);
        for (index = (size_t)chunk * sizeof(capture_samples[0]);
             index < sizeof(capture_samples); ++index) {
            if (tail[index - (size_t)chunk * sizeof(capture_samples[0])] != 0xA5u) {
                return fail(runner, "TAIL_CHANGED: capture wrote beyond the requested prefix");
            }
        }
        if (result.observed_frame_boundaries > UINT64_MAX -
                runner->reported_boundaries) {
            return fail(runner, "HARNESS_FAILURE: frame-boundary counter overflowed");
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
        if (runner->raw_falls < falls_before || runner->raw_falls - falls_before > 1u) {
            return fail(runner, "ORACLE_MISMATCH: a bounded chunk crossed an invalid number of frame anchors");
        }
        runner->now += chunk;
        remaining -= chunk;
        if (runner->failed) {
            return 1;
        }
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
    if (!runner->frame_coverage_checked && check_complete_crop(runner) != 0) {
        return 1;
    }
    return check_guest_state(runner);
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

static int run_control_scenario(beacon_runner *runner)
{
    const twx_beacon_board_contract *board =
        &twx_beacon_boards[runner->board_id];
    unsigned pulse;
    unsigned to_first_target;
    unsigned to_right_edge;
    unsigned frame_count = 0u;

    runner->route_frames = 0u;
    if (run_play_frame(runner, TWX_BEACON_INPUT_FIRE, 0, 0) != 0 ||
        expect_event(runner, TWX_BEACON_EVENT_START, "title start") != 0) {
        return 1;
    }
    ++frame_count;
    if (run_play_frame(runner, TWX_BEACON_INPUT_FIRE, 0, 0) != 0 ||
        expect_event(runner, TWX_BEACON_EVENT_NONE, "held title input") != 0 ||
        runner->model.mode != TWX_BEACON_MODE_ACTIVE || runner->model.cursor != 0u) {
        return fail(runner, "SPACE must be inert after starting on the title");
    }
    ++frame_count;
    if (run_play_frame(runner, TWX_BEACON_INPUT_LEFT, 0, 0) != 0 ||
        runner->model.cursor != 0u || runner->model.collected != 0u) {
        return fail(runner, "left movement must clamp at cell zero without collecting");
    }
    ++frame_count;
    if (run_play_frame(runner, TWX_BEACON_INPUT_LEFT, 0, 0) != 0 ||
        runner->model.cursor != 0u) {
        return fail(runner, "held left input repeated at the left clamp");
    }
    ++frame_count;
    if (run_play_frame(runner, 0u, 0, 0) != 0 ||
        expect_event(runner, TWX_BEACON_EVENT_NONE, "left release") != 0) {
        return 1;
    }
    ++frame_count;
    if (run_play_frame(runner, TWX_BEACON_INPUT_LEFT, 0, 0) != 0 ||
        runner->model.cursor != 0u || runner->model.collected != 0u) {
        return fail(runner, "fresh left press must remain clamped at cell zero");
    }
    ++frame_count;
    if (run_play_frame(runner, 0u, 0, 0) != 0) {
        return 1;
    }
    ++frame_count;

    to_first_target = board->targets[0];
    for (pulse = 0u; pulse < to_first_target; ++pulse) {
        if (run_play_frame(runner, TWX_BEACON_INPUT_RIGHT, 0, 0) != 0) {
            return 1;
        }
        if (expect_event(runner,
                         pulse + 1u == to_first_target
                             ? TWX_BEACON_EVENT_COLLECT
                             : TWX_BEACON_EVENT_NONE,
                         "first target route") != 0) {
            return 1;
        }
        ++frame_count;
        if (run_play_frame(runner, 0u, 0, 0) != 0) {
            return 1;
        }
        ++frame_count;
    }
    to_right_edge = TWX_BEACON_CELLS - 1u - runner->model.cursor;
    for (pulse = 0u; pulse < to_right_edge; ++pulse) {
        if (run_play_frame(runner, TWX_BEACON_INPUT_RIGHT, 0, 0) != 0 ||
            expect_event(runner, TWX_BEACON_EVENT_NONE, "right edge route") != 0) {
            return 1;
        }
        ++frame_count;
        if (run_play_frame(runner, 0u, 0, 0) != 0) {
            return 1;
        }
        ++frame_count;
    }
    if (runner->model.cursor != TWX_BEACON_CELLS - 1u ||
        runner->model.target >= runner->model.cursor) {
        return fail(runner, "bank-owned second target must remain left of the right clamp");
    }
    if (run_play_frame(runner, TWX_BEACON_INPUT_RIGHT, 0, 0) != 0 ||
        runner->model.cursor != TWX_BEACON_CELLS - 1u ||
        runner->model.collected != 1u) {
        return fail(runner, "right movement must clamp at cell fifteen");
    }
    ++frame_count;
    if (run_play_frame(runner, TWX_BEACON_INPUT_RIGHT, 0, 0) != 0 ||
        runner->model.cursor != TWX_BEACON_CELLS - 1u ||
        runner->model.collected != 1u) {
        return fail(runner, "held right input repeated at the right clamp");
    }
    ++frame_count;
    if (run_play_frame(runner, 0u, 0, 0) != 0) {
        return 1;
    }
    ++frame_count;
    if (run_play_frame(runner, 0u, 1, 0) != 0 ||
        expect_event(runner, TWX_BEACON_EVENT_RESET, "guest Reset") != 0 ||
        runner->model.mode != TWX_BEACON_MODE_TITLE ||
        runner->model.cursor != 0u || runner->model.collected != 0u ||
        runner->model.cue_frames != 0u) {
        return fail(runner, "guest Reset did not return the active game to a quiet title");
    }
    ++frame_count;
    if (frame_count >= TWX_BEACON_MAX_ROUTE_FRAMES) {
        return fail(runner, "preflight input scenario exceeded its bounded frame budget");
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
    if (run_play_frame(runner, TWX_BEACON_INPUT_FIRE, 0, 1) != 0 ||
        expect_event(runner, TWX_BEACON_EVENT_START, "fresh title start") != 0 ||
        runner->model.mode != TWX_BEACON_MODE_ACTIVE ||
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
           (!runner->title_row_only || runner->complete_crop_frames == 0u)) {
        const uint64_t left = TWX_BEACON_BOOT_BUDGET_CC - runner->now;
        const uint64_t chunk = left < TWX_BEACON_CHUNK_CC
            ? left : TWX_BEACON_CHUNK_CC;
        if (advance_capture(runner, &neutral, chunk) != 0) {
            return 1;
        }
    }
    if (runner->raw_falls < 2u || runner->model.mode != TWX_BEACON_MODE_TITLE ||
        runner->model.target != 0xFFu || runner->model.collected != 0u ||
        runner->complete_crop_frames == 0u) {
        return fail(runner, "normal reset-vector boot did not reach a complete title frame within its declared budget");
    }
    return check_guest_state(runner);
}

static int run_board(uint8_t board_id, const char *path, int title_row_only)
{
    uint8_t image[TWX_BEACON_F4_BANKS * TWX_BEACON_BANK_SIZE];
    const twx_beacon_board_contract *board = &twx_beacon_boards[board_id];
    const size_t extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    const twx_cartridge_id cartridge = board_id == TWX_BEACON_BOARD_F6_16K
        ? TWX_CART_BANKED_F6_16K : TWX_CART_BANKED_F4_32K;
    beacon_runner runner;

    memset(&runner, 0, sizeof(runner));
    runner.board_id = board_id;
    runner.title_row_only = title_row_only;
    runner.raw_frame = -1;
    twx_beacon_boot(&runner.model, board_id);
    if (!read_image(path, image, extent)) {
        return fail(&runner, "CONTENT_INPUT_FAILURE: image does not match the explicit board extent");
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &runner.machine) != TWX_OK ||
        runner.machine == NULL) {
        twx_machine_destroy(runner.machine);
        return fail(&runner, "HARNESS_FAILURE: fresh NTSC Color machine creation failed");
    }
    if (twx_machine_load_cartridge(runner.machine, cartridge, image, extent) !=
        TWX_OK) {
        twx_machine_destroy(runner.machine);
        return fail(&runner, "CONTENT_INPUT_FAILURE: explicit board load was refused");
    }
    if (boot_and_anchor(&runner) != 0) {
        twx_machine_destroy(runner.machine);
        return 1;
    }
    if (runner.title_row_only) {
        unsigned title_row;
        for (title_row = 0u; title_row < 18u; ++title_row) {
            if (runner.title_heading_coverage[title_row] !=
                TWX_BEACON_CROP_WIDTH) {
                const int result = fail(&runner,
                    "MISSING_OUTPUT: title heading row coverage was incomplete");
                twx_machine_destroy(runner.machine);
                return result;
            }
            if (runner.title_start_coverage[title_row] !=
                TWX_BEACON_CROP_WIDTH) {
                const int result = fail(&runner,
                    "MISSING_OUTPUT: title start row coverage was incomplete");
                twx_machine_destroy(runner.machine);
                return result;
            }
        }
        (void)printf("BEACON_TITLE_RASTER_PASS board=%s frame_span=%" PRIu64
                     " heading_rows=62-79 start_rows=101-118"
                     " samples_per_row=%u"
                     " row107=%u row108=%u row109=%u crop_samples=%" PRIu64
                     " pcm_samples=%" PRIu64 "\n",
                     board->name, runner.last_frame_span,
                     (unsigned)TWX_BEACON_CROP_WIDTH,
                     runner.title_row_coverage[0],
                     runner.title_row_coverage[1],
                     runner.title_row_coverage[2],
                     runner.total_crop_samples, runner.total_pcm_samples);
        twx_machine_destroy(runner.machine);
        return 0;
    }
    if (run_control_scenario(&runner) != 0 || run_frozen_route(&runner) != 0) {
        twx_machine_destroy(runner.machine);
        return 1;
    }
    (void)printf("BEACON_ROUTE_PASS board=%s stages=%u checkpoints=%u route_frames=%u guest_clocks=%" PRIu64 " crop_frames=%" PRIu64 " crop_samples=%" PRIu64 " audio_windows=%" PRIu64 " pcm_samples=%" PRIu64 " native_boundaries=%" PRIu64 " raw_falls=%" PRIu64 "\n",
                 board->name, (unsigned)board->target_count,
                 runner.route_checkpoints, runner.route_frames, runner.now,
                 runner.complete_crop_frames, runner.total_crop_samples,
                 runner.active_pcm_windows + runner.quiet_pcm_windows,
                 runner.total_pcm_samples, runner.reported_boundaries,
                 runner.raw_falls);
    twx_machine_destroy(runner.machine);
    return 0;
}

int main(int argc, char **argv)
{
    uint8_t board_id;
    const char *board_argument;
    const char *image_path;
    int title_row_only = 0;

    if (argc == 4 && strcmp(argv[1], "--title-row") == 0) {
        title_row_only = 1;
        board_argument = argv[2];
        image_path = argv[3];
    } else if (argc == 3) {
        board_argument = argv[1];
        image_path = argv[2];
    } else {
        (void)fprintf(stderr,
                      "usage: beacon_relay_fixture_run [--title-row] <f6-16k|f4-32k> <image>\n");
        return 2;
    }
    if (strcmp(board_argument, "f6-16k") == 0) {
        board_id = TWX_BEACON_BOARD_F6_16K;
    } else if (strcmp(board_argument, "f4-32k") == 0) {
        board_id = TWX_BEACON_BOARD_F4_32K;
    } else {
        (void)fprintf(stderr, "CONTENT_INPUT_FAILURE: unknown explicit board selector\n");
        return 2;
    }
    {
        return run_board(board_id, image_path, title_row_only);
    }
}
