#ifndef TWX_SC_GUEST_EXPECTATIONS_H
#define TWX_SC_GUEST_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Original project-authored observations, derived before a guest or core run
 * from docs/cartridge-board-design.md and the MOS MCS6500 Programming Manual
 * (https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf).
 * The port/latch and startup choices are project policy, not silicon proof.
 * No emulator output, descriptor, guest code, or image supplies these values.
 *
 * Every bank has $40+bank beneath $F000-$F0FF, $A0+bank at $F300,
 * and a reset vector to $F100. Starting banks are 1, 3, 7 respectively.
 * Seven reset cycles precede LDA #$35 (2), STA $F000 (4), LDA $F080
 * (4), STA $80 (3), LDA #$C7 (2), STA $F080 (4), LDA $F080 (4),
 * STA $81 (3), LDA $F000 (4), STA $82 (3), LDA $F080 (4), STA $83
 * (3). Thus port cycles are 13,17,26,30,37,44. The high operand $F0
 * immediately precedes the write-port read, setting its pre-access latch.
 * Each BIT hotspot, LDA $F300, STA zero-page costs 4+4+3 cycles; signature
 * store b ends at 58+11*b. LDA #$5A and STA $90 add 5, so the marker
 * completes at 52+11*bank_count (74, 96, 140), before 512 color clocks.
 *
 * Counterexamples, first semantic divergence in RIOT order:
 * no window: $80 = $40+startup bank; write-port reads ROM: $82 = that
 * filler (RAM remains $35); single mirrored port: $81 = $C7. These are
 * separate hypotheses, not alternate expected outputs from the core.
 */

enum { SC_PORT_COUNT = 6, SC_MAX_BANKS = 8, SC_RIOT_BYTES = 17 };
enum { SC_READ = 0, SC_WRITE = 1 };
/* Mismatch codes $80-$90 identify RIOT addresses; the remainder identify
 * trace, timing, or shape errors without colliding with a RIOT address. */
enum { SC_MATCH = 0, SC_MISMATCH_SHAPE = 0x100,
       SC_MISMATCH_PORT = 0x101, SC_MISMATCH_SIGNATURE_CYCLE = 0x102,
       SC_MISMATCH_COMPLETION_CYCLE = 0x103 };

typedef struct sc_port_observation {
    uint16_t address;
    uint16_t cycle;
    uint8_t direction;
    uint8_t value;
} sc_port_observation;

typedef struct sc_observation {
    uint8_t riot[SC_RIOT_BYTES]; /* $80 through $90 */
    sc_port_observation ports[SC_PORT_COUNT];
    uint16_t signature_cycles[SC_MAX_BANKS];
    uint16_t completion_cycle;
    unsigned port_count;
    unsigned signature_count;
} sc_observation;

typedef struct sc_expected {
    unsigned board_id;
    size_t image_size;
    unsigned startup_bank;
    uint16_t hotspot_base;
    unsigned bank_count;
    uint16_t entry;
    uint16_t cut_color_clocks;
    sc_observation observation;
} sc_expected;

#define SC_PORTS \
    {{0xf000u,13u,SC_WRITE,0x35u}, {0xf080u,17u,SC_READ,0x35u}, \
     {0xf080u,26u,SC_WRITE,0xc7u}, {0xf080u,30u,SC_READ,0x35u}, \
     {0xf000u,37u,SC_READ,0xf0u}, {0xf080u,44u,SC_READ,0xf0u}}

static const sc_expected sc_expectations[] = {
    {5u, 8192u, 1u, 0x1ff8u, 2u, 0xf100u, 512u,
     {{0x35u,0x35u,0xf0u,0xf0u,0xa0u,0xa1u,0,0,0,0,0,0,0,0,0,0,0x5au},
      SC_PORTS, {58u,69u,0,0,0,0,0,0}, 74u, 6u, 2u}},
    {6u, 16384u, 3u, 0x1ff6u, 4u, 0xf100u, 512u,
     {{0x35u,0x35u,0xf0u,0xf0u,0xa0u,0xa1u,0xa2u,0xa3u,0,0,0,0,0,0,0,0,0x5au},
      SC_PORTS, {58u,69u,80u,91u,0,0,0,0}, 96u, 6u, 4u}},
    {7u, 32768u, 7u, 0x1ff4u, 8u, 0xf100u, 512u,
     {{0x35u,0x35u,0xf0u,0xf0u,0xa0u,0xa1u,0xa2u,0xa3u,0xa4u,0xa5u,0xa6u,0xa7u,0,0,0,0,0x5au},
      SC_PORTS, {58u,69u,80u,91u,102u,113u,124u,135u}, 140u, 6u, 8u}}
};
#undef SC_PORTS

