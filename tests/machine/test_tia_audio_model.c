#include "tia_audio_anchors.h"
#include "tia_audio_model.h"
#include "tia_audio_scenarios.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef TWX_TIA_AUDIO_MODEL_SHA256
#define TWX_TIA_AUDIO_MODEL_SHA256 "unavailable"
#endif
#ifndef TWX_TIA_AUDIO_SCENARIOS_SHA256
#define TWX_TIA_AUDIO_SCENARIOS_SHA256 "unavailable"
#endif
#ifndef TWX_TIA_AUDIO_ANCHORS_SHA256
#define TWX_TIA_AUDIO_ANCHORS_SHA256 "unavailable"
#endif

#define TWX_AUDIO_PI 3.14159265358979323846
#define TWX_AUDIO_SETTLE_STEPS 2048u
#define TWX_AUDIO_WINDOW_STEPS 2048u
#define TWX_AUDIO_MAX_PERIOD 1024u
#define TWX_AUDIO_DUTY_PERIODS 16u
#define TWX_AUDIO_FIRST_40 40u
#define TWX_AUDIO_SPECTRAL_RELATIVE 1e-6
#define TWX_AUDIO_ANCHOR_LIMIT 20000u
#define TWX_AUDIO_MAX_DUTY_WINDOW \
    (TWX_AUDIO_MAX_PERIOD * TWX_AUDIO_DUTY_PERIODS)

/* Negative-control mutations. Each one perturbs the model, its schedule or its
 * expectation by exactly one documented property, so a checker that accepts a
 * perturbed run is vacuous. */
enum {
    TWX_CONTROL_NONE = 0,
    TWX_CONTROL_WRONG_MODE,
    TWX_CONTROL_WRONG_DIVIDER,
    TWX_CONTROL_WRONG_DUTY,
    TWX_CONTROL_WRONG_EPOCH,
    TWX_CONTROL_WRONG_PHASE
};

typedef struct twx_audio_anchor_case {
    const char *name;
    uint8_t control;
    uint8_t frequency;
    uint8_t volume;
    unsigned control_clock;
    unsigned frequency_clock;
    unsigned volume_clock;
    unsigned first_high;
} twx_audio_anchor_case;

/* Three authored schedules whose first nonzero level is a documented anchor.
 * The write clocks are the completion clocks used by the machine fixtures. */
static const twx_audio_anchor_case twx_audio_anchor_cases[] = {
    {
        "mode-4 audf0",
        4u, 0u, 15u, 36u, 51u, 66u,
        TWX_TIA_AUDIO_MODE4_AUDF0_FIRST_HIGH
    },
    {
        "audio probe",
        4u, 31u, 15u, 36u, 51u, 66u,
        TWX_TIA_AUDIO_PROBE_FIRST_HIGH
    },
    {
        "continuation",
        4u, 1u, 5u, 69u, 99u, 84u,
        TWX_TIA_AUDIO_CONTINUE_FIRST_HIGH
    }
};

static unsigned control_diagnostics;

static int fail(const char *message)
{
    fprintf(stderr, "TIA_AUDIO_MODEL_FAIL: %s\n", message);
    return 0;
}

static void report(const char *name, const char *what, unsigned expected,
                   unsigned actual)
{
    ++control_diagnostics;
    (void)printf("# ORACLE_MISMATCH: %s %s expected=%u actual=%u\n", name, what,
                 expected, actual);
}

/* Drive one row's registers. The wrong-mode control maps the documented
 * control through a different AUDC row; the wrong-divider control writes
 * AUDF + 1 so the model's compare-first divider sees a different frequency. */
static void write_row_state(twx_audio_model_state *state,
                            const twx_tia_audio_scenario *row, int mutation)
{
    uint8_t control = row->control;
    uint8_t frequency = 0u;

    if (mutation == TWX_CONTROL_WRONG_MODE) {
        control = (uint8_t)((control + 1u) & 0x0fu);
    } else if (mutation == TWX_CONTROL_WRONG_DIVIDER) {
        frequency = 1u;
    }
    twx_audio_model_reset(state);
    twx_audio_model_write(state, TWX_AUDIO_MODEL_AUDC, control);
    twx_audio_model_write(state, TWX_AUDIO_MODEL_AUDF, frequency);
    twx_audio_model_write(state, TWX_AUDIO_MODEL_AUDV, 15u);
}

