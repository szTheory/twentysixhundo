/* Real-module Beacon Relay route harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, answers the
 * twx_mapper core option with the selected board, loads the admitted Beacon
 * Relay image, and drives the route through the public libretro ABI only. It
 * never links the adapter: every function comes from the module and the only
 * observation surface is the recorder's published video, audio and input
 * callbacks.
 *
 * The module exports no guest RAM (retro_get_memory_data returns NULL), so a
 * live lockstep reference runs the same machine, image, input and 228-by-352
 * chunk loop through its own twx_presentation_consume. The reference's RIOT RAM
 * supplies the guest-state oracle the module cannot, its presentation supplies
 * the exact frame and the core int16 accessor supplies the exact PCM. The
 * independent route_model.h is the authored expectation for the picture, the
 * state machine and the event sequence; it is stepped once per scheduled route
 * frame, so it stays frame-aligned even when the adapter's chunk loop samples
 * the reference's RIOT cells mid-Logic.
 *
 * The Beacon image is at most the F4 extent (32768 bytes). It is read with an
 * exact-extent check into a fixed buffer and its path is never printed. */

#include "harness_common.h"
#include "libretro.h"
#include "audio.h"
#include "route_model.h"
#include "presentation.h"
#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The chunk budget and outer cap are the adapter's, not a harness copy, so a
 * change to the adapter contract cannot leave the reference modelling a
 * different loop. */
#define TWX_CHUNK TWX_LIBRETRO_CHUNK
#define TWX_MAX_CHUNKS TWX_LIBRETRO_MAX_CHUNKS

/* A Beacon image is at most the F4 extent. The read is exact-extent, so a short
 * or long file is refused before any machine exists. */
#define TWX_BEACON_IMAGE_CAPACITY \
    ((size_t)TWX_BEACON_F4_BANKS * (size_t)TWX_BEACON_BANK_SIZE)

/* A normal reset-vector boot publishes its first complete title frame within a
 * couple of calls; the cap bounds a guest that never syncs. */
#define TWX_BEACON_BOOT_CAP 16u

/* The bounded route call count after the title anchor. The native consumer's
 * schedule is 49 F6 / 75 F4 publishing frames; the extra headroom lets the
 * positive lane name an overrun and the bad-input control observe a stall
 * within the same cap. */
#define TWX_BEACON_ROUTE_CALL_CAP (TWX_BEACON_MAX_ROUTE_FRAMES + 8u)

/* The reference PCM a single call produces. One NTSC frame is ~801 samples and
 * the anchor call is shorter, so 4096 samples is generous headroom. */
#define TWX_ROUTE_CALL_PCM_CAPACITY 4096u

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_route_reference {
    twx_machine *machine;
    /* The presentation supplies the frame and boundary counters that end a
     * call; its retired float PCM is never read. */
    twx_presentation presentation;
    uint64_t native_boundaries;
    uint64_t published_frames;
    /* The mono int16 samples this one call produced, accumulated across its
     * chunks exactly as the adapter accumulates them. */
    int16_t call_pcm[TWX_ROUTE_CALL_PCM_CAPACITY];
    size_t call_pcm_count;
    uint8_t board_id;
} twx_route_reference;

static twx_cartridge_id cartridge_for_board(uint8_t board_id)
{
    return board_id == TWX_BEACON_BOARD_F6_16K
        ? TWX_CART_BANKED_F6_16K : TWX_CART_BANKED_F4_32K;
}

static void reference_create(twx_route_reference *ref, uint8_t board_id,
                             const uint8_t *image, size_t size)
{
    memset(ref, 0, sizeof *ref);
    ref->board_id = board_id;
    twx_harness_require(
        twx_machine_create(TWX_PROFILE_NTSC_COLOR, &ref->machine) == TWX_OK,
        "reference machine creation failed");
    twx_harness_require(
        twx_machine_load_cartridge(ref->machine, cartridge_for_board(board_id),
            image, size) == TWX_OK,
        "reference cartridge load failed");
}

static void reference_destroy(twx_route_reference *ref)
{
    if (ref->machine)
        twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk with the caller's held snapshot,
 * feed the raw span to its own presentation and append exactly the int16
 * samples the core accessor produced for that chunk. This mirrors the adapter
 * loop's per-chunk work. */
static void reference_chunk(twx_route_reference *ref, const twx_input *input)
{
    twx_av_sample samples[TWX_CHUNK];
    twx_output_buffers output;
    twx_advance_result result;

    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = TWX_CHUNK;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

    twx_harness_require(
        twx_machine_advance(ref->machine, input, TWX_CHUNK, &output,
            &result) == TWX_OK,
        "reference advance failed");
    ref->native_boundaries += result.observed_frame_boundaries;
    if (result.samples_written != 0u) {
        int16_t pcm[TWX_LIBRETRO_AUDIO_SCRATCH_MAX];
        size_t count = 0u;

        twx_harness_require(
            twx_presentation_consume(&ref->presentation, samples,
                result.samples_written),
            "reference presentation refused a span");
        twx_harness_require(
            twx_machine_audio_read(ref->machine, pcm,
                TWX_LIBRETRO_AUDIO_SCRATCH_MAX, &count, NULL) == TWX_OK,
            "reference accessor refused a span");
        twx_harness_require(
            count <= TWX_ROUTE_CALL_PCM_CAPACITY - ref->call_pcm_count,
            "reference PCM capture overflow");
        if (count != 0u)
            memcpy(ref->call_pcm + ref->call_pcm_count, pcm,
                count * sizeof(int16_t));
        ref->call_pcm_count += count;
    }
}

/* One module-equivalent call: advance in bounded chunks with the same held
 * snapshot, stop on the first increase of the reference frames, presentation
 * boundaries or native boundaries, and reset the per-call PCM accumulator. */
static void reference_run(twx_route_reference *ref, const twx_input *input)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    ref->call_pcm_count = 0u;
    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        reference_chunk(ref, input);
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
    if (ref->presentation.frames != frames_before)
        ref->published_frames += ref->presentation.frames - frames_before;
}

/* The documented frame-boundary invariant: the reference's native boundary
 * count must never fall below its published frames and may lead by at most one
 * (`native_boundaries - published_frames <= 1`) after every call. */
static void reference_check_invariant(const twx_route_reference *ref)
{
    twx_harness_require(ref->native_boundaries >= ref->published_frames,
        "reference native boundaries fell below published frames");
    twx_harness_require(ref->native_boundaries - ref->published_frames <= 1u,
        "reference native boundaries exceeded published frames by more than one");
}

/* Build the authored state from the reference's own RIOT RAM. Offsets 0..6 are
 * the seven contract cells the guest stores at $80..$86. */
static void reference_state(twx_route_reference *ref, twx_beacon_state *state)
{
    uint8_t ram[TWX_BEACON_CELL_COUNT];

    twx_harness_require(
        twx_machine_read_riot_ram(ref->machine, 0u, ram, sizeof ram) == TWX_OK,
        "reference RIOT RAM read failed");
    memset(state, 0, sizeof *state);
    state->board_id = ref->board_id;
    state->mode = ram[TWX_BEACON_CELL_MODE];
    state->cursor = ram[TWX_BEACON_CELL_CURSOR];
    state->collected = ram[TWX_BEACON_CELL_COLLECTED];
    state->target = ram[TWX_BEACON_CELL_TARGET];
    state->marker = ram[TWX_BEACON_CELL_MARKER];
    state->cue_frames = ram[TWX_BEACON_CELL_CUE];
    state->previous_buttons = ram[TWX_BEACON_CELL_PREV];
}

