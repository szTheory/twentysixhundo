/* Real-module never-VSYNC fallback harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "frame-stall" guest (a guest that consumes clocks but never writes
 * VSYNC) and drives five bounded retro_run calls. The first call ends at the
 * chunk cap with a NULL frame and no stop. The second must stop at the
 * presentation's own 136,800-color-clock startup no-sync refusal, publish no
 * frame and emit exactly one bounded path-free diagnostic after load. Later
 * calls return immediately while still polling input once per call.
 *
 * The message baseline is captured after load, not assumed to be zero: the
 * shared recording environment refuses RETRO_ENVIRONMENT_GET_VARIABLE, so the
 * mapper resolution emits one unset/unknown-mapper warning during
 * retro_load_game. Only the post-load diagnostic is counted.
 *
 * Two guests are then each restored once and must still stop, for the same
 * reasons, with no further restore.
 *
 * A live lockstep reference runs the same machine, fixture, all-zero input and
 * 228-clock chunks through its own twx_presentation_consume. It proves the
 * actual trigger is the presentation's startup no-sync bound on chunk 601, in
 * the second call, and not an outer safety cap. The "unbounded" control models
 * a harness loop that ignores the consume refusal and shows it would advance
 * far past both the cap and 136,800 clocks, while the real adapter stays
 * bounded. */

#include "harness_common.h"
#include "instance.h"
#include "libretro.h"
#include "audio.h"
#include "diagnostic_recipe_internal.h"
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

/* Pinned mirror: 228 clocks per line times the 600-line NTSC startup bound
 * twx_presentation_consume enforces before the first frame boundary. The
 * harness pins the documented value so the lane fails closed if the
 * presentation contract moves. */
#define TWX_NO_SYNC_BOUND (228u * 600u)

/* The refusal lands on the first chunk whose cumulative clocks exceed the
 * bound; derive that 1-based chunk index from the pinned bound and the adapter
 * chunk rather than hardcoding it. At 228 clocks the bound is reached exactly
 * at chunk 600, so the refusal fires on chunk 601: the 248th of the second
 * call. */
#define TWX_NO_SYNC_REFUSAL_CHUNK ((TWX_NO_SYNC_BOUND / TWX_CHUNK) + 1u)
_Static_assert(TWX_NO_SYNC_REFUSAL_CHUNK > TWX_MAX_CHUNKS &&
                   TWX_NO_SYNC_REFUSAL_CHUNK <= 2u * TWX_MAX_CHUNKS,
               "a never-VSYNC guest must stop in its second call");

/* The serialized payload is the frozen NTSC snapshot. */
#define TWX_FALLBACK_STATE_SIZE 692u

/* The diagnostic is capped at the adapter's message capacity. */
#define TWX_DIAGNOSTIC_CAPACITY TWX_LIBRETRO_MESSAGE_CAPACITY

/* A deliberately large cap for the unbounded model loop. */
#define TWX_UNBOUNDED_MODEL_CHUNKS 1024u

/* A canary supplied as game.path. The adapter must never echo a
 * frontend-supplied path into a diagnostic. */
#define TWX_GAME_PATH_CANARY "twx-fallback-canary-content-path.a26"

/* A harness-authored guest that qualifies VSYNC falls but never completes a
 * 160x192 frame: three VSYNC-high lines followed by twenty-seven low lines,
 * then repeat. One 228-clock chunk spans at most one raster line, which is
 * shorter than the guest's 27-line low interval, so each call ends at one
 * native boundary and the two-call sequence stays deterministic. The image is
 * built in harness memory rather than admitted as a fixture asset because it
 * exists only to exercise the adapter's documented native-boundary difference
 * invariant. */
static const uint8_t sync_no_frame_program[] = {
    0xa9u, 0x02u, 0x85u, 0x00u, /* LDA #$02; STA VSYNC (high) */
    0xa2u, 0x03u,              /* LDX #$03 */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* STA WSYNC; DEX; BNE */
    0xa9u, 0x00u, 0x85u, 0x00u, /* LDA #$00; STA VSYNC (low) */
    0xa2u, 0x1bu,              /* LDX #$1B (27 low lines) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0x4cu, 0x00u, 0xf0u        /* JMP $F000 */
};
static const uint8_t sync_no_frame_reset_vector[] = {0x00u, 0xf0u};

