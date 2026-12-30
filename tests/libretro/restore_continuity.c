/* Real-module restore continuity harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, makes states from
 * project-authored guests and loads them with retro_unserialize into sessions
 * whose presentation does not match the restored machine. Video must keep
 * publishing: no diagnostic, no stop.
 *
 * A libretro call ends just past a frame boundary. A guest whose VSYNC-off
 * write lands on a line's last color clock ends every other call with the edge
 * not yet in the presentation, so its sessions can also be restored while the
 * kept presentation is still inside VSYNC.
 *
 * Guests with short frames run without a restore and must not stop either. The
 * never-completing guest, which must still stop, is video_fallback's.
 *
 * Guests whose first VSYNC comes after the running no-sync limit must publish:
 * the limit is longer until the first frame boundary, and a state saved during
 * that wait must get there too when a running session restores it.
 *
 * The expected result is computed live by a native reference: a second machine
 * restored from the same snapshot, with its own presentation and the adapter's
 * call rule. No captured emulator output is stored. */

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "restore_guest.h"
#include "presentation.h"
#include "video.h"
#include "twentysixhundo/twentysixhundo.h"

#include <stdio.h>
#include <string.h>

#define TWX_CHUNK TWX_LIBRETRO_CHUNK
#define TWX_MAX_CHUNKS TWX_LIBRETRO_MAX_CHUNKS

/* The serialized payload is the frozen NTSC snapshot. */
#define TWX_RESTORE_STATE_SIZE 692u

/* Calls run before a restore so the session's presentation is warmed. */
#define TWX_RESTORE_WARMUP 6u

/* A restored session must publish within this many calls, and then on every one
 * of the following TWX_RESTORE_STEADY_CALLS calls. The line-end guest publishes
 * on every second call, and needs up to two more calls to start when its
 * presentation misses the first edge. */
#define TWX_RESTORE_SETTLE_CALLS 3u
#define TWX_RESTORE_LINE_END_SETTLE_CALLS 5u
#define TWX_RESTORE_STEADY_CALLS 8u

/* ------------------------------------------------------------------------- */
/* Native reference                                                          */
/* ------------------------------------------------------------------------- */

typedef struct twx_restore_reference {
    twx_machine *machine;
    twx_presentation presentation;
    twx_input input;
    uint64_t native_boundaries;
} twx_restore_reference;

static void reference_open_region(twx_restore_reference *ref,
                                  const uint8_t *image, const twx_input *input,
                                  twx_presentation_region region)
{
    memset(ref, 0, sizeof *ref);
    ref->input = *input;
    twx_presentation_select_region(&ref->presentation, region);
    twx_harness_require(
        twx_machine_create(twx_presentation_profile_for_region(region),
            &ref->machine) == TWX_OK,
        "reference machine creation failed");
    twx_harness_require(
        twx_machine_load_cartridge(ref->machine, TWX_CART_UNBANKED_4K, image,
            TWX_FIXTURE_ROM_SIZE) == TWX_OK,
        "reference cartridge load failed");
}

static void reference_open(twx_restore_reference *ref, const uint8_t *image,
                           const twx_input *input)
{
    reference_open_region(ref, image, input, TWX_PRESENTATION_NTSC);
}

static void reference_close(twx_restore_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

static void reference_save(const twx_restore_reference *ref, uint8_t *state)
{
    size_t written = 0u;

    twx_harness_require(
        twx_machine_save_snapshot(ref->machine, state, TWX_RESTORE_STATE_SIZE,
            &written) == TWX_OK &&
        written == TWX_RESTORE_STATE_SIZE,
        "reference snapshot save failed");
}

/* Advance by one span of at most one chunk. The samples are fed to the
 * presentation only when `present` is set, so state making can skip it. */
static void reference_span(twx_restore_reference *ref, unsigned clocks,
                           bool present, twx_av_sample *samples,
                           uint64_t *boundaries)
{
    twx_output_buffers output;
    twx_advance_result result;

    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = clocks;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
    twx_harness_require(
        twx_machine_advance(ref->machine, &ref->input, clocks, &output,
            &result) == TWX_OK &&
        result.consumed_color_clocks == clocks,
        "reference advance failed");
    ref->native_boundaries += result.observed_frame_boundaries;
    if (boundaries)
        *boundaries += result.observed_frame_boundaries;
    if (present)
        twx_harness_require(
            twx_presentation_consume(&ref->presentation, samples,
                result.samples_written),
            "reference presentation refused a span");
}

/* One uninterrupted reference call with the adapter's stop rule. Returns true
 * when the call published a new frame. */
static bool reference_run(twx_restore_reference *ref)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        twx_av_sample samples[TWX_CHUNK];

        reference_span(ref, TWX_CHUNK, true, samples, NULL);
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
    return ref->presentation.frames != frames_before;
}

