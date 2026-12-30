#ifndef TWX_BOARD_STATE_GUEST_H
#define TWX_BOARD_STATE_GUEST_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Original project-authored NTSC guests for the changed board-state round-trip
 * lanes. No bytes are imported from software images. Each guest publishes a new
 * frame every time round its loop, and each frame's picture and tone follow
 * state that a save must carry.
 *
 * SuperChip (F8SC, 8 KiB): a frame counter that lives only in cartridge RAM.
 * Each frame reads it from the read port, adds one, writes it back through the
 * write port, writes its complement to the last cell and takes both band colors
 * and the tone frequency from what it reads back.
 *
 * E0 (8 KiB): each frame selects the next bank into all three slices, reading
 * the choice from the bank each slice shows now, then colors one band per slice
 * from the newly selected bank. The sequence therefore depends on the three
 * selectors. */
#define TWX_BOARD_STATE_SC_SIZE 8192u
#define TWX_BOARD_STATE_E0_SIZE 8192u

/* Positions in the current 692-byte snapshot (docs/snapshot-format-v8.md). */
#define TWX_BOARD_STATE_SNAPSHOT_SIZE 692u
#define TWX_BOARD_STATE_SELECTOR_0 371u
#define TWX_BOARD_STATE_RAM_FIRST 562u
#define TWX_BOARD_STATE_RAM_LAST 689u
#define TWX_BOARD_STATE_SELECTOR_1 690u
#define TWX_BOARD_STATE_SELECTOR_2 691u

static inline size_t board_state_build_sc_guest(uint8_t *out, size_t capacity)
{
    /* Placed at $F100 in both banks: $F000-$F0FF is the cartridge RAM. */
    static const uint8_t program[] = {
        0x78, 0xd8, 0xa2, 0xff, 0x9a,               /* SEI; CLD; LDX #$FF; TXS */
        0xa9, 0x00, 0x8d, 0x00, 0xf0,               /* LDA #$00; STA $F000 */
        /* The frame loop starts at $F10A. */
        0xa9, 0x02, 0x85, 0x02, 0x85, 0x00,         /* STA WSYNC; STA VSYNC */
        0x85, 0x02, 0x85, 0x02, 0x85, 0x02,         /* three line starts */
        0xa9, 0x00, 0x85, 0x00,                     /* STA VSYNC */
        0xad, 0x80, 0xf0,                           /* LDA $F080 */
        0x18, 0x69, 0x01,                           /* CLC; ADC #$01 */
        0x8d, 0x00, 0xf0,                           /* STA $F000 */
        0x49, 0xff, 0x8d, 0x7f, 0xf0,               /* EOR #$FF; STA $F07F */
        0xa9, 0x04, 0x85, 0x15,                     /* AUDC0 = 4 */
        0xa9, 0x08, 0x85, 0x19,                     /* AUDV0 = 8 */
        0xad, 0x80, 0xf0, 0x85, 0x17,               /* AUDF0 = counter */
        0x0a, 0x85, 0x09,                           /* ASL; STA COLUBK */
        0xa2, 0x82, 0x85, 0x02, 0xca, 0xd0, 0xfb,   /* 130 lines */
        0xad, 0x80, 0xf0, 0x0a, 0x49, 0x40, 0x85, 0x09, /* second color */
        0xa2, 0x80, 0x85, 0x02, 0xca, 0xd0, 0xfb,   /* 128 lines */
        0x4c, 0x0a, 0xf1                            /* JMP $F10A */
    };
    size_t bank;

    if (!out || capacity < TWX_BOARD_STATE_SC_SIZE)
        return 0u;
    memset(out, 0xea, TWX_BOARD_STATE_SC_SIZE);
    for (bank = 0u; bank < 2u; ++bank) {
        const size_t base = bank * 4096u;
        memcpy(out + base + 0x100u, program, sizeof program);
        out[base + 0xffcu] = 0x00u;
        out[base + 0xffdu] = 0xf1u;
    }
    return TWX_BOARD_STATE_SC_SIZE;
}