static uint64_t fnv1a64(const void *data, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    size_t i;

    for (i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

/* Exact-extent image read: a short or long file is refused. The path is never
 * printed, and the destination is only touched after a successful open. */
static int read_image(const char *path, uint8_t *image, size_t extent)
{
    FILE *stream = fopen(path, "rb");
    size_t offset = 0u;
    int ok = 1;
    int extra;

    if (stream == NULL)
        return 0;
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
        if (extra != EOF || ferror(stream) != 0)
            ok = 0;
    }
    if (fclose(stream) != 0)
        ok = 0;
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

/* Script exactly the route's RetroPad ids on port 0: LEFT, RIGHT, B and the
 * terminal START. Every other entry is cleared. */
static void script_input(uint8_t buttons, int reset)
{
    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);
    if ((buttons & TWX_BEACON_INPUT_LEFT) != 0u)
        twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_LEFT] = 1;
    if ((buttons & TWX_BEACON_INPUT_RIGHT) != 0u)
        twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_RIGHT] = 1;
    if ((buttons & TWX_BEACON_INPUT_FIRE) != 0u)
        twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_B] = 1;
    if (reset != 0)
        twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_START] = 1;
}

/* ------------------------------------------------------------------------- */
/* Assertions                                                                */
/* ------------------------------------------------------------------------- */

static void assert_frame_geometry(void)
{
    twx_harness_require(twx_harness_rec.video_has_frame,
        "expected a non-NULL Beacon frame");
    twx_harness_require(
        twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
        twx_harness_rec.video_height == TWX_HARNESS_FRAME_HEIGHT,
        "Beacon frame is not 160x192");
    twx_harness_require(twx_harness_rec.video_pitch ==
                        TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t),
        "Beacon frame pitch is not 640");
}

/* Every published pixel must equal the authored crop resolved forward through
 * twx_palette, and the whole frame must equal the live reference. The palette is
 * not injective, so the comparison is forward only. */
static bool frame_matches_state(const twx_beacon_state *state,
                                const twx_route_reference *ref)
{
    unsigned y;
    unsigned x;

    for (y = 0; y < TWX_HARNESS_FRAME_HEIGHT; ++y) {
        for (x = 0; x < TWX_HARNESS_FRAME_WIDTH; ++x) {
            const uint32_t expected =
                twx_palette(twx_beacon_color_at(state, (int)x, (int)y));

            if (twx_harness_rec.video_argb[y * TWX_HARNESS_FRAME_WIDTH + x] !=
                expected)
                return false;
        }
    }
    return fnv1a64(twx_harness_rec.video_argb,
               sizeof twx_harness_rec.video_argb) ==
           fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb);
}

/* A hard picture assertion with a bounded path-free diagnostic. */
static void assert_frame_matches_state(const twx_beacon_state *state,
                                       const twx_route_reference *ref,
                                       unsigned frame, const char *label)
{
    unsigned y;
    unsigned x;

    assert_frame_geometry();
    for (y = 0; y < TWX_HARNESS_FRAME_HEIGHT; ++y) {
        for (x = 0; x < TWX_HARNESS_FRAME_WIDTH; ++x) {
            const uint32_t expected =
                twx_palette(twx_beacon_color_at(state, (int)x, (int)y));

            if (twx_harness_rec.video_argb[y * TWX_HARNESS_FRAME_WIDTH + x] !=
                expected) {
                (void)fprintf(stderr,
                    "LIBRETRO_BEACON_PIXEL: board=%s frame=%u %s x=%u y=%u "
                    "expected=0x%08x actual=0x%08x mode=%u cursor=%u "
                    "collected=%u target=%u\n",
                    twx_beacon_board(state->board_id)->name, frame, label,
                    x, y, (unsigned)expected,
                    (unsigned)twx_harness_rec.video_argb[
                        y * TWX_HARNESS_FRAME_WIDTH + x],
                    (unsigned)state->mode, (unsigned)state->cursor,
                    (unsigned)state->collected, (unsigned)state->target);
                twx_harness_require(false,
                    "a published Beacon pixel differs from the route model");
            }
        }
    }
    twx_harness_require(
        fnv1a64(twx_harness_rec.video_argb,
            sizeof twx_harness_rec.video_argb) ==
        fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb),
        "the Beacon frame differs from the live reference");
}

/* A captured batch is silent when every submitted int16 sample is zero. */
static bool batch_is_silent(size_t frames)
{
    size_t i;

    for (i = 0; i < 2u * frames; ++i) {
        if (twx_harness_rec.audio_batch_data[i] != 0)
            return false;
    }
    return true;
}

/* A publishing call: exactly one non-NULL video callback, one audio batch whose
 * frame count and every int16 value match the live reference accessor stream,
 * no single-sample callback, no overflow, and the once-per-call input
 * cadence. */
static void assert_publishing_call(unsigned before_video, unsigned before_nonnull,
                                   unsigned before_audio, unsigned before_batch,
                                   unsigned before_poll, unsigned before_state,
                                   const twx_route_reference *ref)
{
    size_t i;

    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "a publishing retro_run did not emit exactly one video callback");
    twx_harness_require(
        twx_harness_rec.video_nonnull_calls == before_nonnull + 1u,
        "a publishing retro_run did not publish exactly one non-NULL frame");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "retro_run used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch + 1u,
        "a publishing retro_run did not submit exactly one audio batch");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "the audio batch exceeded the capture buffer");
    twx_harness_require(
        (size_t)twx_harness_rec.audio_batch_frames == ref->call_pcm_count,
        "the audio batch frame count differs from the live reference count");
    twx_harness_require(ref->call_pcm_count > 0u,
        "a publishing call produced no PCM samples");
    for (i = 0; i < ref->call_pcm_count; ++i) {
        twx_harness_require(twx_harness_rec.audio_batch_data[2u * i] ==
                            ref->call_pcm[i],
            "a submitted left sample differs from the reference accessor stream");
        twx_harness_require(twx_harness_rec.audio_batch_data[2u * i + 1u] ==
                            ref->call_pcm[i],
            "a submitted right sample differs from the reference accessor stream");
    }
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "a non-stopped retro_run did not poll input exactly once");
    twx_harness_require(twx_harness_rec.input_state_calls == before_state + 7u,
        "a non-stopped retro_run did not read exactly seven input IDs");
    twx_harness_require(!twx_harness_rec.input_state_without_poll,
        "an input state read preceded the poll");
}

/* ------------------------------------------------------------------------- */
/* Route driver                                                              */
/* ------------------------------------------------------------------------- */

