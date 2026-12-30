/* Real-module audio lifecycle harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common and proves the
 * AUDIO-02 lifecycle contract: a reset, an unload and a reload clear the
 * presentation's resampler phase, DC-blocker state and the adapter's PCM
 * accumulator rather than carrying them into the next content session; a stop
 * submits exactly one bounded 801-frame all-zero batch and then no audio on
 * any later stopped call; and a frontend that installs a NULL batch callback
 * is served without a crash and without a fallback to the single-sample
 * callback.
 *
 * Every cleared-state proof is exact and against a freshly created reference:
 * the same authored "audio-probe" guest (AUDC0=4, AUDF0=31, AUDV0=15) is run
 * through a live lockstep reference (its own twx_machine, twx_presentation
 * frame counters, the adapter's 228-by-352 chunk loop and the core int16
 * accessor), and the module's first post-lifecycle batch must equal the fresh
 * reference's first publishing batch value for value with no tolerance. No
 * captured emulator PCM is stored as the expected audio.
 *
 * The stop phase uses the authored "frame-stall" guest (a guest that consumes
 * clocks but never writes VSYNC), which drives the adapter into its bounded
 * stop state on the second call: the first ends at the chunk cap inside the
 * presentation's startup bound and submits no audio. Two named controls make the stop-silence requirement observable:
 * "missing-stop-silence" rejects a model that omits the one silence batch and
 * "audio-after-stop" rejects a model that repeats it on the later stopped
 * calls. */

#include "harness_common.h"
#include "libretro.h"
#include "audio.h"
#include "diagnostic_recipe_internal.h"
#include "presentation.h"
#include "video.h"

#include <stdio.h>
#include <string.h>

/* The chunk budget and outer cap are the adapter's, not a harness copy, so a
 * change to the adapter contract cannot leave the reference modelling a
 * different loop. */
#define TWX_CHUNK TWX_LIBRETRO_CHUNK
#define TWX_MAX_CHUNKS TWX_LIBRETRO_MAX_CHUNKS

/* A call publishes at most one frame and consumes at most 353 chunks, so 1,152
 * mono int16 samples (the adapter's own accumulator capacity) always cover one
 * reference call. */
#define TWX_LIFECYCLE_CALL_FRAMES TWX_LIBRETRO_AUDIO_CAPACITY

/* Generous call cap: the initial phase drives two publications and each
 * lifecycle phase drives an anchor plus one publication. */
#define TWX_LIFECYCLE_MAX_CALLS 64u

/* The initial phase proves the carried state exists before any lifecycle
 * transition; two publications guarantee the DC blocker and resampler phase
 * are non-zero. */
#define TWX_LIFECYCLE_INITIAL_PUBLICATIONS 2u

/* The stop phase runs the stopping call plus three later stopped calls. */
#define TWX_LIFECYCLE_LATER_CALLS 3u

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_lifecycle_reference {
    twx_machine *machine;
    /* The presentation supplies only the frame and boundary counters that end
     * a call; its retired float PCM is never read. */
    twx_presentation presentation;
    uint64_t native_boundaries;
    /* The mono int16 samples this one call produced, accumulated across its
     * chunks exactly as the adapter accumulates them. */
    int16_t call_pcm[TWX_LIFECYCLE_CALL_FRAMES];
    size_t call_pcm_count;
} twx_lifecycle_reference;

static void reference_create(twx_lifecycle_reference *ref, const uint8_t *image,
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

static void reference_destroy(twx_lifecycle_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk, feed the raw span to its own
 * presentation and append exactly the int16 samples the core accessor produced
 * for that chunk. */
static void reference_chunk(twx_lifecycle_reference *ref)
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
            count <= TWX_LIFECYCLE_CALL_FRAMES - ref->call_pcm_count,
            "reference PCM capture overflow");
        if (count != 0u)
            memcpy(ref->call_pcm + ref->call_pcm_count, pcm,
                count * sizeof(int16_t));
        ref->call_pcm_count += count;
    }
}

/* One module-equivalent call: advance in bounded chunks, stop on the first
 * increase of the reference frames, presentation boundaries or native
 * boundaries, and reset the per-call PCM accumulator first. */
static void reference_run(twx_lifecycle_reference *ref)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    ref->call_pcm_count = 0u;
    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        reference_chunk(ref);
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
}