/* ------------------------------------------------------------------------- */
/* Module session                                                            */
/* ------------------------------------------------------------------------- */

static void session_open(twx_harness_lib *api, const uint8_t *image)
{
    struct retro_game_info game;

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = TWX_FIXTURE_ROM_SIZE;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game), "content load was refused");
}

static void session_close(twx_harness_lib *api)
{
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
}

/* One retro_run. A diagnostic is a failure. Returns true when the call
 * published a new frame: only a publishing call submits an audio batch, while a
 * resubmitted old frame carries none. */
static bool module_run(twx_harness_lib *api)
{
    const unsigned messages = twx_harness_rec.message_count;
    const unsigned batches = twx_harness_rec.audio_batch_calls;

    twx_harness_begin_call();
    api->run();
    if (twx_harness_rec.message_count != messages)
        (void)fprintf(stderr, "diagnostic: %s\n",
            twx_harness_rec.last_message);
    twx_harness_require(twx_harness_rec.message_count == messages,
        "a session that must keep running emitted a diagnostic");
    return twx_harness_rec.audio_batch_calls == batches + 1u;
}

static bool frame_equals_reference(const twx_restore_reference *ref)
{
    return memcmp(twx_harness_rec.video_argb, ref->presentation.pixels,
        sizeof twx_harness_rec.video_argb) == 0;
}

/* ------------------------------------------------------------------------- */
/* Guests and states                                                         */
/* ------------------------------------------------------------------------- */

/* A held D-pad Right keeps the input-probe's position counter moving, so each
 * of its frames differs from the last. */
static void hold_right(twx_input *input)
{
    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);
    twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_RIGHT] = 1;
    memset(input, 0, sizeof *input);
    input->joystick_right = true;
}

/* A state saved part way through a line in the middle of the picture: five whole
 * frames, then 100 lines and 117 color clocks. */
static void make_mid_line_state(const uint8_t *image, const twx_input *input,
                                uint8_t *state)
{
    twx_restore_reference ref;
    twx_av_sample samples[TWX_CHUNK];
    uint64_t boundaries = 0u;
    unsigned line;

    reference_open(&ref, image, input);
    while (boundaries < 5u)
        reference_span(&ref, TWX_CHUNK, false, samples, &boundaries);
    for (line = 0; line < 100u; ++line)
        reference_span(&ref, TWX_CHUNK, false, samples, NULL);
    reference_span(&ref, 117u, false, samples, NULL);
    reference_save(&ref, state);
    reference_close(&ref);
}

/* ------------------------------------------------------------------------- */
/* restore_guest states                                                      */
/* ------------------------------------------------------------------------- */

/* The counter value whose frame is the guest's first short one. */
#define TWX_RESTORE_FIRST_SHORT 6u

/* Where a native state is taken, counted from the start of the sixth VSYNC or
 * from the middle of the picture. */
typedef struct twx_restore_point {
    const char *name;
    bool from_vsync;
    unsigned lines;
    unsigned clocks;
} twx_restore_point;

