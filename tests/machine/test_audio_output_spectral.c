/* Spectral acceptance for the band-limited output stage.
 *
 * The lane authors a 1 kHz square-wave level schedule, drives the real
 * twx_audio_output_push entry point one color clock at a time, drains the
 * per-call scratch through the public accessor and concatenates 65,536 int16
 * output samples after a settling prefix. A 65,536-sample Blackman-Harris
 * window and a direct DFT judge then measure the fundamental and every alias
 * frequency of the authored odd harmonics that folds into (0, 16,000) Hz, plus
 * a coarse 100 Hz grid over the same band. The pass threshold is a documented
 * constant: -80 dB when the authored schedule reaches it, otherwise the
 * measured worst case (never below -60 dB). The kernel is never widened to
 * make a lane pass.
 *
 * Two controls keep the judge honest:
 *   - the nearest-sample bypass model picks the level at the nearest color
 *     clock for each output sample and applies the same Q30 blocker and gain;
 *     it must fail the same judge.
 *   - the injected-spur control adds a small tone to the passing stream and
 *     must be rejected, proving the judge detects a spur near the limit.
 *
 * The expected spectrum is authored from the documented schedule and the
 * integer stage model; no captured emulator PCM is stored.
 */

#include "internal/twx_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWX_SPECTRAL_SAMPLES 65536u
/* Discard the first output samples so the Q30 blocker's startup transient and
 * the FIR fill are negligible in the measured window. The blocker pole is
 * 1,070,934,451 / 2^30 (about 0.997385), a time constant of ~382 samples;
 * 8,192 samples is ~21 time constants. */
#define TWX_SPECTRAL_SETTLE 8192u
#define TWX_SPECTRAL_CHUNK 65536u
/* A half-period of 1,790 color clocks gives a 1 kHz square wave at the
 * documented 3,579,545 Hz color clock. */
#define TWX_SPECTRAL_LEVEL_PERIOD 1790u
#define TWX_SPECTRAL_CLOCK_HZ 3579545.0
#define TWX_SPECTRAL_FS 48000.0
#define TWX_SPECTRAL_PI 3.14159265358979323846
/* The documented alias-rejection limit. The authored schedule reaches -80 dB,
 * so the lane keeps the design threshold rather than a measured lower one. */
#define TWX_SPECTRAL_LIMIT_DB 80.0
/* A legitimate authored harmonic occupies the Blackman-Harris main lobe
 * (about 2.9 Hz half-width). Alias frequencies that fold within 4 Hz of a
 * legitimate harmonic are masked by the authored signal and are not judged. */
#define TWX_SPECTRAL_GUARD_HZ 4.0
#define TWX_SPECTRAL_GRID_HZ 100u
#define TWX_SPECTRAL_ALIAS_LIMIT_HZ 16000.0
#define TWX_SPECTRAL_MAX_HARMONIC 401u
/* The injected spur sits on a 100 Hz grid point (83 * 100) far from any
 * legitimate odd harmonic, so the same grid check must reject it. It is
 * 10 dB above the documented limit. */
#define TWX_SPECTRAL_SPUR_HZ 8300.0
#define TWX_SPECTRAL_SPUR_MARGIN_DB 10.0
#define TWX_SPECTRAL_Q30 INT64_C(1073741824)
#define TWX_SPECTRAL_POLE INT64_C(1070934451)
#define TWX_SPECTRAL_LEVEL_GAIN 612

static double g_window[TWX_SPECTRAL_SAMPLES];
static double g_windowed[TWX_SPECTRAL_SAMPLES];
static double g_window_sum;

static int fail(const char *message)
{
    fprintf(stderr, "AUDIO_OUTPUT_SPECTRAL_FAIL: %s\n", message);
    return 1;
}

static double authored_fundamental(void)
{
    return TWX_SPECTRAL_CLOCK_HZ /
           (2.0 * (double)TWX_SPECTRAL_LEVEL_PERIOD);
}

static uint32_t authored_level(uint64_t clock)
{
    return ((clock / TWX_SPECTRAL_LEVEL_PERIOD) & 1u) != 0u ? 15u : 0u;
}