typedef struct twx_route_session {
    twx_harness_lib *api;
    twx_route_reference *ref;
    uint8_t board_id;
    uint8_t prev_buttons;
    twx_beacon_state last_state;
    /* The independent model stepped once per scheduled route frame. It is
     * frame-aligned and unaffected by the adapter's chunk phase, unlike the
     * reference's RIOT cells, which can be sampled mid-Logic. */
    twx_beacon_state ideal;
    /* Consecutive calls whose cue was quiet on both boundaries. The core Q30
     * blocker (pole 1,070,934,451, about 0.997385) needs roughly 4,300 samples
     * (5.35 frames) to decay a full-scale cue transition below one int16 step,
     * so the all-zero claim starts on the sixth quiet call, after the authored
     * five-frame cue tail. */
    unsigned quiet_streak;
    unsigned calls;
    unsigned route_frames;
    unsigned checkpoints;
    unsigned collected_seen;
    bool saw_complete;
} twx_route_session;

/* Compare the authored game-state cells. The PREVIOUS cell is an input-edge
 * artifact rather than restored game state: with the one-line chunk the reset
 * completes in the same call, but the split Logic can still leave PREVIOUS
 * carrying the last processed input, so it is excluded here. */
static bool cells_equal(const twx_beacon_state *a, const twx_beacon_state *b)
{
    uint8_t cell;

    for (cell = 0u; cell < TWX_BEACON_CELL_COUNT; ++cell) {
        if (cell == TWX_BEACON_CELL_PREV)
            continue;
        if (twx_beacon_ram_cell(a, cell) != twx_beacon_ram_cell(b, cell))
            return false;
    }
    return true;
}

/* Drive one scheduled route frame and assert its evidence.
 *
 * The adapter advances in one-line (228-clock) chunks and samples input once per
 * call, so the call boundary lands mid-Logic: the switches are read in the call
 * whose input is applied, but the mode/cursor transition and the PREVIOUS write
 * complete at the start of the next call. The lane therefore advances its
 * frame-aligned model with the previous call's buttons (while the reset switch,
 * read before the split, lands in the current call). It asserts the exact
 * reference-frame hash (lockstep), the authored picture against the independent
 * model that renders the frame, the per-call audio and input cadence, and the
 * frame-boundary invariant. The authored schedule is validated independently by
 * validate_schedule; the reference's own cells prove the route reaches
 * completion and the terminal reset. */
static void route_call(twx_route_session *session, uint8_t buttons, int reset,
                       const char *description)
{
    twx_route_reference *ref = session->ref;
    const twx_input input = input_from(buttons, reset);
    const twx_beacon_input model_input = {buttons, (uint8_t)(reset != 0)};
    /* The reset switch is read before the mid-Logic split, so it lands in the
     * current call; the direction/fire edges are processed after the split, so
     * they land one call later with the previous call's buttons. */
    const twx_beacon_input previous_input = {
        session->prev_buttons, (uint8_t)(reset != 0)};
    unsigned before_video;
    unsigned before_nonnull;
    unsigned before_audio;
    unsigned before_batch;
    unsigned before_poll;
    unsigned before_state;
    unsigned before_messages;
    twx_beacon_state pre_state;
    twx_beacon_state ideal_before;
    twx_beacon_state ideal_current;
    twx_beacon_state ideal_previous;
    twx_beacon_state post_state;

    twx_harness_require(session->calls < TWX_BEACON_ROUTE_CALL_CAP,
        "the route exceeded its bounded call cap");
    ++session->calls;

    /* The reference's cue cells at both call boundaries bound the audio cue
     * semantics below; the values are read before and after the call. */
    reference_state(ref, &pre_state);
    before_video = twx_harness_rec.video_calls;
    before_nonnull = twx_harness_rec.video_nonnull_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    before_poll = twx_harness_rec.input_poll_calls;
    before_state = twx_harness_rec.input_state_calls;
    before_messages = twx_harness_rec.message_count;

    twx_harness_begin_call();
    script_input(buttons, reset);
    session->api->run();
    reference_run(ref, &input);

    assert_publishing_call(before_video, before_nonnull, before_audio,
        before_batch, before_poll, before_state, ref);
    reference_check_invariant(ref);
    ++session->route_frames;

    /* The route must never stop: a stopped call would publish the one-shot
     * stop silence and emit a bounded "video stopped" diagnostic. */
    twx_harness_require(twx_harness_rec.message_count == before_messages,
        "a route call emitted a diagnostic message (the route stopped)");

    reference_state(ref, &post_state);

    /* Cue semantics, secondary to the exact parity above. The reference's RIOT
     * cells can be sampled mid-Logic, so a call whose cue state changes across
     * its boundaries makes no semantic claim. While the cue is active on both
     * boundaries the batch must carry a nonzero sample; once the cue has been
     * quiet for the six-call decay window the Q30 blocker has decayed below
     * one int16 step, so the batch must be all zero. */
    if (pre_state.cue_frames != 0u && post_state.cue_frames != 0u) {
        session->quiet_streak = 0u;
        twx_harness_require(!batch_is_silent(ref->call_pcm_count),
            "a cue-active call published a silent audio batch");
    } else if (pre_state.cue_frames == 0u && post_state.cue_frames == 0u) {
        ++session->quiet_streak;
        if (session->quiet_streak >= 6u)
            twx_harness_require(batch_is_silent(ref->call_pcm_count),
                "a quiet call after the cue tail published a nonzero batch");
    } else {
        session->quiet_streak = 0u;
    }

    /* Lockstep: the module's published frame must equal the reference's. */
    twx_harness_require(
        fnv1a64(twx_harness_rec.video_argb,
            sizeof twx_harness_rec.video_argb) ==
        fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb),
        "the module frame diverged from the live reference");

    if (post_state.collected > session->collected_seen) {
        session->checkpoints +=
            (unsigned)(post_state.collected - session->collected_seen);
        session->collected_seen = post_state.collected;
    }
    if (post_state.mode == TWX_BEACON_MODE_COMPLETE &&
        post_state.collected ==
            twx_beacon_board(session->board_id)->target_count &&
        post_state.target == 0xFFu)
        session->saw_complete = true;
    session->last_state = post_state;
    session->prev_buttons = buttons;

    /* The published frame is the last complete frame; the ideal model's frame
     * step renders it. The one-line chunk stops mid-Logic: a call reads the
     * current input's switches, but the mode/cursor transition and the PREVIOUS
     * write complete at the start of the next call. The published frame and the
     * reference's RIOT cells therefore reflect the *previous* call's input, so
     * the frame-aligned model advances with the previous input and the current
     * input's step becomes the next candidate. */
    assert_frame_geometry();
    ideal_before = session->ideal;
    ideal_previous = ideal_before;
    (void)twx_beacon_step(&ideal_previous, previous_input);
    ideal_current = ideal_previous;
    (void)twx_beacon_step(&ideal_current, model_input);
    session->ideal = ideal_previous;
    if (!frame_matches_state(&ideal_before, ref) &&
        !frame_matches_state(&ideal_current, ref) &&
        !frame_matches_state(&ideal_previous, ref)) {
        (void)fprintf(stderr,
            "LIBRETRO_BEACON_CANDIDATES: board=%s frame=%u "
            "before[m=%u c=%u k=%u t=%u q=%u] current[m=%u c=%u k=%u t=%u "
            "q=%u] previous[m=%u c=%u k=%u t=%u q=%u]\n",
            twx_beacon_board(session->board_id)->name, session->route_frames,
            (unsigned)ideal_before.mode, (unsigned)ideal_before.cursor,
            (unsigned)ideal_before.collected, (unsigned)ideal_before.target,
            (unsigned)ideal_before.cue_frames,
            (unsigned)ideal_current.mode, (unsigned)ideal_current.cursor,
            (unsigned)ideal_current.collected, (unsigned)ideal_current.target,
            (unsigned)ideal_current.cue_frames,
            (unsigned)ideal_previous.mode, (unsigned)ideal_previous.cursor,
            (unsigned)ideal_previous.collected, (unsigned)ideal_previous.target,
            (unsigned)ideal_previous.cue_frames);
        assert_frame_matches_state(&ideal_current, ref, session->route_frames,
            description);
    }
}