static const twx_restore_point restore_points[] = {
    {"vsync-line-1", true, 0u, 0u},
    {"vsync-line-2", true, 1u, 0u},
    {"vsync-line-3", true, 2u, 0u},
    {"vsync-line-1-mid", true, 0u, 117u},
    {"vsync-line-2-mid", true, 1u, 117u},
    {"vsync-last-clocks", true, 2u, 11u},
    {"picture-line-start", false, 100u, 0u},
    {"picture-mid-line", false, 100u, 117u},
    {"picture-hblank", false, 100u, 30u},
};

static void make_point_state(const uint8_t *image,
    const twx_restore_point *point, uint8_t *state)
{
    const twx_input input = {0};
    twx_restore_reference ref;
    twx_av_sample samples[TWX_CHUNK];
    uint64_t boundaries = 0u;
    unsigned line;

    reference_open(&ref, image, &input);
    while (boundaries < 5u)
        reference_span(&ref, TWX_CHUNK, false, samples, &boundaries);
    if (point->from_vsync) {
        /* Whole lines until one ends inside VSYNC: a line-aligned state. */
        do {
            reference_span(&ref, TWX_CHUNK, false, samples, NULL);
        } while ((samples[TWX_CHUNK - 1u].video_flags & TWX_VIDEO_VSYNC) == 0);
    }
    for (line = 0; line < point->lines; ++line)
        reference_span(&ref, TWX_CHUNK, false, samples, NULL);
    if (point->clocks != 0u)
        reference_span(&ref, point->clocks, false, samples, NULL);
    if (point->from_vsync)
        twx_harness_require(
            (samples[(point->clocks ? point->clocks : TWX_CHUNK) - 1u]
                .video_flags & TWX_VIDEO_VSYNC) != 0,
            "a VSYNC restore point fell outside VSYNC");
    reference_save(&ref, state);
    reference_close(&ref);
}

/* ------------------------------------------------------------------------- */
/* Resumption                                                                */
/* ------------------------------------------------------------------------- */

/* How a session is prepared before the state is loaded. `calls` retro_run calls
 * are mirrored by a native reference, which says whether the module's kept
 * presentation is inside VSYNC or past the edge (the "mid-picture" sessions). */
typedef struct twx_restore_session {
    const char *name;
    unsigned calls;
    bool in_vsync;
} twx_restore_session;

/* A guest whose write lands early in a line always ends a call past the edge. */
static const twx_restore_session mid_line_sessions[] = {
    {"fresh", 0u, false},
    {"warmed-mid-picture", TWX_RESTORE_WARMUP, false},
};

/* A guest whose write lands on a line's last clock ends every other call with
 * the edge still to come. */
static const twx_restore_session line_end_sessions[] = {
    {"fresh", 0u, false},
    {"warmed-mid-picture", TWX_RESTORE_WARMUP, false},
    {"warmed-mid-vsync", TWX_RESTORE_WARMUP + 1u, true},
};

/* More frames than any case reaches: states are taken within the first eight. */
#define TWX_REFERENCE_FRAMES 40u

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

/* The frames an uninterrupted reference publishes from power-on, in order.
 * Every state the cases load lies on this timeline. */
static void reference_frames(const uint8_t *image, uint64_t *frames)
{
    const twx_input input = {0};
    twx_restore_reference ref;
    unsigned count = 0u;
    unsigned call;

    reference_open(&ref, image, &input);
    for (call = 0; call < 3u * TWX_REFERENCE_FRAMES &&
                   count < TWX_REFERENCE_FRAMES; ++call)
        if (reference_run(&ref))
            frames[count++] = fnv1a64(ref.presentation.pixels,
                sizeof twx_harness_rec.video_argb);
    twx_harness_require(count == TWX_REFERENCE_FRAMES,
        "the reference did not publish the expected frames");
    reference_close(&ref);
}

/* The published frame as a hash, or 0 for a call that published none. */
static uint64_t run_hash(twx_harness_lib *api)
{
    return module_run(api) ? fnv1a64(twx_harness_rec.video_argb,
        sizeof twx_harness_rec.video_argb) : 0u;
}

/* Require the module to publish again within `settle` calls, then at least every
 * `period` calls, walking the reference's frames in order with none skipped.
 * The first frame after a restore is not compared: a kept presentation that was
 * waiting for an edge publishes the frame it had already assembled, so for the
 * line-end guest the next one may again take `settle` calls. */