/* One A/B pair with at most one perturbation. The wrong-duty control inverts
 * one pulse input bit in an otherwise documented phase B; the wrong-phase
 * control runs B before A. */
static uint8_t step_pair(twx_audio_model_state *state, int mutation)
{
    if (mutation == TWX_CONTROL_WRONG_PHASE) {
        twx_audio_model_phase_b(state);
        twx_audio_model_phase_a(state);
        return (uint8_t)(state->pulse & 1u);
    }
    if (mutation == TWX_CONTROL_WRONG_DUTY) {
        uint8_t noise_input;
        uint8_t pulse_input;

        twx_audio_model_phase_a(state);
        if (state->res != 0u) {
            noise_input = twx_audio_model_noise_input(
                state->control, state->noise, state->pulse);
            pulse_input = (uint8_t)(twx_audio_model_pulse_input(
                                        state->control, state->noise,
                                        state->pulse) ^
                                    1u);
            state->noise =
                (uint8_t)((state->noise >> 1u) | (noise_input << 4u));
            if (state->gate != 0u) {
                state->pulse =
                    (uint8_t)((state->pulse >> 1u) | (pulse_input << 3u));
            }
        }
        return (uint8_t)(state->pulse & 1u);
    }
    return twx_audio_model_step_pair(state);
}

/* The smallest p in 1..TWX_AUDIO_MAX_PERIOD for which every sample in the
 * window equals the sample p steps earlier. A candidate that reproduces only
 * the tail is rejected because the whole window must hold. */
static unsigned find_period(const uint8_t *window, size_t length)
{
    unsigned p;

    for (p = 1u; p <= TWX_AUDIO_MAX_PERIOD && (size_t)p <= length; ++p) {
        size_t i;
        int ok = 1;

        for (i = (size_t)p; i < length; ++i) {
            if (window[i] != window[i - (size_t)p]) {
                ok = 0;
                break;
            }
        }
        if (ok != 0) {
            return p;
        }
    }
    return 0u;
}

static int run_table(int mutation)
{
    static uint8_t window[TWX_AUDIO_WINDOW_STEPS];
    unsigned i;
    int failures = 0;

    for (i = 0u; i < (unsigned)TWX_TIA_AUDIO_SCENARIO_COUNT; ++i) {
        const twx_tia_audio_scenario *row = &twx_tia_audio_scenarios[i];
        twx_audio_model_state state;
        char actual[TWX_AUDIO_FIRST_40 + 1u];
        unsigned period;
        unsigned ones = 0u;
        unsigned j;
        int ok = 1;

        write_row_state(&state, row, mutation);
        for (j = 0u; j < TWX_AUDIO_FIRST_40; ++j) {
            actual[j] = (char)('0' + step_pair(&state, mutation));
        }
        actual[TWX_AUDIO_FIRST_40] = '\0';
        if (strlen(row->first_40) != (size_t)TWX_AUDIO_FIRST_40) {
            ++control_diagnostics;
            (void)printf(
                "# ORACLE_MISMATCH: %s authored first-40 length=%u\n",
                row->name, (unsigned)strlen(row->first_40));
            ok = 0;
        } else if (strcmp(actual, row->first_40) != 0) {
            ++control_diagnostics;
            (void)printf(
                "# ORACLE_MISMATCH: %s first-40 expected=%s actual=%s\n",
                row->name, row->first_40, actual);
            ok = 0;
        }

        /* Settle past the startup window, then measure a complete cycle. */
        for (j = 0u; j < TWX_AUDIO_SETTLE_STEPS; ++j) {
            (void)step_pair(&state, mutation);
        }
        for (j = 0u; j < TWX_AUDIO_WINDOW_STEPS; ++j) {
            window[j] = step_pair(&state, mutation);
        }
        period = find_period(window, (size_t)TWX_AUDIO_WINDOW_STEPS);
        if (period == 0u) {
            report(row->name, "settled-period", (unsigned)row->period, 0u);
            ok = 0;
        } else {
            for (j = 0u; j < period; ++j) {
                ones += window[j];
            }
            if (period != (unsigned)row->period) {
                report(row->name, "period", (unsigned)row->period, period);
                ok = 0;
            }
            if (ones != (unsigned)row->ones) {
                report(row->name, "ones", (unsigned)row->ones, ones);
                ok = 0;
            }
        }
        (void)printf("%s %u - %s\n", ok != 0 ? "ok" : "not ok", i + 1u,
                     row->name);
        if (ok == 0) {
            ++failures;
        }
    }
    return failures;
}

