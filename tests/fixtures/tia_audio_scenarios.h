#ifndef TWX_TIA_AUDIO_SCENARIOS_H
#define TWX_TIA_AUDIO_SCENARIOS_H

#include <stdint.h>

/* Authored zero-start table for the independent TIA audio model: one row per
 * AUDC control 0-15 at AUDF 0, starting from the documented zero state
 * (N = P = 0) and holding AUDC/AUDF/AUDV fixed.
 *
 * Every row is transcribed from the documented sources named in
 * tia_audio_model.h, never generated from the implementation, the model or a
 * captured emulator trace:
 *
 *   - the family column is the Stella Programmer's Guide 12-3-79 AUDC table
 *     (p. 43);
 *   - the first-40 string is the documented zero-start step order from the
 *     Muhtari TIA page ("Zero-start expectations"), sampling P3 after each
 *     complete A/B pair;
 *   - period and ones describe a complete settled minimal output cycle, not
 *     the startup window. AUDF multiplies both by AUDF + 1.
 *
 * Row boundaries are deliberately kept apart: the first-40 string is the
 * startup assertion, and the period/ones pair is measured later over a
 * settled cycle. A row whose first forty outputs are all zero (2, 6, 10 and
 * 14) is still observable because the settle window is much longer than
 * forty steps. */

typedef struct twx_tia_audio_scenario {
    const char *name;      /* documented AUDC family */
    uint8_t control;       /* AUDC 0..15 */
    const char *first_40;  /* documented zero-start P3 outputs, step order */
    uint16_t period;       /* settled minimal cycle length in steps */
    uint16_t ones;         /* high steps in one settled cycle (256 for row 8) */
} twx_tia_audio_scenario;

static const twx_tia_audio_scenario twx_tia_audio_scenarios[] = {
    {
        .name = "audc 0 set to 1",
        .control = 0u,
        .first_40 = "0001111111111111111111111111111111111111",
        .period = 1u,
        .ones = 1u
    },
    {
        .name = "audc 1 4 bit poly",
        .control = 1u,
        .first_40 = "0001001101011110001001101011110001001101",
        .period = 15u,
        .ones = 8u
    },
    {
        .name = "audc 2 div 15 to 4 bit poly",
        .control = 2u,
        .first_40 = "0000000000000000000000000000000000000000",
        .period = 465u,
        .ones = 248u
    },
    {
        .name = "audc 3 5 bit poly to 4 bit poly",
        .control = 3u,
        .first_40 = "0000000000011100110000100111111000000000",
        .period = 465u,
        .ones = 248u
    },
    {
        .name = "audc 4 div 2 pure tone",
        .control = 4u,
        .first_40 = "0001010101010101010101010101010101010101",
        .period = 2u,
        .ones = 1u
    },
    {
        .name = "audc 5 div 2 pure tone",
        .control = 5u,
        .first_40 = "0001010101010101010101010101010101010101",
        .period = 2u,
        .ones = 1u
    },
    {
        .name = "audc 6 div 31 pure tone",
        .control = 6u,
        .first_40 = "0000000000000000000000000000000000000000",
        .period = 31u,
        .ones = 18u
    },
    {
        .name = "audc 7 5 bit poly to div 2",
        .control = 7u,
        .first_40 = "0000000000011101010000100101100111110001",
        .period = 31u,
        .ones = 16u
    },
    {
        .name = "audc 8 9 bit poly white noise",
        .control = 8u,
        .first_40 = "0000000010000100011000010011100101010110",
        .period = 511u,
        .ones = 256u
    },
    {
        .name = "audc 9 5 bit poly",
        .control = 9u,
        .first_40 = "0000000010010110011111000110111010100001",
        .period = 31u,
        .ones = 16u
    },
    {
        .name = "audc 10 div 31 pure tone",
        .control = 10u,
        .first_40 = "0000000000000000000000000000000000000000",
        .period = 31u,
        .ones = 18u
    },
    {
        .name = "audc 11 set last 4 bits to 1",
        .control = 11u,
        .first_40 = "0000000000011111111111111111111111111111",
        .period = 1u,
        .ones = 1u
    },
    {
        .name = "audc 12 div 6 pure tone",
        .control = 12u,
        .first_40 = "0001110001110001110001110001110001110001",
        .period = 6u,
        .ones = 3u
    },
    {
        .name = "audc 13 div 6 pure tone",
        .control = 13u,
        .first_40 = "0001110001110001110001110001110001110001",
        .period = 6u,
        .ones = 3u
    },
    {
        .name = "audc 14 div 93 pure tone",
        .control = 14u,
        .first_40 = "0000000000000000000000000000000000000000",
        .period = 93u,
        .ones = 49u
    },
    {
        .name = "audc 15 5 bit poly div 6",
        .control = 15u,
        .first_40 = "0000000000011111000000111100000111111111",
        .period = 93u,
        .ones = 47u
    }
};

#define TWX_TIA_AUDIO_SCENARIO_COUNT \
    (sizeof(twx_tia_audio_scenarios) / sizeof(twx_tia_audio_scenarios[0]))

_Static_assert(TWX_TIA_AUDIO_SCENARIO_COUNT == 16u,
               "the zero-start table must carry exactly one row per AUDC value");

#endif /* TWX_TIA_AUDIO_SCENARIOS_H */