static void require_resumes(twx_harness_lib *api, const uint64_t *frames,
                            unsigned settle, unsigned period)
{
    unsigned published = 0u;
    unsigned silent = 0u;
    unsigned next = 0u;

    while (published < 1u + TWX_RESTORE_STEADY_CALLS) {
        const uint64_t hash = run_hash(api);

        if (hash == 0u) {
            const bool starting =
                published == 0u || (published == 1u && period > 1u);

            ++silent;
            twx_harness_require(silent < (starting ? settle : period),
                "publication did not resume after a restore");
            continue;
        }
        silent = 0u;
        if (++published == 1u)
            continue;
        if (published == 2u)
            while (next < TWX_REFERENCE_FRAMES && frames[next] != hash)
                ++next;
        twx_harness_require(
            next < TWX_REFERENCE_FRAMES && frames[next] == hash,
            "a restored frame is out of the reference's order");
        ++next;
    }
}

/* An ordinary libretro state taken and loaded after a restore replays the same
 * calls: the same ones publish, with the same pixels. */
static void require_round_trip(twx_harness_lib *api)
{
    uint8_t state[TWX_RESTORE_STATE_SIZE];
    uint64_t first[4];
    unsigned published = 0u;
    unsigned call;

    twx_harness_require(api->serialize(state, sizeof state),
        "retro_serialize refused a restored session");
    for (call = 0; call < 4u; ++call) {
        first[call] = run_hash(api);
        published += first[call] != 0u;
    }
    twx_harness_require(published >= 2u,
        "publication stopped after an ordinary state was taken");
    twx_harness_require(api->unserialize(state, sizeof state),
        "retro_unserialize refused an ordinary state");
    for (call = 0; call < 4u; ++call)
        twx_harness_require(run_hash(api) == first[call],
            "an ordinary round trip did not replay the same calls");
}

static void session_prepare(twx_harness_lib *api, const uint8_t *image,
                            const twx_restore_session *session)
{
    const twx_input input = {0};
    twx_restore_reference mirror;
    unsigned call;

    session_open(api, image);
    reference_open(&mirror, image, &input);
    for (call = 0; call < session->calls; ++call) {
        const bool published = module_run(api);

        twx_harness_require(published == reference_run(&mirror),
            "the warming session and its reference mirror disagree");
    }
    if (session->calls != 0u)
        twx_harness_require(
            mirror.presentation.previous_sync == session->in_vsync,
            "the warmed session is not in the VSYNC phase the case needs");
    reference_close(&mirror);
}

/* Every restore point into every session of one guest. */
static void require_points_resume(twx_harness_lib *api, const uint8_t *image,
    const twx_restore_session *sessions, size_t session_count, unsigned settle,
    unsigned period)
{
    uint8_t state[TWX_RESTORE_STATE_SIZE];
    uint64_t frames[TWX_REFERENCE_FRAMES];
    size_t point;
    size_t session;

    reference_frames(image, frames);
    for (point = 0;
         point < sizeof restore_points / sizeof restore_points[0]; ++point) {
        make_point_state(image, &restore_points[point], state);
        for (session = 0; session < session_count; ++session) {
            (void)fprintf(stderr, "case: %s into %s\n",
                restore_points[point].name, sessions[session].name);
            session_prepare(api, image, &sessions[session]);
            twx_harness_require(api->unserialize(state, sizeof state),
                "retro_unserialize refused the state");
            require_resumes(api, frames, settle, period);
            require_round_trip(api);
            session_close(api);
        }
    }
}

/* A state from retro_serialize after `saved_after` calls, loaded into every
 * session. With no calls it is a state saved before the first run; for the
 * line-end guest, an odd count is one saved on a call that ends at the
 * VSYNC-off write. */
