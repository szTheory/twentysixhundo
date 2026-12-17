#include "app.h"
#include "host.h"
#include "video.h"
#include "beacon_relay/route_model.h"

#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

#define SAMPLE_UNITS UINT64_C(39375000)
#define CLOCK_UNITS UINT64_C(528000)
#define CLOCKS_PER_SECOND UINT64_C(39375000)
#define NS_DENOMINATOR UINT64_C(11000000000)
#define MAX_GUEST_CLOCKS ((uint64_t)TWX_BEACON_BOOT_BUDGET_CC + \
    (uint64_t)(TWX_BEACON_MAX_ROUTE_FRAMES + 2u) * TWX_BEACON_FRAME_CC)
#define MAX_ADVANCE_TURNS ((MAX_GUEST_CLOCKS + TWX_BEACON_CHUNK_CC - 1u) / \
    TWX_BEACON_CHUNK_CC + 1u)
#define MAX_EVENT_TURNS (4u * TWX_BEACON_MAX_ROUTE_FRAMES + 32u)
#define MAX_TURNS (MAX_ADVANCE_TURNS + MAX_EVENT_TURNS)
#define MAX_CAPTURED_CUE_SAMPLES 4096u

typedef enum beacon_fault {
    BEACON_FAULT_NONE = 0,
    BEACON_FAULT_STALLED_PROGRESS,
    BEACON_FAULT_WRONG_STATE,
    BEACON_FAULT_WRONG_PICTURE,
    BEACON_FAULT_WRONG_AUDIO,
    BEACON_FAULT_MISSING_PICTURE,
    BEACON_FAULT_MISSING_AUDIO
} beacon_fault;

typedef struct beacon_run {
    twx_host host;
    twx_app app;
    twx_cli cli;
    twx_beacon_state model;
    uint8_t board_id;
    uint64_t fake_now_ns;
    uint64_t turns;
    uint64_t advance_turns;
    uint64_t route_frames;
    uint64_t route_checkpoints;
    uint64_t last_fall_clock;
    uint64_t last_presented_generation;
    uint64_t picture_checks;
    uint64_t present_calls;
    uint64_t pcm_submitted;
    uint64_t audio_epoch_at_open;
    uint64_t cue_capture_first;
    uint64_t cue_capture_end;
    uint64_t cue_compare_first;
    uint64_t cue_compare_end;
    uint64_t cue_window_start_units;
    uint64_t cue_window_end_units;
    uint64_t cue_start_clock;
    size_t cue_captured;
    float cue_samples[MAX_CAPTURED_CUE_SAMPLES];
    twx_beacon_state cue_model;
    bool host_open;
    bool app_attempted;
    bool cue_configured;
    bool present_armed;
    bool readback_seen;
    bool fault_armed;
    bool title_checked;
    bool completion_checked;
    bool boundary_controls_passed;
    bool active_checked[TWX_BEACON_F4_BANKS];
    bool failed;
    bool cleanup_failed;
    beacon_fault fault;
    const char *checkpoint;
    twx_beacon_state render_model;
    uint64_t render_generation;
} beacon_run;

static beacon_run *active_run;

static bool route_fail(beacon_run *run, const char *kind,
                       const char *checkpoint, const char *format, ...)
{
    va_list args;
    if (run == NULL || !run->failed) {
        const char *board = run != NULL && run->board_id < TWX_BEACON_BOARD_COUNT
            ? twx_beacon_boards[run->board_id].name : "unknown";
        (void)fprintf(stderr, "%s: board=%s checkpoint=%s ", kind, board,
                      checkpoint != NULL ? checkpoint : "setup");
        va_start(args, format);
        (void)vfprintf(stderr, format, args);
        va_end(args);
        (void)fputc('\n', stderr);
    }
    if (run != NULL) run->failed = true;
    return false;
}

static void cleanup_fail(beacon_run *run, const char *detail)
{
    const char *board = run != NULL && run->board_id < TWX_BEACON_BOARD_COUNT
        ? twx_beacon_boards[run->board_id].name : "unknown";
    (void)fprintf(stderr,
        "HARNESS_FAILURE: board=%s checkpoint=cleanup %s\n", board, detail);
    if (run != NULL) {
        run->cleanup_failed = true;
        run->failed = true;
    }
}

static bool fault_is_first_active_picture(const beacon_run *run)
{
    return run != NULL && run->render_model.mode == TWX_BEACON_MODE_ACTIVE &&
        run->render_model.collected == 0u;
}

static uint64_t ceil_div(uint64_t numerator, uint64_t denominator)
{
    return numerator / denominator + (numerator % denominator != 0u);
}

static bool publication_generation_is_fresh(uint64_t generation,
                                            uint64_t last_accepted)
{
    return generation > last_accepted;
}

static bool cue_sample_interval_is_within_window(uint64_t sample_index,
                                                 uint64_t window_start_units,
                                                 uint64_t window_end_units)
{
    uint64_t begin;
    uint64_t end;
    if (sample_index > UINT64_MAX / SAMPLE_UNITS) return false;
    begin = sample_index * SAMPLE_UNITS;
    if (begin > UINT64_MAX - SAMPLE_UNITS) return false;
    end = begin + SAMPLE_UNITS;
    return begin >= window_start_units && end <= window_end_units;
}

static bool beacon_boundary_controls_pass(beacon_run *run)
{
    const uint64_t window_start = UINT64_C(2) * SAMPLE_UNITS;
    const uint64_t window_end = UINT64_C(4) * SAMPLE_UNITS;
    if (publication_generation_is_fresh(UINT64_C(73), UINT64_C(73)) ||
        !publication_generation_is_fresh(UINT64_C(74), UINT64_C(73))) {
        return route_fail(run, "HARNESS_FAILURE", "boundary controls",
                          "publication generation freshness control failed");
    }
    if (!cue_sample_interval_is_within_window(UINT64_C(2), window_start,
                                               window_end) ||
        !cue_sample_interval_is_within_window(UINT64_C(3), window_start,
                                               window_end) ||
        cue_sample_interval_is_within_window(UINT64_C(1), window_start,
                                              window_end) ||
        cue_sample_interval_is_within_window(UINT64_C(3), window_start,
                                              window_end - 1u) ||
        cue_sample_interval_is_within_window(UINT64_C(4), window_start,
                                              window_end)) {
        return route_fail(run, "HARNESS_FAILURE", "boundary controls",
                          "whole PCM interval cue-window control failed");
    }
    run->boundary_controls_passed = true;
    return true;
}

static uint64_t ns_for_guest_clock(uint64_t guest_clock)
{
    const uint64_t numerator = guest_clock * NS_DENOMINATOR;
    return ceil_div(numerator, CLOCKS_PER_SECOND);
}

static uint64_t guest_trailing_offset(const beacon_run *run)
{
    return (uint64_t)run->host.presentation.row * TWX_BEACON_CLOCKS_PER_LINE +
        run->host.presentation.h;
}