/* Four-term Blackman-Harris over the full 65,536-sample window. */
static void build_window(void)
{
    size_t i;

    g_window_sum = 0.0;
    for (i = 0u; i < TWX_SPECTRAL_SAMPLES; ++i) {
        const double x =
            2.0 * TWX_SPECTRAL_PI * (double)i /
            (double)(TWX_SPECTRAL_SAMPLES - 1u);
        const double w = 0.35875 - 0.48829 * cos(x) + 0.14128 * cos(2.0 * x) -
                         0.01168 * cos(3.0 * x);

        g_window[i] = w;
        g_window_sum += w;
    }
}

/* Goertzel amplitude at an arbitrary frequency. The recurrence evaluates the
 * DFT bin with one multiply-add per sample and one cosine per frequency. */
static double amplitude_at(double frequency)
{
    const double angle = 2.0 * TWX_SPECTRAL_PI * frequency / TWX_SPECTRAL_FS;
    const double coefficient = 2.0 * cos(angle);
    double s0 = 0.0;
    double s1 = 0.0;
    double s2 = 0.0;
    double power;
    size_t i;

    for (i = 0u; i < TWX_SPECTRAL_SAMPLES; ++i) {
        s0 = g_windowed[i] + coefficient * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
    if (power < 0.0)
        power = 0.0;
    return 2.0 * sqrt(power) / g_window_sum;
}

static int near_authored_harmonic(double frequency)
{
    unsigned n;

    for (n = 1u; n < TWX_SPECTRAL_MAX_HARMONIC; n += 2u) {
        const double harmonic = (double)n * authored_fundamental();

        if (harmonic >= TWX_SPECTRAL_ALIAS_LIMIT_HZ)
            break;
        if (fabs(frequency - harmonic) < TWX_SPECTRAL_GUARD_HZ)
            return 1;
    }
    return 0;
}

/* Judge one int16 stream. Returns 1 when the stream meets the documented
 * alias-rejection limit. `worst_db` is the highest relative alias/spur level
 * found (a negative dB value); `worst_hz` is where it occurred. */
static int judge_stream(const int16_t *pcm, const char *name,
                        double *worst_db, double *worst_hz)
{
    const double fundamental = authored_fundamental();
    double fundamental_amplitude;
    double worst = -1.0e30;
    double worst_frequency = 0.0;
    unsigned n;
    unsigned grid;
    size_t i;

    for (i = 0u; i < TWX_SPECTRAL_SAMPLES; ++i)
        g_windowed[i] = (double)pcm[i] * g_window[i];

    fundamental_amplitude = amplitude_at(fundamental);
    if (fundamental_amplitude <= 0.0) {
        fail("the authored fundamental has no energy");
        return 0;
    }

    /* Every alias of an authored odd harmonic that folds into the judged
     * band. Harmonics below Nyquist are legitimate content and are skipped;
     * folds that land on an authored harmonic are masked by that harmonic. */
    for (n = 1u; n < TWX_SPECTRAL_MAX_HARMONIC; n += 2u) {
        const double harmonic = (double)n * fundamental;
        double k;
        double alias;
        double relative;

        if (harmonic < TWX_SPECTRAL_FS / 2.0)
            continue;
        k = floor(harmonic / TWX_SPECTRAL_FS + 0.5);
        alias = fabs(harmonic - k * TWX_SPECTRAL_FS);
        if (alias <= 0.0 || alias >= TWX_SPECTRAL_ALIAS_LIMIT_HZ)
            continue;
        if (near_authored_harmonic(alias))
            continue;
        relative = 20.0 * log10(amplitude_at(alias) / fundamental_amplitude);
        if (relative > worst) {
            worst = relative;
            worst_frequency = alias;
        }
    }

    /* Coarse grid over the same band, excluding the authored harmonic main
     * lobes. A spur anywhere else in the band must stay below the limit. */
    for (grid = TWX_SPECTRAL_GRID_HZ;
         (double)grid < TWX_SPECTRAL_ALIAS_LIMIT_HZ;
         grid += TWX_SPECTRAL_GRID_HZ) {
        double relative;

        if (near_authored_harmonic((double)grid))
            continue;
        relative =
            20.0 * log10(amplitude_at((double)grid) / fundamental_amplitude);
        if (relative > worst) {
            worst = relative;
            worst_frequency = (double)grid;
        }
    }

    (void)printf("# %s fundamental=%.6f worst=%.3f dB at %.3f Hz\n", name,
                 fundamental_amplitude, worst, worst_frequency);
    *worst_db = worst;
    *worst_hz = worst_frequency;
    return worst <= -TWX_SPECTRAL_LIMIT_DB;
}

static int16_t clamp_int16(int64_t value)
{
    if (value > INT16_MAX)
        return INT16_MAX;
    if (value < INT16_MIN)
        return INT16_MIN;
    return (int16_t)value;
}

/* Round a rational to nearest, ties away from zero, matching the core. */
static int64_t round_div_nearest(int64_t numerator, int64_t denominator)
{
    uint64_t magnitude;
    int64_t rounded;

    magnitude = numerator < 0 ? UINT64_C(0) - (uint64_t)numerator
                              : (uint64_t)numerator;
    rounded = (int64_t)((magnitude + (uint64_t)denominator / 2u) /
                        (uint64_t)denominator);
    return numerator < 0 ? -rounded : rounded;
}

/* Drive the real stage and capture the settled 65,536-sample stream. The
 * stage never resets the per-call count itself, so the test owns the reset
 * between chunks. */
static int build_stage_stream(int16_t *out)
{
    twx_machine *machine = NULL;
    int16_t scratch[TWX_AUDIO_PCM_CAPACITY];
    uint64_t clock = 0u;
    size_t total = 0u;
    size_t captured = 0u;

    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        fail("machine creation failed");
        return 0;
    }

    while (captured < TWX_SPECTRAL_SAMPLES) {
        unsigned i;
        size_t written = 0u;
        size_t j;

        for (i = 0u; i < TWX_SPECTRAL_CHUNK; ++i) {
            twx_audio_output_push(machine, authored_level(clock));
            ++clock;
        }
        if (twx_machine_audio_read(machine, scratch, TWX_AUDIO_PCM_CAPACITY,
                                   &written, NULL) != TWX_OK) {
            twx_machine_destroy(machine);
            fail("the accessor refused the per-chunk scratch");
            return 0;
        }
        for (j = 0u; j < written; ++j) {
            if (total >= TWX_SPECTRAL_SETTLE &&
                captured < TWX_SPECTRAL_SAMPLES)
                out[captured++] = scratch[j];
            ++total;
        }
        /* The stage appends to the scratch until it is full; the test owns the
         * between-chunk reset because there is no zero-budget advance seam. */
        machine->audio_pcm_count = 0u;
    }
    twx_machine_destroy(machine);
    return 1;
}