static void require_module_state_resumes(twx_harness_lib *api,
    const uint8_t *image, const twx_restore_session *sessions,
    size_t session_count, unsigned saved_after, bool saved_in_vsync,
    unsigned settle, unsigned period)
{
    const twx_restore_session saver = {"saver", saved_after, saved_in_vsync};
    uint8_t state[TWX_RESTORE_STATE_SIZE];
    uint64_t frames[TWX_REFERENCE_FRAMES];
    size_t session;
    unsigned call;

    session_prepare(api, image, &saver);
    twx_harness_require(api->serialize(state, sizeof state),
        "retro_serialize refused the state to save");
    reference_frames(image, frames);
    /* Several runs later, into the session that saved it. */
    for (call = 0; call < TWX_RESTORE_WARMUP; ++call)
        (void)module_run(api);
    twx_harness_require(api->unserialize(state, sizeof state),
        "retro_unserialize refused the saved state");
    require_resumes(api, frames, settle, period);
    session_close(api);
    for (session = 0; session < session_count; ++session) {
        (void)fprintf(stderr, "case: state after %u calls into %s\n",
            saved_after, sessions[session].name);
        session_prepare(api, image, &sessions[session]);
        twx_harness_require(api->unserialize(state, sizeof state),
            "retro_unserialize refused the state");
        require_resumes(api, frames, settle, period);
        require_round_trip(api);
        session_close(api);
    }
}

/* ------------------------------------------------------------------------- */
/* Short frames                                                              */
/* ------------------------------------------------------------------------- */

/* A guest with `short_count` consecutive short frames, from the frame whose
 * counter is `first_short`, runs in lockstep with the reference: no stop, and
 * the calls that publish nothing are followed by further frames. A first short
 * frame of 1 follows the boundary that only anchors. */
static void require_short_frames_keep_running(twx_harness_lib *api,
    uint8_t first_short, uint8_t short_count, bool off_at_line_end)
{
    const twx_input input = {0};
    twx_restore_reference ref;
    uint8_t image[TWX_RESTORE_GUEST_SIZE];
    unsigned published = 0u;
    unsigned silent = 0u;
    unsigned call;

    (void)fprintf(stderr, "case: %u short frames from frame %u, write at %s\n",
        short_count, first_short, off_at_line_end ? "line end" : "line start");
    twx_harness_require(
        restore_build_guest(image, sizeof image, first_short, short_count,
            off_at_line_end) == sizeof image,
        "restore guest build failed");
    session_open(api, image);
    reference_open(&ref, image, &input);
    for (call = 0; call < 32u; ++call) {
        const bool new_frame = module_run(api);

        twx_harness_require(new_frame == reference_run(&ref),
            "a short-frame guest and the reference published on different calls");
        if (new_frame) {
            twx_harness_require(frame_equals_reference(&ref),
                "a short-frame guest's frame differs from the reference");
            ++published;
            silent = 0u;
        } else {
            ++silent;
        }
    }
    twx_harness_require(published >= 10u && silent <= 1u,
        "publication did not resume after the short frames");
    /* One boundary only anchors; the short ones publish nothing either. */
    twx_harness_require(
        ref.presentation.boundaries - ref.presentation.frames >=
            1u + short_count,
        "the guest did not run its short frames");
    reference_close(&ref);
    session_close(api);
}

/* A rewind out of a short-frame stretch: the replayed short frames count from
 * the restore, not on top of the two already unpublished. */
static void require_rewind_over_short_frames(twx_harness_lib *api)
{
    uint8_t image[TWX_RESTORE_GUEST_SIZE];
    uint8_t state[TWX_RESTORE_STATE_SIZE];
    unsigned call;

    (void)fprintf(stderr, "case: rewind over two short frames\n");
    twx_harness_require(
        restore_build_guest(image, sizeof image, TWX_RESTORE_FIRST_SHORT,
            2u, 0) == sizeof image,
        "restore guest build failed");
    session_open(api, image);
    for (call = 0; call < 4u; ++call)
        (void)module_run(api);
    /* Keep the state from before the last call. When that call publishes
     * nothing, it is the state just before the first short frame. */
    for (call = 0; call < 8u; ++call) {
        twx_harness_require(api->serialize(state, sizeof state),
            "retro_serialize refused the state before the short frames");
        if (!module_run(api))
            break;
    }
    twx_harness_require(call < 8u, "the first short frame was not reached");
    twx_harness_require(!module_run(api),
        "the second short frame was not reached");
    twx_harness_require(api->unserialize(state, sizeof state),
        "retro_unserialize refused the state before the short frames");
    for (call = 0; call < 2u; ++call)
        twx_harness_require(!module_run(api),
            "a replayed short frame published");
    for (call = 0; call < 4u; ++call)
        twx_harness_require(module_run(api),
            "publication did not resume after the replayed short frames");
    session_close(api);
}

