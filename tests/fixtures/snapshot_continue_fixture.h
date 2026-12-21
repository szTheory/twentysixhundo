#ifndef TWX_SNAPSHOT_CONTINUE_FIXTURE_H
#define TWX_SNAPSHOT_CONTINUE_FIXTURE_H

#include <twentysixhundo/twentysixhundo.h>

#include <stddef.h>
#include <stdint.h>

/* Original project-authored, source-built continuation guest. Each bank gets
 * the same program and reset vector. Banked boards replace the opening LDA's
 * operand with their first hotspot so execution selects bank 0 before the
 * second, distinct-address signature read. */
static const uint8_t twx_snapshot_continue_program[] = {
    0xadu, 0x00u, 0xf1u,             /* F000: LDA $F100 (4-cycle prelude) */
    0xadu, 0x00u, 0xf1u,             /* LDA $F100 */
    0x85u, 0x80u,                    /* STA $80: signature by CC 54 */
    0xa9u, 0x04u, 0x85u, 0x15u,      /* AUDC0=4, write by CC 69 */
    0xa9u, 0x05u, 0x85u, 0x19u,      /* AUDV0=5, write by CC 84 */
    0xa9u, 0x01u, 0x85u, 0x17u,      /* AUDF0=1, write by CC 99 */
    0xadu, 0x80u, 0x02u, 0x85u, 0x81u, /* SWCHA then store by CC 120 */
    0x29u, 0x80u, 0x85u, 0x09u,      /* AND #$80; COLUBK by CC 135 */
    0xa9u, 0x03u, 0x8du, 0x96u, 0x02u, /* TIM64T=3 by CC 153 */
    0xa9u, 0x02u, 0x85u, 0x00u,      /* assert VSYNC by CC 168 */
    0xadu, 0x84u, 0x02u, 0x85u, 0x82u, /* INTIM; store by CC 189 */
    0xa2u, 0x33u,                    /* LDX #51 by CC 195 */
    0xcau,                          /* loop: DEX */
    0xd0u, 0xfdu,                    /* BNE loop; 50 taken, one final */
    0xa9u, 0x00u, 0x85u, 0x00u,      /* clear VSYNC by CC 972 */
    0xadu, 0x00u, 0xf1u, 0x85u, 0x83u, /* signature then STA by CC 993 */
    0xadu, 0x80u, 0x02u, 0x85u, 0x84u, /* SWCHA then store by CC 1014 */
    0xadu, 0x85u, 0x02u, 0x85u, 0x85u, /* INSTAT then store by CC 1035 */
    0x02u                           /* refused opcode fetch at CC 1038 */
};

typedef struct twx_snapshot_continue_board_row {
    twx_cartridge_id id;
    size_t image_size;
    size_t bank_size;
    uint8_t unbanked_signature;
    uint8_t first_hotspot_low;
} twx_snapshot_continue_board_row;

/* Explicit board/extent rows: never infer the board from image length. */
static const twx_snapshot_continue_board_row
    twx_snapshot_continue_boards[] = {
        {TWX_CART_UNBANKED_4K, 4096u, 4096u, 0xa4u, 0u},
        {TWX_CART_UNBANKED_2K, 2048u, 2048u, 0xa2u, 0u},
        {TWX_CART_BANKED_F8_8K, 8192u, 4096u, 0xa0u, 0xf8u},
        {TWX_CART_BANKED_F6_16K, 16384u, 4096u, 0xa0u, 0xf6u},
        {TWX_CART_BANKED_F4_32K, 32768u, 4096u, 0xa0u, 0xf4u}};

/* Writes an exact synthetic image into caller storage, returning its extent.
 * Unsupported boards and insufficient storage are refused before writing. */
