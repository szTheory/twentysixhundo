#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/f8game_expectations.h"
#include "../fixtures/f8game_oracle.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#if !defined(TWX_CONSUMER_PATHS_RELOCATED) || \
    TWX_CONSUMER_PATHS_RELOCATED != 1
#error "the f8game consumer must build outside the project source/build tree"
#endif

_Static_assert(TWX_API_VERSION == 1u, "native API version must remain 1");

#define RAM_SIZE 128u

static uint8_t image[TWX_F8GAME_IMAGE_SIZE];
static uint8_t pristine[TWX_F8GAME_IMAGE_SIZE];
static const char *control;

static int fail(const char *message)
{
    (void)fprintf(stderr, "%s\n", message);
    return 1;
}

/* Exact-length read with a trailing-byte check. */
static int read_image(const char *path, uint8_t *out, size_t size)
{
    int fd = open(path, O_RDONLY);
    size_t done = 0u;
    uint8_t extra;
    ssize_t got;

    if (fd < 0) {
        return 0;
    }
    while (done < size) {
        got = read(fd, out + done, size - done);
        if (got <= 0) {
            (void)close(fd);
            return 0;
        }
        done += (size_t)got;
    }
    got = read(fd, &extra, 1u);
    if (close(fd) != 0 || got != 0) {
        return 0;
    }
    return 1;
}

/* Advances the fixed budget in chunks; every stop must be a budget stop. */
static int advance_budget(twx_machine *machine)
{
    const twx_input input = {false, false, false, false, false, false, false};
    unsigned remaining = TWX_F8GAME_BOOT_BUDGET_CC;

    while (remaining > 0u) {
        const unsigned chunk = remaining < TWX_F8GAME_CHUNK_CC
            ? remaining : TWX_F8GAME_CHUNK_CC;
        twx_output_buffers output = {NULL, 0u, 0u};
        twx_advance_result result;
        twx_status status;

        memset(&result, 0, sizeof(result));
        status = twx_machine_advance(machine, &input, chunk, &output, &result);
        if (status != TWX_OK) {
            (void)fprintf(stderr, "HARNESS_FAILURE: advance status %d\n",
                          (int)status);
            return 1;
        }
        if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
            return fail("ORACLE_MISMATCH: unsupported stop");
        }
        remaining -= chunk;
    }
    return 0;
}

static int check_cell(const uint8_t *ram, const char *name, unsigned cell,
                      unsigned expected)
{
    if (ram[cell] != expected) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: bank signature %s expected 0x%02x actual 0x%02x\n",
                      name, expected, (unsigned)ram[cell]);
        return 1;
    }
    return 0;
}

/* Bank evidence first, so a broken bank switch is reported by what it left
 * behind and not as a missing frame count. */
static int check_boot(twx_machine *machine)
{
    uint8_t ram[RAM_SIZE];

    if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
        return fail("HARNESS_FAILURE: RIOT RAM read refused");
    }
    if (check_cell(ram, "LOGICBANK", TWX_F8GAME_CELL_LOGICBANK,
                   TWX_F8GAME_SIG_BANK0) != 0 ||
        check_cell(ram, "DRAWBANK", TWX_F8GAME_CELL_DRAWBANK,
                   TWX_F8GAME_SIG_BANK1) != 0 ||
        check_cell(ram, "PICKBANK", TWX_F8GAME_CELL_PICKBANK,
                   TWX_F8GAME_PICKBANK_TITLE_IDLE) != 0) {
        return 1;
    }
    if (ram[TWX_F8GAME_CELL_FRAME] < 3u) {
        return fail("ORACLE_MISMATCH: no progress");
    }
    return 0;
}

static int apply_no_switch(void)
{
    size_t bank;
    size_t row;

    for (bank = 0u; bank < 2u; bank++) {
        for (row = 0u; row < TWX_F8GAME_PATCH_COUNT; row++) {
            const size_t at = bank * TWX_F8GAME_BANK_SIZE +
                twx_f8game_patch_sites[row].offset;

            if (image[at] != twx_f8game_patch_sites[row].original) {
                return fail("HARNESS_FAILURE: patch site");
            }
        }
    }
    for (bank = 0u; bank < 2u; bank++) {
        for (row = 0u; row < TWX_F8GAME_PATCH_COUNT; row++) {
            image[bank * TWX_F8GAME_BANK_SIZE +
                  twx_f8game_patch_sites[row].offset] =
                twx_f8game_patch_sites[row].replacement;
        }
    }
    return 0;
}

