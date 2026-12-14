#ifndef TWX_AUDIO_PROBE_EXPECTATIONS_H
#define TWX_AUDIO_PROBE_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Independent, model-derived audio expectations for the authored
 * "audio-probe" guest. Every value below is derived from the guest's own
 * written AUDC0/AUDF0/AUDV0 registers and the documented raw-audio model in
 * docs/hardware-timing.md: a shared 114-color-clock reference phase, mode 4
 * toggling its output and reloading the divider every 114 * (AUDF + 1)
 * clocks, the 528000/39375000 rational resampler, the 0.995 DC blocker and
 * the 0.5 gain. No PCM values are stored and no emulator or capture output
 * contributed to this header. A later disagreement is resolved from the
 * authored bytes and the documented model, never from captured audio.
 *
 * The guest prepends LDA #$04; STA AUDC0, LDA #$1F; STA AUDF0 and
 * LDA #$0F; STA AUDV0 to the unchanged frame-probe playfield setup. Each
 * write is five CPU cycles (two for LDA immediate, three for STA zero page),
 * so the three writes complete at clocks 36, 51 and 66 after the seven-cycle
 * reset sequence ends at clock 21. All land before the first reference edge at
 * clock 114. At that edge the pending values latch, the divider is zero, so
 * mode 4 toggles the output high and reloads the divider from AUDF 31. With
 * sample-before-tick ordering the first high sample is index 114; the output
 * stays high for 32 reference edges (3,648 clocks) and then toggles low. */

/* Authored register values (masked to four bits for AUDC/AUDV, five for AUDF). */
#define TWX_AUDIO_PROBE_AUDC0 4u
#define TWX_AUDIO_PROBE_AUDF0 31u
#define TWX_AUDIO_PROBE_AUDV0 15u

/* TIA zero-page register addresses used by the authored store bytes. */
#define TWX_AUDIO_PROBE_AUDC0_ADDRESS 0x15u
#define TWX_AUDIO_PROBE_AUDF0_ADDRESS 0x17u
#define TWX_AUDIO_PROBE_AUDV0_ADDRESS 0x19u

/* Raw-audio reference phase and the mode-4 divider rule. */
#define TWX_AUDIO_PROBE_REFERENCE_DIVISOR 114u
#define TWX_AUDIO_PROBE_DIVIDER_PLUS_ONE 32u /* AUDF 31, so f + 1 = 32 */
#define TWX_AUDIO_PROBE_FIRST_EDGE 114u
#define TWX_AUDIO_PROBE_HALF_PERIOD 3648u   /* 32 * 114 */
#define TWX_AUDIO_PROBE_FULL_PERIOD 7296u   /* 2 * 3648 */
#define TWX_AUDIO_PROBE_FIRST_FALLING_EDGE 3762u /* 114 + 3648 */

/* 262-line NTSC frame geometry and the rational resampler. */
#define TWX_AUDIO_PROBE_FRAME_LINES 262u
#define TWX_AUDIO_PROBE_CLOCKS_PER_LINE 228u
#define TWX_AUDIO_PROBE_FRAME_CLOCKS 59736u /* 262 * 228 */
#define TWX_AUDIO_PROBE_RESAMPLER_CLOCK_UNITS 528000u
#define TWX_AUDIO_PROBE_RESAMPLER_SAMPLE_UNITS 39375000u
#define TWX_AUDIO_PROBE_FRAME_SAMPLES 801u
#define TWX_AUDIO_PROBE_FRAME_REMAINDER 1233000u

/* DC blocker and gain as integer ratios: z = x - xprev + (995/1000) * zprev,
 * out = (1/2) * z, matching the presentation's 0.995 pole and 0.5 gain. */
#define TWX_AUDIO_PROBE_BLOCKER_NUMERATOR 995u
#define TWX_AUDIO_PROBE_BLOCKER_DENOMINATOR 1000u
#define TWX_AUDIO_PROBE_GAIN_NUMERATOR 1u
#define TWX_AUDIO_PROBE_GAIN_DENOMINATOR 2u

typedef struct twx_audio_probe_write {
    uint8_t address;  /* TIA zero-page address */
    uint8_t value;    /* masked authored value */
} twx_audio_probe_write;

#if defined(__GNUC__)
#define TWX_AUDIO_PROBE_MAYBE_UNUSED __attribute__((unused))
#else
#define TWX_AUDIO_PROBE_MAYBE_UNUSED
#endif

/* The three authored audio writes, in program order, before the playfield. */
static const twx_audio_probe_write twx_audio_probe_writes[]
    TWX_AUDIO_PROBE_MAYBE_UNUSED = {
    {TWX_AUDIO_PROBE_AUDC0_ADDRESS, TWX_AUDIO_PROBE_AUDC0},
    {TWX_AUDIO_PROBE_AUDF0_ADDRESS, TWX_AUDIO_PROBE_AUDF0},
    {TWX_AUDIO_PROBE_AUDV0_ADDRESS, TWX_AUDIO_PROBE_AUDV0}
};

/* Cross-checks are valid C17 integer constant expressions. */
_Static_assert(TWX_AUDIO_PROBE_DIVIDER_PLUS_ONE *
                       TWX_AUDIO_PROBE_REFERENCE_DIVISOR ==
                   TWX_AUDIO_PROBE_HALF_PERIOD,
               "the mode-4 half period is 32 reference edges of 114 clocks");
_Static_assert(2u * TWX_AUDIO_PROBE_HALF_PERIOD ==
                   TWX_AUDIO_PROBE_FULL_PERIOD,
               "the full mode-4 period is twice the half period");
_Static_assert(TWX_AUDIO_PROBE_FIRST_EDGE + TWX_AUDIO_PROBE_HALF_PERIOD ==
                   TWX_AUDIO_PROBE_FIRST_FALLING_EDGE,
               "the first falling edge follows one half period after the first edge");
_Static_assert(TWX_AUDIO_PROBE_FRAME_LINES * TWX_AUDIO_PROBE_CLOCKS_PER_LINE ==
                   TWX_AUDIO_PROBE_FRAME_CLOCKS,
               "a 262-line NTSC frame is 59,736 color clocks");
_Static_assert(sizeof(twx_audio_probe_writes) /
                       sizeof(twx_audio_probe_writes[0]) == 3u,
               "the guest writes exactly AUDC0, AUDF0 and AUDV0");
_Static_assert(UINT64_C(59736) * UINT64_C(528000) /
                       UINT64_C(39375000) ==
                   TWX_AUDIO_PROBE_FRAME_SAMPLES,
               "a frame is 801 whole output samples at 48 kHz");
_Static_assert(UINT64_C(59736) * UINT64_C(528000) %
                       UINT64_C(39375000) ==
                   TWX_AUDIO_PROBE_FRAME_REMAINDER,
               "the frame leaves 1,233,000 rational units for the next frame");
_Static_assert(TWX_AUDIO_PROBE_BLOCKER_NUMERATOR == 995u &&
                   TWX_AUDIO_PROBE_BLOCKER_DENOMINATOR == 1000u,
               "the DC blocker pole is 0.995");
_Static_assert(TWX_AUDIO_PROBE_GAIN_NUMERATOR == 1u &&
                   TWX_AUDIO_PROBE_GAIN_DENOMINATOR == 2u,
               "the output gain is 0.5");

#endif