/* Drive the full authored route through the real module: one title idle frame,
 * a fresh start with Fire, each leg's press and neutral release, five cue-tail
 * frames after the first collection, five terminal held-control frames, and a
 * terminal guest Reset. Each call validates the reference transition and the
 * published picture; the terminal state is asserted from the reference cells. */
static void run_route(twx_route_session *session, uint8_t board_id)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const twx_beacon_route_leg *legs = board_id == TWX_BEACON_BOARD_F6_16K
        ? twx_beacon_f6_route : twx_beacon_f4_route;
    const size_t leg_count = board_id == TWX_BEACON_BOARD_F6_16K
        ? sizeof twx_beacon_f6_route / sizeof twx_beacon_f6_route[0]
        : sizeof twx_beacon_f4_route / sizeof twx_beacon_f4_route[0];
    unsigned leg;
    unsigned pulse;

    twx_harness_require(twx_beacon_route_valid(board_id),
        "the frozen independent route is invalid");
    twx_harness_require(leg_count == board->target_count,
        "the route leg count differs from the board's target count");
    twx_beacon_boot(&session->ideal, board_id);

    route_call(session, 0u, 0, "title idle");
    route_call(session, TWX_BEACON_INPUT_FIRE, 0, "fresh title start");
    /* The one-line chunk stops mid-Logic, so the Fire transition completes in
     * the next call; a neutral settle call lets it land before the assertion. */
    route_call(session, 0u, 0, "fresh start settle");
    twx_harness_require(
        session->last_state.mode == TWX_BEACON_MODE_ACTIVE &&
        session->last_state.target == board->targets[0] &&
        session->last_state.marker == board->markers[0],
        "a fresh game did not start at the first bank-owned target");

    for (leg = 0u; leg < leg_count; ++leg) {
        const twx_beacon_route_leg route_leg = legs[leg];

        for (pulse = 0u; pulse < route_leg.pulses; ++pulse) {
            route_call(session, route_leg.direction, 0, "route press");
            route_call(session, 0u, 0, "route release");
            if (leg == 0u && pulse + 1u == route_leg.pulses) {
                unsigned cue_tail;

                for (cue_tail = 0u; cue_tail < 5u; ++cue_tail)
                    route_call(session, 0u, 0, "cue tail");
            }
        }
    }

    /* The reference's own cells prove the route reached completion; the model's
     * ideal schedule is validated separately. The adapter's chunk phase can
     * place the final collection one call later, so the lane requires that the
     * reference reached completion and every checkpoint, not that the last call
     * is the exact instant. */
    twx_harness_require(
        session->saw_complete &&
        session->checkpoints == board->target_count,
        "the full route did not reach its bank-owned terminal state");

    /* Mix fresh, held, released and re-pressed controls while the terminal
     * screen remains fixed and the six-frame cue reaches silence. */
    {
        static const uint8_t terminal_inputs[5] = {
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
            0u,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT,
        };
        size_t index;

        for (index = 0u; index < sizeof terminal_inputs; ++index)
            route_call(session, terminal_inputs[index], 0,
                "terminal hold input");
    }

    route_call(session, 0u, 1, "terminal guest Reset");
    /* The reset switch is read before the mid-Logic split, so it completes in
     * this call; the assertion reads the restored title state directly. */
    twx_harness_require(
        session->last_state.mode == TWX_BEACON_MODE_TITLE &&
        session->last_state.cursor == 0u &&
        session->last_state.collected == 0u &&
        session->last_state.cue_frames == 0u,
        "the terminal guest Reset did not restore the title state");
    {
        twx_beacon_state booted;

        twx_beacon_boot(&booted, board_id);
        twx_harness_require(cells_equal(&session->last_state, &booted),
            "the terminal guest Reset state differs from a fresh boot");
    }
}

/* Validate the authored schedule independently of the adapter: the ideal
 * frame-aligned model must produce the expected events, every checkpoint,
 * completion and the terminal reset in the native consumer's frame count. */
static void validate_schedule(uint8_t board_id)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const twx_beacon_route_leg *legs = board_id == TWX_BEACON_BOARD_F6_16K
        ? twx_beacon_f6_route : twx_beacon_f4_route;
    const size_t leg_count = board_id == TWX_BEACON_BOARD_F6_16K
        ? sizeof twx_beacon_f6_route / sizeof twx_beacon_f6_route[0]
        : sizeof twx_beacon_f4_route / sizeof twx_beacon_f4_route[0];
    const unsigned expected_frames =
        board_id == TWX_BEACON_BOARD_F6_16K ? 49u : 75u;
    twx_beacon_state model;
    unsigned leg;
    unsigned pulse;
    unsigned frames = 0u;
    unsigned checkpoints = 0u;

    twx_harness_require(twx_beacon_route_valid(board_id),
        "the frozen independent route is invalid");
    twx_harness_require(leg_count == board->target_count,
        "the route leg count differs from the board's target count");
    twx_beacon_boot(&model, board_id);

    twx_harness_require(
        twx_beacon_step(&model, (twx_beacon_input){0u, 0u}) ==
            TWX_BEACON_EVENT_NONE, "the title idle frame did not stay idle");
    ++frames;
    twx_harness_require(
        twx_beacon_step(&model, (twx_beacon_input){TWX_BEACON_INPUT_FIRE, 0u}) ==
            TWX_BEACON_EVENT_START, "the fresh start frame did not start");
    ++frames;
    twx_harness_require(
        model.mode == TWX_BEACON_MODE_ACTIVE &&
        model.target == board->targets[0] &&
        model.marker == board->markers[0],
        "the ideal schedule did not start at the first target");

    for (leg = 0u; leg < leg_count; ++leg) {
        const twx_beacon_route_leg route_leg = legs[leg];

        for (pulse = 0u; pulse < route_leg.pulses; ++pulse) {
            const uint8_t event_expected =
                pulse + 1u == route_leg.pulses
                    ? (route_leg.checkpoint == board->target_count
                           ? TWX_BEACON_EVENT_COMPLETE
                           : TWX_BEACON_EVENT_COLLECT)
                    : TWX_BEACON_EVENT_NONE;
            const twx_beacon_input press = {route_leg.direction, 0u};

            twx_harness_require(
                twx_beacon_step(&model, press) == event_expected,
                "the ideal schedule produced a different route event");
            ++frames;
            if (event_expected == TWX_BEACON_EVENT_COLLECT ||
                event_expected == TWX_BEACON_EVENT_COMPLETE) {
                ++checkpoints;
                twx_harness_require(
                    model.collected == route_leg.checkpoint &&
                    model.cue_frames == TWX_BEACON_CUE_FRAMES,
                    "the ideal schedule missed a collection or cue");
            }
            twx_harness_require(
                twx_beacon_step(&model, (twx_beacon_input){0u, 0u}) ==
                    TWX_BEACON_EVENT_NONE,
                "the ideal schedule release frame was not neutral");
            ++frames;
            if (leg == 0u && pulse + 1u == route_leg.pulses) {
                unsigned cue_tail;

                for (cue_tail = 0u; cue_tail < 5u; ++cue_tail) {
                    twx_harness_require(
                        twx_beacon_step(&model, (twx_beacon_input){0u, 0u}) ==
                            TWX_BEACON_EVENT_NONE,
                        "the ideal cue tail was not neutral");
                    ++frames;
                }
                twx_harness_require(model.cue_frames == 0u,
                    "the ideal six-frame cue did not reach its tail");
            }
        }
    }
    twx_harness_require(
        checkpoints == board->target_count &&
        model.mode == TWX_BEACON_MODE_COMPLETE &&
        model.target == 0xFFu &&
        model.marker == board->markers[board->target_count - 1u],
        "the ideal schedule did not reach its terminal state");

    {
        static const uint8_t terminal_inputs[5] = {
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_RIGHT,
            0u,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT,
            TWX_BEACON_INPUT_FIRE | TWX_BEACON_INPUT_LEFT,
        };
        size_t index;

        for (index = 0u; index < sizeof terminal_inputs; ++index) {
            const twx_beacon_input hold = {terminal_inputs[index], 0u};

            twx_harness_require(
                twx_beacon_step(&model, hold) == TWX_BEACON_EVENT_NONE,
                "the ideal terminal hold produced an event");
            ++frames;
            twx_harness_require(
                model.mode == TWX_BEACON_MODE_COMPLETE &&
                model.cursor == board->targets[board->target_count - 1u] &&
                model.collected == board->target_count,
                "the ideal terminal hold changed the completed route");
        }
    }
    twx_harness_require(model.cue_frames == 0u,
        "the ideal terminal cue was not silent");
    twx_harness_require(
        twx_beacon_step(&model, (twx_beacon_input){0u, 1u}) ==
            TWX_BEACON_EVENT_RESET,
        "the ideal terminal reset did not reset");
    ++frames;
    twx_harness_require(
        model.mode == TWX_BEACON_MODE_TITLE &&
        model.cursor == 0u && model.collected == 0u && model.cue_frames == 0u,
        "the ideal terminal reset did not restore the title");
    twx_harness_require(frames == expected_frames,
        "the ideal schedule frame count differs from the native consumer");
}

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

