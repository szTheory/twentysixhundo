#ifndef TWX_SC_GUEST_H
#define TWX_SC_GUEST_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Original SuperChip diagnostics. No bytes are imported from software images. */
static size_t sc_build_guest(uint8_t *out, size_t capacity)
{
    static const uint8_t prefix[] = {
        0xa9,0x35, 0x8d,0x00,0xf0, 0xad,0x80,0xf0, 0x85,0x80,
        0xa9,0xc7, 0x8d,0x80,0xf0, 0xad,0x80,0xf0, 0x85,0x81,
        0xad,0x00,0xf0, 0x85,0x82, 0xad,0x80,0xf0, 0x85,0x83
    };
    uint8_t program[128];
    size_t bank, pos = sizeof(prefix), banks;
    unsigned hotspot;
    if (capacity == 8192u) {
        banks = 2;
        hotspot = 0xf8;
    } else if (capacity == 16384u) {
        banks = 4;
        hotspot = 0xf6;
    } else if (capacity == 32768u) {
        banks = 8;
        hotspot = 0xf4;
    } else {
        return 0;
    }
    if (!out) return 0;
    memcpy(program, prefix, sizeof(prefix));
    for (bank = 0; bank < banks; ++bank) {
        const uint8_t visit[] = {0x2c, (uint8_t)(hotspot + bank), 0xff,
                                 0xad, 0x00, 0xf3, 0x85, (uint8_t)(0x84 + bank)};
        memcpy(program + pos, visit, sizeof(visit));
        pos += sizeof(visit);
    }
    program[pos++] = 0xa9;
    program[pos++] = 0x5a;
    program[pos++] = 0x85;
    program[pos++] = 0x90;
    program[pos++] = 0x4c;
    program[pos++] = (uint8_t)(0x22 + 8 * banks);
    program[pos++] = 0xf1;
    memset(out, 0xea, capacity);
    for (bank = 0; bank < banks; ++bank) {
        size_t base = bank * 4096u;
        memset(out + base, (int)(0x40u + bank), 256u);
        memcpy(out + base + 0x100u, program, pos);
        out[base + 0x300u] = (uint8_t)(0xa0u + bank);
        out[base + 0xffcu] = 0x00u;
        out[base + 0xffdu] = 0xf1u;
    }
    return capacity;
}
#endif