static int run_period_duty(int mutation)
{
    static uint8_t window[TWX_AUDIO_MAX_DUTY_WINDOW];
    unsigned i;
    int failures = 0;

    for (i = 0u; i < (unsigned)TWX_TIA_AUDIO_SCENARIO_COUNT; ++i) {
        const twx_tia_audio_scenario *row = &twx_tia_audio_scenarios[i];
        twx_audio_model_state state;
        const size_t length =
            (size_t)row->period * (size_t)TWX_AUDIO_DUTY_PERIODS;
        unsigned saw_nonzero = 0u;
        unsigned ones = 0u;
        unsigned period;
        size_t j;
        int ok = 1;

        write_row_state(&state, row, mutation);
        for (j = 0u; j < (size_t)TWX_AUDIO_SETTLE_STEPS; ++j) {
            if (step_pair(&state, mutation) != 0u) {
                saw_nonzero = 1u;
            }
        }
        if (length > sizeof(window)) {
            report(row->name, "duty-window", (unsigned)sizeof(window),
                   (unsigned)length);
            ++failures;
            continue;
        }
        for (j = 0u; j < length; ++j) {
            window[j] = step_pair(&state, mutation);
        }
        period = find_period(window, length);
        if (period == 0u || period != (unsigned)row->period) {
            report(row->name, "duty-period", (unsigned)row->period, period);
            ok = 0;
        }
        for (j = 0u; j < length; ++j) {
            ones += window[j];
        }
        /* Exact duty: sixteen whole periods must carry exactly sixteen
         * authored one-counts, so the duty is exactly ones/period. */
        if (ones != (unsigned)row->ones * TWX_AUDIO_DUTY_PERIODS) {
            report(row->name, "exact-duty",
                   (unsigned)row->ones * TWX_AUDIO_DUTY_PERIODS, ones);
            ok = 0;
        }
        /* Empty-edge guard: a row whose first forty outputs are all zero is
         * only accepted once a nonzero level is observed in the settle. */
        if ((row->control == 2u || row->control == 6u ||
             row->control == 10u || row->control == 14u) &&
            saw_nonzero == 0u) {
            report(row->name, "nonzero-output", 1u, 0u);
            ok = 0;
        }
        if (ok == 0) {
            ++failures;
        }
    }
    return failures;
}

static double spectral_magnitude(const uint8_t *window, size_t length,
                                 size_t bin)
{
    const double angle =
        2.0 * TWX_AUDIO_PI * (double)bin / (double)length;

    return twx_audio_model_goertzel(window, length, bin, cos(angle),
                                    sin(angle));
}

