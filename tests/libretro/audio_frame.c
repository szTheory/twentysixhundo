/* Real-module audio frame harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "audio-probe" guest (AUDC0=4, AUDF0=31, AUDV0=15) and drives the
 * bounded retro_run cadence. It asserts the exact 48 kHz av_info declaration,
 * one interleaved int16 stereo batch per publishing call and none on a call
 * that publishes no frame, the exact per-call sample count derived from a live
 * lockstep reference, exact sample parity with the native int16 accessor,
 * mono duplication into both channels and the nominal 801.031314
 * samples-per-262-line-frame long-run production.
 *
 * A live lockstep reference runs the same machine, fixture, all-zero input and
 * 228-by-352 chunk loop through its own presentation (for the frame and
 * boundary counters that end a call) and captures each chunk's PCM through
 * twx_machine_audio_read, accumulating exactly the accessor's samples the way
 * the adapter does. No captured emulator PCM is stored as the expected audio:
 * the reference is computed live and compared sample-exact.
 *
 * Five named controls replay the lane and require a plausible wrong model to
 * be rejected: a duplicated-channel swap, a doubled sample scale, a dropped
 * chunk-boundary sample, a duplicated chunk-boundary sample, and a per-call
 * reset of the reference machine's persistent output-stage state. */

#include "harness_common.h"
#include "libretro.h"
#include "audio.h"
#include "diagnostic_recipe_internal.h"
#include "internal/twx_internal.h"
#include "presentation.h"
#include "video.h"

#include <stdio.h>
#include <string.h>

/* The chunk budget and outer cap are the adapter's, not a harness copy, so a
 * change to the adapter contract cannot leave the reference modelling a
 * different loop. */
#define TWX_CHUNK TWX_LIBRETRO_CHUNK
#define TWX_MAX_CHUNKS TWX_LIBRETRO_MAX_CHUNKS

/* Lane-owned capture capacity: 64 publications of at most 824 frames each is
 * 52,736 frames, plus the dropped anchor prefix and generous headroom. */
#define TWX_AUDIO_CAPTURE_FRAMES 65536u
#define TWX_AUDIO_PUBLICATIONS 64u
#define TWX_AUDIO_MAX_CALLS 256u

/* The documented long-run production and per-call bounds. */
#define TWX_AUDIO_NOMINAL_MEAN 801.031314
#define TWX_AUDIO_MEAN_BAND 1.5
#define TWX_AUDIO_MIN_CALL 768u
#define TWX_AUDIO_MAX_CALL 824u

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_audio_reference {
    twx_machine *machine;
    /* The presentation supplies only the frame and boundary counters that end
     * a call; its retired float PCM is never read. */
    twx_presentation presentation;
    uint64_t native_boundaries;
    uint64_t published_frames;
    /* The mono samples this one call produced, accumulated across its chunks
     * exactly as the adapter accumulates them. */
    size_t call_pcm_count;
    /* Per-chunk sample counts for this call, used to locate the first chunk
     * boundary inside the first submitted batch. */
    size_t chunk_counts[TWX_MAX_CHUNKS];
    unsigned chunk_count;
    size_t last_chunk_pcm;
    /* The caller-owned full int16 stream (every call, including the dropped
     * anchor prefix) and its total. */
    int16_t *capture;
    size_t capture_capacity;
    size_t *capture_count;
} twx_audio_reference;

/* The full reference int16 stream and the concatenated submitted batches. Both
 * are process-wide because the named controls replay the lane and then inspect
 * the captured stream. */
static int16_t g_ref_pcm[TWX_AUDIO_CAPTURE_FRAMES];
static size_t g_ref_count;
static int16_t g_captured[TWX_AUDIO_CAPTURE_FRAMES * 2u];
static size_t g_captured_frames;
static size_t g_dropped;
static int16_t g_wrong[TWX_AUDIO_CAPTURE_FRAMES + 1u];
static size_t g_first_boundary_offset;