/* Frame-length case. Fire and Right are held from time zero. VSYNC falls are
 * tracked from the raw video flags exactly as the host presentation does
 * (three lines of VSYNC at color clock 0 of a line, then the first sample with
 * VSYNC low), and the distance between falls is compared with the length the
 * contract header derives by hand for each call class. */
#define FRAMES_FALLS_NEEDED (TWX_F8GAME_FRAMES_CASE_CALLS + 1u)
#define FRAMES_ADVANCE_CAP 400u
#define FRAMES_LINE_CC 228u

static twx_av_sample frame_samples[TWX_F8GAME_CHUNK_CC];

static unsigned expected_lines(unsigned call, int lowered)
{
    const twx_f8game_call_class class_of_call =
        twx_f8game_frames_case_classes[call];
    unsigned lines = twx_f8game_class_lines[class_of_call];

    if (lowered != 0 && class_of_call != TWX_F8GAME_CLASS_SCORE) {
        lines -= 1u;
    }
    return lines;
}

static int check_frames(twx_machine *machine, int lowered)
{
    twx_input input = {false, false, false, false, false, false, false};
    uint64_t falls[FRAMES_FALLS_NEEDED];
    uint64_t now = 0u;
    unsigned seen = 0u;
    unsigned high_lines = 0u;
    unsigned call;
    unsigned advances;
    int previous_sync = 0;
    uint8_t ram[RAM_SIZE];

    input.joystick_fire = (twx_f8game_frames_case_input & TWX_F8GAME_IN_FIRE) != 0u;
    input.joystick_right = (twx_f8game_frames_case_input & TWX_F8GAME_IN_RIGHT) != 0u;
    for (advances = 0u; seen < FRAMES_FALLS_NEEDED; advances++) {
        twx_output_buffers output = {frame_samples, TWX_F8GAME_CHUNK_CC,
                                     TWX_CAPTURE_VIDEO};
        twx_advance_result result;
        size_t index;

        if (advances >= FRAMES_ADVANCE_CAP) {
            return fail("ORACLE_MISMATCH: no progress");
        }
        memset(&result, 0, sizeof(result));
        if (twx_machine_advance(machine, &input, TWX_F8GAME_CHUNK_CC, &output,
                                &result) != TWX_OK) {
            return fail("HARNESS_FAILURE: advance refused");
        }
        if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            result.samples_written != TWX_F8GAME_CHUNK_CC) {
            return fail("ORACLE_MISMATCH: unsupported stop");
        }
        for (index = 0u; index < TWX_F8GAME_CHUNK_CC && seen < FRAMES_FALLS_NEEDED;
             index++) {
            const uint64_t clock = now + index;
            const int sync =
                (frame_samples[index].video_flags & TWX_VIDEO_VSYNC) != 0;

            if (sync && clock % FRAMES_LINE_CC == 0u) {
                high_lines++;
            }
            if (previous_sync != 0 && !sync) {
                if (high_lines >= 3u) {
                    falls[seen++] = clock;
                }
                high_lines = 0u;
            }
            if (!sync) {
                high_lines = 0u;
            }
            previous_sync = sync;
        }
        now += TWX_F8GAME_CHUNK_CC;
    }
    for (call = 0u; call < TWX_F8GAME_FRAMES_CASE_CALLS; call++) {
        const uint64_t span = falls[call + 1u] - falls[call];
        const unsigned expected = expected_lines(call, lowered);
        const unsigned actual = (unsigned)(span / FRAMES_LINE_CC);

        if (span % FRAMES_LINE_CC != 0u || actual != expected) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: frame length call %u expected %u actual %u lines\n",
                          call, expected, actual);
            return 1;
        }
    }
    /* The class table assumes the title started and call 9 scored once; the
     * state read here is stable across calls 10 to 16 (header derivation of
     * the frames case). */
    if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
        return fail("HARNESS_FAILURE: RIOT RAM read refused");
    }
    if (ram[TWX_F8GAME_CELL_MODE] != 1u || ram[TWX_F8GAME_CELL_POS] != 4u ||
        ram[TWX_F8GAME_CELL_TARGET] != 6u || ram[TWX_F8GAME_CELL_SCORE] != 1u) {
        return fail("ORACLE_MISMATCH: frames case state");
    }
    (void)printf("F8GAME_PASS case=frames lengths=");
    for (call = 0u; call < TWX_F8GAME_FRAMES_CASE_CALLS; call++) {
        (void)printf("%s%u", call == 0u ? "" : ",",
                     (unsigned)((falls[call + 1u] - falls[call]) / FRAMES_LINE_CC));
    }
    (void)printf("\n");
    return 0;
}