/* Boot the loaded module until its first complete frame publishes, then assert
 * the authored title picture against the live reference. */
static void boot_and_anchor(twx_harness_lib *api, twx_route_reference *ref)
{
    twx_beacon_state observed;
    twx_input neutral;
    unsigned boot_calls;
    bool published = false;

    memset(&neutral, 0, sizeof neutral);
    for (boot_calls = 0; boot_calls < TWX_BEACON_BOOT_CAP; ++boot_calls) {
        const unsigned before_video = twx_harness_rec.video_calls;
        const unsigned before_nonnull = twx_harness_rec.video_nonnull_calls;
        const unsigned before_audio = twx_harness_rec.audio_calls;
        const unsigned before_batch = twx_harness_rec.audio_batch_calls;
        const unsigned before_poll = twx_harness_rec.input_poll_calls;
        const unsigned before_state = twx_harness_rec.input_state_calls;

        twx_harness_begin_call();
        script_input(0u, 0);
        api->run();
        reference_run(ref, &neutral);
        reference_check_invariant(ref);

        if (ref->presentation.frames > 0u) {
            published = true;
            assert_publishing_call(before_video, before_nonnull, before_audio,
                before_batch, before_poll, before_state, ref);
            break;
        }

        /* A non-publishing call is allowed only before the first publication:
         * it submits a zero-geometry NULL frame and no audio batch. */
        twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
            "a non-publishing boot call did not emit exactly one video callback");
        twx_harness_require(!twx_harness_rec.video_has_frame,
            "a boot call submitted a non-NULL frame before the first publication");
        twx_harness_require(twx_harness_rec.audio_calls == before_audio,
            "a boot call used the single-sample audio callback");
        twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
            "a non-publishing boot call submitted an audio batch");
    }
    twx_harness_require(published,
        "the title frame did not publish within the boot cap");
    twx_harness_require(ref->presentation.frames == 1u,
        "the first publication was not exactly one frame");

    /* The title anchor: the published frame is the authored title picture and
     * matches the live reference. */
    reference_state(ref, &observed);
    twx_harness_require(observed.mode == TWX_BEACON_MODE_TITLE,
        "the first published frame is not the title");
    assert_frame_matches_state(&observed, ref, 0u, "title anchor");
}

/* Validate the authored schedule independently, then drive it through the real
 * module and require every route frame and checkpoint. */
static void drive_loaded_route(twx_harness_lib *api, uint8_t board_id,
                               twx_route_reference *ref,
                               twx_route_session *session)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);

    boot_and_anchor(api, ref);

    memset(session, 0, sizeof *session);
    session->api = api;
    session->ref = ref;
    session->board_id = board_id;
    validate_schedule(board_id);
    run_route(session, board_id);

    /* The authored schedule plus the one neutral settle call that lets the
     * mid-Logic Fire transition complete before the fresh-start assertion. */
    twx_harness_require(
        session->route_frames ==
            (board_id == TWX_BEACON_BOARD_F6_16K ? 50u : 76u),
        "the route did not publish the expected number of frames");
    twx_harness_require(session->checkpoints == board->target_count,
        "the route did not reach every checkpoint");
}