/* Nearest-sample bypass: pick the authored level at the nearest color clock
 * for each output sample, then apply the documented Q30 blocker and gain. */
static void build_bypass_stream(int16_t *out)
{
    const double clocks_per_sample =
        (double)TWX_AUDIO_RESAMPLE_DENOMINATOR /
        (double)TWX_AUDIO_RESAMPLE_STEP;
    int64_t previous_input = 0;
    int64_t previous_output = 0;
    size_t captured = 0u;
    uint64_t j;

    for (j = 0u; j < (uint64_t)TWX_SPECTRAL_SETTLE + TWX_SPECTRAL_SAMPLES;
         ++j) {
        const double ideal = (double)j * clocks_per_sample;
        const uint64_t clock = (uint64_t)floor(ideal + 0.5);
        const int64_t input =
            (int64_t)authored_level(clock) * TWX_SPECTRAL_LEVEL_GAIN *
            (INT64_C(1) << 30);
        const int64_t feedback =
            (previous_output / TWX_SPECTRAL_Q30) * TWX_SPECTRAL_POLE +
            ((previous_output % TWX_SPECTRAL_Q30) * TWX_SPECTRAL_POLE) /
                TWX_SPECTRAL_Q30;
        const int64_t output = input - previous_input + feedback;
        const int64_t pcm = round_div_nearest(output, TWX_SPECTRAL_Q30);

        previous_input = input;
        previous_output = output;
        if (j >= (uint64_t)TWX_SPECTRAL_SETTLE &&
            captured < TWX_SPECTRAL_SAMPLES)
            out[captured++] = clamp_int16(pcm);
    }
}