/* ===========================================================================
 * Replay case. The guest plays the scripted input of the contract header; the
 * independent model of f8game_oracle.h gives the expected state after every
 * logic call and the expected raw picture and audio of every frame.
 * =========================================================================== */
#define LINE_CC 228u
#define REPLAY_CAPTURE (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
#define LIFECYCLE_CALLS 16u
#define FIRST_OPCODE_SEI 0x78u
#define UNSUPPORTED_OPCODE 0x02u
#define PIXEL_CONTROL_LINE 60u
#define PIXEL_CONTROL_X 20u

static const char *const cell_names[TWX_F8GAME_CELL_COUNT] = {
    "MODE", "POS", "TARGET", "SCORE", "RNG", "FRAME", "DELAY", "SOUND",
    "LASTB", "SPEED", "LOGICBANK", "PICKBANK", "DRAWBANK"};

static twx_av_sample av_buffer[TWX_F8GAME_CHUNK_CC + 1u];
static twx_f8game_state model_states[TWX_F8GAME_SCRIPT_CALLS];
static unsigned pixel_control_frame;
static unsigned audio_control_frame;

/* Raw stream tracker (state shared by every sample of the scripted run). */
static int raw_previous_sync;
static unsigned raw_high_lines;
static int raw_frame = -1;
static unsigned raw_row;
static uint64_t raw_falls;
static unsigned raw_frames_covered;
static uint64_t raw_visible;
static uint64_t raw_hblank;
static uint64_t raw_audio_silent;
static uint64_t raw_audio_sound;
static unsigned raw_sound_frames_high;
static int raw_high_seen;

static int selected(const char *name)
{
    return control != NULL && strcmp(control, name) == 0;
}

static void build_model(void)
{
    twx_f8game_state state = twx_f8game_boot();
    unsigned call;

    pixel_control_frame = TWX_F8GAME_SCRIPT_CALLS;
    audio_control_frame = TWX_F8GAME_SCRIPT_CALLS;
    for (call = 0u; call < TWX_F8GAME_SCRIPT_CALLS; call++) {
        twx_f8game_input scripted;

        twx_f8game_script_input(call, &scripted);
        twx_f8game_step(&state, &scripted);
        model_states[call] = state;
        if (pixel_control_frame == TWX_F8GAME_SCRIPT_CALLS && state.pos != 0u) {
            pixel_control_frame = call;
        }
        if (audio_control_frame == TWX_F8GAME_SCRIPT_CALLS && state.sound != 0u) {
            audio_control_frame = call;
        }
    }
}

static twx_input guest_input(unsigned call)
{
    twx_f8game_input scripted;
    twx_input input = {false, false, false, false, false, false, false};

    if (selected("no-progress")) {
        return input;
    }
    twx_f8game_script_input(call, &scripted);
    input.joystick_right = scripted.right != 0u;
    input.joystick_left = scripted.left != 0u;
    input.joystick_fire = scripted.fire != 0u;
    input.console_reset = scripted.reset != 0u;
    input.console_select = scripted.select != 0u;
    return input;
}

/* Called at each VSYNC fall for the frame that just ended. */
static int frame_completed(int frame)
{
    if (frame < 0 || (unsigned)frame >= TWX_F8GAME_FRAMES_CHECKED) {
        return 0;
    }
    raw_frames_covered++;
    if (twx_f8game_audio_active(&model_states[frame])) {
        if (!raw_high_seen) {
            (void)fprintf(stderr,
                          "AUDIO_MISMATCH: frame %d never reached level %u\n",
                          frame, (unsigned)TWX_F8GAME_AUDIO_LEVEL_ON);
            return 1;
        }
        raw_sound_frames_high++;
    }
    return 0;
}

