#ifndef TWX_E0_GUEST_EXPECTATIONS_H
#define TWX_E0_GUEST_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Project policy in docs/cartridge-board-design.md; instruction durations are
 * from the MOS MCS6500 Programming Manual (see PROVENANCE.md). This model is
 * authored without a guest image, core output, or board descriptor. Startup
 * and the switching-read value are policy, not electrical measurements.
 * Reset vector cycles 6/7 precede twelve (absolute LDA, zero-page STA)
 * pairs, one absolute STA, and an immediate LDA/zero-page STA. Hence
 * 7 + 12*7 + 4 + 5 = 100 CPU cycles, or 300 color clocks.
 */
enum { E0_FETCHES = 27, E0_OPERANDS = 40, E0_DATA = 26,
       E0_VECTORS = 2, E0_RIOT_BYTES = 17 };
enum { E0_READ = 0, E0_WRITE = 1 };
enum { E0_MATCH = 0, E0_MISMATCH_SHAPE = 0x100,
       E0_MISMATCH_FETCH, E0_MISMATCH_OPERAND, E0_MISMATCH_DATA,
       E0_MISMATCH_VECTOR, E0_MISMATCH_MARKER, E0_MISMATCH_CLOCKS };

typedef struct e0_event {
    uint16_t address, cycle;
    uint8_t value, direction;
} e0_event;

typedef struct e0_observation {
    uint8_t riot[E0_RIOT_BYTES]; /* $80..$90, including completion marker */
    e0_event fetches[E0_FETCHES], operands[E0_OPERANDS], data[E0_DATA];
    e0_event vectors[E0_VECTORS], marker;
    unsigned fetch_count, operand_count, data_count, vector_count, marker_count;
    unsigned color_clocks;
} e0_observation;

static inline int e0_event_equal(const e0_event *a, const e0_event *b)
{
    return a->address == b->address && a->cycle == b->cycle &&
           a->value == b->value && a->direction == b->direction;
}

/* Explicit phase-derived expected events. The data rows carry the selected
 * window values, including the fixed-bank bytes at the two hotspots. */
static inline e0_observation e0_expected_observation(void)
{
    static const uint16_t addresses[12] = {
        0xf000,0xf400,0xf800,0xfc00,0xffe7,0xf000,
        0xf400,0xfff2,0xf800,0xfff8,0xf800,0xfc00
    };
    static const uint8_t values[12] = {
        0xa4,0xa5,0xa6,0xa7,0xd7,0xa7,0xa1,0xd2,0xa2,0xe8,0xa2,0xa7
    };
    e0_observation o = {0};
    unsigned i, f = 0, p = 0, d = 0, cycle = 8;
    uint16_t pc = 0xfc20;
#define E0_EVENT(array, index, addr, tick, byte, dir) \
    do { (array)[(index)++] = (e0_event){(uint16_t)(addr), (uint16_t)(tick), \
                                        (uint8_t)(byte), (uint8_t)(dir)}; } while (0)
    o.vectors[0] = (e0_event){0xfffc,6,0x20,E0_READ};
    o.vectors[1] = (e0_event){0xfffd,7,0xfc,E0_READ};
    for (i = 0; i < 12; ++i) {
        E0_EVENT(o.fetches,f,pc,cycle,0xad,E0_READ);
        E0_EVENT(o.operands,p,pc+1,cycle+1,addresses[i],E0_READ);
        E0_EVENT(o.operands,p,pc+2,cycle+2,addresses[i] >> 8,E0_READ);
        E0_EVENT(o.data,d,addresses[i],cycle+3,values[i],E0_READ);
        E0_EVENT(o.fetches,f,pc+3,cycle+4,0x85,E0_READ);
        E0_EVENT(o.operands,p,pc+4,cycle+5,0x80+i,E0_READ);
        E0_EVENT(o.data,d,0x80+i,cycle+6,values[i],E0_WRITE);
        o.riot[i] = values[i];
        pc += 5; cycle += 7;
        if (i == 5) {
            E0_EVENT(o.fetches,f,pc,cycle,0x8d,E0_READ);
            E0_EVENT(o.operands,p,pc+1,cycle+1,0xe9,E0_READ);
            E0_EVENT(o.operands,p,pc+2,cycle+2,0xff,E0_READ);
            E0_EVENT(o.data,d,0xffe9,cycle+3,0xa7,E0_WRITE);
            pc += 3; cycle += 4;
        }
    }
    E0_EVENT(o.fetches,f,pc,cycle,0xa9,E0_READ);
    E0_EVENT(o.operands,p,pc+1,cycle+1,0x5a,E0_READ);
    E0_EVENT(o.fetches,f,pc+2,cycle+2,0x85,E0_READ);
    E0_EVENT(o.operands,p,pc+3,cycle+3,0x90,E0_READ);
    E0_EVENT(o.data,d,0x90,cycle+4,0x5a,E0_WRITE);
#undef E0_EVENT
    o.riot[16] = 0x5a;
    o.marker = (e0_event){0x90,100,0x5a,E0_WRITE};
    o.fetch_count = f; o.operand_count = p; o.data_count = d;
    o.vector_count = 2; o.marker_count = 1; o.color_clocks = 300;
    return o;
}