static int run_positive(uint8_t board_id, const char *image_path,
                        const char *module_path)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    uint8_t image[TWX_BEACON_IMAGE_CAPACITY];
    twx_harness_lib api;
    struct retro_game_info game;
    twx_route_reference ref;
    twx_route_session session;
    size_t extent;

    twx_harness_require(board != NULL,
        "the selected board is not in the route contract");
    extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    twx_harness_require(read_image(image_path, image, extent),
        "the Beacon image read/close failed or its extent differs from the board contract");

    reference_create(&ref, board_id, image, extent);

    if (twx_harness_open(module_path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    /* The frontend answers the mapper option with the selected board; the
     * update flag stays false so the adapter never reports a live change. */
    twx_harness_option_mapper = board->name;
    twx_harness_option_update = false;

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = extent;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "Beacon content load was refused under the selected mapper");
    twx_harness_require(
        twx_harness_rec.pixel_format_request_count >= 1u &&
        twx_harness_rec.pixel_format_requests[0] ==
            (unsigned)RETRO_PIXEL_FORMAT_XRGB8888,
        "the first pixel-format request was not XRGB8888");
    twx_harness_require(twx_harness_rec.message_count == 0u,
        "the Beacon load emitted a diagnostic message");

    drive_loaded_route(&api, board_id, &ref, &session);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    {
        const char *marker = board_id == TWX_BEACON_BOARD_F6_16K
            ? "LIBRETRO_BEACON_F6_PASS" : "LIBRETRO_BEACON_F4_PASS";
        (void)printf(
            "%s frames=%u checkpoints=%u board=%s video_calls=%u "
            "call_pcm=%zu audio_batches=%u native_boundaries=%llu "
            "published_frames=%llu hash=%016llx\n",
            marker, session.route_frames, session.checkpoints, board->name,
            twx_harness_rec.video_nonnull_calls, ref.call_pcm_count,
            twx_harness_rec.audio_batch_calls,
            (unsigned long long)ref.native_boundaries,
            (unsigned long long)ref.published_frames,
            (unsigned long long)fnv1a64(ref.presentation.pixels,
                sizeof twx_harness_rec.video_argb));
    }

    reference_destroy(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named negative controls                                                   */
/* ------------------------------------------------------------------------- */

/* Open the real module, install the recorder and initialize it. Every control
 * observes its refusal through the same frontend the positive lanes use. */
static void open_and_init(const char *module_path, twx_harness_lib *api)
{
    if (twx_harness_open(module_path, api) != 0)
        exit(1);
    twx_harness_install(api);
    twx_harness_phase = TWX_PHASE_INIT;
    api->init();
}

/* A refused load must emit exactly one message equal to the expected template
 * and carrying neither a path separator nor the content path canary. */
static void assert_refusal_message(unsigned before_messages,
                                   const char *expected_message,
                                   const char *canary)
{
    twx_harness_require(
        twx_harness_rec.message_count == before_messages + 1u,
        "a refused load did not emit exactly one diagnostic message");
    twx_harness_require(
        strcmp(twx_harness_rec.last_message, expected_message) == 0,
        "a refused load did not emit the exact bounded message");
    twx_harness_require(strchr(twx_harness_rec.last_message, '/') == NULL,
        "a refusal message contains a path separator");
    twx_harness_require(strstr(twx_harness_rec.last_message, canary) == NULL,
        "a refusal message leaked the content path");
}

/* A refused load leaves no machine: retro_run must publish nothing. */
static void assert_unloaded_run_publishes_nothing(twx_harness_lib *api)
{
    const unsigned before_video = twx_harness_rec.video_calls;
    const unsigned before_nonnull = twx_harness_rec.video_nonnull_calls;
    const unsigned before_audio = twx_harness_rec.audio_calls;
    const unsigned before_batch = twx_harness_rec.audio_batch_calls;
    const unsigned before_messages = twx_harness_rec.message_count;

    api->run();
    twx_harness_require(twx_harness_rec.video_calls == before_video,
        "retro_run emitted a video callback while the core was unloaded");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == before_nonnull,
        "retro_run published a frame while the core was unloaded");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "retro_run emitted a single-sample audio callback while unloaded");
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
        "retro_run submitted an audio batch while the core was unloaded");
    twx_harness_require(twx_harness_rec.message_count == before_messages,
        "retro_run emitted a diagnostic message while the core was unloaded");
}

/* The bad-input control swaps the second leg's direction. For F6 the authored
 * leg 2 is LEFT times 2, so the control runs RIGHT times 2; for F4 the authored
 * leg 2 is LEFT times 1, so the control runs RIGHT times 1. */
static uint8_t swapped_direction(uint8_t direction)
{
    return direction == TWX_BEACON_INPUT_LEFT
        ? TWX_BEACON_INPUT_RIGHT : TWX_BEACON_INPUT_LEFT;
}

/* Step the model and fail closed the moment the swapped schedule completes.
 * The precheck runs before any module call, so a completing swap can never
 * produce a vacuous control. */
static uint8_t model_step_checked(twx_beacon_state *model,
                                  const twx_beacon_board_contract *board,
                                  twx_beacon_input input, const char *phase)
{
    const uint8_t event = twx_beacon_step(model, input);

    if (model->mode == TWX_BEACON_MODE_COMPLETE) {
        (void)fprintf(stderr,
            "LIBRETRO_BEACON_BAD_INPUT_VACUOUS: board=%s phase=%s "
            "collected=%u target=%u\n",
            board->name, phase, (unsigned)model->collected,
            (unsigned)model->target);
        twx_harness_require(false,
            "the swapped second leg completed the model; the control would be vacuous");
    }
    return event;
}

/* Prove in the model alone that the swapped second leg never reaches
 * MODE_COMPLETE within the bounded call cap. */
static void bad_input_model_precheck(uint8_t board_id)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const twx_beacon_route_leg *legs = board_id == TWX_BEACON_BOARD_F6_16K
        ? twx_beacon_f6_route : twx_beacon_f4_route;
    const size_t leg_count = board_id == TWX_BEACON_BOARD_F6_16K
        ? sizeof twx_beacon_f6_route / sizeof twx_beacon_f6_route[0]
        : sizeof twx_beacon_f4_route / sizeof twx_beacon_f4_route[0];
    twx_beacon_state model;
    unsigned leg;
    unsigned pulse;
    unsigned calls = 0u;
    unsigned checkpoints = 0u;

    twx_harness_require(twx_beacon_route_valid(board_id),
        "the frozen independent route is invalid");
    twx_beacon_boot(&model, board_id);

    ++calls;
    twx_harness_require(
        model_step_checked(&model, board, (twx_beacon_input){0u, 0u},
            "stalled title idle") == TWX_BEACON_EVENT_NONE,
        "the stalled title idle frame did not stay idle");
    ++calls;
    twx_harness_require(
        model_step_checked(&model, board,
            (twx_beacon_input){TWX_BEACON_INPUT_FIRE, 0u},
            "stalled fresh title start") == TWX_BEACON_EVENT_START,
        "the stalled fresh start frame did not start");

    for (leg = 0u; leg < leg_count; ++leg) {
        const twx_beacon_route_leg route_leg = legs[leg];
        const uint8_t direction = leg == 1u
            ? swapped_direction(route_leg.direction) : route_leg.direction;

        for (pulse = 0u; pulse < route_leg.pulses; ++pulse) {
            const uint8_t event = model_step_checked(&model, board,
                (twx_beacon_input){direction, 0u}, "stalled route press");

            ++calls;
            if (event == TWX_BEACON_EVENT_COLLECT)
                ++checkpoints;
            ++calls;
            (void)model_step_checked(&model, board,
                (twx_beacon_input){0u, 0u}, "stalled route release");
            if (leg == 0u && pulse + 1u == route_leg.pulses) {
                unsigned cue_tail;

                for (cue_tail = 0u; cue_tail < 5u; ++cue_tail) {
                    ++calls;
                    (void)model_step_checked(&model, board,
                        (twx_beacon_input){0u, 0u}, "stalled cue tail");
                }
            }
        }
    }
    twx_harness_require(calls <= TWX_BEACON_ROUTE_CALL_CAP,
        "the model-only precheck exceeded the bounded call cap");
    twx_harness_require(checkpoints == 1u,
        "the swapped second leg did not stall after the first checkpoint");
    twx_harness_require(
        model.mode == TWX_BEACON_MODE_ACTIVE &&
        model.collected == 1u && model.target == board->targets[1],
        "the swapped second leg did not stall the model at the expected stage");
}

/* Drive the same schedule through the module with the second leg's direction
 * swapped, and require the route to stall after the first checkpoint. */