static int check_sample(uint64_t clock, const twx_av_sample *sample)
{
    const unsigned h = (unsigned)(clock % LINE_CC);
    const int sync = (sample->video_flags & TWX_VIDEO_VSYNC) != 0;
    const twx_f8game_state *state;
    unsigned frame;

    if (raw_frame >= 0 && h == 0u) {
        raw_row++;
    }
    if (sync && h == 0u) {
        raw_high_lines++;
    }
    if (raw_previous_sync != 0 && !sync) {
        if (raw_high_lines >= 3u) {
            if (frame_completed(raw_frame) != 0) {
                return 1;
            }
            raw_frame++;
            raw_row = 0u;
            raw_falls++;
            raw_high_seen = 0;
        }
        raw_high_lines = 0u;
    }
    if (!sync) {
        raw_high_lines = 0u;
    }
    raw_previous_sync = sync;
    if (sample->audio_channel_1 != 0u) {
        (void)fprintf(stderr,
                      "AUDIO_MISMATCH: frame %d CC=%llu actual=%u/%u expected=x/0\n",
                      raw_frame, (unsigned long long)clock,
                      (unsigned)sample->audio_channel_0,
                      (unsigned)sample->audio_channel_1);
        return 1;
    }
    if (raw_frame < 0 || (unsigned)raw_frame >= TWX_F8GAME_FRAMES_CHECKED) {
        return 0;
    }
    frame = (unsigned)raw_frame;
    state = &model_states[frame];
    if (raw_row >= TWX_F8GAME_ROW_OF_KERNEL_LINE(0u) &&
        raw_row < TWX_F8GAME_ROW_OF_KERNEL_LINE(192u)) {
        const unsigned line = raw_row - TWX_F8GAME_ROW_OF_KERNEL_LINE(0u);

        if (h < 68u) {
            if (sample->video_flags != TWX_VIDEO_HBLANK) {
                (void)fprintf(stderr,
                              "PIXEL_MISMATCH: frame %u line %u clock %u flags=%u expected=%u\n",
                              frame, line, h, (unsigned)sample->video_flags,
                              (unsigned)TWX_VIDEO_HBLANK);
                return 1;
            }
            raw_hblank++;
        } else {
            const unsigned x = h - 68u;
            uint8_t expected = twx_f8game_expected_color(state, line, x);

            if (selected("wrong-pixel") && frame == pixel_control_frame &&
                line == PIXEL_CONTROL_LINE && x == PIXEL_CONTROL_X) {
                expected = (uint8_t)(expected ^ 1u);
            }
            if (sample->video_flags != 0u || sample->color_code != expected) {
                (void)fprintf(stderr,
                              "PIXEL_MISMATCH: frame %u line %u x %u actual=%u expected=%u\n",
                              frame, line, x, (unsigned)sample->color_code,
                              (unsigned)expected);
                return 1;
            }
            raw_visible++;
        }
    }
    if (raw_row >= TWX_F8GAME_AUDIO_FIRST_ROW &&
        raw_row < TWX_F8GAME_LINES_PER_FRAME) {
        int active = twx_f8game_audio_active(state);
        const uint8_t level = sample->audio_channel_0;

        if (selected("wrong-audio") && frame == audio_control_frame) {
            active = 0;
        }
        if ((active == 0 && level != 0u) ||
            (active != 0 && level != 0u && level != TWX_F8GAME_AUDIO_LEVEL_ON)) {
            (void)fprintf(stderr,
                          "AUDIO_MISMATCH: frame %u CC=%llu actual=%u/%u expected=%s\n",
                          frame, (unsigned long long)clock, (unsigned)level,
                          (unsigned)sample->audio_channel_1,
                          active != 0 ? "0|8/0" : "0/0");
            return 1;
        }
        if (active != 0) {
            raw_audio_sound++;
            if (level == TWX_F8GAME_AUDIO_LEVEL_ON) {
                raw_high_seen = 1;
            }
        } else {
            raw_audio_silent++;
        }
    }
    return 0;
}

static int bank_cell(const uint8_t *ram, unsigned cell, unsigned expected,
                     unsigned call)
{
    if (ram[cell] != expected) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: bank signature %s expected 0x%02x actual 0x%02x call %u\n",
                      cell_names[cell], expected, (unsigned)ram[cell], call);
        return 1;
    }
    return 0;
}