static bool infer_last_fall(beacon_run *run, uint64_t *fall)
{
    const uint64_t offset = guest_trailing_offset(run);
    const uint64_t boundaries = run->host.presentation.boundaries;
    const uint64_t current = run->host.guest_cc;
    uint64_t prior_span;
    uint64_t first_fall;
    if (boundaries == 0u || offset == 0u || offset >= TWX_BEACON_FRAME_CC ||
        current < offset || boundaries - 1u > UINT64_MAX / TWX_BEACON_FRAME_CC) {
        return route_fail(run, "FRAME_MISMATCH", "frame anchor",
                          "publication boundary count or trailing raster position is invalid");
    }
    prior_span = (boundaries - 1u) * TWX_BEACON_FRAME_CC;
    if (current - offset < prior_span) {
        return route_fail(run, "FRAME_MISMATCH", "frame anchor",
                          "qualified boundary count exceeds the observed guest timeline");
    }
    first_fall = current - offset - prior_span;
    *fall = first_fall + prior_span;
    return true;
}

static bool fake_events(void *context, twx_host *host)
{
    beacon_run *run = context;
    return twx_sdl_events(host, &run->app, NULL);
}

static bool fake_audio(void *context, twx_host *host, bool submit)
{
    beacon_run *run = context;
    return twx_app_audio(&run->app, host, submit);
}

static uint64_t fake_now(void *context)
{
    return ((beacon_run *)context)->fake_now_ns;
}

static uint64_t fake_frequency(void *context)
{
    (void)context;
    return UINT64_C(1000000000);
}

static void fake_sleep(void *context, uint64_t nanoseconds)
{
    (void)context;
    (void)nanoseconds;
}

static bool turn(beacon_run *run)
{
    const twx_turn_ops operations = {
        fake_now, fake_frequency, fake_events, fake_audio, fake_sleep, run
    };
    if (++run->turns > MAX_TURNS) {
        return route_fail(run, "NO_PROGRESS", run->checkpoint,
                          "host turn bound derived from route and chunk limits was exceeded");
    }
    if (!twx_host_turn(&run->host, &operations)) {
        return route_fail(run, "GUEST_STOP", run->checkpoint,
                          "production host turn stopped (error=%u)",
                          (unsigned)run->host.error);
    }
    if (run->host.stopped || run->host.overruns != 0u ||
        run->host.audio_epoch != run->audio_epoch_at_open ||
        run->app.audio_epoch != run->audio_epoch_at_open) {
        return route_fail(run, "HARNESS_FAILURE", run->checkpoint,
                          "host stopped, rebased pacing, or reset the PCM epoch");
    }
    return true;
}

static bool advance_clocks(beacon_run *run, uint64_t clocks)
{
    const uint64_t target = run->host.guest_cc + clocks;
    if (target > MAX_GUEST_CLOCKS || run->host.debt != 0u) {
        return route_fail(run, "NO_PROGRESS", run->checkpoint,
                          "guest-time bound or drained-debt precondition failed");
    }
    while (run->host.guest_cc < target) {
        uint64_t next = run->host.guest_cc + TWX_BEACON_CHUNK_CC;
        if (next > target) next = target;
        if (run->fault == BEACON_FAULT_STALLED_PROGRESS && run->fault_armed) {
            run->fault_armed = false;
        } else {
            run->fake_now_ns = ns_for_guest_clock(next);
        }
        ++run->advance_turns;
        if (run->advance_turns > MAX_ADVANCE_TURNS || !turn(run)) return false;
        if (run->host.guest_cc != next || run->host.debt != 0u ||
            run->host.remainder >= NS_DENOMINATOR) {
            return route_fail(run, "NO_PROGRESS", run->checkpoint,
                              "inverse rational host clock did not drain exactly the requested chunk");
        }
    }
    return run->host.guest_cc == target;
}

static bool zero_elapsed_turn(beacon_run *run)
{
    const uint64_t guest = run->host.guest_cc;
    const uint64_t calls = run->host.calls;
    const uint64_t frames = run->host.presentation.frames;
    const uint64_t boundaries = run->host.presentation.boundaries;
    const uint64_t now = run->fake_now_ns;
    if (run->host.debt != 0u || !turn(run)) return false;
    if (run->host.guest_cc != guest || run->host.calls != calls ||
        run->host.presentation.frames != frames ||
        run->host.presentation.boundaries != boundaries ||
        run->fake_now_ns != now || run->host.debt != 0u) {
        return route_fail(run, "INPUT_MISMATCH", run->checkpoint,
                          "zero-elapsed event turn advanced guest time or published output");
    }
    return true;
}

static uint8_t held_buttons(const twx_input *input)
{
    uint8_t buttons = 0u;
    if (input->joystick_left) buttons |= TWX_BEACON_INPUT_LEFT;
    if (input->joystick_right) buttons |= TWX_BEACON_INPUT_RIGHT;
    if (input->joystick_fire) buttons |= TWX_BEACON_INPUT_FIRE;
    return buttons;
}

static bool input_matches(const twx_input *actual, uint8_t buttons, bool reset)
{
    return actual->joystick_left == ((buttons & TWX_BEACON_INPUT_LEFT) != 0u) &&
        actual->joystick_right == ((buttons & TWX_BEACON_INPUT_RIGHT) != 0u) &&
        actual->joystick_fire == ((buttons & TWX_BEACON_INPUT_FIRE) != 0u) &&
        actual->console_reset == reset && !actual->joystick_up &&
        !actual->joystick_down && !actual->console_select;
}

static bool push_key(beacon_run *run, SDL_Scancode scancode, bool down)
{
    SDL_Event event = {0};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = scancode;
    event.key.down = down;
    event.key.repeat = false;
    return twx_sdl_push(&event, SDL_PushEvent) ||
        route_fail(run, "INPUT_MISMATCH", run->checkpoint,
                   "SDL refused or filtered a queued key transition");
}

static bool set_input(beacon_run *run, uint8_t buttons, bool reset)
{
    static const struct { uint8_t bit; SDL_Scancode key; } keys[] = {
        {TWX_BEACON_INPUT_LEFT, SDL_SCANCODE_LEFT},
        {TWX_BEACON_INPUT_RIGHT, SDL_SCANCODE_RIGHT},
        {TWX_BEACON_INPUT_FIRE, SDL_SCANCODE_SPACE}
    };
    const uint8_t previous = held_buttons(&run->host.input);
    const bool previous_reset = run->host.input.console_reset;
    unsigned i;
    for (i = 0u; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        if ((previous & keys[i].bit) != 0u && (buttons & keys[i].bit) == 0u &&
            !push_key(run, keys[i].key, false)) return false;
    }
    if (previous_reset && !reset && !push_key(run, SDL_SCANCODE_R, false)) return false;
    for (i = 0u; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        if ((previous & keys[i].bit) == 0u && (buttons & keys[i].bit) != 0u &&
            !push_key(run, keys[i].key, true)) return false;
    }
    if (!previous_reset && reset && !push_key(run, SDL_SCANCODE_R, true)) return false;
    if (!zero_elapsed_turn(run)) return false;
    if (!input_matches(&run->host.input, buttons, reset)) {
        return route_fail(run, "INPUT_MISMATCH", run->checkpoint,
                          "production event pump mapped the queued controls incorrectly");
    }
    return true;
}