static void run_stalled_schedule(twx_route_session *session, uint8_t board_id)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const twx_beacon_route_leg *legs = board_id == TWX_BEACON_BOARD_F6_16K
        ? twx_beacon_f6_route : twx_beacon_f4_route;
    const size_t leg_count = board_id == TWX_BEACON_BOARD_F6_16K
        ? sizeof twx_beacon_f6_route / sizeof twx_beacon_f6_route[0]
        : sizeof twx_beacon_f4_route / sizeof twx_beacon_f4_route[0];
    unsigned leg;
    unsigned pulse;

    twx_harness_require(twx_beacon_route_valid(board_id),
        "the frozen independent route is invalid");
    twx_beacon_boot(&session->ideal, board_id);

    route_call(session, 0u, 0, "stalled title idle");
    route_call(session, TWX_BEACON_INPUT_FIRE, 0, "stalled fresh title start");
    /* The one-line chunk stops mid-Logic; a neutral settle call lets the Fire
     * transition complete before the assertion. */
    route_call(session, 0u, 0, "stalled fresh start settle");
    twx_harness_require(
        session->last_state.mode == TWX_BEACON_MODE_ACTIVE &&
        session->last_state.target == board->targets[0] &&
        session->last_state.marker == board->markers[0],
        "the stalled route did not start at the first target");

    for (leg = 0u; leg < leg_count; ++leg) {
        const twx_beacon_route_leg route_leg = legs[leg];
        const uint8_t direction = leg == 1u
            ? swapped_direction(route_leg.direction) : route_leg.direction;

        for (pulse = 0u; pulse < route_leg.pulses; ++pulse) {
            route_call(session, direction, 0, "stalled route press");
            route_call(session, 0u, 0, "stalled route release");
            if (leg == 0u && pulse + 1u == route_leg.pulses) {
                unsigned cue_tail;

                for (cue_tail = 0u; cue_tail < 5u; ++cue_tail)
                    route_call(session, 0u, 0, "stalled cue tail");
            }
        }
    }

    twx_harness_require(session->checkpoints == 1u,
        "the swapped input route did not stall after the first checkpoint");
    twx_harness_require(!session->saw_complete,
        "the swapped input schedule completed the module route");
    twx_harness_require(
        session->last_state.mode == TWX_BEACON_MODE_ACTIVE &&
        session->last_state.collected == 1u &&
        session->last_state.target == board->targets[1],
        "the module did not stall at the expected leg");
    twx_harness_require(
        session->ideal.mode == TWX_BEACON_MODE_ACTIVE &&
        session->ideal.collected == 1u,
        "the frame-aligned model did not stall with the module");
}

/* CTRL-02 wrong-mapper control: the F6 image under f4-32k and the F4 image
 * under f6-16k are refused before a machine exists, with the exact path-free
 * message and no publication from an unloaded retro_run. The same image under
 * its own mapper completes the route in the same invocation. */
static int run_control_wrong_mapper(uint8_t board_id, const char *image_path,
                                    const char *module_path)
{
    static const char canary[] = "twx-canary-path-should-not-appear";
    static const char f6_as_f4_message[] =
        "twentysixhundo: twx_mapper=f4-32k expects 32768 bytes; received 16384 bytes. Content not loaded.";
    static const char f4_as_f6_message[] =
        "twentysixhundo: twx_mapper=f6-16k expects 16384 bytes; received 32768 bytes. Content not loaded.";
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const uint8_t opposite_id = board_id == TWX_BEACON_BOARD_F6_16K
        ? TWX_BEACON_BOARD_F4_32K : TWX_BEACON_BOARD_F6_16K;
    const twx_beacon_board_contract *opposite = twx_beacon_board(opposite_id);
    const char *expected_message = board_id == TWX_BEACON_BOARD_F6_16K
        ? f6_as_f4_message : f4_as_f6_message;
    uint8_t image[TWX_BEACON_IMAGE_CAPACITY];
    twx_harness_lib api;
    struct retro_game_info game;
    twx_route_reference ref;
    twx_route_session session;
    unsigned before_messages;
    size_t extent;
    size_t opposite_extent;

    twx_harness_require(board != NULL && opposite != NULL,
        "the selected board is not in the route contract");
    extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    opposite_extent = (size_t)opposite->bank_count * TWX_BEACON_BANK_SIZE;
    twx_harness_require(read_image(image_path, image, extent),
        "the Beacon image read/close failed or its extent differs from the board contract");
    twx_harness_require(
        (board_id == TWX_BEACON_BOARD_F6_16K &&
         extent == 16384u && opposite_extent == 32768u) ||
        (board_id == TWX_BEACON_BOARD_F4_32K &&
         extent == 32768u && opposite_extent == 16384u),
        "the board contract extents differ from the exact wrong-mapper messages");

    reference_create(&ref, board_id, image, extent);
    open_and_init(module_path, &api);

    /* The opposite board value is the wrong mapper for this image. */
    twx_harness_option_mapper = opposite->name;
    twx_harness_option_update = false;
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = extent;
    game.path = canary;
    before_messages = twx_harness_rec.message_count;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(!api.load_game(&game),
        "a wrong-mapper load was accepted");
    assert_refusal_message(before_messages, expected_message, canary);
    assert_unloaded_run_publishes_nothing(&api);

    /* Positive sibling in the same invocation: the same image under its own
     * mapper completes the route. */
    twx_harness_option_mapper = board->name;
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = extent;
    before_messages = twx_harness_rec.message_count;
    twx_harness_require(api.load_game(&game),
        "the same image was refused under its own mapper");
    twx_harness_require(twx_harness_rec.message_count == before_messages,
        "the correct-mapper sibling load emitted a diagnostic message");
    drive_loaded_route(&api, board_id, &ref, &session);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();
    (void)printf(
        "%s board=%s wrong_mapper=%s route_frames=%u checkpoints=%u\n",
        board_id == TWX_BEACON_BOARD_F6_16K
            ? "LIBRETRO_BEACON_WRONG_MAPPER_F6_PASS"
            : "LIBRETRO_BEACON_WRONG_MAPPER_F4_PASS",
        board->name, opposite->name, session.route_frames,
        session.checkpoints);
    reference_destroy(&ref);
    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* CTRL-02 missing-image control: a NULL game pointer and three absent or empty
 * buffer shapes are refused with the exact bounded message and leave the core
 * loadable, so the correct image publishes the title in the same invocation. */
static int run_control_missing_image(const char *f6_path,
                                     const char *module_path)
{
    static const char canary[] = "twx-canary-path-should-not-appear";
    static const char expected_message[] =
        "twentysixhundo: no content buffer was supplied.";
    const uint8_t board_id = TWX_BEACON_BOARD_F6_16K;
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    uint8_t image[TWX_BEACON_IMAGE_CAPACITY];
    twx_harness_lib api;
    struct retro_game_info game;
    twx_route_reference ref;
    twx_route_session session;
    unsigned before_messages;
    unsigned variant;
    size_t extent;

    twx_harness_require(board != NULL,
        "the selected board is not in the route contract");
    extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    twx_harness_require(read_image(f6_path, image, extent),
        "the Beacon image read/close failed or its extent differs from the board contract");
    twx_harness_require(extent == 16384u,
        "the missing-image control expects the 16384-byte F6 image");

    reference_create(&ref, board_id, image, extent);
    open_and_init(module_path, &api);
    twx_harness_option_mapper = board->name;
    twx_harness_option_update = false;

    for (variant = 0u; variant < 4u; ++variant) {
        memset(&game, 0, sizeof game);
        switch (variant) {
        case 0u:
            /* A NULL game pointer. */
            break;
        case 1u:
            /* data = NULL with size = 0. */
            game.data = NULL;
            game.size = 0u;
            game.path = canary;
            break;
        case 2u:
            /* data = image with size = 0. */
            game.data = image;
            game.size = 0u;
            game.path = canary;
            break;
        default:
            /* data = NULL with size = 4096. */
            game.data = NULL;
            game.size = 4096u;
            game.path = canary;
            break;
        }
        before_messages = twx_harness_rec.message_count;
        twx_harness_phase = TWX_PHASE_LOADED;
        twx_harness_require(!api.load_game(variant == 0u ? NULL : &game),
            "an absent or empty content load was accepted");
        assert_refusal_message(before_messages, expected_message, canary);
        assert_unloaded_run_publishes_nothing(&api);
    }

    /* The core stays loadable: the correct F6 image publishes the title. */
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = extent;
    before_messages = twx_harness_rec.message_count;
    twx_harness_require(api.load_game(&game),
        "the correct image was refused after the missing-content controls");
    twx_harness_require(twx_harness_rec.message_count == before_messages,
        "the correct-image sibling load emitted a diagnostic message");
    drive_loaded_route(&api, board_id, &ref, &session);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();
    (void)printf(
        "LIBRETRO_BEACON_MISSING_IMAGE_PASS variants=4 board=%s "
        "route_frames=%u checkpoints=%u\n",
        board->name, session.route_frames, session.checkpoints);
    reference_destroy(&ref);
    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* CTRL-02 bad-input control: the swapped second leg provably stalls the model
 * before the module is observed, then stalls the module at the same leg. The
 * correct schedule completes from a fresh unload-and-reload in the same
 * invocation. */
static int run_control_bad_input(uint8_t board_id, const char *image_path,
                                 const char *module_path)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    uint8_t image[TWX_BEACON_IMAGE_CAPACITY];
    twx_harness_lib api;
    struct retro_game_info game;
    twx_route_reference ref;
    twx_route_session stalled;
    twx_route_session session;
    unsigned before_messages;
    size_t extent;

    twx_harness_require(board != NULL,
        "the selected board is not in the route contract");
    extent = (size_t)board->bank_count * TWX_BEACON_BANK_SIZE;
    twx_harness_require(read_image(image_path, image, extent),
        "the Beacon image read/close failed or its extent differs from the board contract");

    /* Prove the control's expectation in the model alone before any module
     * call: a swapped schedule that completes would make the control vacuous. */
    bad_input_model_precheck(board_id);

    reference_create(&ref, board_id, image, extent);
    open_and_init(module_path, &api);
    twx_harness_option_mapper = board->name;
    twx_harness_option_update = false;

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = extent;
    before_messages = twx_harness_rec.message_count;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "the Beacon content load was refused under the selected mapper");
    twx_harness_require(twx_harness_rec.message_count == before_messages,
        "the Beacon load emitted a diagnostic message");

    boot_and_anchor(&api, &ref);
    memset(&stalled, 0, sizeof stalled);
    stalled.api = &api;
    stalled.ref = &ref;
    stalled.board_id = board_id;
    run_stalled_schedule(&stalled, board_id);

    /* The stalled guest cannot follow the title-idle/fire-start schedule, so
     * the positive sibling starts from a fresh unload and reload. The load
     * below must follow the unload, which the absence of the already-loaded
     * refusal in this lane proves. */
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    reference_destroy(&ref);
    reference_create(&ref, board_id, image, extent);
    twx_harness_option_mapper = board->name;
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = extent;
    before_messages = twx_harness_rec.message_count;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "the correct-schedule sibling load was refused after the unload");
    twx_harness_require(twx_harness_rec.message_count == before_messages,
        "the sibling load emitted a diagnostic message");
    drive_loaded_route(&api, board_id, &ref, &session);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();
    (void)printf(
        "%s board=%s stalled_collected=%u route_frames=%u checkpoints=%u\n",
        board_id == TWX_BEACON_BOARD_F6_16K
            ? "LIBRETRO_BEACON_BAD_INPUT_F6_PASS"
            : "LIBRETRO_BEACON_BAD_INPUT_F4_PASS",
        board->name, (unsigned)stalled.last_state.collected,
        session.route_frames, session.checkpoints);
    reference_destroy(&ref);
    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