static void reference_create(twx_audio_reference *ref, const uint8_t *image,
                             size_t size, int16_t *capture,
                             size_t capture_capacity, size_t *capture_count)
{
    memset(ref, 0, sizeof *ref);
    ref->capture = capture;
    ref->capture_capacity = capture_capacity;
    ref->capture_count = capture_count;
    *capture_count = 0u;
    twx_harness_require(
        twx_machine_create(TWX_PROFILE_NTSC_COLOR, &ref->machine) == TWX_OK,
        "reference machine creation failed");
    twx_harness_require(
        twx_machine_load_cartridge(ref->machine, TWX_CART_UNBANKED_4K,
            image, size) == TWX_OK,
        "reference cartridge load failed");
}

static void reference_destroy(twx_audio_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk, feed the raw span to its own
 * presentation and append exactly the int16 samples the core accessor
 * produced for that chunk. */
static void reference_chunk(twx_audio_reference *ref)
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
    ref->last_chunk_pcm = 0u;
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
            count <= ref->capture_capacity - *ref->capture_count,
            "reference PCM capture overflow");
        if (count != 0u)
            memcpy(ref->capture + *ref->capture_count, pcm,
                count * sizeof(int16_t));
        *ref->capture_count += count;
        ref->call_pcm_count += count;
        ref->last_chunk_pcm = count;
    }
}

/* One module-equivalent call: advance in bounded chunks, stop on the first
 * increase of the reference frames, presentation boundaries or native
 * boundaries, and reset the per-call PCM accumulator first. When reset_state
 * is set the persistent output-stage state is cleared at the call start, the
 * plausible wrong model the state-reset control must reject. */
static void reference_run(twx_audio_reference *ref, bool reset_state)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    ref->call_pcm_count = 0u;
    ref->chunk_count = 0u;
    if (reset_state)
        ref->machine->audio_output = (twx_audio_output_state){0};
    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        reference_chunk(ref);
        if (ref->chunk_count < TWX_MAX_CHUNKS)
            ref->chunk_counts[ref->chunk_count++] = ref->last_chunk_pcm;
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
    if (ref->presentation.frames != frames_before)
        ref->published_frames += ref->presentation.frames - frames_before;
}

/* ------------------------------------------------------------------------- */
/* Assertions                                                                */
/* ------------------------------------------------------------------------- */

static void assert_no_audio(unsigned before_audio, unsigned before_batch)
{
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "retro_run used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
        "retro_run submitted an audio batch when none was expected");
}

static void append_captured(size_t frames)
{
    twx_harness_require(
        frames <= TWX_AUDIO_CAPTURE_FRAMES - g_captured_frames,
        "the lane capture buffer overflowed");
    memcpy(g_captured + 2u * g_captured_frames,
        twx_harness_rec.audio_batch_data, frames * 2u * sizeof(int16_t));
    g_captured_frames += frames;
}

static void assert_one_batch(unsigned before_audio, unsigned before_batch,
                             size_t expected_frames)
{
    size_t i;

    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "retro_run used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch + 1u,
        "a publishing retro_run did not submit exactly one audio batch");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "the audio batch exceeded the capture buffer");
    twx_harness_require(
        (size_t)twx_harness_rec.audio_batch_frames == expected_frames,
        "the audio batch frame count differs from the live reference count");
    twx_harness_require(expected_frames > 0u,
        "a publishing call produced no PCM samples");
    for (i = 0; i < expected_frames; ++i) {
        twx_harness_require(twx_harness_rec.audio_batch_data[2u * i] ==
                            twx_harness_rec.audio_batch_data[2u * i + 1u],
            "an audio frame left value differs from its right value");
    }
    append_captured(expected_frames);
}

/* Every submitted sample must equal the live native accessor's int16 for the
 * same call, with no tolerance, and each mono sample must appear in both
 * interleaved channels. The reference's dropped prefix is the samples from
 * calls that published no frame. */
static void assert_reference_parity(void)
{
    size_t k;

    twx_harness_require(g_ref_count >= g_dropped,
        "the dropped prefix exceeds the reference total");
    twx_harness_require(g_ref_count - g_dropped == g_captured_frames,
        "submitted total plus dropped prefix differs from the reference total");
    for (k = 0; k < g_captured_frames; ++k) {
        const int16_t ref_sample = g_ref_pcm[g_dropped + k];

        twx_harness_require(ref_sample == g_captured[2u * k],
            "a submitted sample differs from the live native accessor stream");
        twx_harness_require(g_captured[2u * k] == g_captured[2u * k + 1u],
            "an audio frame left value differs from its right value");
    }
}

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