/* Bank evidence first, then progress, then every remaining cell. */
static int compare_call(const uint8_t *ram, unsigned call)
{
    uint8_t want[TWX_F8GAME_CELL_COUNT];
    unsigned cell;

    twx_f8game_cell_image(&model_states[call], want);
    if (bank_cell(ram, TWX_F8GAME_CELL_LOGICBANK,
                  want[TWX_F8GAME_CELL_LOGICBANK], call) != 0 ||
        bank_cell(ram, TWX_F8GAME_CELL_DRAWBANK,
                  want[TWX_F8GAME_CELL_DRAWBANK], call) != 0 ||
        bank_cell(ram, TWX_F8GAME_CELL_PICKBANK,
                  want[TWX_F8GAME_CELL_PICKBANK], call) != 0) {
        return 1;
    }
    if (want[TWX_F8GAME_CELL_MODE] == 1u && ram[TWX_F8GAME_CELL_MODE] == 0u) {
        (void)fprintf(stderr, "ORACLE_MISMATCH: no progress call %u\n", call);
        return 1;
    }
    for (cell = 0u; cell <= TWX_F8GAME_CELL_SPEED; cell++) {
        if (ram[cell] != want[cell]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: RAM cell %s call %u expected 0x%02x actual 0x%02x\n",
                          cell_names[cell], call, (unsigned)want[cell],
                          (unsigned)ram[cell]);
            return 1;
        }
    }
    return 0;
}

static int compare_anchor(const uint8_t *ram, size_t index, int main_segment)
{
    uint8_t want[TWX_F8GAME_CELL_COUNT];
    unsigned cell;

    memcpy(want, twx_f8game_anchors[index].cells, sizeof(want));
    if (main_segment && selected("wrong-expectation") &&
        index == TWX_F8GAME_ANCHOR_COUNT - 1u) {
        want[TWX_F8GAME_CELL_SCORE] = (uint8_t)(want[TWX_F8GAME_CELL_SCORE] ^ 1u);
    }
    for (cell = 0u; cell < TWX_F8GAME_CELL_COUNT; cell++) {
        if (ram[cell] != want[cell]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: RAM cell %s anchor %u expected 0x%02x actual 0x%02x\n",
                          cell_names[cell],
                          (unsigned)twx_f8game_anchors[index].call,
                          (unsigned)want[cell], (unsigned)ram[cell]);
            return 1;
        }
    }
    return 0;
}

/* One guest advance of at most one chunk with the same input throughout. */
static int replay_advance(twx_machine *machine, const twx_input *input,
                          uint64_t *now, uint64_t end, int raw,
                          uint64_t *boundaries)
{
    const unsigned channels = raw ? REPLAY_CAPTURE : 0u;
    const uint64_t left = end - *now;
    const unsigned chunk = left < TWX_F8GAME_CHUNK_CC
        ? (unsigned)left : TWX_F8GAME_CHUNK_CC;
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    const unsigned char *tail;
    size_t tail_bytes;
    size_t index;

    if (raw) {
        memset(av_buffer, 0xA5, sizeof(av_buffer));
        output.samples = av_buffer;
        output.capacity_color_clocks = TWX_F8GAME_CHUNK_CC;
        output.requested_channels = selected("missing-output") ? 0u : channels;
    }
    memset(&result, 0, sizeof(result));
    if (twx_machine_advance(machine, input, chunk, &output, &result) != TWX_OK) {
        return fail("HARNESS_FAILURE: advance refused");
    }
    if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
        return fail("ORACLE_MISMATCH: unsupported stop");
    }
    if (result.requested_color_clocks != chunk ||
        result.consumed_color_clocks != chunk ||
        result.guest_color_clock_after != *now + chunk) {
        return fail("ORACLE_MISMATCH: time extent requested/consumed/absolute");
    }
    if (result.valid_channels != channels ||
        result.samples_written != (raw ? (size_t)chunk : 0u)) {
        return fail("MISSING_OUTPUT: full raw A/V prefix required");
    }
    if (raw) {
        tail = (const unsigned char *)(av_buffer + chunk);
        tail_bytes = (TWX_F8GAME_CHUNK_CC + 1u - chunk) * sizeof(av_buffer[0]);
        for (index = 0u; index < tail_bytes; index++) {
            if (tail[index] != 0xA5u) {
                return fail("TAIL_CHANGED: capture changed unwritten tail");
            }
        }
        if (!selected("no-progress")) {
            for (index = 0u; index < chunk; index++) {
                if (check_sample(*now + index, &av_buffer[index]) != 0) {
                    return 1;
                }
            }
        }
    }
    *boundaries += result.observed_frame_boundaries;
    *now += chunk;
    return 0;
}