static int run_spectral(void)
{
    static uint8_t window[TWX_AUDIO_WINDOW_STEPS];
    unsigned i;
    int failures = 0;

    for (i = 0u; i < (unsigned)TWX_TIA_AUDIO_SCENARIO_COUNT; ++i) {
        const twx_tia_audio_scenario *row = &twx_tia_audio_scenarios[i];
        twx_audio_model_state state;
        unsigned k = TWX_AUDIO_WINDOW_STEPS / (unsigned)row->period;
        size_t length;
        double floor_magnitude;
        double floor_power;
        double harmonic_energy = 0.0;
        double time_energy = 0.0;
        unsigned saw_harmonic = 0u;
        unsigned j;
        size_t b;
        int ok = 1;

        if (k == 0u) {
            k = 1u;
        }
        length = (size_t)k * (size_t)row->period;
        if (length > sizeof(window)) {
            report(row->name, "spectral-window", (unsigned)sizeof(window),
                   (unsigned)length);
            ++failures;
            continue;
        }
        write_row_state(&state, row, TWX_CONTROL_NONE);
        for (j = 0u; j < TWX_AUDIO_SETTLE_STEPS; ++j) {
            (void)step_pair(&state, TWX_CONTROL_NONE);
        }
        for (b = 0u; b < length; ++b) {
            window[b] = step_pair(&state, TWX_CONTROL_NONE);
        }

        floor_magnitude = TWX_AUDIO_SPECTRAL_RELATIVE * (double)length;
        floor_power = floor_magnitude * floor_magnitude;

        /* The window is an exact multiple of the period, so the DFT has
         * support only at bins that are multiples of k. Every other bin must
         * sit at the floating-point noise floor. */
        for (b = 1u; b <= length / 2u; ++b) {
            if (b % (size_t)k == 0u) {
                continue;
            }
            if (spectral_magnitude(window, length, b) > floor_power) {
                ++control_diagnostics;
                (void)printf(
                    "# ORACLE_MISMATCH: %s spectral-bin=%u not at the noise "
                    "floor\n",
                    row->name, (unsigned)b);
                ok = 0;
            }
        }

        for (j = 0u; j < (unsigned)row->period; ++j) {
            const double power =
                spectral_magnitude(window, length, (size_t)j * (size_t)k);

            harmonic_energy += power;
            if (power > floor_power) {
                saw_harmonic = 1u;
            }
        }
        for (b = 0u; b < length; ++b) {
            const double x = (double)window[b];

            time_energy += x * x;
        }
        time_energy *= (double)length;
        if (saw_harmonic == 0u) {
            report(row->name, "harmonic-energy", 1u, 0u);
            ok = 0;
        }
        if (time_energy <= 0.0 ||
            fabs(harmonic_energy - time_energy) >
                TWX_AUDIO_SPECTRAL_RELATIVE * time_energy) {
            ++control_diagnostics;
            (void)printf(
                "# ORACLE_MISMATCH: %s parseval harmonic=%f time=%f\n",
                row->name, harmonic_energy, time_energy);
            ok = 0;
        }

        /* The 50% duty period-6 rows have a null second harmonic. */
        if (row->control == 12u || row->control == 13u) {
            if (2u * k < length &&
                spectral_magnitude(window, length, 2u * (size_t)k) >
                    floor_power) {
                ++control_diagnostics;
                (void)printf(
                    "# ORACLE_MISMATCH: %s second-harmonic not null\n",
                    row->name);
                ok = 0;
            }
        }

        /* A period-1 row is a constant level: the DC bin carries the whole
         * time-domain energy and every other bin is empty. */
        if (row->period == 1u) {
            const double dc = spectral_magnitude(window, length, 0u);

            if (fabs(dc - time_energy) >
                TWX_AUDIO_SPECTRAL_RELATIVE * time_energy) {
                ++control_diagnostics;
                (void)printf("# ORACLE_MISMATCH: %s dc-energy=%f time=%f\n",
                             row->name, dc, time_energy);
                ok = 0;
            }
        }

        if (ok == 0) {
            ++failures;
        }
    }
    return failures;
}

/* Replay the schedule the machine uses: apply the write for a color clock,
 * sample the level, then dispatch the audio event at the next color clock. */
static void dispatch(twx_audio_model_state *state, unsigned next, int mutation)
{
    if (mutation == TWX_CONTROL_WRONG_EPOCH) {
        if (next == 0u || next == 73u) {
            twx_audio_model_phase_a(state);
        } else if (next == 32u || next == 145u) {
            twx_audio_model_phase_b(state);
        }
    } else if (mutation == TWX_CONTROL_WRONG_PHASE) {
        if (next == 0u || next == 72u) {
            twx_audio_model_phase_b(state);
        } else if (next == 32u || next == 144u) {
            twx_audio_model_phase_a(state);
        }
    } else {
        twx_audio_model_tick(state, next);
    }
}