/* A freshly created reference's first publishing batch. The anchor calls
 * before it publish no frame, exactly as the module's do; the first publishing
 * call's int16 samples are the reference stream. */
static size_t fresh_first_publication(const uint8_t *image, size_t size,
                                      int16_t *out, size_t capacity)
{
    twx_lifecycle_reference ref;
    unsigned call;

    reference_create(&ref, image, size);
    for (call = 0; call < TWX_LIFECYCLE_MAX_CALLS; ++call) {
        const uint64_t frames_before = ref.presentation.frames;

        reference_run(&ref);
        if (ref.presentation.frames == frames_before)
            continue;
        twx_harness_require(ref.presentation.frames == frames_before + 1u,
            "the fresh reference published more than one frame in a call");
        {
            const size_t count = ref.call_pcm_count;

            twx_harness_require(count <= capacity,
                "the fresh reference call exceeds the lane buffer");
            memcpy(out, ref.call_pcm, count * sizeof(int16_t));
            reference_destroy(&ref);
            return count;
        }
    }
    reference_destroy(&ref);
    twx_harness_require(false, "the fresh reference never published a frame");
    return 0u;
}

/* Drive the module and its lockstep reference until the reference publishes
 * one frame. Every earlier call published none and must submit no audio. The
 * publishing call must add exactly one batch; the module's values and the
 * lockstep reference's int16 stream must agree exactly. The module batch is
 * copied to module_out and its frame count returned. */
static size_t drive_first_publication(twx_harness_lib *api,
                                      twx_lifecycle_reference *ref,
                                      int16_t *module_out,
                                      size_t module_capacity)
{
    unsigned call;

    for (call = 0; call < TWX_LIFECYCLE_MAX_CALLS; ++call) {
        const uint64_t frames_before = ref->presentation.frames;
        const unsigned before_batch = twx_harness_rec.audio_batch_calls;
        const unsigned before_audio = twx_harness_rec.audio_calls;

        api->run();
        reference_run(ref);

        if (ref->presentation.frames == frames_before) {
            twx_harness_require(
                twx_harness_rec.audio_batch_calls == before_batch,
                "a non-publishing call submitted an audio batch");
            twx_harness_require(twx_harness_rec.audio_calls == before_audio,
                "a non-publishing call used the single-sample audio callback");
            continue;
        }

        twx_harness_require(ref->presentation.frames == frames_before + 1u,
            "a call published more than one frame");
        twx_harness_require(twx_harness_rec.audio_calls == before_audio,
            "a publishing call used the single-sample audio callback");
        twx_harness_require(
            twx_harness_rec.audio_batch_calls == before_batch + 1u,
            "a publishing call did not submit exactly one audio batch");
        twx_harness_require(!twx_harness_rec.audio_batch_overflow,
            "the published batch exceeded the capture buffer");
        {
            const size_t frames = (size_t)twx_harness_rec.audio_batch_frames;
            const size_t expected = ref->call_pcm_count;
            size_t i;

            twx_harness_require(frames <= module_capacity,
                "the published batch exceeds the lane buffer");
            twx_harness_require(frames == expected,
                "the published frame count differs from the live reference");
            for (i = 0; i < frames; ++i) {
                const int16_t left = twx_harness_rec.audio_batch_data[2u * i];
                const int16_t right =
                    twx_harness_rec.audio_batch_data[2u * i + 1u];

                twx_harness_require(left == ref->call_pcm[i] &&
                                    right == ref->call_pcm[i],
                    "a published sample differs from the live reference");
                module_out[i] = left;
            }
            return frames;
        }
    }
    twx_harness_require(false, "the module never published a frame");
    return 0u;
}

/* ------------------------------------------------------------------------- */
/* Stop phase                                                                */
/* ------------------------------------------------------------------------- */

typedef struct twx_lifecycle_capture {
    size_t reset_frames;
    size_t reload_frames;
    unsigned stop_frames;
    unsigned stop_batch_delta;
    unsigned later_batch_delta;
    unsigned later_audio_delta;
    bool stop_all_zero;
} twx_lifecycle_capture;

/* The first call of a never-VSYNC guest: inside the startup bound, so it
 * neither stops nor submits audio. */
static void run_startup_call(twx_harness_lib *api)
{
    const unsigned before_batch = twx_harness_rec.audio_batch_calls;
    const unsigned before_audio = twx_harness_rec.audio_calls;
    const unsigned before_message = twx_harness_rec.message_count;

    api->run();
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
        "the startup call submitted an audio batch");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "the startup call used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.message_count == before_message,
        "the never-VSYNC guest stopped in its first call");
}