/* RIOT first: alternative policies report their first guest-visible result.
 * Counts are checked before indexing. Fetch and operand categories are
 * determined by instruction phase, never by the address being tested. */
static inline unsigned e0_expected_matches(const e0_observation *expected,
                                           const e0_observation *actual)
{
    size_t i;
    if (!expected || !actual || expected->fetch_count != E0_FETCHES ||
        expected->operand_count != E0_OPERANDS || expected->data_count != E0_DATA ||
        expected->vector_count != E0_VECTORS || actual->fetch_count != E0_FETCHES ||
        actual->operand_count != E0_OPERANDS || actual->data_count != E0_DATA ||
        actual->vector_count != E0_VECTORS) return E0_MISMATCH_SHAPE;
    for (i = 0; i < E0_RIOT_BYTES; ++i)
        if (actual->riot[i] != expected->riot[i]) return 0x80u + (unsigned)i;
    if (expected->marker_count != 1 || actual->marker_count != 1 ||
        !e0_event_equal(&expected->marker, &actual->marker)) return E0_MISMATCH_MARKER;
    for (i = 0; i < E0_FETCHES; ++i) {
        uint16_t physical = (uint16_t)(actual->fetches[i].address & 0x1fffu);
        if (physical < 0x1c20u || physical > 0x1c62u ||
            (physical >= 0x1fe0u && physical <= 0x1ff7u) ||
            !e0_event_equal(&expected->fetches[i], &actual->fetches[i]))
            return E0_MISMATCH_FETCH;
    }
    for (i = 0; i < E0_OPERANDS; ++i) {
        uint16_t physical = (uint16_t)(actual->operands[i].address & 0x1fffu);
        if (physical < 0x1c20u || physical > 0x1c62u ||
            !e0_event_equal(&expected->operands[i], &actual->operands[i]))
            return E0_MISMATCH_OPERAND;
    }
    for (i = 0; i < E0_DATA; ++i)
        if (!e0_event_equal(&expected->data[i], &actual->data[i])) return E0_MISMATCH_DATA;
    for (i = 0; i < E0_VECTORS; ++i)
        if (!e0_event_equal(&expected->vectors[i], &actual->vectors[i])) return E0_MISMATCH_VECTOR;
    if (actual->color_clocks != 300 || expected->color_clocks != 300)
        return E0_MISMATCH_CLOCKS;
    return E0_MATCH;
}

