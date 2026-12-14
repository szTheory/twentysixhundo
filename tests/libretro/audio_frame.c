/* Real-module audio frame harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "audio-probe" guest (AUDC0=4, AUDF0=31, AUDV0=15) and drives the
 * bounded retro_run cadence. It asserts the exact 48 kHz av_info declaration,
 * one interleaved int16 stereo batch per publishing call and none on a call
 * that publishes no frame, the exact per-call sample count derived from a live
 * lockstep reference, exact int16 parity with the SDL3 presentation
 * conversion, exact agreement with an independent model derived only from
 * audio_probe_expectations.h, the exact v*32767 scale literals, mono
 * duplication into both channels, the carried DC blocker/resampler state and
 * the nominal 801.031314 samples-per-262-line-frame long-run production.
 *
 * The independent model integrates each output sample's 39,375,000-unit
 * interval against the authored mode-4 waveform (channel sum 15 while high, 0
 * while low, first high sample at index 114, 3,648-clock half period), then
 * applies the documented 0.995 DC blocker, the 0.5 gain and the same libm-free
 * round-to-nearest v*32767 conversion the adapter uses. The model starts at
 * sample zero so its blocker state matches the presentation's carried state;
 * only the window beginning at the dropped anchor prefix is compared with the
 * captured stream.
 *
 * A live lockstep reference runs the same machine, fixture, all-zero input and
 * 4096-by-32 chunk loop through its own twx_presentation_consume, accumulating
 * exactly pcm[0..pcm_count) per call the way the adapter does. No captured
 * emulator PCM is stored as the expected audio: both the reference and the
 * model are computed live. */

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "audio_probe_expectations.h"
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

/* The documented presentation constants. The model is derived from the
 * authored registers and these values only; no emulator output contributes. */
#define TWX_MODEL_BLOCKER 0.995
#define TWX_MODEL_GAIN 0.5
#define TWX_MODEL_NOMINAL_MEAN 801.031314
#define TWX_MODEL_MEAN_BAND 1.5
#define TWX_MODEL_MIN_CALL 768u
#define TWX_MODEL_MAX_CALL 824u

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_audio_reference {
    twx_machine *machine;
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
} twx_audio_reference;

/* The full reference float stream (every call, including the dropped anchor
 * prefix) and the concatenated submitted batches. Both are process-wide
 * because the named controls replay the lane and then inspect the captured
 * stream. */
static float g_ref_pcm[TWX_AUDIO_CAPTURE_FRAMES];
static size_t g_ref_count;
static int16_t g_captured[TWX_AUDIO_CAPTURE_FRAMES * 2u];
static size_t g_captured_frames;
static size_t g_dropped;

/* The independent model for the captured window only, plus the per-call global
 * start indices the state-reset control needs. */
static int16_t g_model_int16[TWX_AUDIO_CAPTURE_FRAMES];
static int16_t g_wrong[TWX_AUDIO_CAPTURE_FRAMES + 1u];
static size_t g_model_frames;
static size_t g_call_starts[TWX_AUDIO_MAX_CALLS];
static size_t g_call_count;
static size_t g_first_boundary_offset;

static void reference_create(twx_audio_reference *ref, const uint8_t *image,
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

static void reference_destroy(twx_audio_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 4096-clock chunk, feed the raw span to its own
 * presentation and append exactly the floats that consume wrote. */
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
        size_t count;

        twx_harness_require(
            twx_presentation_consume(&ref->presentation, samples,
                result.samples_written),
            "reference presentation refused a span");
        count = ref->presentation.pcm_count;
        twx_harness_require(
            count <= TWX_AUDIO_CAPTURE_FRAMES - g_ref_count,
            "reference PCM capture overflow");
        if (count != 0u)
            memcpy(g_ref_pcm + g_ref_count, ref->presentation.pcm,
                count * sizeof(float));
        g_ref_count += count;
        ref->call_pcm_count += count;
        ref->last_chunk_pcm = count;
    }
}

/* One module-equivalent call: advance in bounded chunks, stop on the first
 * increase of the reference frames, presentation boundaries or native
 * boundaries, and reset the per-call PCM accumulator first. */
static void reference_run(twx_audio_reference *ref)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    ref->call_pcm_count = 0u;
    ref->chunk_count = 0u;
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
/* Independent model                                                         */
/* ------------------------------------------------------------------------- */

/* Independent model inputs, all taken from audio_probe_expectations.h: the
 * 114-clock reference edge, the 3648-clock half period, 528000 units per
 * color clock, 39375000 units per output sample, the 0.995 blocker and the
 * 0.5 gain. No value here is captured from emulator output.
 *
 * The authored mode-4 waveform: the channel sum is 15 while high and 0 while
 * low. The first high sample is index 114; the output toggles every 3648
 * clocks. */