static inline size_t twx_make_snapshot_continue_fixture(
    twx_cartridge_id board, uint8_t *image, size_t capacity)
{
    const twx_snapshot_continue_board_row *row = NULL;
    size_t index;
    size_t bank;

    if (image == NULL) {
        return 0u;
    }
    for (index = 0u;
         index < sizeof(twx_snapshot_continue_boards) /
                     sizeof(twx_snapshot_continue_boards[0]);
         index++) {
        if (twx_snapshot_continue_boards[index].id == board) {
            row = &twx_snapshot_continue_boards[index];
            break;
        }
    }
    if (row == NULL || capacity < row->image_size) {
        return 0u;
    }

    for (index = 0u; index < row->image_size; index++) {
        image[index] = 0xeau;
    }
    for (bank = 0u; bank < row->image_size; bank += row->bank_size) {
        size_t program_index;
        for (program_index = 0u;
             program_index < sizeof(twx_snapshot_continue_program);
             program_index++) {
            image[bank + program_index] =
                twx_snapshot_continue_program[program_index];
        }
        if (row->first_hotspot_low != 0u) {
            image[bank + 1u] = row->first_hotspot_low;
            image[bank + 2u] = 0x1fu;
            image[bank + 0x100u] =
                (uint8_t)(0xa0u + (uint8_t)(bank / row->bank_size));
        } else {
            image[bank + 0x100u] = row->unbanked_signature;
        }
        image[bank + row->bank_size - 4u] = 0x00u;
        image[bank + row->bank_size - 3u] = 0xf0u;
    }
    return row->image_size;
}

/* Phase 53 REDRV-04: a second project-authored guest whose next cycle after
 * the derived cut is an unmodeled read. The zero-page operand fetch of LDA $0E
 * drives 0x0E onto the shared bus latch; the following cycle reads $000E,
 * which the TIA leaves undriven (low nibble $E) and which therefore returns
 * the latch. STA $80 consumes that value into RIOT RAM offset 0. The cut clock
 * (CC 42) is derived from the instruction schedule, never captured from a run:
 * reset 7 CPU cycles = 21 color clocks, LDA #$5A 2 = 6, STA $2E 3 = 9, and
 * LDA $0E 3 with the cut after its operand-fetch cycle = 6, for 21+6+9+6 = 42.
 * The deterministic tail after the store keeps the image well-formed; it is
 * not reached by the open-bus route's continuation window. Callers reach this
 * program only through twx_make_snapshot_continue_open_bus_fixture. */
static const uint8_t twx_snapshot_continue_open_bus_program[] = {
    0xa9u, 0x5au,                    /* LDA #$5A: 2 cycles */
    0x85u, 0x2eu,                    /* STA $2E: TIA write drives 0x5A */
    0xa5u, 0x0eu,                    /* LDA $0E: operand fetch drives 0x0E, then unmodeled read */
    0x85u, 0x80u,                    /* STA $80: consume the read value into RAM[0] */
    0xa9u, 0x04u, 0x85u, 0x15u,      /* AUDC0=4 */
    0xa9u, 0x05u, 0x85u, 0x19u,      /* AUDV0=5 */
    0xa9u, 0x01u, 0x85u, 0x17u,      /* AUDF0=1 */
    0xa2u, 0x20u,                    /* LDX #32 */
    0xcau,                           /* loop: DEX */
    0xd0u, 0xfdu,                    /* BNE loop */
    0x02u                            /* refused opcode */
};

/* Writes the open-bus image into every bank and the reset vector at the top of
 * each bank. No hotspot is patched: this guest never reads a cartridge
 * address, so bank selection never depends on its opening operand. */
static inline size_t twx_make_snapshot_continue_open_bus_fixture(
    twx_cartridge_id board, uint8_t *image, size_t capacity)
{
    const twx_snapshot_continue_board_row *row = NULL;
    size_t index;
    size_t bank;

    if (image == NULL) {
        return 0u;
    }
    for (index = 0u;
         index < sizeof(twx_snapshot_continue_boards) /
                     sizeof(twx_snapshot_continue_boards[0]);
         index++) {
        if (twx_snapshot_continue_boards[index].id == board) {
            row = &twx_snapshot_continue_boards[index];
            break;
        }
    }
    if (row == NULL || capacity < row->image_size) {
        return 0u;
    }

    for (index = 0u; index < row->image_size; index++) {
        image[index] = 0xeau;
    }
    for (bank = 0u; bank < row->image_size; bank += row->bank_size) {
        size_t program_index;
        for (program_index = 0u;
             program_index < sizeof(twx_snapshot_continue_open_bus_program);
             program_index++) {
            image[bank + program_index] =
                twx_snapshot_continue_open_bus_program[program_index];
        }
        image[bank + row->bank_size - 4u] = 0x00u;
        image[bank + row->bank_size - 3u] = 0xf0u;
    }
    return row->image_size;
}

#endif
