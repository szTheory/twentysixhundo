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

#endif