static unsigned model_level(uint64_t clock)
{
    uint64_t relative;

    if (clock < TWX_AUDIO_PROBE_FIRST_EDGE)
        return 0u;
    relative = clock - TWX_AUDIO_PROBE_FIRST_EDGE;
    return ((relative / TWX_AUDIO_PROBE_HALF_PERIOD) % 2u == 0u)
               ? TWX_AUDIO_PROBE_AUDV0
               : 0u;
}

/* The exact output-domain overlap integral for global output sample j. Each
 * color clock contributes 528,000 units of level; one output sample spans
 * 39,375,000 units. */
static double model_x(uint64_t sample)
{
    const uint64_t clock_units = TWX_AUDIO_PROBE_RESAMPLER_CLOCK_UNITS;
    const uint64_t begin =
        sample * TWX_AUDIO_PROBE_RESAMPLER_SAMPLE_UNITS;
    const uint64_t end = begin + TWX_AUDIO_PROBE_RESAMPLER_SAMPLE_UNITS;
    uint64_t area = 0u;
    uint64_t clock;

    for (clock = begin / clock_units;
         clock < (end + clock_units - 1u) / clock_units; ++clock) {
        const uint64_t cell_begin = clock * clock_units;
        const uint64_t cell_end = cell_begin + clock_units;
        const uint64_t lo = cell_begin > begin ? cell_begin : begin;
        const uint64_t hi = cell_end < end ? cell_end : end;

        area += (hi - lo) * model_level(clock);
    }
    return (double)area /
           (30.0 * (double)TWX_AUDIO_PROBE_RESAMPLER_SAMPLE_UNITS);
}

/* The same libm-free round-to-nearest conversion the adapter uses, so the
 * model, the reference and the module share one scale. */
static int16_t lane_int16_scaled(float value, float scale)
{
    int32_t rounded;

    /* The presentation emits 0.5*z with z clamped to [-1,1], so value is in
     * [-0.5, 0.5]. The negated comparisons also replace a non-finite value
     * before the integer cast, which would otherwise be undefined behavior. */
    if (!(value > -0.5f))
        value = -0.5f;
    if (!(value < 0.5f))
        value = 0.5f;
    rounded = (int32_t)(value * scale + (value >= 0.0f ? 0.5f : -0.5f));
    if (rounded < -32768)
        rounded = -32768;
    if (rounded > 32767)
        rounded = 32767;
    return (int16_t)rounded;
}

static int16_t lane_int16(float value)
{
    return lane_int16_scaled(value, 32767.0f);
}

/* Build the model for the captured window. The blocker carries from sample
 * zero; when reset_per_call is set the state is cleared at every call start,
 * which is the plausible wrong model the state-reset control must reject. */