/* A state from the frame before two short ones. The first boundary after the
 * restore publishes nothing whatever the guest does: a fresh session only
 * anchors on it, and a warmed one has assembled part of another frame. It must
 * not count with the two short frames. */
static void require_restore_before_short_frames(twx_harness_lib *api)
{
    static const twx_restore_point point = {"picture-line-start", false, 100u, 0u};
    static const unsigned warmups[] = {0u, TWX_RESTORE_WARMUP};
    uint8_t image[TWX_RESTORE_GUEST_SIZE];
    uint8_t state[TWX_RESTORE_STATE_SIZE];
    size_t session;
    unsigned call;

    twx_harness_require(
        restore_build_guest(image, sizeof image, TWX_RESTORE_FIRST_SHORT,
            2u, 0) == sizeof image,
        "restore guest build failed");
    /* Five boundaries in: the frame counted 5, one before the first short. */
    make_point_state(image, &point, state);
    for (session = 0; session < sizeof warmups / sizeof warmups[0];
         ++session) {
        (void)fprintf(stderr,
            "case: restore before two short frames after %u calls\n",
            warmups[session]);
        session_open(api, image);
        for (call = 0; call < warmups[session]; ++call)
            (void)module_run(api);
        twx_harness_require(api->unserialize(state, sizeof state),
            "retro_unserialize refused the state before the short frames");
        for (call = 0; call < 3u; ++call)
            twx_harness_require(!module_run(api),
                "a frame the restore or the guest cut short was published");
        for (call = 0; call < 4u; ++call)
            twx_harness_require(module_run(api),
                "publication did not resume after the short frames");
        session_close(api);
    }
}

static void require_restore_guest_cases(twx_harness_lib *api)
{
    uint8_t image[TWX_RESTORE_GUEST_SIZE];
    uint8_t count;

    for (count = 1u; count <= 2u; ++count) {
        require_short_frames_keep_running(api, TWX_RESTORE_FIRST_SHORT, count,
            false);
        require_short_frames_keep_running(api, TWX_RESTORE_FIRST_SHORT, count,
            true);
    }
    require_short_frames_keep_running(api, 1u, 2u, false);
    require_short_frames_keep_running(api, 1u, 2u, true);
    require_rewind_over_short_frames(api);
    require_restore_before_short_frames(api);

    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);
    twx_harness_require(
        restore_build_guest(image, sizeof image, 0u, 0u, 0) == sizeof image,
        "restore guest build failed");
    require_points_resume(api, image, mid_line_sessions,
        sizeof mid_line_sessions / sizeof mid_line_sessions[0],
        TWX_RESTORE_SETTLE_CALLS, 1u);
    require_module_state_resumes(api, image, mid_line_sessions,
        sizeof mid_line_sessions / sizeof mid_line_sessions[0], 0u, false,
        TWX_RESTORE_SETTLE_CALLS, 1u);

    twx_harness_require(
        restore_build_guest(image, sizeof image, 0u, 0u, 1) == sizeof image,
        "restore guest build failed");
    require_points_resume(api, image, line_end_sessions,
        sizeof line_end_sessions / sizeof line_end_sessions[0],
        TWX_RESTORE_LINE_END_SETTLE_CALLS, 2u);
    require_module_state_resumes(api, image, line_end_sessions,
        sizeof line_end_sessions / sizeof line_end_sessions[0], 0u, false,
        TWX_RESTORE_LINE_END_SETTLE_CALLS, 2u);
    /* Saved on a call that ends at the VSYNC-off write. */
    require_module_state_resumes(api, image, line_end_sessions,
        sizeof line_end_sessions / sizeof line_end_sessions[0],
        TWX_RESTORE_WARMUP + 1u, true,
        TWX_RESTORE_LINE_END_SETTLE_CALLS, 2u);
}