static int build_sync_no_frame_image(uint8_t *image)
{
    twx_fixture_layout layout;

    layout.program.bytes = sync_no_frame_program;
    layout.program.offset = 0u;
    layout.program.length = sizeof sync_no_frame_program;
    layout.reset_vector.bytes = sync_no_frame_reset_vector;
    layout.reset_vector.offset = 0xffcu;
    layout.reset_vector.length = 2u;
    return twx_fixture_build_image(image, TWX_FIXTURE_ROM_SIZE, &layout) ==
           TWX_FIXTURE_BUILD_OK;
}

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_fallback_reference {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
    uint64_t consumed_clocks;
    unsigned stop_chunk;
    bool refused;
} twx_fallback_reference;

static void reference_open(twx_fallback_reference *ref, const uint8_t *image,
                           size_t size)
{
    memset(ref, 0, sizeof *ref);
    twx_harness_require(
        twx_machine_create(TWX_PROFILE_NTSC_COLOR, &ref->machine) == TWX_OK,
        "reference machine creation failed");
    twx_harness_require(
        twx_machine_load_cartridge(ref->machine, TWX_CART_UNBANKED_4K,
            image, size) == TWX_OK,
        "reference cartridge load failed");
}

static void reference_close(twx_fallback_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk and feed the raw span to its
 * own presentation. Returns false when the presentation refuses the span. */
static bool reference_chunk(twx_fallback_reference *ref)
{
    twx_av_sample samples[TWX_CHUNK];
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input;

    memset(&input, 0, sizeof input);
    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = TWX_CHUNK;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

    twx_harness_require(
        twx_machine_advance(ref->machine, &input, TWX_CHUNK, &output,
            &result) == TWX_OK,
        "reference advance failed");
    ref->native_boundaries += result.observed_frame_boundaries;
    ref->consumed_clocks += result.consumed_color_clocks;
    if (result.samples_written != 0u)
        return twx_presentation_consume(&ref->presentation, samples,
            result.samples_written);
    return true;
}

/* Advance until the presentation refuses the never-VSYNC span, for at most two
 * calls' worth of chunks, recording the 1-based chunk index at refusal. */
static void reference_advance_until_refusal(twx_fallback_reference *ref)
{
    unsigned chunk;

    for (chunk = 1; chunk <= 2u * TWX_MAX_CHUNKS; ++chunk) {
        if (!reference_chunk(ref)) {
            ref->refused = true;
            ref->stop_chunk = chunk;
            return;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Diagnostic parsing                                                        */
/* ------------------------------------------------------------------------- */

static bool parse_counter(const char *text, const char *field,
                          unsigned long long *out)
{
    const char *position = strstr(text, field);
    char *end = NULL;
    unsigned long long value;

    if (!position)
        return false;
    position += strlen(field);
    value = strtoull(position, &end, 10);
    if (end == position)
        return false;
    *out = value;
    return true;
}

/* The Phase 32 stop transition submits exactly one bounded silent batch: 801
 * frames of zero in both interleaved channels, then nothing. */
static void assert_silence_batch(unsigned before_batch)
{
    size_t i;

    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch + 1u,
        "the stop call did not submit exactly one silent audio batch");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "the stop silence exceeded the capture buffer");
    twx_harness_require(
        twx_harness_rec.audio_batch_frames == TWX_LIBRETRO_STOP_SILENCE_FRAMES,
        "the stop silence frame count is not 801");
    for (i = 0; i < TWX_LIBRETRO_STOP_SILENCE_FRAMES; ++i) {
        twx_harness_require(
            twx_harness_rec.audio_batch_data[2u * i] == 0 &&
            twx_harness_rec.audio_batch_data[2u * i + 1u] == 0,
            "the stop silence is not all zero");
    }
}

/* A call that neither publishes a frame nor stops submits no audio at all. */
static void assert_no_audio_batch(unsigned before_audio, unsigned before_batch)
{
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "a non-stopping call used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
        "a non-stopping call submitted an audio batch");
}

static void assert_diagnostic(void)
{
    const char *text = twx_harness_rec.last_message;
    unsigned long long reason = 0;
    unsigned long long chunks = 0;
    unsigned long long native_boundaries = 0;
    unsigned long long published_frames = 0;

    twx_harness_require(text[0] != '\0', "the stop diagnostic is empty");
    twx_harness_require(strlen(text) <= TWX_DIAGNOSTIC_CAPACITY,
        "the stop diagnostic exceeds the 192-byte bound");
    twx_harness_require(strchr(text, '/') == NULL && strchr(text, '\\') == NULL,
        "the stop diagnostic contains a path separator");
    twx_harness_require(strstr(text, TWX_GAME_PATH_CANARY) == NULL,
        "the stop diagnostic leaked the frontend-supplied game path");
    twx_harness_require(strstr(text, "reason=") != NULL &&
                        strstr(text, "chunks=") != NULL,
        "the stop diagnostic lacks the reason/chunks fields");
    twx_harness_require(parse_counter(text, "reason=", &reason) &&
                        reason == TWX_VIDEO_STOP_PRESENTATION_REFUSED,
        "the never-VSYNC guest did not stop at the presentation refusal");
    twx_harness_require(parse_counter(text, "chunks=", &chunks) &&
                        chunks == TWX_NO_SYNC_REFUSAL_CHUNK - TWX_MAX_CHUNKS,
        "the never-VSYNC stop did not land on the startup bound");
    twx_harness_require(
        parse_counter(text, "native_boundaries=", &native_boundaries),
        "the stop diagnostic lacks native_boundaries=");
    twx_harness_require(
        parse_counter(text, "published_frames=", &published_frames),
        "the stop diagnostic lacks published_frames=");
    twx_harness_require(native_boundaries == 0u && published_frames == 0u,
        "the never-VSYNC stop counters are not both zero");
    twx_harness_require(native_boundaries >= published_frames,
        "native_boundaries fell below published_frames");
    twx_harness_require(native_boundaries - published_frames <= 1u,
        "native_boundaries - published_frames exceeded the difference bound");
}

/* The qualified-sync guest must stop for the unpublished-boundary bound, not
 * for the presentation refusal or an advance failure, and the diagnostic must
 * carry four boundaries: the one that only anchored and three in a row that
 * published nothing. */
static void assert_invariant_diagnostic(void)
{
    const char *text = twx_harness_rec.last_message;
    unsigned long long reason = 0;
    unsigned long long native_boundaries = 0;
    unsigned long long published_frames = 0;

    twx_harness_require(text[0] != '\0',
        "the invariant stop diagnostic is empty");
    twx_harness_require(parse_counter(text, "reason=", &reason),
        "the invariant stop diagnostic lacks reason=");
    twx_harness_require(reason == TWX_VIDEO_STOP_BOUNDARY_INVARIANT,
        "the qualified-sync guest stopped for a reason other than the boundary invariant");
    twx_harness_require(
        parse_counter(text, "native_boundaries=", &native_boundaries),
        "the invariant stop diagnostic lacks native_boundaries=");
    twx_harness_require(
        parse_counter(text, "published_frames=", &published_frames),
        "the invariant stop diagnostic lacks published_frames=");
    twx_harness_require(published_frames == 0u,
        "the qualified-sync guest reported a complete frame");
    twx_harness_require(native_boundaries == 4u,
        "the stop did not come on the third unpublished boundary after the "
        "anchor");
}

/* Publish one complete frame in a prior content session, then unload. The
 * unload is a full reset: native_boundaries is cleared and the adapter captures
 * the presentation's preserved lifetime frame generation as frames_base. The
 * qualified-sync guest loaded next must still stop on its fourth boundary, which
 * proves the unpublished-boundary count restarts at a reset rather than
 * carrying the previous session's publications. */
static int run_publish_before_sync_phase(twx_harness_lib *api)
{
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    unsigned nonnull_before;

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "post-reset frame-probe fixture build failed");

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "post-reset frame-probe content load was refused");

    /* Call 1 anchors the first qualified fall; call 2 publishes one frame. */
    api->run();
    nonnull_before = twx_harness_rec.video_nonnull_calls;
    api->run();
    twx_harness_require(
        twx_harness_rec.video_nonnull_calls == nonnull_before + 1u,
        "the post-reset frame-probe guest did not publish a frame");

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
    return 0;
}