/* Drive the startup call, the stop transition and three later stopped calls. The
 * stopping call submits exactly one 801-frame all-zero batch; every later call
 * submits no audio batch and no single-sample sample. */
static void run_stop_phase(twx_harness_lib *api, twx_lifecycle_capture *cap)
{
    unsigned before_batch;
    unsigned before_audio;
    unsigned call;
    size_t i;

    run_startup_call(api);
    before_batch = twx_harness_rec.audio_batch_calls;
    before_audio = twx_harness_rec.audio_calls;
    api->run();
    cap->stop_batch_delta =
        twx_harness_rec.audio_batch_calls - before_batch;
    twx_harness_require(cap->stop_batch_delta == 1u,
        "the stop call did not submit exactly one audio batch");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "the stop call used the single-sample audio callback");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "the stop silence exceeded the capture buffer");
    cap->stop_frames = twx_harness_rec.audio_batch_frames;
    twx_harness_require(cap->stop_frames == TWX_LIBRETRO_STOP_SILENCE_FRAMES,
        "the stop silence frame count is not 801");
    for (i = 0; i < cap->stop_frames; ++i) {
        twx_harness_require(
            twx_harness_rec.audio_batch_data[2u * i] == 0 &&
            twx_harness_rec.audio_batch_data[2u * i + 1u] == 0,
            "the stop silence is not all zero");
    }
    cap->stop_all_zero = true;

    before_batch = twx_harness_rec.audio_batch_calls;
    before_audio = twx_harness_rec.audio_calls;
    for (call = 0; call < TWX_LIFECYCLE_LATER_CALLS; ++call)
        api->run();
    cap->later_batch_delta =
        twx_harness_rec.audio_batch_calls - before_batch;
    cap->later_audio_delta = twx_harness_rec.audio_calls - before_audio;
    twx_harness_require(cap->later_batch_delta == 0u,
        "a stopped call submitted an audio batch");
    twx_harness_require(cap->later_audio_delta == 0u,
        "a stopped call used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.audio_calls == 0u,
        "the single-sample audio callback was used during the stop phase");
}

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