static bool check_guest_state(beacon_run *run)
{
    uint8_t ram[TWX_BEACON_CELL_COUNT];
    unsigned cell;
    if (twx_machine_read_riot_ram(run->host.machine, 0u, ram, sizeof(ram)) != TWX_OK) {
        return route_fail(run, "HARNESS_FAILURE", run->checkpoint,
                          "public RIOT RAM read was refused");
    }
    for (cell = 0u; cell < TWX_BEACON_CELL_COUNT; ++cell) {
        uint8_t expected = twx_beacon_ram_cell(&run->model, (uint8_t)cell);
        if (run->fault == BEACON_FAULT_WRONG_STATE &&
            strcmp(run->checkpoint, "fresh title start") == 0 &&
            cell == TWX_BEACON_CELL_CURSOR) {
            expected ^= 1u;
        }
        if (ram[cell] != expected) {
            const char *kind = cell == TWX_BEACON_CELL_MARKER ? "BANK_MISMATCH" :
                cell == TWX_BEACON_CELL_TARGET ? "TARGET_MISMATCH" : "STATE_MISMATCH";
            return route_fail(run, kind, run->checkpoint,
                              "frame=%" PRIu64 " cell=%u expected=0x%02x actual=0x%02x",
                              run->route_frames, cell, expected, ram[cell]);
        }
    }
    return true;
}

static bool argb_for_code(uint8_t code, uint32_t *argb)
{
    switch (code) {
    case TWX_BEACON_CODE_BLACK: *argb = UINT32_C(0xff000000); break;
    case TWX_BEACON_CODE_SECONDARY: *argb = UINT32_C(0xffb0d8ff); break;
    case TWX_BEACON_CODE_CURSOR: *argb = UINT32_C(0xfffff0a0); break;
    case TWX_BEACON_CODE_TARGET: *argb = UINT32_C(0xffffb0ff); break;
    default: return false;
    }
    return true;
}

static bool readback_picture(beacon_run *run, SDL_Renderer *renderer)
{
    SDL_FRect area;
    SDL_Surface *surface;
    bool restored;
    int x, y;
    if (!run->present_armed ||
        !publication_generation_is_fresh(run->render_generation,
                                         run->last_presented_generation) ||
        run->host.presentation.frames != run->render_generation) {
        return route_fail(run, "MISSING_OUTPUT", run->checkpoint,
                          "renderer present was stale or had no scheduled model owner");
    }
    int logical_w = 0, logical_h = 0;
    SDL_RendererLogicalPresentation logical_mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    if (!SDL_GetRenderLogicalPresentation(renderer, &logical_w, &logical_h,
            &logical_mode) ||
        !SDL_GetRenderLogicalPresentationRect(renderer, &area) ||
        !isfinite(area.x) || !isfinite(area.y) ||
        !isfinite(area.w) || !isfinite(area.h) ||
        area.w <= 0.0f || area.h <= 0.0f) {
        return route_fail(run, "MISSING_OUTPUT", run->checkpoint,
                          "software renderer did not report a logical content rectangle");
    }
    if (!SDL_SetRenderLogicalPresentation(renderer, 640, 480,
            SDL_LOGICAL_PRESENTATION_DISABLED)) {
        return route_fail(run, "MISSING_OUTPUT", run->checkpoint,
                          "software renderer could not expose the full target for readback");
    }
    surface = SDL_RenderReadPixels(renderer, NULL);
    restored = SDL_SetRenderLogicalPresentation(renderer, logical_w, logical_h,
        logical_mode);
    if (surface == NULL || !restored) {
        if (surface != NULL) SDL_DestroySurface(surface);
        return route_fail(run, "MISSING_OUTPUT", run->checkpoint,
                          "software renderer readback or logical-presentation restore failed");
    }
    if (area.x < 0.0f || area.y < 0.0f || area.x + area.w > (float)surface->w + 1.0f ||
        area.y + area.h > (float)surface->h + 1.0f) {
        SDL_DestroySurface(surface);
        return route_fail(run, "PICTURE_MISMATCH", run->checkpoint,
                          "logical content rectangle lies outside the physical readback surface");
    }
    for (y = 0; y < TWX_BEACON_CROP_HEIGHT; ++y) {
        const float center_y = area.y + area.h * ((float)y + 0.5f) /
            (float)TWX_BEACON_CROP_HEIGHT;
        const int sample_y = (int)floorf(center_y);
        for (x = 0; x < TWX_BEACON_CROP_WIDTH; ++x) {
            const float center_x = area.x + area.w * ((float)x + 0.5f) /
                (float)TWX_BEACON_CROP_WIDTH;
            const int sample_x = (int)floorf(center_x);
            Uint8 red, green, blue, alpha;
            uint32_t expected, actual;
            const uint8_t code = twx_beacon_color_at(&run->render_model, x, y);
            if (!argb_for_code(code, &expected)) {
                SDL_DestroySurface(surface);
                return route_fail(run, "PICTURE_MISMATCH", run->checkpoint,
                                  "route model emitted unknown raster code 0x%02x at source pixel (%d,%d)",
                                  code, x, y);
            }
            if (run->fault == BEACON_FAULT_WRONG_PICTURE &&
                fault_is_first_active_picture(run) && x == 74 && y == 35) {
                expected ^= UINT32_C(1);
            }
            if (center_x < area.x || center_x >= area.x + area.w ||
                center_y < area.y || center_y >= area.y + area.h ||
                sample_x < 0 || sample_x >= surface->w || sample_y < 0 ||
                sample_y >= surface->h) {
                SDL_DestroySurface(surface);
                return route_fail(run, "PICTURE_MISMATCH", run->checkpoint,
                                  "logical content sample (%d,%d) lies outside readback surface at source pixel (%d,%d)",
                                  sample_x, sample_y, x, y);
            }
            if (!SDL_ReadSurfacePixel(surface, sample_x, sample_y,
                    &red, &green, &blue, &alpha)) {
                SDL_DestroySurface(surface);
                return route_fail(run, "PICTURE_MISMATCH", run->checkpoint,
                                  "could not read logical content sample (%d,%d) at source pixel (%d,%d)",
                                  sample_x, sample_y, x, y);
            }
            actual = ((uint32_t)alpha << 24) | ((uint32_t)red << 16) |
                ((uint32_t)green << 8) | blue;
            if (actual != expected || alpha != 255u) {
                SDL_DestroySurface(surface);
                return route_fail(run, "PICTURE_MISMATCH", run->checkpoint,
                                  "fresh full-crop readback differs at source pixel (%d,%d)", x, y);
            }
        }
    }
    SDL_DestroySurface(surface);
    run->readback_seen = true;
    ++run->picture_checks;
    return true;
}

static bool observed_present(SDL_Renderer *renderer)
{
    const bool omit_readback = active_run != NULL &&
        active_run->fault == BEACON_FAULT_MISSING_PICTURE &&
        fault_is_first_active_picture(active_run);
    bool readback_ok = active_run != NULL && (omit_readback ||
        readback_picture(active_run, renderer));
    bool present_ok = SDL_RenderPresent(renderer);
    if (active_run != NULL) {
        if (!present_ok) {
            (void)route_fail(active_run, "MISSING_OUTPUT", active_run->checkpoint,
                             "real SDL_RenderPresent failed after software readback");
        } else {
            ++active_run->present_calls;
        }
    }
    return readback_ok && present_ok;
}