static void build_model(bool reset_per_call, float scale)
{
    double xprev = 0.0;
    double zprev = 0.0;
    size_t call_index = 0u;
    size_t j;

    g_model_frames = 0u;
    for (j = 0; j < g_ref_count; ++j) {
        double x;
        double z;
        float value;

        if (reset_per_call) {
            while (call_index < g_call_count &&
                   g_call_starts[call_index] < j)
                ++call_index;
            if (j != 0u && call_index < g_call_count &&
                g_call_starts[call_index] == j) {
                xprev = 0.0;
                zprev = 0.0;
            }
        }
        x = model_x((uint64_t)j);
        z = x - xprev + TWX_MODEL_BLOCKER * zprev;
        xprev = x;
        zprev = z;
        if (z < -1.0)
            z = -1.0;
        if (z > 1.0)
            z = 1.0;
        value = (float)(TWX_MODEL_GAIN * z);
        if (j < g_dropped)
            continue;
        twx_harness_require(g_model_frames < TWX_AUDIO_CAPTURE_FRAMES,
            "model window overflow");
        g_model_int16[g_model_frames] = lane_int16_scaled(value, scale);
        ++g_model_frames;
    }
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

/* Every reference float is finite and inside the SDL3 host's [-0.5, 0.5]
 * contract; the range check also rejects NaN and infinities. The reference
 * floats converted with the shared helper must equal the submitted stream
 * exactly, with no tolerance. */
static void assert_reference_parity(void)
{
    size_t j;

    twx_harness_require(g_ref_count >= g_dropped,
        "the dropped prefix exceeds the reference total");
    twx_harness_require(g_ref_count - g_dropped == g_captured_frames,
        "submitted total plus dropped prefix differs from the reference total");
    for (j = 0; j < g_ref_count; ++j) {
        twx_harness_require(g_ref_pcm[j] >= -0.5f && g_ref_pcm[j] <= 0.5f,
            "a reference PCM sample is outside the SDL3 [-0.5, 0.5] contract");
        if (j < g_dropped)
            continue;
        {
            const size_t k = j - g_dropped;
            const int16_t ref_sample = lane_int16(g_ref_pcm[j]);

            twx_harness_require(ref_sample == g_captured[2u * k],
                "a submitted sample differs from the SDL3 conversion of the "
                "same reference float");
            twx_harness_require(g_captured[2u * k] == g_captured[2u * k + 1u],
                "an audio frame left value differs from its right value");
        }
    }
}

/* The independent model converted with the same helper must equal the
 * submitted stream exactly, with no tolerance. */
static void assert_model_matches(void)
{
    size_t k;

    twx_harness_require(g_model_frames == g_captured_frames,
        "the model window length differs from the submitted stream");
    for (k = 0; k < g_model_frames; ++k) {
        twx_harness_require(g_model_int16[k] == g_captured[2u * k],
            "a submitted left sample differs from the independent model");
        twx_harness_require(g_model_int16[k] == g_captured[2u * k + 1u],
            "a submitted right sample differs from the independent model");
    }
}

static void assert_scale_literals(void)
{
    twx_harness_require(lane_int16(0.5f) == 16384,
        "a native peak of 0.5 did not map to 16384");
    twx_harness_require(lane_int16(-0.5f) == -16384,
        "a native peak of -0.5 did not map to -16384");
    twx_harness_require(lane_int16(0.0f) == 0,
        "a native value of 0 did not map to 0");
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
    g_model_frames = 0u;
    g_call_count = 0u;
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
    reference_create(&ref, image, sizeof image);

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
    g_call_starts[g_call_count++] = g_ref_count;
    api.run();
    reference_run(&ref);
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

        twx_harness_require(g_call_count < TWX_AUDIO_MAX_CALLS,
            "too many retro_run calls before 64 publications");
        frames_before = ref.presentation.frames;
        before_audio = twx_harness_rec.audio_calls;
        before_batch = twx_harness_rec.audio_batch_calls;
        g_call_starts[g_call_count++] = g_ref_count;
        api.run();
        reference_run(&ref);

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
        twx_harness_require(frames >= TWX_MODEL_MIN_CALL &&
                            frames <= TWX_MODEL_MAX_CALL,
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
                TWX_MODEL_NOMINAL_MEAN;
    if (mean_diff < 0.0)
        mean_diff = -mean_diff;
    twx_harness_require(mean_diff <= TWX_MODEL_MEAN_BAND,
        "the mean per-call count is not within 1.5 of 801.031314");
    cap->mean = (double)cap->submitted / (double)cap->publications;
    cap->dropped = g_dropped;

    assert_scale_literals();
    assert_reference_parity();
    build_model(false, 32767.0f);
    assert_model_matches();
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
        if (g_model_int16[k] != g_captured[2u * k] ||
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

static int run_control_wrong_scale(const char *path)
{
    twx_audio_capture cap;
    size_t k;
    bool differs = false;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    /* Recompute the model with value*65535, the doubled-scale mistake. It must
     * differ from the captured v*32767 stream. */
    build_model(false, 65535.0f);
    for (k = 0; k < g_captured_frames; ++k) {
        if (g_model_int16[k] != g_captured[2u * k]) {
            differs = true;
            break;
        }
    }
    if (!differs) {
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
    twx_harness_require(boundary < g_model_frames,
        "the first chunk boundary is outside the model window");
    /* Drop the model sample at the first chunk boundary and shift the tail
     * left. The stream is one frame shorter and its tail is misaligned, so the
     * lane's length-and-value comparison must reject it. */
    for (k = 0; k < g_model_frames - 1u; ++k) {
        const size_t source = k < boundary ? k : k + 1u;

        g_wrong[k] = g_model_int16[source];
    }
    if (mono_matches_captured(g_wrong, g_model_frames - 1u)) {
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
    twx_harness_require(boundary < g_model_frames,
        "the first chunk boundary is outside the model window");
    /* Repeat the model sample at the first chunk boundary and shift the tail
     * right. The stream is one frame longer and misaligned, so the lane must
     * reject it. */
    for (k = 0; k <= boundary; ++k)
        g_wrong[k] = g_model_int16[k];
    for (k = boundary + 1u; k <= g_model_frames; ++k)
        g_wrong[k] = g_model_int16[k - 1u];
    if (mono_matches_captured(g_wrong, g_model_frames + 1u)) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a duplicated chunk-boundary sample was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_FRAME_DUPLICATED_SAMPLE_PASS\n");
    return 0;
}

static int run_control_state_reset(const char *path)
{
    twx_audio_capture cap;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    /* Recompute the model with the DC blocker cleared at every call boundary.
     * A model that loses the carried filter state must differ from the
     * captured stream. */
    build_model(true, 32767.0f);
    if (mono_matches_captured(g_model_int16, g_model_frames)) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a per-call blocker reset was accepted\n");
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