static int run_anchors(int mutation)
{
    unsigned i;
    int failures = 0;

    for (i = 0u;
         i < (unsigned)(sizeof(twx_audio_anchor_cases) /
                        sizeof(twx_audio_anchor_cases[0]));
         ++i) {
        const twx_audio_anchor_case *anchor = &twx_audio_anchor_cases[i];
        twx_audio_model_state state;
        unsigned found = TWX_AUDIO_ANCHOR_LIMIT;
        unsigned clock;
        int ok = 1;

        twx_audio_model_reset(&state);
        for (clock = 0u; clock < TWX_AUDIO_ANCHOR_LIMIT; ++clock) {
            if (clock == anchor->control_clock) {
                twx_audio_model_write(&state, TWX_AUDIO_MODEL_AUDC,
                                      anchor->control);
            }
            if (clock == anchor->frequency_clock) {
                twx_audio_model_write(&state, TWX_AUDIO_MODEL_AUDF,
                                      anchor->frequency);
            }
            if (clock == anchor->volume_clock) {
                twx_audio_model_write(&state, TWX_AUDIO_MODEL_AUDV,
                                      anchor->volume);
            }
            if (twx_audio_model_level(&state) != 0u) {
                found = clock;
                break;
            }
            dispatch(&state,
                     (clock + 1u) % TWX_TIA_AUDIO_COLOR_CLOCKS_PER_LINE,
                     mutation);
        }
        if (found != anchor->first_high) {
            report(anchor->name, "first-high", anchor->first_high, found);
            ok = 0;
        } else if (twx_audio_model_level(&state) != anchor->volume) {
            report(anchor->name, "first-high-level", anchor->volume,
                   (unsigned)twx_audio_model_level(&state));
            ok = 0;
        }
        if (ok == 0) {
            ++failures;
        }
    }
    return failures;
}

static int run_controls(void)
{
    static const struct {
        const char *name;
        int mutation;
    } controls[] = {
        {"wrong-mode", TWX_CONTROL_WRONG_MODE},
        {"wrong-divider", TWX_CONTROL_WRONG_DIVIDER},
        {"wrong-duty", TWX_CONTROL_WRONG_DUTY},
        {"wrong-epoch", TWX_CONTROL_WRONG_EPOCH},
        {"wrong-phase", TWX_CONTROL_WRONG_PHASE}
    };
    unsigned i;
    int rejected = 1;

    /* The unmutated model must pass before any mutation is applied. */
    control_diagnostics = 0u;
    if (run_table(TWX_CONTROL_NONE) != 0 ||
        run_anchors(TWX_CONTROL_NONE) != 0 || control_diagnostics != 0u) {
        fprintf(stderr,
                "TIA_AUDIO_MODEL_CONTROLS_FAIL: the unmutated model did not "
                "pass\n");
        return 1;
    }
    for (i = 0u; i < (unsigned)(sizeof(controls) / sizeof(controls[0])); ++i) {
        control_diagnostics = 0u;
        (void)run_table(controls[i].mutation);
        (void)run_anchors(controls[i].mutation);
        if (control_diagnostics == 0u) {
            (void)printf("CONTROL_ACCEPTED: %s\n", controls[i].name);
            rejected = 0;
        }
    }
    if (rejected == 0) {
        return 1;
    }
    (void)printf("TIA_AUDIO_MODEL_CONTROLS_PASS: wrong-mode wrong-divider "
                 "wrong-duty wrong-epoch wrong-phase rejected\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--controls") == 0) {
        return run_controls();
    }
    if (argc != 1) {
        fprintf(stderr, "usage: %s [--controls]\n", argv[0]);
        return 2;
    }

    (void)printf("1..%u\n", (unsigned)TWX_TIA_AUDIO_SCENARIO_COUNT);
    (void)printf("# model-sha256: %s\n", TWX_TIA_AUDIO_MODEL_SHA256);
    (void)printf("# scenarios-sha256: %s\n", TWX_TIA_AUDIO_SCENARIOS_SHA256);
    (void)printf("# anchors-sha256: %s\n", TWX_TIA_AUDIO_ANCHORS_SHA256);

    if (run_table(TWX_CONTROL_NONE) != 0) {
        return fail("the documented zero-start table disagreed");
    }
    if (run_period_duty(TWX_CONTROL_NONE) != 0) {
        return fail("the settled period or exact duty disagreed");
    }
    if (run_spectral() != 0) {
        return fail("the spectral check disagreed");
    }
    if (run_anchors(TWX_CONTROL_NONE) != 0) {
        return fail("a color-clock anchor disagreed");
    }
    (void)printf("TIA_AUDIO_MODEL_PASS: rows=%u anchors=%u\n",
                 (unsigned)TWX_TIA_AUDIO_SCENARIO_COUNT,
                 (unsigned)(sizeof(twx_audio_anchor_cases) /
                            sizeof(twx_audio_anchor_cases[0])));
    return 0;
}