static bool present_checkpoint(beacon_run *run,
                               const twx_beacon_state *model,
                               const char *checkpoint)
{
    const uint64_t previous_reads = run->picture_checks;
    const uint64_t previous_presents = run->present_calls;
    run->checkpoint = checkpoint;
    run->render_model = *model;
    run->render_generation = run->host.presentation.frames;
    run->present_armed = true;
    run->readback_seen = false;
    if (!publication_generation_is_fresh(run->render_generation,
                                         run->last_presented_generation) ||
        !twx_video_draw(&run->app.video, &run->host.presentation) ||
        !twx_video_present(&run->app.video)) {
        run->present_armed = false;
        if (!run->failed) {
            (void)route_fail(run, "MISSING_OUTPUT", checkpoint,
                             "production draw/present path failed");
        }
        return false;
    }
    run->present_armed = false;
    if (!run->readback_seen || run->picture_checks != previous_reads + 1u ||
        run->present_calls != previous_presents + 1u) {
        return route_fail(run, "MISSING_OUTPUT", checkpoint,
                          "checkpoint did not perform one fresh readback and real present");
    }
    run->last_presented_generation = run->render_generation;
    return true;
}

static bool captured_put_audio(SDL_AudioStream *stream, const void *data, int bytes)
{
    size_t count, index;
    const float *samples = data;
    bool forwarded;
    if (active_run == NULL || bytes < 0 || bytes % (int)sizeof(float) != 0 ||
        data == NULL || (uintptr_t)data % _Alignof(float) != 0u) {
        if (active_run != NULL) {
            (void)route_fail(active_run, "PCM_MISMATCH", active_run->checkpoint,
                             "submitted PCM pointer or byte extent is invalid");
        }
        return false;
    }
    count = (size_t)bytes / sizeof(float);
    if (count == 0u || count > 64u || active_run->app.submitted != active_run->pcm_submitted ||
        active_run->pcm_submitted > UINT64_MAX - count) {
        (void)route_fail(active_run, "PCM_MISMATCH", active_run->checkpoint,
                         "submitted float count is empty, oversized, or discontinuous");
        return false;
    }
    for (index = 0u; index < count; ++index) {
        const uint64_t sample_index = active_run->pcm_submitted + index;
        if (!isfinite(samples[index]) || samples[index] < -0.5f || samples[index] > 0.5f) {
            (void)route_fail(active_run, "PCM_MISMATCH", active_run->checkpoint,
                             "submitted sample is non-finite or outside the production bound");
        }
        if (active_run->cue_configured && sample_index >= active_run->cue_capture_first &&
            sample_index < active_run->cue_capture_end &&
            !(active_run->fault == BEACON_FAULT_MISSING_AUDIO &&
              cue_sample_interval_is_within_window(sample_index,
                  active_run->cue_window_start_units,
                  active_run->cue_window_end_units))) {
            const uint64_t offset = sample_index - active_run->cue_capture_first;
            if (offset >= MAX_CAPTURED_CUE_SAMPLES || offset != active_run->cue_captured) {
                (void)route_fail(active_run, "PCM_MISMATCH", active_run->checkpoint,
                                 "cue capture is out of bounds or has a missing submitted sample");
            } else {
                active_run->cue_samples[offset] = samples[index];
                ++active_run->cue_captured;
            }
        }
    }
    active_run->pcm_submitted += count;
    forwarded = SDL_PutAudioStreamData(stream, data, bytes);
    if (!forwarded) {
        (void)route_fail(active_run, "PCM_MISMATCH", active_run->checkpoint,
                         "real SDL_PutAudioStreamData rejected the captured buffer");
    }
    return forwarded;
}

static bool configure_cue_capture(beacon_run *run, uint64_t collection_clock)
{
    const uint64_t warm_clock = collection_clock + TWX_BEACON_ROW140_START_CC;
    const uint64_t window_clock = collection_clock +
        3u * TWX_BEACON_FRAME_CC + TWX_BEACON_ROW140_START_CC;
    const uint64_t cue_end_clock = collection_clock +
        (uint64_t)TWX_BEACON_CUE_FRAMES * TWX_BEACON_FRAME_CC;
    const uint64_t warm_units = warm_clock * CLOCK_UNITS;
    const uint64_t window_start_units = window_clock * CLOCK_UNITS;
    const uint64_t window_end_units =
        (window_clock + TWX_BEACON_AUDIO_WINDOW_CC) * CLOCK_UNITS;
    const uint64_t cue_end_units = cue_end_clock * CLOCK_UNITS;
    if (run->cue_configured || window_clock + TWX_BEACON_AUDIO_WINDOW_CC > cue_end_clock) {
        return route_fail(run, "PCM_MISMATCH", "collection cue",
                          "the selected row-140 window is outside the stable six-frame cue");
    }
    run->cue_capture_first = ceil_div(warm_units, SAMPLE_UNITS);
    run->cue_capture_end = window_end_units / SAMPLE_UNITS;
    run->cue_compare_first = ceil_div(window_start_units, SAMPLE_UNITS);
    run->cue_compare_end = window_end_units / SAMPLE_UNITS;
    run->cue_window_start_units = window_start_units;
    run->cue_window_end_units = window_end_units;
    run->cue_start_clock = collection_clock;
    if (run->cue_capture_end <= run->cue_capture_first ||
        run->cue_compare_end <= run->cue_compare_first ||
        run->cue_capture_end - run->cue_capture_first > MAX_CAPTURED_CUE_SAMPLES ||
        (run->cue_capture_end * SAMPLE_UNITS) > cue_end_units) {
        return route_fail(run, "PCM_MISMATCH", "collection cue",
                          "no bounded whole output intervals fit the cue and comparison windows");
    }
    run->cue_model = run->model;
    run->cue_model.cue_frames = 1u;
    run->cue_configured = true;
    return true;
}

/* Independent integer model of the documented core output stage: a 64-phase,
 * 16-tap Q23 impulse-ring resampler (exact rational accumulator), a Q30
 * high-pass/DC blocker with pole 1,070,934,451, then nearest rounding and an
 * int16 clamp. The coefficient table is regenerated here from the documented
 * Kaiser-beta8 cell-integral recipe with Simpson quadrature and the exact Q23
 * row-sum correction; nothing is copied from the emulator or from a capture. */
#define CUE_PHASES 64u
#define CUE_TAPS 16u
#define CUE_STEP UINT32_C(528000)
#define CUE_DENOMINATOR UINT32_C(39375000)
#define CUE_Q23 INT64_C(8388608)
#define CUE_Q30 INT64_C(1073741824)
#define CUE_DC_POLE INT64_C(1070934451)
#define CUE_LEVEL_GAIN 612
#define CUE_INTEGRATION_STEPS 2000u
#define CUE_PI 3.14159265358979323846