static int parse_board(const char *name, uint8_t *out)
{
    if (strcmp(name, "f6-16k") == 0) {
        *out = TWX_BEACON_BOARD_F6_16K;
        return 0;
    }
    if (strcmp(name, "f4-32k") == 0) {
        *out = TWX_BEACON_BOARD_F4_32K;
        return 0;
    }
    return 1;
}

static void usage(const char *program)
{
    (void)fprintf(stderr,
        "usage: %s --board f6-16k|f4-32k --f6 <path> --f4 <path> "
        "[--control wrong-mapper|missing-image|bad-input] <twx_libretro.so>\n",
        program);
}

int main(int argc, char **argv)
{
    const char *control = NULL;
    const char *board_name = NULL;
    const char *f6_path = NULL;
    const char *f4_path = NULL;
    const char *module_path = NULL;
    const char *image_path;
    uint8_t board_id;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--control") == 0 && i + 1 < argc) {
            control = argv[++i];
        } else if (strcmp(argv[i], "--board") == 0 && i + 1 < argc) {
            board_name = argv[++i];
        } else if (strcmp(argv[i], "--f6") == 0 && i + 1 < argc) {
            f6_path = argv[++i];
        } else if (strcmp(argv[i], "--f4") == 0 && i + 1 < argc) {
            f4_path = argv[++i];
        } else if (!module_path) {
            module_path = argv[i];
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if (!module_path) {
        usage(argv[0]);
        return 2;
    }

    if (control != NULL) {
        if (strcmp(control, "missing-image") == 0) {
            if (!f6_path) {
                (void)fprintf(stderr,
                    "the missing-image control needs --f6 <path>\n");
                return 2;
            }
            return run_control_missing_image(f6_path, module_path);
        }
        if (strcmp(control, "wrong-mapper") == 0 ||
            strcmp(control, "bad-input") == 0) {
            if (!board_name || parse_board(board_name, &board_id) != 0) {
                (void)fprintf(stderr, "unknown or missing board: %s\n",
                    board_name ? board_name : "<none>");
                return 2;
            }
            image_path = board_id == TWX_BEACON_BOARD_F6_16K
                ? f6_path : f4_path;
            if (!image_path) {
                (void)fprintf(stderr,
                    "the selected board's image path is missing\n");
                return 2;
            }
            if (strcmp(control, "wrong-mapper") == 0)
                return run_control_wrong_mapper(board_id, image_path,
                    module_path);
            return run_control_bad_input(board_id, image_path, module_path);
        }
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    if (!board_name || parse_board(board_name, &board_id) != 0) {
        (void)fprintf(stderr, "unknown or missing board: %s\n",
            board_name ? board_name : "<none>");
        return 2;
    }
    image_path = board_id == TWX_BEACON_BOARD_F6_16K ? f6_path : f4_path;
    if (!image_path) {
        (void)fprintf(stderr, "the selected board's image path is missing\n");
        return 2;
    }

    return run_positive(board_id, image_path, module_path);
}