/* Return the first differing semantic field, or SC_MATCH. RIOT is checked
 * first so a control can identify its first guest-visible divergence. */
static inline unsigned sc_expected_matches(const sc_expected *expected,
                                            const sc_observation *actual)
{
    size_t i;
    if (!expected || !actual || expected->bank_count > SC_MAX_BANKS ||
        actual->port_count != SC_PORT_COUNT ||
        actual->signature_count != expected->bank_count)
        return SC_MISMATCH_SHAPE;
    for (i = 0; i < SC_RIOT_BYTES; ++i)
        if (actual->riot[i] != expected->observation.riot[i])
            return 0x80u + (unsigned)i;
    for (i = 0; i < SC_PORT_COUNT; ++i) {
        const sc_port_observation *a = &actual->ports[i];
        const sc_port_observation *e = &expected->observation.ports[i];
        if (a->address != e->address || a->cycle != e->cycle ||
            a->direction != e->direction || a->value != e->value)
            return SC_MISMATCH_PORT;
    }
    for (i = 0; i < expected->bank_count; ++i)
        if (actual->signature_cycles[i] != expected->observation.signature_cycles[i])
            return SC_MISMATCH_SIGNATURE_CYCLE;
    if (actual->completion_cycle != expected->observation.completion_cycle)
        return SC_MISMATCH_COMPLETION_CYCLE;
    return SC_MATCH;
}

#ifdef SC_EXPECTATIONS_SELF_CHECK
#include <stdio.h>

int main(void)
{
    /* Independent literal test observations, not copies of expected rows. */
    static const sc_observation observations[] = {
        {{0x35,0x35,0xf0,0xf0,0xa0,0xa1,0,0,0,0,0,0,0,0,0,0,0x5a},
         {{0xf000,13,1,0x35},{0xf080,17,0,0x35},{0xf080,26,1,0xc7},
          {0xf080,30,0,0x35},{0xf000,37,0,0xf0},{0xf080,44,0,0xf0}},
         {58,69,0,0,0,0,0,0},74,6,2},
        {{0x35,0x35,0xf0,0xf0,0xa0,0xa1,0xa2,0xa3,0,0,0,0,0,0,0,0,0x5a},
         {{0xf000,13,1,0x35},{0xf080,17,0,0x35},{0xf080,26,1,0xc7},
          {0xf080,30,0,0x35},{0xf000,37,0,0xf0},{0xf080,44,0,0xf0}},
         {58,69,80,91,0,0,0,0},96,6,4},
        {{0x35,0x35,0xf0,0xf0,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0,0,0,0,0x5a},
         {{0xf000,13,1,0x35},{0xf080,17,0,0x35},{0xf080,26,1,0xc7},
          {0xf080,30,0,0x35},{0xf000,37,0,0xf0},{0xf080,44,0,0xf0}},
         {58,69,80,91,102,113,124,135},140,6,8}
    };
    static const unsigned ids[] = {5,6,7}, banks[] = {2,4,8};
    static const size_t sizes[] = {8192,16384,32768};
    static const uint16_t hotspots[] = {0x1ff8,0x1ff6,0x1ff4};
    size_t i;
    if (sizeof(sc_expectations)/sizeof(sc_expectations[0]) != 3 ||
        sizeof(observations)/sizeof(observations[0]) != 3) return 1;
    for (i = 0; i < 3; ++i) {
        const sc_expected *e = &sc_expectations[i];
        sc_observation a = observations[i];
        uint8_t filler = (uint8_t)(0x40u + banks[i] - 1u);
        if (e->board_id != ids[i] || e->image_size != sizes[i] ||
            e->startup_bank != banks[i]-1u || e->hotspot_base != hotspots[i] ||
            e->bank_count != banks[i] || e->entry != 0xf100u ||
            e->cut_color_clocks != 512u ||
            sc_expected_matches(e, &a) != SC_MATCH) return 1;
        a.riot[0] = filler;
        if (sc_expected_matches(e, &a) != 0x80u) return 1;
        a = observations[i]; a.riot[2] = filler;
        if (sc_expected_matches(e, &a) != 0x82u) return 1;
        a = observations[i]; a.riot[1] = 0xc7u;
        if (sc_expected_matches(e, &a) != 0x81u) return 1;
    }
    puts("SC_MODEL_PASS boards=3 positive=3 controls=9");
    return 0;
}
#endif
#endif