/* Plays calls 0..count-1 from a fresh boot. Input changes only at T(k). */
static int run_calls(twx_machine *machine, unsigned count, int raw,
                     int main_segment)
{
    uint64_t now = 0u;
    uint64_t boundaries = 0u;
    unsigned call;

    for (call = 0u; call < count; call++) {
        const twx_input input = guest_input(call);
        const uint64_t end = TWX_F8GAME_T_CC(call);
        uint8_t ram[RAM_SIZE];
        size_t anchor;

        while (now < end) {
            if (replay_advance(machine, &input, &now, end, raw,
                               &boundaries) != 0) {
                return 1;
            }
        }
        if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
            return fail("HARNESS_FAILURE: RIOT RAM read refused");
        }
        if (compare_call(ram, call) != 0) {
            return 1;
        }
        for (anchor = 0u; anchor < TWX_F8GAME_ANCHOR_COUNT; anchor++) {
            if (twx_f8game_anchors[anchor].call == call &&
                compare_anchor(ram, anchor, main_segment) != 0) {
                return 1;
            }
        }
    }
    if (boundaries != TWX_F8GAME_BOUNDARIES_AT(count - 1u) ||
        (raw && raw_falls != TWX_F8GAME_BOUNDARIES_AT(count - 1u))) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: frame boundaries expected %u reported %llu raw %llu\n",
                      TWX_F8GAME_BOUNDARIES_AT(count - 1u),
                      (unsigned long long)boundaries,
                      (unsigned long long)raw_falls);
        return 1;
    }
    return 0;
}

static int require_zero_ram(twx_machine *machine)
{
    uint8_t ram[RAM_SIZE];
    size_t index;

    if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
        return fail("HARNESS_FAILURE: RIOT RAM read refused");
    }
    for (index = 0u; index < RAM_SIZE; index++) {
        if (ram[index] != 0u) {
            return fail("ORACLE_MISMATCH: RAM not cleared by restart");
        }
    }
    return 0;
}

static int coverage_complete(void)
{
    return raw_frames_covered == TWX_F8GAME_FRAMES_CHECKED &&
           raw_visible == TWX_F8GAME_COVERAGE_VISIBLE_SAMPLES &&
           raw_hblank == TWX_F8GAME_COVERAGE_HBLANK_SAMPLES &&
           raw_audio_silent == TWX_F8GAME_COVERAGE_AUDIO_SILENT_SAMPLES &&
           raw_audio_sound == TWX_F8GAME_COVERAGE_AUDIO_SOUND_SAMPLES &&
           raw_sound_frames_high >= TWX_F8GAME_SOUND_FRAMES_MIN &&
           raw_sound_frames_high == TWX_F8GAME_SOUND_FRAMES &&
           raw_frames_covered != 0u && raw_visible != 0u && raw_hblank != 0u &&
           raw_audio_silent != 0u && raw_audio_sound != 0u;
}

static int check_replay(twx_machine *machine)
{
    if (twx_f8game_anchors_well_formed() == 0) {
        return fail("HARNESS_FAILURE: anchor table malformed");
    }
    build_model();
    if (run_calls(machine, TWX_F8GAME_SCRIPT_CALLS, 1, 1) != 0) {
        return 1;
    }
    if (!coverage_complete()) {
        return fail("HARNESS_FAILURE: declared raw sample coverage was incomplete");
    }
    /* Native reset: the guest restarts from the title. */
    if (twx_machine_reset(machine) != TWX_OK) {
        return fail("HARNESS_FAILURE: reset refused");
    }
    if (require_zero_ram(machine) != 0 ||
        run_calls(machine, LIFECYCLE_CALLS, 0, 0) != 0) {
        return 1;
    }
    /* Reload of the pristine image: the same restart. */
    if (twx_machine_load_cartridge(machine, TWX_CART_BANKED_F8_8K, pristine,
                                   TWX_F8GAME_IMAGE_SIZE) != TWX_OK) {
        return fail("ORACLE_MISMATCH: load status");
    }
    if (require_zero_ram(machine) != 0 ||
        run_calls(machine, LIFECYCLE_CALLS, 0, 0) != 0) {
        return 1;
    }
    (void)printf("F8GAME_PASS case=replay calls=%u anchors=%u frames=%u "
                 "visible=%llu hblank=%llu audio_silent=%llu audio_sound=%llu "
                 "sound_frames=%u boundaries=%llu lifecycle=reset,reload\n",
                 (unsigned)TWX_F8GAME_SCRIPT_CALLS,
                 (unsigned)TWX_F8GAME_ANCHOR_COUNT, raw_frames_covered,
                 (unsigned long long)raw_visible,
                 (unsigned long long)raw_hblank,
                 (unsigned long long)raw_audio_silent,
                 (unsigned long long)raw_audio_sound, raw_sound_frames_high,
                 (unsigned long long)raw_falls);
    return 0;
}