/* ------------------------------------------------------------------------- */
/* Late first sync                                                           */
/* ------------------------------------------------------------------------- */

/* A late-sync guest publishes on its third call and on every call after it:
 * call 1 spends the whole chunk cap without a boundary and call 2 anchors. */
#define TWX_RESTORE_LATE_FIRST_FRAME 3u

static void require_late_sync_publishes(twx_harness_lib *api,
    twx_presentation_region region)
{
    const bool pal = region == TWX_PRESENTATION_PAL;
    const twx_input input = {0};
    twx_restore_reference ref;
    uint8_t image[TWX_RESTORE_GUEST_SIZE];
    uint64_t previous = 0u;
    unsigned call;

    (void)fprintf(stderr, "case: late first sync, %s\n", pal ? "pal" : "ntsc");
    twx_harness_require(
        restore_build_late_guest(image, sizeof image, pal) == sizeof image,
        "late-sync guest build failed");
    twx_harness_option_region = pal ? "pal" : "ntsc";
    session_open(api, image);
    reference_open_region(&ref, image, &input, region);
    for (call = 1u;
         call < TWX_RESTORE_LATE_FIRST_FRAME + TWX_RESTORE_STEADY_CALLS;
         ++call) {
        const bool published = module_run(api);
        const void *pixels = pal ? (const void *)twx_harness_rec.video_argb_pal
                                 : (const void *)twx_harness_rec.video_argb;
        const size_t size = pal ? sizeof twx_harness_rec.video_argb_pal
                                : sizeof twx_harness_rec.video_argb;
        uint64_t hash;

        twx_harness_require(
            published == (call >= TWX_RESTORE_LATE_FIRST_FRAME),
            "a late-sync guest did not publish from its third call on");
        twx_harness_require(published == reference_run(&ref),
            "a late-sync guest and the reference published on different calls");
        if (!published) {
            twx_harness_require(!twx_harness_rec.video_has_frame,
                "a startup call submitted a frame");
            continue;
        }
        twx_harness_require(
            memcmp(pixels, ref.presentation.pixels, size) == 0,
            "a late-sync guest's frame differs from the reference");
        hash = fnv1a64(pixels, size);
        twx_harness_require(hash != previous,
            "a late-sync guest's picture did not change between frames");
        previous = hash;
    }
    reference_close(&ref);
    session_close(api);
    twx_harness_option_region = "ntsc";
}

/* A state saved while a late-sync guest still waits for its first VSYNC,
 * restored into the session once it publishes. The kept presentation has seen
 * boundaries, so only the restore's startup allowance lets the guest get there:
 * a state saved before the first run has its whole delay left, more than the
 * running limit. */
static void require_startup_state_resumes(twx_harness_lib *api,
    twx_presentation_region region, unsigned saved_after)
{
    const bool pal = region == TWX_PRESENTATION_PAL;
    uint8_t image[TWX_RESTORE_GUEST_SIZE];
    uint8_t state[TWX_RESTORE_STATE_SIZE];
    unsigned call;

    (void)fprintf(stderr, "case: startup state after %u calls, %s\n",
        saved_after, pal ? "pal" : "ntsc");
    twx_harness_require(
        restore_build_late_guest(image, sizeof image, pal) == sizeof image,
        "late-sync guest build failed");
    twx_harness_option_region = pal ? "pal" : "ntsc";
    session_open(api, image);
    for (call = 0; call < saved_after; ++call)
        twx_harness_require(!module_run(api),
            "a frame was published before the state was saved");
    twx_harness_require(api->serialize(state, sizeof state),
        "retro_serialize refused a startup state");
    for (call = saved_after; call < TWX_RESTORE_WARMUP; ++call)
        (void)module_run(api);
    twx_harness_require(module_run(api),
        "the session was not publishing before the restore");
    twx_harness_require(api->unserialize(state, sizeof state),
        "retro_unserialize refused a startup state");
    for (call = 1u;
         call < TWX_RESTORE_LATE_FIRST_FRAME + TWX_RESTORE_STEADY_CALLS;
         ++call) {
        const bool published = module_run(api);

        twx_harness_require(published || call < TWX_RESTORE_LATE_FIRST_FRAME,
            "a restored startup state did not reach its frames");
    }
    session_close(api);
    twx_harness_option_region = "ntsc";
}

