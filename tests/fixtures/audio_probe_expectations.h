#ifndef TWX_AUDIO_PROBE_EXPECTATIONS_H
#define TWX_AUDIO_PROBE_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Independent, model-derived audio expectations for the authored
 * "audio-probe" guest. Every value below is derived from the guest's own
 * written AUDC0/AUDF0/AUDV0 registers and the documented raw-audio model in
 * docs/hardware-timing.md: the 456-master-tick horizontal epoch with phase A
 * at color clocks 0/72 and phase B at 32/144, the compare-first modulo-32
 * AUDF divider, the split-phase AUDC/AUDF latch with immediate AUDV, the
 * 528000/39375000 rational resampler, the 0.995 DC blocker and the 0.5 gain.
 * No PCM values are stored and no emulator or capture output contributed to
 * this header. A later disagreement is resolved from the authored bytes and
 * the documented model, never from captured audio.
 *
 * The guest prepends LDA #$04; STA AUDC0, LDA #$1F; STA AUDF0 and
 * LDA #$0F; STA AUDV0 to the unchanged frame-probe playfield setup. Each
 * write is five CPU cycles (two for LDA immediate, three for STA zero page),
 * so the three writes complete at clocks 36, 51 and 66 after the seven-cycle
 * reset sequence ends at clock 21. All land before the first processed A at
 * clock 72. The line-0 A at clock 0 is skipped by the increment-before-
 * dispatch tick, so the first processed A is the one at clock 72; that is a
 * startup convention, not a recurrence difference.
 *
 * Derivation of the first high from the documented schedule. At AUDF 31 the
 * compare-first divider matches after 32 A events. The two A events per line
 * are 72 color clocks apart within a line and 156 apart across the line
 * boundary, so 32 A events span 16 lines, or 16 * 228 = 3,648 color clocks.
 * The average enabled-B spacing is therefore 114 audio clocks per event. At
 * AUDF 31 the match always falls on the same A slot, so the enabled-B spacing
 * is uniform at 3,648 color clocks rather than the alternating 112/116 of
 * smaller frequencies. The first match is the A at color clock 3,648 and its
 * enabled B is at 3,648 + 32 = 3,680. Mode 4's poly4 feedback drives the
 * output high on the fourth enabled B, which is the fourth shift, at
 * 3,680 + 3 * 3,648 = 14,624. With sample-before-tick ordering the level
 * produced by that B is first visible in sample 14,624. Each later enabled B
 * alternates the level, so the output stays high for one half period and the
 * first falling edge is at 14,624 + 3,648 = 18,272. */

/* Authored register values (masked to four bits for AUDC/AUDV, five for AUDF). */
#define TWX_AUDIO_PROBE_AUDC0 4u
#define TWX_AUDIO_PROBE_AUDF0 31u
#define TWX_AUDIO_PROBE_AUDV0 15u

/* TIA zero-page register addresses used by the authored store bytes. */
#define TWX_AUDIO_PROBE_AUDC0_ADDRESS 0x15u
#define TWX_AUDIO_PROBE_AUDF0_ADDRESS 0x17u
#define TWX_AUDIO_PROBE_AUDV0_ADDRESS 0x19u

/* The documented 456-tick schedule: AUDF 31 matches after 32 A events, whose
 * average enabled-B spacing is 114 audio clocks, and the output's first high
 * is the fourth enabled B under a uniform 3,648-clock half period. */
#define TWX_AUDIO_PROBE_DIVIDER_PLUS_ONE 32u /* AUDF 31, so f + 1 = 32 */
#define TWX_AUDIO_PROBE_AVERAGE_AUDIO_CLOCK 114u
#define TWX_AUDIO_PROBE_HALF_PERIOD 3648u /* 32 * 114, also 16 lines */
#define TWX_AUDIO_PROBE_FULL_PERIOD 7296u /* 2 * 3648 */
#define TWX_AUDIO_PROBE_FIRST_HIGH 14624u /* 3680 + 3 * 3648 */
#define TWX_AUDIO_PROBE_FIRST_FALLING_EDGE 18272u /* 14624 + 3648 */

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

/* Cross-checks are valid C17 integer constant expressions. 3,680 is the first
 * enabled B: 16 lines (16 * 228) plus the B at horizontal clock 32. */
_Static_assert(TWX_AUDIO_PROBE_FIRST_HIGH + TWX_AUDIO_PROBE_HALF_PERIOD ==
                   TWX_AUDIO_PROBE_FIRST_FALLING_EDGE,
               "the first falling edge follows one half period after the first high");
_Static_assert(2u * TWX_AUDIO_PROBE_HALF_PERIOD ==
                   TWX_AUDIO_PROBE_FULL_PERIOD,
               "the full mode-4 period is twice the half period");
_Static_assert(TWX_AUDIO_PROBE_DIVIDER_PLUS_ONE *
                       TWX_AUDIO_PROBE_AVERAGE_AUDIO_CLOCK ==
                   TWX_AUDIO_PROBE_HALF_PERIOD,
               "AUDF 31 spans 32 A events at the 114-clock average spacing");
_Static_assert(TWX_AUDIO_PROBE_FIRST_HIGH ==
                   3680u + 3u * TWX_AUDIO_PROBE_HALF_PERIOD,
               "the first high is the fourth enabled B after 16 lines and B32");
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