static int apply_unsupported_stop(void)
{
    if (image[0] != FIRST_OPCODE_SEI ||
        image[TWX_F8GAME_BANK_SIZE] != FIRST_OPCODE_SEI) {
        return fail("HARNESS_FAILURE: patch site");
    }
    image[0] = UNSUPPORTED_OPCODE;
    image[TWX_F8GAME_BANK_SIZE] = UNSUPPORTED_OPCODE;
    return 0;
}

int main(int argc, char **argv)
{
    static const char usage[] =
        "usage: twx_f8game_play <image> --case boot [--control no-switch] | "
        "--case frames [--control wrong-expectation] | --case replay "
        "[--control wrong-expectation|no-progress|unsupported-stop|no-switch|"
        "missing-output|wrong-pixel|wrong-audio]";
    static const char *const replay_controls[] = {
        "wrong-expectation", "no-progress", "unsupported-stop", "no-switch",
        "missing-output", "wrong-pixel", "wrong-audio"};
    int frames = 0;
    int replay = 0;
    twx_machine *machine = NULL;
    int rc;

    if (argc != 4 && argc != 6) {
        return fail(usage);
    }
    if (strcmp(argv[2], "--case") != 0) {
        return fail(usage);
    }
    if (strcmp(argv[3], "frames") == 0) {
        frames = 1;
    } else if (strcmp(argv[3], "replay") == 0) {
        replay = 1;
    } else if (strcmp(argv[3], "boot") != 0) {
        return fail(usage);
    }
    if (argc == 6) {
        size_t index;
        int known = 0;

        if (strcmp(argv[4], "--control") != 0) {
            return fail(usage);
        }
        control = argv[5];
        if (replay) {
            for (index = 0u; index < sizeof(replay_controls) /
                                         sizeof(replay_controls[0]); index++) {
                if (strcmp(control, replay_controls[index]) == 0) {
                    known = 1;
                }
            }
        } else {
            known = strcmp(control, frames ? "wrong-expectation"
                                           : "no-switch") == 0;
        }
        if (!known) {
            return fail(usage);
        }
    }
    if (!read_image(argv[1], image, TWX_F8GAME_IMAGE_SIZE)) {
        return fail("CONTENT_INPUT_FAILURE: image size differs from the board size");
    }
    memcpy(pristine, image, sizeof(image));
    if (!frames && selected("no-switch") && apply_no_switch() != 0) {
        return 1;
    }
    if (replay && selected("unsupported-stop") && apply_unsupported_stop() != 0) {
        return 1;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        return fail("HARNESS_FAILURE: machine setup failed");
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_BANKED_F8_8K, image,
                                   TWX_F8GAME_IMAGE_SIZE) != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("ORACLE_MISMATCH: load status");
    }
    if (replay) {
        rc = check_replay(machine);
        twx_machine_destroy(machine);
        return rc != 0 ? 1 : 0;
    }
    if (frames) {
        rc = check_frames(machine, control != NULL);
        twx_machine_destroy(machine);
        return rc != 0 ? 1 : 0;
    }
    rc = advance_budget(machine);
    if (rc == 0) {
        rc = check_boot(machine);
    }
    if (rc == 0) {
        if (twx_machine_reset(machine) != TWX_OK) {
            rc = fail("HARNESS_FAILURE: reset refused");
        } else {
            rc = advance_budget(machine);
            if (rc == 0) {
                rc = check_boot(machine);
            }
        }
    }
    twx_machine_destroy(machine);
    if (rc != 0) {
        return 1;
    }
    (void)printf("F8GAME_PASS case=boot\n");
    return 0;
}