/* Second guest in the same module instance: qualified VSYNC falls without a
 * complete frame. Each call observes one boundary. The first only anchors, so
 * calls 1 to 3 do not stop; call 4 is the third in a row to publish nothing and
 * must stop with exactly one diagnostic. */
static int run_sync_no_frame_phase(twx_harness_lib *api)
{
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    unsigned messages_after_load;
    unsigned nonnull_before;
    unsigned before_video;
    unsigned before_audio;
    unsigned before_batch;
    unsigned before_poll;
    unsigned call;

    twx_harness_require(build_sync_no_frame_image(image),
        "qualified-sync fixture build failed");

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "qualified-sync content load was refused");

    messages_after_load = twx_harness_rec.message_count;
    /* A prior session may already have published a frame, so assert no new
     * publication during this guest rather than a lifetime zero. */
    nonnull_before = twx_harness_rec.video_nonnull_calls;

    for (call = 1u; call <= 3u; ++call) {
        before_video = twx_harness_rec.video_calls;
        before_audio = twx_harness_rec.audio_calls;
        before_batch = twx_harness_rec.audio_batch_calls;
        before_poll = twx_harness_rec.input_poll_calls;
        api->run();
        twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
            "a qualified-sync call did not emit exactly one video callback");
        twx_harness_require(!twx_harness_rec.video_has_frame &&
                            twx_harness_rec.video_width == 0u &&
                            twx_harness_rec.video_height == 0u &&
                            twx_harness_rec.video_pitch == 0u,
            "a qualified-sync call did not submit a zero-geometry NULL frame");
        twx_harness_require(
            twx_harness_rec.input_poll_calls == before_poll + 1u,
            "a qualified-sync call did not poll input once");
        twx_harness_require(
            twx_harness_rec.message_count == messages_after_load,
            "the qualified-sync guest stopped before its fourth boundary");
        assert_no_audio_batch(before_audio, before_batch);
    }

    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    before_poll = twx_harness_rec.input_poll_calls;
    api->run();
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "the qualified-sync stop call did not emit exactly one video callback");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull_before,
        "the qualified-sync guest published a frame");
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "the qualified-sync stop call did not poll input once");
    twx_harness_require(
        twx_harness_rec.message_count == messages_after_load + 1u,
        "the qualified-sync stop did not emit exactly one diagnostic");
    assert_invariant_diagnostic();
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "the qualified-sync stop used the single-sample audio callback");
    assert_silence_batch(before_batch);

    for (call = 0u; call < 2u; ++call) {
        before_video = twx_harness_rec.video_calls;
        before_audio = twx_harness_rec.audio_calls;
        before_batch = twx_harness_rec.audio_batch_calls;
        before_poll = twx_harness_rec.input_poll_calls;
        api->run();
        twx_harness_require(twx_harness_rec.video_calls == before_video,
            "a stopped qualified-sync call emitted a video callback");
        twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
            "a stopped qualified-sync call did not poll input once");
        assert_no_audio_batch(before_audio, before_batch);
        twx_harness_require(
            twx_harness_rec.message_count == messages_after_load + 1u,
            "a stopped qualified-sync call emitted another diagnostic");
    }

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
    return 0;
}

