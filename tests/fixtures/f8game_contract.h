#ifndef TWX_F8GAME_CONTRACT_H
#define TWX_F8GAME_CONTRACT_H

#include <stddef.h>
#include <stdint.h>

/* Constants shared by the f8game guest source, its installed consumer and the
 * hand-derived expectations. Cell offsets equal the RIOT RAM address minus
 * $80. The guest copies the bank signature byte at cartridge address $FFF7 of
 * whichever bank is selected into a cell, so the cell shows which bank ran the
 * routine that wrote it. */

enum {
    TWX_F8GAME_CELL_MODE = 0,
    TWX_F8GAME_CELL_POS = 1,
    TWX_F8GAME_CELL_TARGET = 2,
    TWX_F8GAME_CELL_SCORE = 3,
    TWX_F8GAME_CELL_RNG = 4,
    TWX_F8GAME_CELL_FRAME = 5,
    TWX_F8GAME_CELL_DELAY = 6,
    TWX_F8GAME_CELL_SOUND = 7,
    TWX_F8GAME_CELL_LASTB = 8,
    TWX_F8GAME_CELL_SPEED = 9,
    TWX_F8GAME_CELL_LOGICBANK = 10,
    TWX_F8GAME_CELL_PICKBANK = 11,
    TWX_F8GAME_CELL_DRAWBANK = 12,
    TWX_F8GAME_CELL_COUNT = 13
};

#define TWX_F8GAME_SIG_BANK0 0xB0u
#define TWX_F8GAME_SIG_BANK1 0xB1u
#define TWX_F8GAME_IMAGE_SIZE 8192u
#define TWX_F8GAME_BANK_SIZE 4096u

/* No target pick runs while the title is idle, so PICKBANK is zero in every
 * state before the first score. */
#define TWX_F8GAME_PICKBANK_TITLE_IDLE 0x00u

/* Boot case: a fixed budget of color clocks (about three frames), advanced in
 * chunks no larger than the chunk size. */
#define TWX_F8GAME_BOOT_BUDGET_CC 200000u
#define TWX_F8GAME_CHUNK_CC 4096u

/* Broken-switch control. Each row is a bank-relative image offset of the low
 * operand byte of a hotspot load in the common region, the byte the source
 * assembles there, and the replacement: $F7 reads the signature byte, which
 * is not an F8 hotspot. */
typedef struct twx_f8game_patch_site {
    uint16_t offset;
    uint8_t original;
    uint8_t replacement;
} twx_f8game_patch_site;

#define TWX_F8GAME_PATCH_COUNT 5u
#define TWX_F8GAME_PATCH_REPLACEMENT 0xF7u

static const twx_f8game_patch_site twx_f8game_patch_sites[] = {
    {0x081u, 0xF9u, TWX_F8GAME_PATCH_REPLACEMENT},
    {0x0A1u, 0xF8u, TWX_F8GAME_PATCH_REPLACEMENT},
    {0x0A7u, 0xF9u, TWX_F8GAME_PATCH_REPLACEMENT},
    {0x0C1u, 0xF9u, TWX_F8GAME_PATCH_REPLACEMENT},
    {0x0C7u, 0xF8u, TWX_F8GAME_PATCH_REPLACEMENT},
};

_Static_assert(TWX_F8GAME_CELL_COUNT <= 0x80, "cell offsets stay in RIOT RAM");
_Static_assert(TWX_F8GAME_CELL_DRAWBANK < 0x80, "offsets are below 0x80");
_Static_assert(sizeof(twx_f8game_patch_sites) /
                       sizeof(twx_f8game_patch_sites[0]) ==
                   TWX_F8GAME_PATCH_COUNT,
               "the patch table has five rows");
_Static_assert(2u * TWX_F8GAME_BANK_SIZE == TWX_F8GAME_IMAGE_SIZE,
               "two banks make the image");

#endif