typedef struct cue_stage {
    uint32_t phase;
    int64_t ring[CUE_TAPS];
    int64_t dc_previous_input;
    int64_t dc_previous_output;
} cue_stage;

static int32_t cue_kernel[CUE_PHASES][CUE_TAPS];
static bool cue_kernel_ready;

static double cue_bessel_i0(double x)
{
    double sum = 1.0;
    double term = 1.0;
    unsigned k = 0u;
    while (k < 200u) {
        ++k;
        term *= (x * x) / (4.0 * (double)k * (double)k);
        sum += term;
        if (term < 1e-18 * sum) break;
    }
    return sum;
}

static double cue_kernel_integrand(double x)
{
    double sinc;
    double window;
    if (x < -7.5 || x > 7.5) return 0.0;
    sinc = x == 0.0 ? 1.0 : sin(CUE_PI * x) / (CUE_PI * x);
    window = cue_bessel_i0(8.0 * sqrt(1.0 - (x / 7.5) * (x / 7.5))) /
        cue_bessel_i0(8.0);
    return sinc * window;
}

static double cue_kernel_integrate(double a, double b)
{
    double h;
    double sum;
    unsigned i;
    if (b <= a) return 0.0;
    h = (b - a) / (double)CUE_INTEGRATION_STEPS;
    sum = cue_kernel_integrand(a) + cue_kernel_integrand(b);
    for (i = 1u; i < CUE_INTEGRATION_STEPS; ++i)
        sum += (i % 2u != 0u ? 4.0 : 2.0) *
            cue_kernel_integrand(a + (double)i * h);
    return sum * h / 3.0;
}

static void cue_kernel_init(void)
{
    unsigned p;
    unsigned j;
    if (cue_kernel_ready) return;
    for (p = 0u; p < CUE_PHASES; ++p) {
        int64_t sum = 0;
        for (j = 0u; j < CUE_TAPS; ++j) {
            const double center = (double)j - 7.0 - (double)p / 64.0;
            double a = center - 0.5;
            double b = center + 0.5;
            if (a < -7.5) a = -7.5;
            if (b > 7.5) b = 7.5;
            cue_kernel[p][j] = (int32_t)floor(
                cue_kernel_integrate(a, b) * (double)CUE_Q23 + 0.5);
            sum += cue_kernel[p][j];
        }
        cue_kernel[p][p < CUE_PHASES / 2u ? 7u : 8u] +=
            (int32_t)(CUE_Q23 - sum);
    }
    cue_kernel_ready = true;
}

static int64_t cue_round_nearest(int64_t numerator, int64_t denominator)
{
    const uint64_t magnitude = numerator < 0
        ? UINT64_C(0) - (uint64_t)numerator : (uint64_t)numerator;
    const int64_t rounded = (int64_t)((magnitude + (uint64_t)denominator / 2u) /
        (uint64_t)denominator);
    return numerator < 0 ? -rounded : rounded;
}

static void cue_row(uint32_t phase, int32_t out[CUE_TAPS])
{
    const uint64_t numerator = (uint64_t)phase * CUE_PHASES;
    const uint32_t row = (uint32_t)(numerator / CUE_DENOMINATOR);
    const uint64_t fraction = numerator % CUE_DENOMINATOR;
    int64_t sum = 0;
    unsigned j;
    for (j = 0u; j < CUE_TAPS; ++j) {
        const int32_t current = cue_kernel[row][j];
        const int32_t next = row == CUE_PHASES - 1u
            ? (j == 0u ? 0 : cue_kernel[0][j - 1u])
            : cue_kernel[row + 1u][j];
        out[j] = (int32_t)((int64_t)current + cue_round_nearest(
            ((int64_t)next - (int64_t)current) * (int64_t)fraction,
            (int64_t)CUE_DENOMINATOR));
        sum += out[j];
    }
    out[phase < CUE_DENOMINATOR / 2u ? 7u : 8u] +=
        (int32_t)(CUE_Q23 - sum);
}

static bool cue_stage_push(cue_stage *stage, uint32_t level, int16_t *sample)
{
    int64_t ring_sum = 0;
    int64_t current;
    int64_t previous_current;
    int32_t row[CUE_TAPS];
    unsigned j;
    current = (int64_t)level * CUE_LEVEL_GAIN;
    for (j = 0u; j < CUE_TAPS; ++j) ring_sum += stage->ring[j];
    previous_current = (stage->dc_previous_input / 128 + ring_sum) >> 23;
    if (current != previous_current) {
        const int64_t delta = current - previous_current;
        cue_row(stage->phase, row);
        for (j = 0u; j < CUE_TAPS; ++j)
            stage->ring[j] += delta * (int64_t)row[j];
    }
    stage->phase += CUE_STEP;
    if (stage->phase < CUE_DENOMINATOR) return false;
    stage->phase -= CUE_DENOMINATOR;
    {
        const int64_t integrator =
            stage->dc_previous_input / 128 + stage->ring[0];
        int64_t x;
        int64_t y;
        int64_t feedback;
        int64_t pcm;
        for (j = 0u; j + 1u < CUE_TAPS; ++j)
            stage->ring[j] = stage->ring[j + 1u];
        stage->ring[CUE_TAPS - 1u] = 0;
        x = integrator * 128;
        feedback = (stage->dc_previous_output / CUE_Q30) * CUE_DC_POLE +
            ((stage->dc_previous_output % CUE_Q30) * CUE_DC_POLE) / CUE_Q30;
        y = x - stage->dc_previous_input + feedback;
        stage->dc_previous_input = x;
        stage->dc_previous_output = y;
        pcm = cue_round_nearest(y, CUE_Q30);
        if (pcm > INT16_MAX) pcm = INT16_MAX;
        else if (pcm < INT16_MIN) pcm = INT16_MIN;
        *sample = (int16_t)pcm;
    }
    return true;
}

/* Documented cue level schedule. AUDC0=4/AUDF0=0 are written every frame, so
 * the pulse register is already in its steady state when the cue begins; only
 * AUDV0 steps from 0 to 8 at the line-26 h33 write of the cue's first audible
 * frame. The route model activates the six-frame cue at the collection event,
 * and the collection frame itself is silent, so the authored steady state
 * (`twx_beacon_audio_at`) is exact from that write onward. Every earlier
 * color clock pushed level 0. */
static uint32_t cue_level_at(const beacon_run *run, uint64_t clock)
{
    const uint64_t onset = run->cue_start_clock +
        UINT64_C(26) * TWX_BEACON_CLOCKS_PER_LINE + UINT64_C(33);
    if (clock < onset) return 0u;
    return (uint32_t)twx_beacon_audio_at(&run->cue_model, clock, 0u) +
        (uint32_t)twx_beacon_audio_at(&run->cue_model, clock, 1u);
}