/* One restore must not leave a stop rule off. After `calls_before` calls the
 * guest is restored once, to `saved` or with no `saved` to its own state at that
 * point, and then runs on with no further restore. It must stop for `reason` on
 * call `stop_call`, not before, and the diagnostic must count its boundaries
 * from the restore. */
static void run_restored_stop_phase(twx_harness_lib *api, const uint8_t *image,
    const uint8_t *saved, unsigned calls_before, unsigned stop_call,
    unsigned reason, unsigned boundaries)
{
    struct retro_game_info game;
    uint8_t state[TWX_FALLBACK_STATE_SIZE];
    unsigned long long reported_reason = 0;
    unsigned long long native_boundaries = 0;
    unsigned long long published_frames = 0;
    unsigned messages;
    unsigned call;

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = TWX_FIXTURE_ROM_SIZE;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "restored-stop content load was refused");

    messages = twx_harness_rec.message_count;
    for (call = 0u; call < calls_before; ++call)
        api->run();
    if (saved)
        memcpy(state, saved, sizeof state);
    else
        twx_harness_require(api->serialize(state, sizeof state),
            "retro_serialize refused a state before the stop");
    twx_harness_require(api->unserialize(state, sizeof state),
        "retro_unserialize refused a state before the stop");
    for (call = 1u; call < stop_call; ++call) {
        api->run();
        twx_harness_require(twx_harness_rec.message_count == messages,
            "a restored guest stopped too early");
    }
    api->run();
    twx_harness_require(twx_harness_rec.message_count == messages + 1u,
        "a restored guest that must stop kept running");
    twx_harness_require(
        parse_counter(twx_harness_rec.last_message, "reason=",
            &reported_reason) && reported_reason == reason,
        "a restored guest stopped for another reason");
    twx_harness_require(
        parse_counter(twx_harness_rec.last_message, "published_frames=",
            &published_frames) && published_frames == 0u,
        "a restored guest reported a complete frame");
    twx_harness_require(
        parse_counter(twx_harness_rec.last_message, "native_boundaries=",
            &native_boundaries) && native_boundaries == boundaries,
        "a restored guest did not count its boundaries from the restore");

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
}