static int run_lane(const char *path, twx_lifecycle_capture *cap,
                    bool announce)
{
    twx_harness_lib api;
    struct retro_system_av_info av;
    struct retro_game_info game;
    uint8_t audio_image[TWX_FIXTURE_ROM_SIZE];
    uint8_t stall_image[TWX_FIXTURE_ROM_SIZE];
    twx_lifecycle_reference ref;
    int16_t module_batch[TWX_LIFECYCLE_CALL_FRAMES];
    int16_t fresh_batch[TWX_LIFECYCLE_CALL_FRAMES];
    int16_t reload_fresh_batch[TWX_LIFECYCLE_CALL_FRAMES];
    size_t fresh_frames;
    size_t reload_fresh_frames;
    size_t frames;
    unsigned publication;

    memset(cap, 0, sizeof *cap);

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    memset(&av, 0, sizeof av);
    api.get_system_av_info(&av);
    twx_harness_require(av.timing.sample_rate == 48000.0,
        "av_info sample rate is not 48000 Hz");

    twx_harness_require(
        twx_fixture_build_audio_probe(audio_image, sizeof audio_image) ==
            sizeof audio_image,
        "audio-probe fixture build failed");
    twx_harness_require(
        twx_fixture_build_frame_stall(stall_image, sizeof stall_image) ==
            sizeof stall_image,
        "frame-stall fixture build failed");

    memset(&game, 0, sizeof game);
    game.data = audio_image;
    game.size = sizeof audio_image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "audio-probe content load was refused");

    /* Initial phase: an anchor call plus two publications, so the carried
     * resampler phase and DC-blocker state are provably non-zero before any
     * lifecycle transition. */
    reference_create(&ref, audio_image, sizeof audio_image);
    for (publication = 0;
         publication < TWX_LIFECYCLE_INITIAL_PUBLICATIONS; ++publication) {
        frames = drive_first_publication(&api, &ref, module_batch,
            TWX_LIFECYCLE_CALL_FRAMES);
        twx_harness_require(frames > 0u,
            "an initial publication produced no PCM samples");
    }

    /* Reset phase: a non-full reset clears the presentation's PCM state and
     * the adapter's accumulator. The first post-reset publication must equal a
     * freshly created reference exactly, proving nothing was carried. */
    fresh_frames = fresh_first_publication(audio_image, sizeof audio_image,
        fresh_batch, TWX_LIFECYCLE_CALL_FRAMES);

    api.reset();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(twx_machine_reset(ref.machine) == TWX_OK,
        "reference machine reset failed");
    twx_presentation_reset(&ref.presentation);
    ref.native_boundaries = 0u;

    cap->reset_frames = drive_first_publication(&api, &ref, module_batch,
        TWX_LIFECYCLE_CALL_FRAMES);
    twx_harness_require(cap->reset_frames == fresh_frames,
        "the post-reset frame count differs from a fresh reference");
    twx_harness_require(
        memcmp(module_batch, fresh_batch,
            fresh_frames * sizeof(int16_t)) == 0,
        "the post-reset batch differs from a fresh reference");
    reference_destroy(&ref);

    /* Reload phase: unload (a full reset) and load the same image again. The
     * first post-reload publication must equal a second fresh reference
     * exactly, proving the previous content's PCM cannot be resubmitted or
     * continued. */
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "audio-probe reload was refused");

    reference_create(&ref, audio_image, sizeof audio_image);
    reload_fresh_frames = fresh_first_publication(audio_image,
        sizeof audio_image, reload_fresh_batch, TWX_LIFECYCLE_CALL_FRAMES);
    twx_harness_require(reload_fresh_frames == fresh_frames,
        "the two fresh references disagree on the frame count");
    twx_harness_require(
        memcmp(reload_fresh_batch, fresh_batch,
            fresh_frames * sizeof(int16_t)) == 0,
        "the two fresh references disagree on the samples");

    cap->reload_frames = drive_first_publication(&api, &ref, module_batch,
        TWX_LIFECYCLE_CALL_FRAMES);
    twx_harness_require(cap->reload_frames == reload_fresh_frames,
        "the post-reload frame count differs from a fresh reference");
    twx_harness_require(
        memcmp(module_batch, reload_fresh_batch,
            reload_fresh_frames * sizeof(int16_t)) == 0,
        "the post-reload batch differs from a fresh reference");
    reference_destroy(&ref);

    /* Stop phase: a guest that never asserts VSYNC drives the adapter into its
     * bounded stop on its second call, which submits exactly one 801-frame
     * all-zero batch and then no audio. */
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    memset(&game, 0, sizeof game);
    game.data = stall_image;
    game.size = sizeof stall_image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "frame-stall content load was refused");

    run_stop_phase(&api, cap);

    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (announce) {
        (void)printf(
            "LIBRETRO_AUDIO_LIFECYCLE_PASS reset_frames=%zu reload_frames=%zu "
            "stop_frames=%u\n",
            cap->reset_frames, cap->reload_frames, cap->stop_frames);
    }

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* NULL batch-callback lane                                                  */
/* ------------------------------------------------------------------------- */

/* A frontend that registers no batch callback is still served: the module
 * loads, runs, publishes video and never crashes, records no audio batch and
 * never falls back to the single-sample callback. */
static int run_null_callback_lane(const char *path)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    unsigned before_audio;
    unsigned before_batch;
    unsigned call;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);
    /* Deliberately remove the batch callback after the recording frontend
     * installed it; the single-sample recorder stays in place so a fallback
     * would be observed. */
    api.set_audio_sample_batch(NULL);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_audio_probe(image, sizeof image) == sizeof image,
        "audio-probe fixture build failed");

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "audio-probe content load was refused");

    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    for (call = 0; call < 3u; ++call) {
        const unsigned before_video = twx_harness_rec.video_calls;

        api.run();
        twx_harness_require(
            twx_harness_rec.video_calls >= before_video + 1u,
            "a NULL-batch-callback call published no video");
    }
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
        "a NULL batch callback still recorded an audio batch");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio &&
                        twx_harness_rec.audio_calls == 0u,
        "the single-sample callback was used as a NULL-batch fallback");

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    (void)printf("LIBRETRO_AUDIO_LIFECYCLE_NULL_CALLBACK_PASS\n");

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named negative controls                                                   */
/* ------------------------------------------------------------------------- */

/* A model that omits the stop silence expects zero batches on the stopping
 * call. The observed stop call must add exactly one 801-frame zero batch, so
 * the model must differ; a matching model is a harness mismatch. */
