#ifndef TWX_TIA_AUDIO_ANCHORS_H
#define TWX_TIA_AUDIO_ANCHORS_H

/* Authored color-clock anchors for the independent TIA audio model.
 *
 * Every value below is derived from the documented sources named in
 * tia_audio_model.h, using this schedule convention:
 *
 *   - the documented 456-master-tick epoch maps to color clocks A at 0 and 72
 *     and B at 32 and 144, so the enabled-B spacing alternates 112 and 116
 *     color clocks;
 *   - the machine samples a level before the tick that advances the color
 *     clock and dispatches on the *next* clock, so the A at clock 0 of the
 *     first line is never processed: the first processed A is the one at
 *     clock 72 (a startup convention, not a recurrence difference);
 *   - a bus write that completes at color clock G is first visible in sample
 *     G, so a schedule whose writes complete before clock 72 latches them at
 *     that first A.
 *
 * The mode-4, probe and continuation anchors are the color clock of the first
 * nonzero emitted level for three documented schedules:
 *
 *   - mode 4 at AUDF 0 with AUDC/AUDF/AUDV written before clock 72: every A
 *     matches, so the fourth enabled B at 2*228 + 32 = 488 is the first high;
 *   - the audio probe at AUDC 4 / AUDF 31: a match occurs every 32 A events,
 *     i.e. every 16 lines, and the fourth enabled B under the uniform 3,648
 *     half-period is at 16*228 + 32 + 3*3,648 = 14,624;
 *   - the continuation schedule at AUDC 4 (written at 69), AUDV 5 (at 84) and
 *     AUDF 1 (at 99): the frequency change latches at the A of the next line,
 *     and the fourth enabled B is at 3*228 + 144 = 828.
 *
 * The model driver recomputes every anchor from the model and the schedule. A
 * mismatch is corrected in this header, never by changing the model to fit a
 * machine result. */

#define TWX_TIA_AUDIO_COLOR_CLOCKS_PER_LINE 228u
#define TWX_TIA_AUDIO_EPOCH_A0 0u
#define TWX_TIA_AUDIO_EPOCH_B0 32u
#define TWX_TIA_AUDIO_EPOCH_A1 72u
#define TWX_TIA_AUDIO_EPOCH_B1 144u
#define TWX_TIA_AUDIO_ENABLED_B_SHORT 112u
#define TWX_TIA_AUDIO_ENABLED_B_LONG 116u
#define TWX_TIA_AUDIO_HALF_PERIOD 3648u
#define TWX_TIA_AUDIO_MODE4_AUDF0_FIRST_HIGH 488u
#define TWX_TIA_AUDIO_PROBE_FIRST_HIGH 14624u
#define TWX_TIA_AUDIO_CONTINUE_FIRST_HIGH 828u

_Static_assert(TWX_TIA_AUDIO_EPOCH_B0 - TWX_TIA_AUDIO_EPOCH_A0 == 32u,
               "the first B trails the first A by 32 color clocks");
_Static_assert(TWX_TIA_AUDIO_EPOCH_B1 - TWX_TIA_AUDIO_EPOCH_A1 == 72u,
               "the second B trails the second A by 72 color clocks");
_Static_assert(TWX_TIA_AUDIO_EPOCH_A1 - TWX_TIA_AUDIO_EPOCH_A0 == 72u,
               "the two A events of a line are 72 color clocks apart");
_Static_assert(TWX_TIA_AUDIO_ENABLED_B_SHORT + TWX_TIA_AUDIO_ENABLED_B_LONG ==
                   TWX_TIA_AUDIO_COLOR_CLOCKS_PER_LINE,
               "the enabled-B spacing alternates 112 and 116 clocks");
_Static_assert(2u * TWX_TIA_AUDIO_HALF_PERIOD == 7296u,
               "a full AUDF-31 enabled-B cycle is two 3,648-clock halves");
_Static_assert(TWX_TIA_AUDIO_HALF_PERIOD ==
                   (16u * TWX_TIA_AUDIO_COLOR_CLOCKS_PER_LINE),
               "AUDF 31 matches every 16 lines");
_Static_assert(TWX_TIA_AUDIO_MODE4_AUDF0_FIRST_HIGH ==
                   (2u * TWX_TIA_AUDIO_COLOR_CLOCKS_PER_LINE) +
                       TWX_TIA_AUDIO_EPOCH_B0,
               "the mode-4 first high is the fourth enabled B from the first "
               "processed A");
_Static_assert(TWX_TIA_AUDIO_PROBE_FIRST_HIGH ==
                   (16u * TWX_TIA_AUDIO_COLOR_CLOCKS_PER_LINE) +
                       TWX_TIA_AUDIO_EPOCH_B0 +
                       (3u * TWX_TIA_AUDIO_HALF_PERIOD),
               "the probe first high is the fourth enabled B under a uniform "
               "3,648-clock spacing");
_Static_assert(TWX_TIA_AUDIO_CONTINUE_FIRST_HIGH ==
                   (3u * TWX_TIA_AUDIO_COLOR_CLOCKS_PER_LINE) +
                       TWX_TIA_AUDIO_EPOCH_B1,
               "the continuation first high is the fourth enabled B at AUDF 1");

#endif /* TWX_TIA_AUDIO_ANCHORS_H */
