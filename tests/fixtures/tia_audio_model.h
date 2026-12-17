#ifndef TWX_TIA_AUDIO_MODEL_H
#define TWX_TIA_AUDIO_MODEL_H

#include <stddef.h>
#include <stdint.h>

/* Independent, header-only reference model of the Atari 2600 TIA audio
 * generator: the nine-bit noise/pulse shift counter, the five-bit AUDF
 * divider, the AUDC-selected gate and the per-color-clock output level.
 *
 * It is written from the documented sources only:
 *
 *   - Stella Programmer's Guide 12-3-79, sound section pp. 27-28 and the
 *     AUDC table on p. 43 (the sixteen documented waveform families);
 *   - the documented 456-master-tick horizontal epoch and the phase A/B
 *     recurrence in the Muhtari TIA page ("Feedback and phase latency",
 *     "Zero-start expectations"), which cites the Atari TIA-1A logic
 *     diagram (revision E, sheet 4) and the jigo2600 TIA_Sound.md analysis.
 *
 * It includes no project header, knows nothing of src/tia.c or the emulator
 * interface, and consumes no emulator output. The authored sixteen-row table
 * in tia_audio_scenarios.h and the color-clock anchors in
 * tia_audio_anchors.h are transcribed from those sources, not generated from
 * the implementation or from a captured trace.
 *
 * The representation deliberately differs from the implementation's
 * left-shift convention so that a transcription error cannot hide behind a
 * shared shape:
 *
 *   - both registers shift right and the emitted output is at bit 0;
 *   - the noise register is bit-reversed: model bit 0 is the physical N4
 *     stage and model bit 2 is the physical N2 stage, so the documented
 *     N == 8 / N == 24 gate decodes to noise == 2 / noise == 3;
 *   - the pulse register is bit-reversed: model bit 0 is the physical P3
 *     stage (the output), bit 1 is P2, bit 2 is P1 and bit 3 is P0;
 *   - AUDC/AUDF are latched at phase A while AUDV is read live;
 *   - the A/B schedule is an explicit stepper driven by the caller's
 *     horizontal color clock (A at 0/72, B at 32/144).
 *
 * Caller contract: twx_audio_model_write() stages a register write,
 * twx_audio_model_level() observes the current level without mutating, and
 * twx_audio_model_tick() runs the audio event, if any, at the supplied
 * horizontal color clock. The machine samples the level before the tick that
 * advances the color clock, so a caller replaying the machine passes the
 * *next* color clock to twx_audio_model_tick(). */

/* Logical register indices for twx_audio_model_write(). They are model
 * indices, not TIA bus addresses, so the model cannot share the
 * implementation's address decode by accident. */
enum {
    TWX_AUDIO_MODEL_AUDC = 0,
    TWX_AUDIO_MODEL_AUDF = 1,
    TWX_AUDIO_MODEL_AUDV = 2
};

/* Horizontal color clocks of the documented 456-master-tick epoch. One
 * master tick is half a color clock. */
enum {
    TWX_AUDIO_MODEL_PHASE_A0 = 0,
    TWX_AUDIO_MODEL_PHASE_B0 = 32,
    TWX_AUDIO_MODEL_PHASE_A1 = 72,
    TWX_AUDIO_MODEL_PHASE_B1 = 144
};

typedef struct twx_audio_model_state {
    uint8_t noise;   /* bit-reversed poly5: bit 0 is N4, bit 2 is N2 */
    uint8_t pulse;   /* bit-reversed poly4: bit 0 is P3 (output) */
    uint8_t divider; /* 0..31 compare-first AUDF counter */
    uint8_t preres;  /* divider pre-reset latch, trails res by one A */
    uint8_t res;     /* divider reset latch: the following B is enabled */
    uint8_t gate;    /* AUDC-selected pulse gate captured at A */
    uint8_t control; /* A-latched effective AUDC */
    uint8_t frequency; /* A-latched effective AUDF */
    uint8_t pending_control;   /* last AUDC write, latched at the next A */
    uint8_t pending_frequency; /* last AUDF write, latched at the next A */
    uint8_t volume;            /* live AUDV: takes effect immediately */
} twx_audio_model_state;