static int run_control_missing_stop_silence(const char *path)
{
    twx_lifecycle_capture cap;
    const unsigned model_stop_batches = 0u;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    twx_harness_require(
        cap.stop_frames == TWX_LIBRETRO_STOP_SILENCE_FRAMES &&
            cap.stop_all_zero,
        "the observed stop call did not submit one 801-frame zero batch");
    if (model_stop_batches == cap.stop_batch_delta) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a model that omits the stop silence was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_LIFECYCLE_MISSING_STOP_SILENCE_PASS\n");
    return 0;
}

/* A model that repeats the stop silence expects one batch on each later
 * stopped call. The observed later-call delta is zero, so the model must
 * differ; a matching model is a harness mismatch. */
static int run_control_audio_after_stop(const char *path)
{
    twx_lifecycle_capture cap;
    const unsigned model_later_batches = TWX_LIFECYCLE_LATER_CALLS;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    twx_harness_require(cap.later_batch_delta == 0u,
        "the observed later stopped calls submitted an audio batch");
    if (model_later_batches == cap.later_batch_delta) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a model that repeats the stop silence was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_LIFECYCLE_AUDIO_AFTER_STOP_PASS\n");
    return 0;
}

/* The PAL stop-silence lane: load the frame-stall guest with the region set to
 * pal, drive the adapter into its bounded stop, and assert exactly one
 * 808-frame all-zero batch and no audio on three later stopped calls. The
 * option is restored to ntsc so the process leaves the recording frontend in
 * its default state. */
static int run_pal_stop_silence_lane(const char *path)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t stall_image[TWX_FIXTURE_ROM_SIZE];
    unsigned before_batch;
    unsigned before_audio;
    unsigned call;
    size_t i;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);
    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_frame_stall(stall_image, sizeof stall_image) ==
            sizeof stall_image,
        "frame-stall fixture build failed");

    twx_harness_option_region = "pal";
    memset(&game, 0, sizeof game);
    game.data = stall_image;
    game.size = sizeof stall_image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "frame-stall PAL content load was refused");

    run_startup_call(&api);
    before_batch = twx_harness_rec.audio_batch_calls;
    before_audio = twx_harness_rec.audio_calls;
    api.run();
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch + 1u,
        "the PAL stop call did not submit exactly one audio batch");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "the PAL stop call used the single-sample audio callback");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "the PAL stop silence exceeded the capture buffer");
    twx_harness_require(twx_harness_rec.audio_batch_frames ==
                            TWX_LIBRETRO_STOP_SILENCE_FRAMES_PAL,
        "the PAL stop silence frame count is not 808");
    for (i = 0; i < twx_harness_rec.audio_batch_frames; ++i) {
        twx_harness_require(
            twx_harness_rec.audio_batch_data[2u * i] == 0 &&
            twx_harness_rec.audio_batch_data[2u * i + 1u] == 0,
            "the PAL stop silence is not all zero");
    }

    before_batch = twx_harness_rec.audio_batch_calls;
    before_audio = twx_harness_rec.audio_calls;
    for (call = 0; call < TWX_LIFECYCLE_LATER_CALLS; ++call)
        api.run();
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
        "a later PAL stopped call submitted an audio batch");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "a later PAL stopped call used the single-sample audio callback");

    twx_harness_option_region = "ntsc";
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    (void)printf("LIBRETRO_AUDIO_LIFECYCLE_PAL_STOP_SILENCE_PASS\n");

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

static void usage(const char *program)
{
    (void)fprintf(stderr, "usage: %s [--control <case>] <twx_libretro.so>\n",
        program);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *control = NULL;
    twx_lifecycle_capture cap;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--control") == 0 && i + 1 < argc) {
            control = argv[++i];
        } else if (!path) {
            path = argv[i];
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if (!path) {
        usage(argv[0]);
        return 2;
    }

    if (control) {
        if (strcmp(control, "null-callback") == 0)
            return run_null_callback_lane(path);
        if (strcmp(control, "missing-stop-silence") == 0)
            return run_control_missing_stop_silence(path);
        if (strcmp(control, "audio-after-stop") == 0)
            return run_control_audio_after_stop(path);
        if (strcmp(control, "pal-stop-silence") == 0)
            return run_pal_stop_silence_lane(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    return run_lane(path, &cap, true);
}