#ifdef E0_EXPECTATIONS_SELF_CHECK
#include <stdio.h>
int main(void)
{
    /* Independent literal observation anchors; no guest or emulator output. */
    static const uint16_t pcs[27] = {
        0xfc20,0xfc23,0xfc25,0xfc28,0xfc2a,0xfc2d,0xfc2f,0xfc32,
        0xfc34,0xfc37,0xfc39,0xfc3c,0xfc3e,0xfc41,0xfc44,0xfc46,
        0xfc49,0xfc4b,0xfc4e,0xfc50,0xfc53,0xfc55,0xfc58,0xfc5a,
        0xfc5d,0xfc5f,0xfc61
    };
    static const uint16_t ticks[27] = {
        8,12,15,19,22,26,29,33,36,40,43,47,50,54,58,61,65,68,72,
        75,79,82,86,89,93,96,98
    };
    static const uint8_t riot[17] = {
        0xa4,0xa5,0xa6,0xa7,0xd7,0xa7,0xa1,0xd2,0xa2,0xe8,0xa2,0xa7,
        0,0,0,0,0x5a
    };
    static const e0_observation supplied = {
        {0xa4,0xa5,0xa6,0xa7,0xd7,0xa7,0xa1,0xd2,0xa2,0xe8,0xa2,0xa7,0,0,0,0,0x5a},
        {
        {0xfc20,8,0xad,0},
        {0xfc23,12,0x85,0},
        {0xfc25,15,0xad,0},
        {0xfc28,19,0x85,0},
        {0xfc2a,22,0xad,0},
        {0xfc2d,26,0x85,0},
        {0xfc2f,29,0xad,0},
        {0xfc32,33,0x85,0},
        {0xfc34,36,0xad,0},
        {0xfc37,40,0x85,0},
        {0xfc39,43,0xad,0},
        {0xfc3c,47,0x85,0},
        {0xfc3e,50,0x8d,0},
        {0xfc41,54,0xad,0},
        {0xfc44,58,0x85,0},
        {0xfc46,61,0xad,0},
        {0xfc49,65,0x85,0},
        {0xfc4b,68,0xad,0},
        {0xfc4e,72,0x85,0},
        {0xfc50,75,0xad,0},
        {0xfc53,79,0x85,0},
        {0xfc55,82,0xad,0},
        {0xfc58,86,0x85,0},
        {0xfc5a,89,0xad,0},
        {0xfc5d,93,0x85,0},
        {0xfc5f,96,0xa9,0},
        {0xfc61,98,0x85,0}},
        {
        {0xfc21,9,0x00,0},
        {0xfc22,10,0xf0,0},
        {0xfc24,13,0x80,0},
        {0xfc26,16,0x00,0},
        {0xfc27,17,0xf4,0},
        {0xfc29,20,0x81,0},
        {0xfc2b,23,0x00,0},
        {0xfc2c,24,0xf8,0},
        {0xfc2e,27,0x82,0},
        {0xfc30,30,0x00,0},
        {0xfc31,31,0xfc,0},
        {0xfc33,34,0x83,0},
        {0xfc35,37,0xe7,0},
        {0xfc36,38,0xff,0},
        {0xfc38,41,0x84,0},
        {0xfc3a,44,0x00,0},
        {0xfc3b,45,0xf0,0},
        {0xfc3d,48,0x85,0},
        {0xfc3f,51,0xe9,0},
        {0xfc40,52,0xff,0},
        {0xfc42,55,0x00,0},
        {0xfc43,56,0xf4,0},
        {0xfc45,59,0x86,0},
        {0xfc47,62,0xf2,0},
        {0xfc48,63,0xff,0},
        {0xfc4a,66,0x87,0},
        {0xfc4c,69,0x00,0},
        {0xfc4d,70,0xf8,0},
        {0xfc4f,73,0x88,0},
        {0xfc51,76,0xf8,0},
        {0xfc52,77,0xff,0},
        {0xfc54,80,0x89,0},
        {0xfc56,83,0x00,0},
        {0xfc57,84,0xf8,0},
        {0xfc59,87,0x8a,0},
        {0xfc5b,90,0x00,0},
        {0xfc5c,91,0xfc,0},
        {0xfc5e,94,0x8b,0},
        {0xfc60,97,0x5a,0},
        {0xfc62,99,0x90,0}},
        {
        {0xf000,11,0xa4,0},
        {0x0080,14,0xa4,1},
        {0xf400,18,0xa5,0},
        {0x0081,21,0xa5,1},
        {0xf800,25,0xa6,0},
        {0x0082,28,0xa6,1},
        {0xfc00,32,0xa7,0},
        {0x0083,35,0xa7,1},
        {0xffe7,39,0xd7,0},
        {0x0084,42,0xd7,1},
        {0xf000,46,0xa7,0},
        {0x0085,49,0xa7,1},
        {0xffe9,53,0xa7,1},
        {0xf400,57,0xa1,0},
        {0x0086,60,0xa1,1},
        {0xfff2,64,0xd2,0},
        {0x0087,67,0xd2,1},
        {0xf800,71,0xa2,0},
        {0x0088,74,0xa2,1},
        {0xfff8,78,0xe8,0},
        {0x0089,81,0xe8,1},
        {0xf800,85,0xa2,0},
        {0x008a,88,0xa2,1},
        {0xfc00,92,0xa7,0},
        {0x008b,95,0xa7,1},
        {0x0090,100,0x5a,1}},
        {{0xfffc,6,0x20,0},{0xfffd,7,0xfc,0}},
        {0x90,100,0x5a,1}, 27,40,26,2,1,300
    };
    e0_observation e = e0_expected_observation(), a = supplied, alternate;
    size_t i;
    for (i = 0; i < 27; ++i) {
        a.fetches[i].address = pcs[i]; a.fetches[i].cycle = ticks[i];
    }
    for (i = 0; i < 17; ++i) a.riot[i] = riot[i];
    if (e0_expected_matches(&e,&a) != E0_MATCH) return 1;
    alternate = e; alternate.riot[0] = 0xa7;
    if (e0_expected_matches(&alternate,&a) != 0x80) return 1;
    alternate = e; alternate.riot[10] = 0xa0;
    if (e0_expected_matches(&alternate,&a) != 0x8a) return 1;
    alternate = e; alternate.riot[11] = 0xa0;
    if (e0_expected_matches(&alternate,&a) != 0x8b) return 1;
    a = e; a.fetch_count++;
    if (e0_expected_matches(&e,&a) != E0_MISMATCH_SHAPE) return 1;
    a = e; a.operand_count--;
    if (e0_expected_matches(&e,&a) != E0_MISMATCH_SHAPE) return 1;
    a = e; a.marker_count = 0;
    if (e0_expected_matches(&e,&a) != E0_MISMATCH_MARKER) return 1;
    a = e; a.fetches[0].address = 0xffe0;
    if (e0_expected_matches(&e,&a) != E0_MISMATCH_FETCH) return 1;
    puts("E0_MODEL_PASS positive=1 controls=3 fetches=27 clocks=300");
    return 0;
}
#endif
#endif