/* A native state taken part way through a line, ten lines after the guest's
 * second boundary. The session's kept presentation is at a line start, so it
 * refuses the first chunk after this restore and is reset and fed again. */
static void make_mid_line_state(const uint8_t *image, uint8_t *state)
{
    twx_fallback_reference ref;
    twx_av_sample samples[TWX_CHUNK];
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input;
    size_t written = 0u;
    unsigned line;

    reference_open(&ref, image, TWX_FIXTURE_ROM_SIZE);
    while (ref.native_boundaries < 2u)
        twx_harness_require(reference_chunk(&ref),
            "the reference refused a span before the mid-line state");
    for (line = 0; line < 10u; ++line)
        twx_harness_require(reference_chunk(&ref),
            "the reference refused a span before the mid-line state");
    memset(&input, 0, sizeof input);
    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = 117u;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
    twx_harness_require(
        twx_machine_advance(ref.machine, &input, 117u, &output,
            &result) == TWX_OK &&
        twx_machine_save_snapshot(ref.machine, state, TWX_FALLBACK_STATE_SIZE,
            &written) == TWX_OK &&
        written == TWX_FALLBACK_STATE_SIZE,
        "mid-line state save failed");
    reference_close(&ref);
}

/* The never-VSYNC guest ends its first call after the restore at the chunk cap
 * and is refused in the second. The never-completing guest's first boundary
 * after the restore is not counted, so it stops on its fourth call. */
static void run_restored_stop_phases(twx_harness_lib *api)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t state[TWX_FALLBACK_STATE_SIZE];

    twx_harness_require(
        twx_fixture_build_frame_stall(image, sizeof image) == sizeof image,
        "frame-stall fixture build failed");
    run_restored_stop_phase(api, image, NULL, 1u, 2u,
        TWX_VIDEO_STOP_PRESENTATION_REFUSED, 0u);

    twx_harness_require(build_sync_no_frame_image(image),
        "qualified-sync fixture build failed");
    run_restored_stop_phase(api, image, NULL, 2u, 4u,
        TWX_VIDEO_STOP_BOUNDARY_INVARIANT, 4u);
    make_mid_line_state(image, state);
    run_restored_stop_phase(api, image, state, 2u, 4u,
        TWX_VIDEO_STOP_BOUNDARY_INVARIANT, 4u);
}

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

typedef struct twx_fallback_measure {
    unsigned stop_chunk;
    uint64_t consumed_clocks;
    uint64_t native_boundaries;
    uint64_t published_frames;
    unsigned message_delta;
} twx_fallback_measure;