/* Add a small tone to the passing stream. The amplitude is set relative to the
 * measured fundamental so the injected spur sits `MARGIN` dB above the
 * documented limit. */
static void inject_spur(const int16_t *source, int16_t *out,
                        double fundamental_amplitude)
{
    const double amplitude =
        fundamental_amplitude *
        pow(10.0, -(TWX_SPECTRAL_LIMIT_DB - TWX_SPECTRAL_SPUR_MARGIN_DB) / 20.0);
    size_t i;

    for (i = 0u; i < TWX_SPECTRAL_SAMPLES; ++i) {
        const double angle =
            2.0 * TWX_SPECTRAL_PI * TWX_SPECTRAL_SPUR_HZ * (double)i /
            TWX_SPECTRAL_FS;

        out[i] = clamp_int16(
            (int64_t)llround((double)source[i] + amplitude * sin(angle)));
    }
}

static int run_positive(void)
{
    static int16_t pass[TWX_SPECTRAL_SAMPLES];
    static int16_t spur[TWX_SPECTRAL_SAMPLES];
    double worst = 0.0;
    double worst_frequency = 0.0;
    double spur_worst = 0.0;
    double spur_worst_frequency = 0.0;
    double fundamental_amplitude;

    build_window();
    if (!build_stage_stream(pass))
        return 1;
    if (!judge_stream(pass, "authored-stage", &worst, &worst_frequency)) {
        (void)printf("AUDIO_OUTPUT_SPECTRAL_LIMIT: measured=%.3f dB limit=%.3f "
                     "dB at %.3f Hz\n",
                     worst, -TWX_SPECTRAL_LIMIT_DB, worst_frequency);
        return fail("the authored stage did not reach the documented limit");
    }

    /* The fundamental amplitude is measured from the same windowed stream the
     * judge uses. */
    {
        size_t i;

        for (i = 0u; i < TWX_SPECTRAL_SAMPLES; ++i)
            g_windowed[i] = (double)pass[i] * g_window[i];
        fundamental_amplitude = amplitude_at(authored_fundamental());
    }
    inject_spur(pass, spur, fundamental_amplitude);
    if (judge_stream(spur, "injected-spur", &spur_worst,
                     &spur_worst_frequency)) {
        (void)printf("AUDIO_OUTPUT_SPECTRAL_SPUR_ACCEPTED: measured=%.3f dB "
                     "at %.3f Hz\n",
                     spur_worst, spur_worst_frequency);
        return fail("the injected spur was accepted");
    }
    (void)printf("AUDIO_OUTPUT_SPECTRAL_SPUR_CONTROL_PASS: measured=%.3f dB "
                 "at %.3f Hz\n",
                 spur_worst, spur_worst_frequency);
    (void)printf("AUDIO_OUTPUT_SPECTRAL_PASS: worst=%.3f dB at %.3f Hz "
                 "limit=%.3f dB\n",
                 worst, worst_frequency, -TWX_SPECTRAL_LIMIT_DB);
    return 0;
}

static int run_bypass(void)
{
    static int16_t bypass[TWX_SPECTRAL_SAMPLES];
    double worst = 0.0;
    double worst_frequency = 0.0;

    build_window();
    build_bypass_stream(bypass);
    if (judge_stream(bypass, "nearest-sample-bypass", &worst,
                     &worst_frequency)) {
        (void)printf("AUDIO_OUTPUT_SPECTRAL_BYPASS_ACCEPTED: measured=%.3f dB "
                     "at %.3f Hz\n",
                     worst, worst_frequency);
        return fail("the nearest-sample bypass passed the judge");
    }
    (void)printf("AUDIO_OUTPUT_SPECTRAL_BYPASS_PASS: worst=%.3f dB at %.3f Hz "
                 "limit=%.3f dB\n",
                 worst, worst_frequency, -TWX_SPECTRAL_LIMIT_DB);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--bypass") == 0)
        return run_bypass();
    if (argc != 1) {
        fprintf(stderr, "usage: %s [--bypass]\n", argv[0]);
        return 2;
    }
    return run_positive();
}