static bool verify_submitted_cue(beacon_run *run)
{
    cue_stage stage;
    uint64_t clock;
    uint64_t emitted;
    uint64_t model_start;
    float actual_min = FLT_MAX;
    float actual_max = -FLT_MAX;
    float expected_min = FLT_MAX;
    float expected_max = -FLT_MAX;
    size_t compared = 0u;
    if (!run->cue_configured || run->cue_captured !=
        run->cue_capture_end - run->cue_capture_first || run->cue_captured == 0u) {
        return route_fail(run, "MISSING_OUTPUT", "collection cue",
                          "bounded cue PCM was not captured contiguously before SDL submission");
    }
    cue_kernel_init();
    /* Start at the first cue write. Every earlier color clock pushed level 0,
     * so the persistent ring and DC words are zero there and only the exact
     * rational phase carries in. */
    model_start = run->cue_start_clock +
        UINT64_C(26) * TWX_BEACON_CLOCKS_PER_LINE + UINT64_C(33);
    memset(&stage, 0, sizeof stage);
    stage.phase = (uint32_t)((model_start * CUE_STEP) % CUE_DENOMINATOR);
    emitted = model_start * CUE_STEP / CUE_DENOMINATOR;
    for (clock = model_start; emitted < run->cue_capture_end; ++clock) {
        int16_t sample;
        const uint32_t level = cue_level_at(run, clock);
        if (!cue_stage_push(&stage, level, &sample)) continue;
        {
            const uint64_t index = emitted++;
            const size_t offset = (size_t)(index - run->cue_capture_first);
            float actual;
            int actual_lsb;
            if (index < run->cue_capture_first || index >= run->cue_capture_end)
                continue;
            if (run->fault == BEACON_FAULT_WRONG_AUDIO &&
                index == run->cue_compare_first) {
                /* The control perturbs exactly one compared sample by 64 LSB,
                 * far beyond the one-LSB model resolution, so it rejects. */
                sample = (int16_t)(sample + 64);
            }
            if (!cue_sample_interval_is_within_window(index,
                    run->cue_window_start_units, run->cue_window_end_units))
                continue;
            actual = run->cue_samples[offset];
            actual_lsb = (int)(actual * 32768.0f);
            if (actual_lsb < (int)sample - 1 || actual_lsb > (int)sample + 1) {
                return route_fail(run, "PCM_MISMATCH", "fourth-frame cue",
                                  "submitted sample index=%" PRIu64
                                  " differs from independent interval/filter model",
                                  index);
            }
            if (actual < actual_min) actual_min = actual;
            if (actual > actual_max) actual_max = actual;
            if ((float)sample / 32768.0f < expected_min)
                expected_min = (float)sample / 32768.0f;
            if ((float)sample / 32768.0f > expected_max)
                expected_max = (float)sample / 32768.0f;
            ++compared;
        }
    }
    if (compared == 0u || actual_max - actual_min < 0.0001f ||
        expected_max - expected_min < 0.0001f) {
        return route_fail(run, "PCM_MISMATCH", "fourth-frame cue",
                          "independently matched submitted cue has no observed waveform variation");
    }
    return true;
}

static uint8_t expected_event_for_leg(const twx_beacon_route_leg *leg,
                                     unsigned pulse,
                                     const twx_beacon_board_contract *board)
{
    if (pulse + 1u != leg->pulses) return TWX_BEACON_EVENT_NONE;
    return leg->checkpoint == board->target_count
        ? TWX_BEACON_EVENT_COMPLETE : TWX_BEACON_EVENT_COLLECT;
}

static bool maybe_present_model(beacon_run *run,
                                const twx_beacon_state *picture)
{
    const twx_beacon_board_contract *board = &twx_beacon_boards[run->board_id];
    if (picture->mode == TWX_BEACON_MODE_TITLE && !run->title_checked) {
        if (!present_checkpoint(run, picture, "title")) return false;
        run->title_checked = true;
    } else if (picture->mode == TWX_BEACON_MODE_ACTIVE &&
               picture->collected < board->target_count &&
               !run->active_checked[picture->collected]) {
        char label[40];
        (void)snprintf(label, sizeof(label), "active stage %u",
                       (unsigned)picture->collected + 1u);
        if (!present_checkpoint(run, picture, label)) return false;
        run->active_checked[picture->collected] = true;
    } else if (picture->mode == TWX_BEACON_MODE_COMPLETE &&
               !run->completion_checked) {
        if (!present_checkpoint(run, picture, "completion")) return false;
        run->completion_checked = true;
    }
    return true;
}

static bool scheduled_frame(beacon_run *run, uint8_t buttons, bool reset,
                            uint8_t expected_event, bool count_route)
{
    const twx_beacon_state picture = run->model;
    const uint64_t before_frames = run->host.presentation.frames;
    const uint64_t before_boundaries = run->host.presentation.boundaries;
    const uint64_t next_fall = run->last_fall_clock + TWX_BEACON_FRAME_CC;
    const uint8_t actual_event = twx_beacon_step(&run->model,
        (twx_beacon_input){buttons, (uint8_t)(reset ? 1u : 0u)});
    if (actual_event != expected_event) {
        return route_fail(run, "STATE_MISMATCH", run->checkpoint,
                          "modeled event expected=%u actual=%u",
                          expected_event, actual_event);
    }
    if (actual_event == TWX_BEACON_EVENT_COLLECT ||
        actual_event == TWX_BEACON_EVENT_COMPLETE) {
        ++run->route_checkpoints;
        if (run->model.collected == 1u && !run->cue_configured &&
            !configure_cue_capture(run, next_fall)) return false;
    }
    if (count_route && ++run->route_frames > TWX_BEACON_MAX_ROUTE_FRAMES) {
        return route_fail(run, "NO_PROGRESS", run->checkpoint,
                          "scheduled guest frame count exceeded the frozen route bound");
    }
    if (run->host.guest_cc != run->last_fall_clock + TWX_BEACON_FRAME_CC - 1u) {
        return route_fail(run, "FRAME_MISMATCH", run->checkpoint,
                          "input turn was not aligned one color clock before guest frame logic");
    }
    if (!advance_clocks(run, TWX_BEACON_FRAME_CC)) return false;
    if (run->host.presentation.frames != before_frames + 1u ||
        run->host.presentation.boundaries != before_boundaries + 1u ||
        run->host.native_boundaries != run->host.presentation.boundaries) {
        return route_fail(run, "MISSING_OUTPUT", run->checkpoint,
                          "scheduled frame did not publish exactly one complete fresh boundary");
    }
    {
        uint64_t observed_fall;
        if (!infer_last_fall(run, &observed_fall) || observed_fall != next_fall) {
            return route_fail(run, "FRAME_MISMATCH", run->checkpoint,
                              "observed falling-sync boundary differs from the scheduled guest endpoint");
        }
        run->last_fall_clock = observed_fall;
    }
    if (!check_guest_state(run) || !maybe_present_model(run, &picture)) return false;
    return true;
}

static bool align_before_next_frame(beacon_run *run)
{
    const uint64_t target = run->last_fall_clock + TWX_BEACON_FRAME_CC - 1u;
    const uint64_t boundaries = run->host.presentation.boundaries;
    const uint64_t frames = run->host.presentation.frames;
    if (run->host.guest_cc > target || !advance_clocks(run, target - run->host.guest_cc)) {
        return route_fail(run, "FRAME_MISMATCH", "frame alignment",
                          "next input boundary is behind guest time or could not be reached");
    }
    if (run->host.presentation.boundaries != boundaries ||
        run->host.presentation.frames != frames) {
        return route_fail(run, "FRAME_MISMATCH", "frame alignment",
                          "alignment unexpectedly crossed a falling-sync publication boundary");
    }
    return true;
}