static int run_fallback_lane(const char *path, twx_fallback_measure *measure,
                             bool announce)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_fallback_reference ref;
    unsigned messages_after_load;
    unsigned before_video;
    unsigned before_audio;
    unsigned before_batch;
    unsigned before_poll;
    unsigned call;

    memset(measure, 0, sizeof *measure);

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_frame_stall(image, sizeof image) == sizeof image,
        "frame-stall fixture build failed");

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    game.path = TWX_GAME_PATH_CANARY;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "frame-stall content load was refused");

    /* Baseline after load: the load-time mapper warning is excluded so only the
     * adapter's post-load diagnostic is counted. */
    messages_after_load = twx_harness_rec.message_count;

    /* Call 1: the chunk cap ends the call inside the startup bound, with one
     * zero-geometry NULL frame, no audio and no stop. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    before_poll = twx_harness_rec.input_poll_calls;
    api.run();
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "the startup call did not emit exactly one video callback");
    twx_harness_require(!twx_harness_rec.video_has_frame &&
                        twx_harness_rec.video_width == 0u &&
                        twx_harness_rec.video_height == 0u &&
                        twx_harness_rec.video_pitch == 0u,
        "the startup call did not submit a zero-geometry NULL frame");
    assert_no_audio_batch(before_audio, before_batch);
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "the startup call did not poll input exactly once");
    twx_harness_require(twx_harness_rec.message_count == messages_after_load,
        "the never-VSYNC guest stopped in its first call");

    /* Call 2: the presentation refuses the never-VSYNC span and the adapter
     * enters the stopped state, then submits one zero-geometry NULL frame. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    before_poll = twx_harness_rec.input_poll_calls;
    api.run();
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "the stop call did not emit exactly one video callback");
    twx_harness_require(!twx_harness_rec.video_has_frame &&
                        twx_harness_rec.video_width == 0u &&
                        twx_harness_rec.video_height == 0u &&
                        twx_harness_rec.video_pitch == 0u,
        "the stop call did not submit a zero-geometry NULL frame");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == 0u,
        "a never-VSYNC guest published a non-NULL frame");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "a never-VSYNC guest used the single-sample audio callback");
    assert_silence_batch(before_batch);
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "retro_run did not poll input exactly once");
    twx_harness_require(
        twx_harness_rec.message_count == messages_after_load + 1u,
        "the stop call did not emit exactly one post-load diagnostic");
    assert_diagnostic();
    measure->message_delta = twx_harness_rec.message_count - messages_after_load;

    /* Calls 3-5: the stopped state returns immediately and polls input once,
     * adding no video callback and no further diagnostic. */
    for (call = 3u; call <= 5u; ++call) {
        before_video = twx_harness_rec.video_calls;
        before_audio = twx_harness_rec.audio_calls;
        before_batch = twx_harness_rec.audio_batch_calls;
        before_poll = twx_harness_rec.input_poll_calls;
        api.run();
        twx_harness_require(twx_harness_rec.video_calls == before_video,
            "a stopped retro_run emitted a video callback");
        twx_harness_require(twx_harness_rec.video_nonnull_calls == 0u,
            "a stopped retro_run published a frame");
        assert_no_audio_batch(before_audio, before_batch);
        twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
            "a stopped retro_run did not poll input exactly once");
        twx_harness_require(
            twx_harness_rec.message_count == messages_after_load + 1u,
            "a stopped retro_run emitted another diagnostic");
    }

    /* The live reference proves the presentation's no-sync refusal is the
     * trigger, on chunk 601, and never an outer cap. */
    reference_open(&ref, image, sizeof image);
    reference_advance_until_refusal(&ref);
    twx_harness_require(ref.refused,
        "the reference presentation never refused the never-VSYNC span");
    twx_harness_require(ref.stop_chunk == TWX_NO_SYNC_REFUSAL_CHUNK,
        "the reference refusal was not on the derived no-sync chunk");
    twx_harness_require(ref.presentation.frames == 0u,
        "the reference published a frame for a never-VSYNC guest");
    twx_harness_require(ref.native_boundaries == 0u,
        "the reference observed a native frame boundary for a never-VSYNC guest");
    measure->stop_chunk = ref.stop_chunk;
    measure->consumed_clocks = ref.consumed_clocks;
    measure->native_boundaries = ref.native_boundaries;
    measure->published_frames = ref.presentation.frames;

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();

    /* Publish a frame in a prior session, unload (a full reset), then load the
     * qualified-sync guest. The reset-relative bound must still stop on the
     * guest's third boundary even though the presentation preserved its
     * lifetime frame generation. */
    if (run_publish_before_sync_phase(&api) != 0)
        return 1;

    /* The never-VSYNC guest proves the presentation refusal. A second guest in
     * the same module instance qualifies VSYNC falls but never completes a
     * frame, proving the adapter's own bound on unpublished boundaries. */
    if (run_sync_no_frame_phase(&api) != 0)
        return 1;

    run_restored_stop_phases(&api);

    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (announce) {
        (void)printf(
            "LIBRETRO_VIDEO_FALLBACK_PASS chunk=%u clocks=%llu "
            "native_boundaries=%llu published_frames=%llu messages=%u\n",
            measure->stop_chunk,
            (unsigned long long)measure->consumed_clocks,
            (unsigned long long)measure->native_boundaries,
            (unsigned long long)measure->published_frames,
            measure->message_delta);
    }

    reference_close(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named control                                                             */
/* ------------------------------------------------------------------------- */

/* A model loop that ignores the consume refusal keeps advancing past both the
 * 353-chunk cap and the 136,800-clock startup bound. The real adapter must
 * stay bounded; a model that also stops is a control failure. */
static int run_control_unbounded(const char *path)
{
    twx_fallback_measure real;
    twx_fallback_reference model;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint64_t model_clocks = 0;
    unsigned chunk;

    if (run_fallback_lane(path, &real, false) != 0)
        return 1;
    twx_harness_require(real.message_delta == 1u,
        "the bounded adapter did not emit exactly one post-load diagnostic");
    twx_harness_require(real.published_frames == 0u,
        "the bounded adapter published a frame");

    twx_harness_require(
        twx_fixture_build_frame_stall(image, sizeof image) == sizeof image,
        "frame-stall fixture build failed");
    reference_open(&model, image, sizeof image);
    for (chunk = 0; chunk < TWX_UNBOUNDED_MODEL_CHUNKS; ++chunk) {
        twx_av_sample samples[TWX_CHUNK];
        twx_output_buffers output;
        twx_advance_result result;
        twx_input input;

        memset(&input, 0, sizeof input);
        memset(&result, 0, sizeof result);
        output.samples = samples;
        output.capacity_color_clocks = TWX_CHUNK;
        output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

        twx_harness_require(
            twx_machine_advance(model.machine, &input, TWX_CHUNK, &output,
                &result) == TWX_OK,
            "unbounded model advance failed");
        model.native_boundaries += result.observed_frame_boundaries;
        model_clocks += result.consumed_color_clocks;
        /* Deliberately ignore the refusal: this is the hang the real adapter
         * must avoid. */
        if (result.samples_written != 0u)
            (void)twx_presentation_consume(&model.presentation, samples,
                result.samples_written);
    }
    reference_close(&model);

    if (chunk <= TWX_MAX_CHUNKS || model_clocks <= TWX_NO_SYNC_BOUND) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: the unbounded model stopped within the bound\n");
        return 1;
    }
    (void)printf(
        "LIBRETRO_VIDEO_FALLBACK_UNBOUNDED_PASS model_chunks=%u model_clocks=%llu\n",
        chunk, (unsigned long long)model_clocks);
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *control = NULL;
    twx_fallback_measure measure;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--control") == 0 && i + 1 < argc) {
            control = argv[++i];
        } else if (!path) {
            path = argv[i];
        } else {
            (void)fprintf(stderr,
                "usage: %s [--control <case>] <twx_libretro.so>\n", argv[0]);
            return 2;
        }
    }
    if (!path) {
        (void)fprintf(stderr,
            "usage: %s [--control <case>] <twx_libretro.so>\n", argv[0]);
        return 2;
    }

    if (control) {
        if (strcmp(control, "unbounded") == 0)
            return run_control_unbounded(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    return run_fallback_lane(path, &measure, true);
}