/* Power-on/reset state is policy: the documented zero start is N = P = 0,
 * divider 0, no latches, AUDC/AUDF/AUDV 0. */
static inline void twx_audio_model_reset(twx_audio_model_state *state)
{
    if (state == NULL) {
        return;
    }
    *state = (twx_audio_model_state){0};
}

/* Masked register writes. AUDC and AUDF are staged and take effect at the
 * next phase A; AUDV is live. */
static inline void twx_audio_model_write(twx_audio_model_state *state,
                                         uint8_t reg, uint8_t value)
{
    if (state == NULL) {
        return;
    }
    switch (reg) {
    case TWX_AUDIO_MODEL_AUDC:
        state->pending_control = (uint8_t)(value & 0x0fu);
        break;
    case TWX_AUDIO_MODEL_AUDF:
        state->pending_frequency = (uint8_t)(value & 0x1fu);
        break;
    case TWX_AUDIO_MODEL_AUDV:
        state->volume = (uint8_t)(value & 0x0fu);
        break;
    default:
        break;
    }
}

/* Documented AUDC-selected pulse gate, captured at phase A from the
 * pre-shift registers. L = AUDC & 3: 1 for L 0/1, the N == 8 / N == 24
 * decode for L 2, and N4 for L 3. Because the noise register is
 * bit-reversed, physical N == 8 is model noise == 2 and N == 24 is
 * model noise == 3. */
static inline uint8_t twx_audio_model_gate(uint8_t control, uint8_t noise)
{
    const unsigned int l = (unsigned int)(control & 3u);

    if (l <= 1u) {
        return 1u;
    }
    if (l == 2u) {
        return (noise == 2u || noise == 3u) ? 1u : 0u;
    }
    return (uint8_t)(noise & 1u);
}

/* Documented noise-register input, computed at an enabled phase B from the
 * pre-shift registers. N4 is model bit 0, N2 is model bit 2 and P3 is model
 * pulse bit 0. */
static inline uint8_t twx_audio_model_noise_input(uint8_t control,
                                                  uint8_t noise,
                                                  uint8_t pulse)
{
    const unsigned int l = (unsigned int)(control & 3u);
    const unsigned int n4 = (unsigned int)(noise & 1u);
    const unsigned int n2 = (unsigned int)((noise >> 2u) & 1u);
    const unsigned int p3 = (unsigned int)(pulse & 1u);
    unsigned int value;

    if (control == 0u) {
        return 1u;
    }
    value = n4 ^ (l != 0u ? n2 : p3);
    if (noise == 0u && (l != 0u || pulse == 0u)) {
        value |= 1u;
    }
    return (uint8_t)(value & 1u);
}

/* Documented pulse-register input, computed at an enabled phase B from the
 * pre-shift registers. H = AUDC >> 2. The H == 3 condition is stated on the
 * physical P & 7; because the model pulse register is bit-reversed, the
 * physical low three bits are the bit-reversal of (pulse >> 1) & 7. */
static inline uint8_t twx_audio_model_pulse_input(uint8_t control,
                                                  uint8_t noise,
                                                  uint8_t pulse)
{
    unsigned int h;

    if (control == 0u) {
        return 1u;
    }
    h = (unsigned int)(control >> 2u);
    if (h == 0u) {
        const unsigned int p2 = (unsigned int)((pulse >> 1u) & 1u);
        const unsigned int p3 = (unsigned int)(pulse & 1u);

        return (uint8_t)((p2 ^ p3) | (pulse == 0u ? 1u : 0u));
    }
    if (h == 1u) {
        return (uint8_t)(((unsigned int)((pulse >> 3u) & 1u) ^ 1u) & 1u);
    }
    if (h == 2u) {
        return (uint8_t)(noise & 1u);
    }
    {
        const unsigned int p_low =
            (((unsigned int)((pulse >> 1u) & 1u)) << 2u) |
            (((unsigned int)((pulse >> 2u) & 1u)) << 1u) |
            ((unsigned int)((pulse >> 3u) & 1u));

        return (uint8_t)((p_low <= 3u || p_low == 5u) ? 1u : 0u);
    }
}