static bool boot_and_anchor(beacon_run *run)
{
    const uint64_t guest_start = run->host.guest_cc;
    twx_beacon_boot(&run->model, run->board_id);
    run->checkpoint = "neutral boot";
    while (run->host.presentation.frames == 0u &&
           run->host.guest_cc - guest_start < TWX_BEACON_BOOT_BUDGET_CC) {
        const uint64_t elapsed = run->host.guest_cc - guest_start;
        uint64_t step = TWX_BEACON_BOOT_BUDGET_CC - elapsed;
        if (step > TWX_BEACON_CHUNK_CC) step = TWX_BEACON_CHUNK_CC;
        if (!advance_clocks(run, step)) return false;
    }
    if (run->host.presentation.frames == 0u ||
        run->host.presentation.boundaries < 2u ||
        run->host.native_boundaries != run->host.presentation.boundaries ||
        !check_guest_state(run)) {
        return route_fail(run, "MISSING_OUTPUT", "neutral boot",
                          "a complete title crop and matching boundary/state were not reached within the boot budget");
    }
    if (!infer_last_fall(run, &run->last_fall_clock) ||
        run->last_fall_clock + guest_trailing_offset(run) != run->host.guest_cc) {
        return route_fail(run, "FRAME_MISMATCH", "neutral boot",
                          "falling-sync anchor could not be derived from published boundary count and trailing raster position");
    }
    if (!present_checkpoint(run, &run->model, "title")) return false;
    run->title_checked = true;
    if (!align_before_next_frame(run)) return false;
    if (run->fault == BEACON_FAULT_STALLED_PROGRESS) run->fault_armed = true;
    return true;
}

static bool run_frozen_route(beacon_run *run)
{
    const twx_beacon_board_contract *board = &twx_beacon_boards[run->board_id];
    const twx_beacon_route_leg *legs = run->board_id == TWX_BEACON_BOARD_F6_16K
        ? twx_beacon_f6_route : twx_beacon_f4_route;
    unsigned leg, pulse;
    const uint8_t terminal_inputs[5] = {
        TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
        TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
        0u,
        TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT,
        TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT
    };
    if (!twx_beacon_route_valid(run->board_id) || !align_before_next_frame(run)) {
        return route_fail(run, "HARNESS_FAILURE", "route setup",
                          "frozen board route is invalid or not frame aligned");
    }
    run->route_frames = 0u;
    run->route_checkpoints = 0u;
    run->checkpoint = "title idle";
    if (!set_input(run, 0u, false) ||
        !scheduled_frame(run, 0u, false, TWX_BEACON_EVENT_NONE, true)) return false;
    run->checkpoint = "fresh title start";
    if (!set_input(run, TWX_BEACON_INPUT_FIRE, false) ||
        !scheduled_frame(run, TWX_BEACON_INPUT_FIRE, false,
                         TWX_BEACON_EVENT_START, true)) return false;
    for (leg = 0u; leg < board->target_count; ++leg) {
        const twx_beacon_route_leg route_leg = legs[leg];
        for (pulse = 0u; pulse < route_leg.pulses; ++pulse) {
            const uint8_t expected = expected_event_for_leg(&route_leg, pulse, board);
            const char *direction_label = route_leg.direction == TWX_BEACON_INPUT_RIGHT
                ? "right pulse" : "left pulse";
            run->checkpoint = direction_label;
            if (!set_input(run, route_leg.direction, false) ||
                !scheduled_frame(run, route_leg.direction, false, expected, true)) return false;
            if (expected == TWX_BEACON_EVENT_COLLECT ||
                expected == TWX_BEACON_EVENT_COMPLETE) {
                if (run->model.collected != route_leg.checkpoint ||
                    run->model.cue_frames != TWX_BEACON_CUE_FRAMES) {
                    return route_fail(run, "STATE_MISMATCH", "bank checkpoint",
                                      "stage count or six-frame cue differs from the frozen model");
                }
            }
            run->checkpoint = "sampled direction release";
            if (!set_input(run, 0u, false) ||
                !scheduled_frame(run, 0u, false, TWX_BEACON_EVENT_NONE, true)) return false;
            if (leg == 0u && pulse + 1u == route_leg.pulses) {
                unsigned tail;
                for (tail = 0u; tail < 5u; ++tail) {
                    run->checkpoint = "neutral cue tail";
                    if (!set_input(run, 0u, false) ||
                        !scheduled_frame(run, 0u, false,
                            TWX_BEACON_EVENT_NONE, true)) return false;
                }
                if (run->model.cue_frames != 0u) {
                    return route_fail(run, "STATE_MISMATCH", "neutral cue tail",
                                      "the first collection did not reach its quiet state");
                }
            }
        }
        if (run->model.collected != route_leg.checkpoint ||
            run->model.mode != (route_leg.checkpoint == board->target_count
                ? TWX_BEACON_MODE_COMPLETE : TWX_BEACON_MODE_ACTIVE)) {
            return route_fail(run, "STATE_MISMATCH", "bank checkpoint",
                              "route stage, bank signature, or completion did not advance together");
        }
    }
    for (leg = 0u; leg < sizeof(terminal_inputs) / sizeof(terminal_inputs[0]); ++leg) {
        run->checkpoint = "terminal held controls";
        if (!set_input(run, terminal_inputs[leg], false) ||
            !scheduled_frame(run, terminal_inputs[leg], false,
                TWX_BEACON_EVENT_NONE, true) ||
            run->model.mode != TWX_BEACON_MODE_COMPLETE ||
            run->model.cursor != board->targets[board->target_count - 1u] ||
            run->model.collected != board->target_count) {
            return route_fail(run, "STATE_MISMATCH", "terminal held controls",
                              "Space and direction input changed a completed route");
        }
    }
    if (run->model.cue_frames != 0u || !verify_submitted_cue(run)) return false;
    run->checkpoint = "terminal guest Reset";
    if (!set_input(run, 0u, true) ||
        !scheduled_frame(run, 0u, true, TWX_BEACON_EVENT_RESET, true) ||
        run->model.mode != TWX_BEACON_MODE_TITLE ||
        run->model.cursor != 0u || run->model.collected != 0u ||
        run->model.cue_frames != 0u || run->route_checkpoints != board->target_count) {
        return route_fail(run, "STATE_MISMATCH", "terminal guest Reset",
                          "guest Reset did not restore the title after all bank markers");
    }
    if (!set_input(run, 0u, false)) return false;
    {
        const uint64_t expected_frames = run->board_id == TWX_BEACON_BOARD_F6_16K
            ? 49u : 75u;
        const uint64_t expected_pictures = (uint64_t)board->target_count + 2u;
        if (run->route_frames != expected_frames ||
            run->route_checkpoints != board->target_count ||
            run->picture_checks != expected_pictures ||
            run->present_calls != expected_pictures ||
            run->cue_compare_end <= run->cue_compare_first) {
            return route_fail(run, "MISSING_OUTPUT", "route completion",
                              "route/picture/cue coverage is incomplete: frames=%" PRIu64 "/%" PRIu64
                              " stages=%" PRIu64 "/%u pictures=%" PRIu64 "/%" PRIu64,
                              run->route_frames, expected_frames, run->route_checkpoints,
                              (unsigned)board->target_count, run->picture_checks,
                              expected_pictures);
        }
    }
    return true;
}