static inline size_t board_state_build_e0_guest(uint8_t *out, size_t capacity)
{
    /* Placed at $FC00, the fixed last bank. */
    static const uint8_t program[] = {
        0x78, 0xd8, 0xa2, 0xff, 0x9a,               /* SEI; CLD; LDX #$FF; TXS */
        /* The frame loop starts at $FC05. */
        0xa9, 0x02, 0x85, 0x02, 0x85, 0x00,         /* STA WSYNC; STA VSYNC */
        0x85, 0x02, 0x85, 0x02, 0x85, 0x02,         /* three line starts */
        0xa9, 0x00, 0x85, 0x00,                     /* STA VSYNC */
        0xae, 0x00, 0xf0, 0xbd, 0xe0, 0xff,         /* slice 0: next bank */
        0xae, 0x01, 0xf4, 0xbd, 0xe8, 0xff,         /* slice 1 */
        0xae, 0x02, 0xf8, 0xbd, 0xf0, 0xff,         /* slice 2 */
        0xa9, 0x04, 0x85, 0x15,                     /* AUDC0 = 4 */
        0xa9, 0x08, 0x85, 0x19,                     /* AUDV0 = 8 */
        0xad, 0x00, 0xf0, 0x85, 0x17,               /* AUDF0 from slice 0 */
        0xad, 0x03, 0xf0, 0x85, 0x09,               /* slice 0 color */
        0xa2, 0x56, 0x85, 0x02, 0xca, 0xd0, 0xfb,   /* 86 lines */
        0xad, 0x03, 0xf4, 0x85, 0x09,               /* slice 1 color */
        0xa2, 0x56, 0x85, 0x02, 0xca, 0xd0, 0xfb,   /* 86 lines */
        0xad, 0x03, 0xf8, 0x85, 0x09,               /* slice 2 color */
        0xa2, 0x56, 0x85, 0x02, 0xca, 0xd0, 0xfb,   /* 86 lines */
        0x4c, 0x05, 0xfc                            /* JMP $FC05 */
    };
    size_t bank;

    if (!out || capacity < TWX_BOARD_STATE_E0_SIZE)
        return 0u;
    memset(out, 0xea, TWX_BOARD_STATE_E0_SIZE);
    for (bank = 0u; bank < 7u; ++bank) {
        uint8_t *data = out + bank * 1024u;
        data[0] = (uint8_t)((bank + 1u) % 7u);   /* slice 0 goes here next */
        data[1] = (uint8_t)((bank + 2u) % 7u);   /* slice 1 goes here next */
        data[2] = (uint8_t)((bank + 3u) % 7u);   /* slice 2 goes here next */
        data[3] = (uint8_t)((bank << 5) | 0x0au);
    }
    memcpy(out + 7u * 1024u, program, sizeof program);
    out[0x1ffcu] = 0x00u;
    out[0x1ffdu] = 0xfcu;
    return TWX_BOARD_STATE_E0_SIZE;
}

/* True when `saved` holds board state that differs from `boot` everywhere the
 * guest changes it: the first and last SuperChip cells, or all three E0
 * selectors. */
static inline int board_state_changed(const uint8_t *saved, const uint8_t *boot,
    int e0)
{
    if (e0)
        return saved[TWX_BOARD_STATE_SELECTOR_0] !=
                boot[TWX_BOARD_STATE_SELECTOR_0] &&
            saved[TWX_BOARD_STATE_SELECTOR_1] !=
                boot[TWX_BOARD_STATE_SELECTOR_1] &&
            saved[TWX_BOARD_STATE_SELECTOR_2] !=
                boot[TWX_BOARD_STATE_SELECTOR_2];
    return saved[TWX_BOARD_STATE_RAM_FIRST] !=
            boot[TWX_BOARD_STATE_RAM_FIRST] &&
        saved[TWX_BOARD_STATE_RAM_LAST] != boot[TWX_BOARD_STATE_RAM_LAST];
}
#endif