/* ------------------------------------------------------------------------- */
/* Cases                                                                     */
/* ------------------------------------------------------------------------- */

/* Load the state into a fresh or warmed session and require that the module
 * then runs in lockstep with a fresh reference restored from the same state. */
static void require_lockstep_after_restore(twx_harness_lib *api,
    const uint8_t *image, const twx_input *input, const uint8_t *state,
    unsigned warmup)
{
    twx_restore_reference ref;
    unsigned first = 0u;
    unsigned call;

    session_open(api, image);
    for (call = 0; call < warmup; ++call)
        (void)module_run(api);
    reference_open(&ref, image, input);
    twx_harness_require(
        twx_machine_restore_snapshot(ref.machine, state,
            TWX_RESTORE_STATE_SIZE) == TWX_OK,
        "reference restore failed");
    twx_harness_require(api->unserialize(state, TWX_RESTORE_STATE_SIZE),
        "retro_unserialize refused the state");

    for (call = 1u; first == 0u && call <= TWX_RESTORE_SETTLE_CALLS; ++call) {
        const bool published = module_run(api);

        twx_harness_require(published == reference_run(&ref),
            "the restored session and the reference published on different calls");
        if (published) {
            twx_harness_require(frame_equals_reference(&ref),
                "the first restored frame differs from the reference");
            first = call;
        }
    }
    twx_harness_require(first != 0u,
        "no new frame within three calls after a restore");
    for (call = 0; call < TWX_RESTORE_STEADY_CALLS; ++call) {
        twx_harness_require(module_run(api),
            "a restored session stopped publishing every call");
        twx_harness_require(reference_run(&ref),
            "the reference stopped publishing every call");
        twx_harness_require(frame_equals_reference(&ref),
            "a restored frame differs from the reference");
    }
    reference_close(&ref);
    session_close(api);
}

int main(int argc, char **argv)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t state[TWX_RESTORE_STATE_SIZE];
    twx_input input;

    if (argc != 2) {
        (void)fprintf(stderr, "usage: %s <twx_libretro.so>\n", argv[0]);
        return 2;
    }
    if (twx_harness_open(argv[1], &api) != 0)
        return 1;
    twx_harness_install(&api);
    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    hold_right(&input);
    twx_harness_require(
        twx_fixture_build_input_probe(image, sizeof image) == sizeof image,
        "input-probe fixture build failed");
    make_mid_line_state(image, &input, state);
    require_lockstep_after_restore(&api, image, &input, state, 0u);
    require_lockstep_after_restore(&api, image, &input, state,
        TWX_RESTORE_WARMUP);
    require_restore_guest_cases(&api);
    require_late_sync_publishes(&api, TWX_PRESENTATION_NTSC);
    require_late_sync_publishes(&api, TWX_PRESENTATION_PAL);
    require_startup_state_resumes(&api, TWX_PRESENTATION_NTSC, 0u);
    require_startup_state_resumes(&api, TWX_PRESENTATION_NTSC, 1u);
    require_startup_state_resumes(&api, TWX_PRESENTATION_PAL, 0u);
    require_startup_state_resumes(&api, TWX_PRESENTATION_PAL, 1u);

    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();
    if (twx_harness_close(&api) != 0)
        return 1;
    (void)printf("LIBRETRO_RESTORE_CONTINUITY_PASS\n");
    return 0;
}