static bool run_board(beacon_run *run, int argc, char **argv)
{
    twx_app_ops operations;
    twx_cartridge_id expected_board;
    run->checkpoint = "CLI board selection";
    if (argc != 5 || strcmp(argv[1], "--rom") != 0 ||
        strcmp(argv[3], "--board") != 0 ||
        (strcmp(argv[4], "f6-16k") != 0 && strcmp(argv[4], "f4-32k") != 0) ||
        !twx_cli_parse(argc, argv, &run->cli, stderr) || run->cli.help ||
        run->cli.rom == NULL) {
        return route_fail(run, "CONTENT_INPUT_FAILURE", run->checkpoint,
                          "production CLI parser rejected the literal installed lane arguments");
    }
    expected_board = run->cli.board;
    if (expected_board == TWX_CART_BANKED_F6_16K &&
        strcmp(argv[4], "f6-16k") == 0) {
        run->board_id = TWX_BEACON_BOARD_F6_16K;
    } else if (expected_board == TWX_CART_BANKED_F4_32K &&
               strcmp(argv[4], "f4-32k") == 0) {
        run->board_id = TWX_BEACON_BOARD_F4_32K;
    } else {
        return route_fail(run, "CONTENT_IDENTITY_INVALID", run->checkpoint,
                          "the production CLI board selection disagrees with the literal lane identity");
    }
    if (!twx_host_open(&run->host, run->cli.rom, run->cli.board)) {
        return route_fail(run, "CONTENT_INPUT_FAILURE", run->checkpoint,
                          "production bounded ROM loader refused the admitted board image");
    }
    run->host_open = true;
    active_run = run;
    operations = twx_app_defaults();
    operations.put_audio = captured_put_audio;
    operations.video.present = observed_present;
    run->app_attempted = true;
    if (!twx_app_open(&run->app, true, "dummy", "dummy", &operations)) {
        return route_fail(run, "HARNESS_FAILURE", "SDL dummy startup",
                          "hidden dummy software renderer and audio stream did not open");
    }
    run->audio_epoch_at_open = run->host.audio_epoch;
    if (run->app.audio_epoch != run->audio_epoch_at_open) {
        return route_fail(run, "HARNESS_FAILURE", "SDL dummy startup",
                          "app and host PCM epochs did not begin together");
    }
    twx_host_rebase(&run->host, run->fake_now_ns);
    if (!boot_and_anchor(run) || !run_frozen_route(run)) return false;
    return !run->failed;
}

int main(int argc, char **argv)
{
    beacon_run run = {0};
    int route_argc = argc;
    char **route_argv = argv;
    char *route_arguments[5];
    bool ok;
    if (argc == 7 && strcmp(argv[1], "--fault") == 0) {
        const char *fault = argv[2];
        const char *board = argv[6];
        if (strcmp(argv[3], "--rom") != 0 || strcmp(argv[5], "--board") != 0) {
            (void)route_fail(&run, "HARNESS_FAILURE", "fault selector",
                             "test-only fault selector must preserve literal --rom and --board arguments");
            ok = false;
            goto cleanup;
        }
        if (strcmp(fault, "stalled-progress") == 0) {
            run.fault = BEACON_FAULT_STALLED_PROGRESS;
        } else if (strcmp(fault, "wrong-state") == 0) {
            run.fault = BEACON_FAULT_WRONG_STATE;
        } else if (strcmp(fault, "wrong-picture") == 0) {
            run.fault = BEACON_FAULT_WRONG_PICTURE;
        } else if (strcmp(fault, "wrong-audio") == 0) {
            run.fault = BEACON_FAULT_WRONG_AUDIO;
        } else if (strcmp(fault, "missing-picture") == 0) {
            run.fault = BEACON_FAULT_MISSING_PICTURE;
        } else if (strcmp(fault, "missing-audio") == 0) {
            run.fault = BEACON_FAULT_MISSING_AUDIO;
        } else {
            (void)route_fail(&run, "HARNESS_FAILURE", "fault selector",
                             "test-only fault selector is not in the closed set");
            ok = false;
            goto cleanup;
        }
        if (strcmp(board, "f6-16k") != 0 &&
            !(strcmp(board, "f4-32k") == 0 &&
              (run.fault == BEACON_FAULT_MISSING_PICTURE ||
               run.fault == BEACON_FAULT_MISSING_AUDIO))) {
            (void)route_fail(&run, "HARNESS_FAILURE", "fault selector",
                             "test-only fault selector is paired with the wrong board");
            ok = false;
            goto cleanup;
        }
        route_argc = 5;
        route_arguments[0] = argv[0];
        route_arguments[1] = argv[3];
        route_arguments[2] = argv[4];
        route_arguments[3] = argv[5];
        route_arguments[4] = argv[6];
        route_argv = route_arguments;
    } else if (argc != 5) {
        (void)route_fail(&run, "HARNESS_FAILURE", "fault selector",
                         "expected a positive route or one closed test-only fault selector");
        ok = false;
        goto cleanup;
    }
    if (!beacon_boundary_controls_pass(&run)) {
        ok = false;
        goto cleanup;
    }
    ok = run_board(&run, route_argc, route_argv);

cleanup:
    if (run.app_attempted) {
        if (run.app.audio != NULL &&
            !twx_app_audio_stop(&run.app, &run.host)) {
            cleanup_fail(&run, "submitted PCM stream did not stop cleanly");
            ok = false;
        }
        if (!twx_app_close(&run.app)) {
            cleanup_fail(&run, "SDL audio/video resources did not close cleanly");
            ok = false;
        }
    }
    if (run.host_open) twx_host_close(&run.host);
    if (SDL_WasInit(0) != 0u) {
        cleanup_fail(&run, "SDL remained initialized after app close");
        SDL_Quit();
        ok = false;
    }
    active_run = NULL;
    if (run.cleanup_failed) return 2;
    if (!ok || run.failed) return 1;
    printf("SDL3_BEACON_F%u_PASS: board=%s stages=%u frames=%" PRIu64
           " picture_checks=%" PRIu64 " submitted_pcm_samples=%" PRIu64
           " boundary_controls=%s synthetic input software picture submitted PCM cleanup=complete\n",
           run.board_id == TWX_BEACON_BOARD_F6_16K ? 6u : 4u,
           twx_beacon_boards[run.board_id].name,
           (unsigned)twx_beacon_boards[run.board_id].target_count,
           run.route_frames, run.picture_checks,
           run.cue_compare_end - run.cue_compare_first,
           run.boundary_controls_passed ? "pass" : "fail");
    return 0;
}