typedef struct twx_audio_capture {
    unsigned publications;
    size_t dropped;
    size_t submitted;
    double mean;
    unsigned first_frames;
    unsigned last_frames;
    bool distinct_counts;
} twx_audio_capture;

static int run_lane(const char *path, twx_audio_capture *cap, bool announce)
{
    twx_harness_lib api;
    struct retro_system_av_info av;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_audio_reference ref;
    uint64_t frames_before;
    unsigned before_audio;
    unsigned before_batch;
    double mean_diff;

    memset(cap, 0, sizeof *cap);
    g_ref_count = 0u;
    g_captured_frames = 0u;
    g_dropped = 0u;
    g_first_boundary_offset = 0u;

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
        twx_fixture_build_audio_probe(image, sizeof image) == sizeof image,
        "audio-probe fixture build failed");
    reference_create(&ref, image, sizeof image, g_ref_pcm,
        TWX_AUDIO_CAPTURE_FRAMES, &g_ref_count);

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "audio-probe content load was refused");

    /* Call 1: the anchor call publishes no frame, so it submits no audio. Its
     * accumulated samples form the dropped prefix. */
    frames_before = ref.presentation.frames;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    api.run();
    reference_run(&ref, false);
    assert_no_audio(before_audio, before_batch);
    twx_harness_require(ref.presentation.frames == frames_before,
        "the anchor call published a frame");
    twx_harness_require(ref.call_pcm_count > 0u,
        "the anchor call produced no PCM to drop");
    g_dropped = ref.call_pcm_count;

    /* Publishing calls. A call that publishes no frame is only allowed before
     * the first publication; its samples join the contiguous dropped prefix. */
    while (cap->publications < TWX_AUDIO_PUBLICATIONS) {
        unsigned frames;

        frames_before = ref.presentation.frames;
        before_audio = twx_harness_rec.audio_calls;
        before_batch = twx_harness_rec.audio_batch_calls;
        api.run();
        reference_run(&ref, false);

        if (ref.presentation.frames == frames_before) {
            twx_harness_require(cap->publications == 0u,
                "a non-publishing call followed the first publication");
            assert_no_audio(before_audio, before_batch);
            twx_harness_require(ref.call_pcm_count > 0u,
                "a non-publishing call produced no PCM");
            g_dropped += ref.call_pcm_count;
            continue;
        }

        twx_harness_require(ref.presentation.frames == frames_before + 1u,
            "a retro_run call published more than one frame");
        assert_one_batch(before_audio, before_batch, ref.call_pcm_count);

        frames = (unsigned)ref.call_pcm_count;
        twx_harness_require(frames >= TWX_AUDIO_MIN_CALL &&
                            frames <= TWX_AUDIO_MAX_CALL,
            "a per-call sample count fell outside 768-824");
        if (cap->publications == 0u) {
            cap->first_frames = frames;
            g_first_boundary_offset = ref.chunk_counts[0];
        } else if (frames != cap->first_frames) {
            cap->distinct_counts = true;
        }
        cap->last_frames = frames;
        cap->submitted += ref.call_pcm_count;
        ++cap->publications;
    }

    twx_harness_require(cap->publications == TWX_AUDIO_PUBLICATIONS,
        "the lane did not reach 64 publishing calls");
    twx_harness_require(cap->distinct_counts,
        "every per-call sample count was identical");
    twx_harness_require(g_dropped > 0u,
        "the dropped anchor prefix was empty");
    twx_harness_require(cap->submitted == g_captured_frames,
        "the submitted total differs from the captured frame count");
    twx_harness_require(twx_harness_rec.audio_calls == 0u,
        "the single-sample audio callback was used");

    mean_diff = (double)cap->submitted / (double)cap->publications -
                TWX_AUDIO_NOMINAL_MEAN;
    if (mean_diff < 0.0)
        mean_diff = -mean_diff;
    twx_harness_require(mean_diff <= TWX_AUDIO_MEAN_BAND,
        "the mean per-call count is not within 1.5 of 801.031314");
    cap->mean = (double)cap->submitted / (double)cap->publications;
    cap->dropped = g_dropped;

    assert_reference_parity();
    {
        size_t k;
        bool nonzero = false;

        for (k = 0; k < g_captured_frames; ++k) {
            if (g_captured[2u * k] != 0) {
                nonzero = true;
                break;
            }
        }
        twx_harness_require(nonzero,
            "the authored audio-probe guest produced an all-zero stream");
    }

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (announce) {
        (void)printf(
            "LIBRETRO_AUDIO_FRAME_PASS publications=%u dropped=%zu "
            "submitted=%zu mean=%.6f first=%u last=%u\n",
            cap->publications, cap->dropped, cap->submitted, cap->mean,
            cap->first_frames, cap->last_frames);
    }

    reference_destroy(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named negative controls                                                   */
/* ------------------------------------------------------------------------- */

/* The lane's exact comparison: a mono stream is accepted only when it has the
 * same length as the captured stream and every sample equals both submitted
 * channels. Each control builds a plausible wrong stream and requires this to
 * be false, so a control that matches the captured stream is a harness
 * mismatch. */
static bool mono_matches_captured(const int16_t *mono, size_t frames)
{
    size_t k;

    if (frames != g_captured_frames)
        return false;
    for (k = 0; k < frames; ++k) {
        if (mono[k] != g_captured[2u * k] ||
            mono[k] != g_captured[2u * k + 1u])
            return false;
    }
    return true;
}

static int run_control_duplicated_swap(const char *path)
{
    twx_audio_capture cap;
    size_t k;
    bool differs = false;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    /* The plausible wrong adapter writes the mono sample to the left slot and
     * zero to the right. That stream must differ from the captured L == R
     * stream. */
    for (k = 0; k < g_captured_frames; ++k) {
        if (g_ref_pcm[g_dropped + k] != g_captured[2u * k] ||
            0 != g_captured[2u * k + 1u]) {
            differs = true;
            break;
        }
    }
    if (!differs) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a duplicated-channel swap was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_FRAME_DUPLICATED_SWAP_PASS\n");
    return 0;
}

/* The plausible wrong adapter doubles each int16 sample (the old 65535 versus
 * 32767 scale mistake) with saturation. */
static int16_t doubled_sample(int16_t sample)
{
    const int32_t scaled = 2 * (int32_t)sample;

    if (scaled > INT16_MAX)
        return INT16_MAX;
    if (scaled < INT16_MIN)
        return INT16_MIN;
    return (int16_t)scaled;
}

static int run_control_wrong_scale(const char *path)
{
    twx_audio_capture cap;
    size_t k;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    /* A doubled sample scale must differ from the captured native int16
     * stream. */
    for (k = 0; k < g_captured_frames; ++k)
        g_wrong[k] = doubled_sample(g_ref_pcm[g_dropped + k]);
    if (mono_matches_captured(g_wrong, g_captured_frames)) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a doubled scale was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_FRAME_WRONG_SCALE_PASS\n");
    return 0;
}

static int run_control_dropped_sample(const char *path)
{
    twx_audio_capture cap;
    size_t boundary;
    size_t k;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    boundary = g_first_boundary_offset;
    twx_harness_require(boundary < g_captured_frames,
        "the first chunk boundary is outside the reference stream");
    /* Drop the reference sample at the first chunk boundary and shift the tail
     * left. The stream is one frame shorter and its tail is misaligned, so the
     * lane's length-and-value comparison must reject it. */
    for (k = 0; k < g_captured_frames - 1u; ++k) {
        const size_t source = k < boundary ? k : k + 1u;

        g_wrong[k] = g_ref_pcm[g_dropped + source];
    }
    if (mono_matches_captured(g_wrong, g_captured_frames - 1u)) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a dropped chunk-boundary sample was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_FRAME_DROPPED_SAMPLE_PASS\n");
    return 0;
}

static int run_control_duplicated_sample(const char *path)
{
    twx_audio_capture cap;
    size_t boundary;
    size_t k;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    boundary = g_first_boundary_offset;
    twx_harness_require(boundary < g_captured_frames,
        "the first chunk boundary is outside the reference stream");
    twx_harness_require(g_captured_frames < TWX_AUDIO_CAPTURE_FRAMES,
        "the duplicated-sample stream exceeds the lane buffer");
    /* Repeat the reference sample at the first chunk boundary and shift the
     * tail right. The stream is one frame longer and misaligned, so the lane
     * must reject it. */
    for (k = 0; k <= boundary; ++k)
        g_wrong[k] = g_ref_pcm[g_dropped + k];
    for (k = boundary + 1u; k <= g_captured_frames; ++k)
        g_wrong[k] = g_ref_pcm[g_dropped + k - 1u];
    if (mono_matches_captured(g_wrong, g_captured_frames + 1u)) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a duplicated chunk-boundary sample was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_FRAME_DUPLICATED_SAMPLE_PASS\n");
    return 0;
}

/* Replay the lane's exact call schedule on a fresh machine, clearing the
 * persistent output-stage state before every call. This is the plausible wrong
 * adapter model the state-reset control must reject: the real adapter carries
 * the stage across calls. */
static void capture_state_reset_stream(const uint8_t *image, size_t size,
                                       int16_t *out, size_t capacity,
                                       size_t *frames, size_t *dropped)
{
    twx_audio_reference ref;
    unsigned publications = 0u;
    unsigned calls = 0u;

    reference_create(&ref, image, size, out, capacity, frames);
    /* The anchor call publishes no frame; its samples are the dropped
     * prefix. */
    reference_run(&ref, true);
    ++calls;
    twx_harness_require(ref.presentation.frames == 0u,
        "the state-reset anchor call published a frame");
    *dropped = ref.call_pcm_count;

    while (publications < TWX_AUDIO_PUBLICATIONS) {
        const uint64_t frames_before = ref.presentation.frames;

        twx_harness_require(calls < TWX_AUDIO_MAX_CALLS,
            "too many state-reset reference calls");
        reference_run(&ref, true);
        ++calls;
        if (ref.presentation.frames == frames_before) {
            twx_harness_require(publications == 0u,
                "a non-publishing state-reset call followed the first publication");
            *dropped += ref.call_pcm_count;
            continue;
        }
        twx_harness_require(ref.presentation.frames == frames_before + 1u,
            "a state-reset reference call published more than one frame");
        ++publications;
    }
    reference_destroy(&ref);
}

static int run_control_state_reset(const char *path)
{
    twx_audio_capture cap;
    static int16_t reset_stream[TWX_AUDIO_CAPTURE_FRAMES];
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    size_t frames = 0u;
    size_t dropped = 0u;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    twx_harness_require(
        twx_fixture_build_audio_probe(image, sizeof image) == sizeof image,
        "audio-probe fixture build failed");
    capture_state_reset_stream(image, sizeof image, reset_stream,
        TWX_AUDIO_CAPTURE_FRAMES, &frames, &dropped);
    twx_harness_require(frames >= dropped,
        "the state-reset dropped prefix exceeds the reference total");
    /* A model that loses the carried output-stage state at every call boundary
     * must differ from the captured stream. */
    if (mono_matches_captured(reset_stream + dropped, frames - dropped)) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a per-call output-stage reset was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_FRAME_STATE_RESET_PASS\n");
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
    twx_audio_capture cap;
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
        if (strcmp(control, "duplicated-swap") == 0)
            return run_control_duplicated_swap(path);
        if (strcmp(control, "wrong-scale") == 0)
            return run_control_wrong_scale(path);
        if (strcmp(control, "dropped-sample") == 0)
            return run_control_dropped_sample(path);
        if (strcmp(control, "duplicated-sample") == 0)
            return run_control_duplicated_sample(path);
        if (strcmp(control, "state-reset") == 0)
            return run_control_state_reset(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    return run_lane(path, &cap, true);
}
