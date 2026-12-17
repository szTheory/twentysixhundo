/* Real-module never-VSYNC fallback harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "frame-stall" guest (a guest that consumes clocks but never writes
 * VSYNC) and drives four bounded retro_run calls. The adapter must stop at the
 * presentation's own 72,960-color-clock no-sync refusal, publish no frame,
 * emit exactly one bounded path-free diagnostic after load, and return
 * immediately on later calls while still polling input once per call.
 *
 * The message baseline is captured after load, not assumed to be zero: the
 * shared recording environment refuses RETRO_ENVIRONMENT_GET_VARIABLE, so the
 * mapper resolution emits one unset/unknown-mapper warning during
 * retro_load_game. Only the post-load diagnostic is counted.
 *
 * A live lockstep reference runs the same machine, fixture, all-zero input and
 * 228-clock chunks through its own twx_presentation_consume. It proves the
 * actual trigger is the presentation's no-sync bound at or before chunk 321,
 * not the 352-chunk outer safety cap. The "unbounded" control models a harness
 * loop that ignores the consume refusal and shows it would advance far past
 * both the cap and 72,960 clocks, while the real adapter stays bounded. */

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

/* Pinned mirror: 228 clocks per line times the 320-line maximum frame length,
 * the bound twx_presentation_consume enforces. It is private to
 * hosts/sdl3/presentation.c, which this phase's protected-tree rule keeps
 * unchanged, so the harness pins the documented value and the lane fails
 * closed if the presentation contract moves. */
#define TWX_NO_SYNC_BOUND (228u * 320u)

/* The refusal lands on the first chunk whose cumulative clocks exceed the
 * bound; derive that 1-based chunk index from the pinned bound and the adapter
 * chunk rather than hardcoding it. At 228 clocks the bound is reached exactly
 * at chunk 320, so the refusal fires on chunk 321. */
#define TWX_NO_SYNC_MAX_CHUNKS ((TWX_NO_SYNC_BOUND / TWX_CHUNK) + 1u)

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

/* Advance until the presentation refuses the never-VSYNC span or the outer cap
 * is reached, recording the 1-based chunk index at refusal. */
static void reference_advance_until_refusal(twx_fallback_reference *ref)
{
    unsigned chunk;

    for (chunk = 1; chunk <= TWX_MAX_CHUNKS; ++chunk) {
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

/* The qualified-sync guest must stop for the documented difference invariant,
 * not for the presentation refusal or an advance failure, and the diagnostic
 * must carry the native count that exceeded the presentation's frame count. */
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
    twx_harness_require(native_boundaries > published_frames + 1u,
        "the stop did not report a native boundary difference above one");
}

/* Publish one complete frame in a prior content session, then unload. The
 * unload is a full reset: native_boundaries is cleared and the adapter captures
 * the presentation's preserved lifetime frame generation as frames_base. The
 * qualified-sync guest loaded next must still stop on its second boundary,
 * which proves the difference invariant is measured reset-relative rather than
 * against the lifetime generation. */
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
 * complete frame. Call 1 observes one boundary and does not stop; call 2
 * observes the next and must stop with exactly one diagnostic. */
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

    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    before_poll = twx_harness_rec.input_poll_calls;
    api->run();
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "the qualified-sync first call did not emit exactly one video callback");
    twx_harness_require(!twx_harness_rec.video_has_frame &&
                        twx_harness_rec.video_width == 0u &&
                        twx_harness_rec.video_height == 0u &&
                        twx_harness_rec.video_pitch == 0u,
        "the qualified-sync first call did not submit a zero-geometry NULL frame");
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "the qualified-sync first call did not poll input once");
    twx_harness_require(twx_harness_rec.message_count == messages_after_load,
        "the qualified-sync first call stopped before exceeding the bound");
    assert_no_audio_batch(before_audio, before_batch);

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

    /* Call 1: the presentation refuses the never-VSYNC span and the adapter
     * enters the stopped state, then submits one zero-geometry NULL frame. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    before_poll = twx_harness_rec.input_poll_calls;
    api.run();
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "the first retro_run did not emit exactly one video callback");
    twx_harness_require(!twx_harness_rec.video_has_frame &&
                        twx_harness_rec.video_width == 0u &&
                        twx_harness_rec.video_height == 0u &&
                        twx_harness_rec.video_pitch == 0u,
        "the first retro_run did not submit a zero-geometry NULL frame");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == 0u,
        "a never-VSYNC guest published a non-NULL frame");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "a never-VSYNC guest used the single-sample audio callback");
    assert_silence_batch(before_batch);
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "retro_run did not poll input exactly once");
    twx_harness_require(
        twx_harness_rec.message_count == messages_after_load + 1u,
        "the first retro_run did not emit exactly one post-load diagnostic");
    assert_diagnostic();
    measure->message_delta = twx_harness_rec.message_count - messages_after_load;

    /* Calls 2-4: the stopped state returns immediately and polls input once,
     * adding no video callback and no further diagnostic. */
    for (call = 2u; call <= 4u; ++call) {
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
     * trigger, at or before chunk 321, and never the 352-chunk cap. */
    reference_open(&ref, image, sizeof image);
    reference_advance_until_refusal(&ref);
    twx_harness_require(ref.refused,
        "the reference presentation never refused the never-VSYNC span");
    twx_harness_require(ref.stop_chunk > 0u &&
                        ref.stop_chunk <= TWX_NO_SYNC_MAX_CHUNKS,
        "the reference refusal was not at or before the derived no-sync chunk");
    twx_harness_require(ref.stop_chunk < TWX_MAX_CHUNKS,
        "the reference reached the 352-chunk cap instead of the no-sync refusal");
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
     * guest's second boundary even though the presentation preserved its
     * lifetime frame generation. */
    if (run_publish_before_sync_phase(&api) != 0)
        return 1;

    /* The never-VSYNC guest proves the presentation refusal. A second guest in
     * the same module instance qualifies VSYNC falls but never completes a
     * frame, proving the documented native_boundaries - published_frames
     * bound is enforced by the adapter itself. */
    if (run_sync_no_frame_phase(&api) != 0)
        return 1;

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
 * 352-chunk budget and the 72,960-clock no-sync bound. The real adapter must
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