/* Phase A: latch AUDC/AUDF, run the compare-first divider, trail the
 * pre-reset latch and capture the gate from the pre-shift registers. */
static inline void twx_audio_model_phase_a(twx_audio_model_state *state)
{
    int match;

    if (state == NULL) {
        return;
    }
    state->control = state->pending_control;
    state->frequency = state->pending_frequency;
    match = state->divider == state->frequency;
    state->preres = state->res;
    if (match != 0) {
        state->divider = 0u;
        state->res = 1u;
    } else {
        state->divider = (uint8_t)((state->divider + 1u) & 31u);
        state->res = 0u;
    }
    state->gate = twx_audio_model_gate(state->control, state->noise);
}

/* Phase B: when the divider reset latch is set, compute both inputs from the
 * pre-shift registers before either shift, then advance the noise register
 * and the gated pulse register. */
static inline void twx_audio_model_phase_b(twx_audio_model_state *state)
{
    uint8_t noise_input;
    uint8_t pulse_input;

    if (state == NULL || state->res == 0u) {
        return;
    }
    noise_input = twx_audio_model_noise_input(state->control, state->noise,
                                              state->pulse);
    pulse_input = twx_audio_model_pulse_input(state->control, state->noise,
                                              state->pulse);
    state->noise = (uint8_t)((state->noise >> 1u) | (noise_input << 4u));
    if (state->gate != 0u) {
        state->pulse = (uint8_t)((state->pulse >> 1u) | (pulse_input << 3u));
    }
}

/* Run the audio event at a horizontal color clock: phase A at 0/72 and phase
 * B at 32/144. Other clocks are no-ops. */
static inline void twx_audio_model_tick(twx_audio_model_state *state,
                                        unsigned hclock)
{
    if (state == NULL) {
        return;
    }
    if (hclock == (unsigned)TWX_AUDIO_MODEL_PHASE_A0 ||
        hclock == (unsigned)TWX_AUDIO_MODEL_PHASE_A1) {
        twx_audio_model_phase_a(state);
    } else if (hclock == (unsigned)TWX_AUDIO_MODEL_PHASE_B0 ||
               hclock == (unsigned)TWX_AUDIO_MODEL_PHASE_B1) {
        twx_audio_model_phase_b(state);
    }
}

/* One documented A then B pair, for the AUDF 0 zero-start table where every
 * A matches. Returns the post-B output bit. */
static inline uint8_t twx_audio_model_step_pair(twx_audio_model_state *state)
{
    if (state == NULL) {
        return 0u;
    }
    twx_audio_model_phase_a(state);
    twx_audio_model_phase_b(state);
    return (uint8_t)(state->pulse & 1u);
}

/* The emitted level: mode 0 is silent at any volume, volume 0 mutes any
 * mode, otherwise the live volume scaled by the output bit. Pure. */
static inline uint8_t twx_audio_model_level(const twx_audio_model_state *state)
{
    if (state == NULL || state->control == 0u || state->volume == 0u) {
        return 0u;
    }
    return (uint8_t)(state->volume * (state->pulse & 1u));
}

/* Test-only spectral probe: |X_bin|^2 over a caller window, where
 * X_bin = sum(window[n] * exp(+i * 2*pi*bin*n/length)). The caller supplies
 * cos/sin of 2*pi*bin/length so this frozen header needs no <math.h>; double
 * precision is confined to this function and never reaches the core. */
static inline double twx_audio_model_goertzel(const uint8_t *window,
                                              size_t length, size_t bin,
                                              double cos_step, double sin_step)
{
    double real = 0.0;
    double imag = 0.0;
    double c = 1.0;
    double s = 0.0;
    size_t i;

    if (window == NULL || length == 0u || bin >= length) {
        return 0.0;
    }
    for (i = 0u; i < length; ++i) {
        const double x = (double)window[i];
        const double next_c = c * cos_step - s * sin_step;

        real += x * c;
        imag -= x * s;
        s = s * cos_step + c * sin_step;
        c = next_c;
    }
    return real * real + imag * imag;
}

#endif /* TWX_TIA_AUDIO_MODEL_H */
