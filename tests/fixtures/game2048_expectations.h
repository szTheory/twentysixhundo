#ifndef TWX_GAME2048_EXPECTATIONS_H
#define TWX_GAME2048_EXPECTATIONS_H

#include <stdint.h>

/*
 * Source-derived prefix for the admitted listing, not an emulator transcript.
 * The exact generated listing binds Initialize=$F914, StartFrame=$F99C, and
 * Tiles=$F800. Beginning from the reset vector, seven reset cycles are followed
 * by 1,169 Initialize cycles, five CTRLPF cycles, 69 pointer-fill cycles, 264
 * sentinel-fill cycles, 12 title-setup cycles, 284 cycles for the 19 title
 * table iterations, and the three-cycle JMP to StartFrame. The indexed title
 * loads and all backward loop branches stay within page $F9, so no page-cross
 * penalty applies. Thus 1,813 CPU cycles consume exactly 5,439 NTSC color clocks.
 *
 * CellTable=$80 maps to RIOT RAM offset 0. The initial clear zeros $80-$FF;
 * the sentinel pass fills CellTable[0..28], and the descending title loop
 * replaces offsets 5..23 from the literal TitleTiles table at $F956. The odd
 * bytes of TileBmpPtr=$B0 hold >Tiles ($F8); the intervening even bytes remain
 * zero from Initialize's RAM clear. GameState=$A8 is TitleScreen (0), while
 * P0ScoreBCD=$C0..$C5 is still zero because the game-start routine has not run.
 */

enum {
    TWX_GAME2048_IMAGE_SIZE = 2048,
    TWX_GAME2048_TITLE_PREFIX_CPU_CYCLES = 1813,
    TWX_GAME2048_TITLE_PREFIX_CLOCKS = 5439,
    TWX_GAME2048_TITLE_RAM_OFFSET = 0x00,
    TWX_GAME2048_TITLE_GAME_STATE_OFFSET = 0x28,
    TWX_GAME2048_TITLE_POINTERS_OFFSET = 0x30,
    TWX_GAME2048_TITLE_SCORE_OFFSET = 0x40,
    TWX_GAME2048_TITLE_MARKER_OFFSET = 5,
    TWX_GAME2048_TITLE_MARKER_VALUE = 1,
    TWX_GAME2048_TITLE_GAME_STATE_VALUE = 0,
    TWX_GAME2048_TITLE_POINTER_PAGE = 0xf8,
    TWX_GAME2048_TITLE_CELL_COUNT = 29,
    TWX_GAME2048_TITLE_POINTER_BYTE_COUNT = 12,
    TWX_GAME2048_TITLE_SCORE_BYTE_COUNT = 6
};

static const uint8_t TWX_GAME2048_TITLE_RAM[TWX_GAME2048_TITLE_CELL_COUNT] = {
    0x7fu, 0x7fu, 0x7fu, 0x7fu, 0x7fu,
    1u, 14u, 2u, 3u, 0x7fu,
    1u, 15u, 14u, 14u, 0x7fu,
    0u, 0u, 0u, 0u, 0x7fu,
    0u, 0u, 16u, 17u, 0x7fu,
    0x7fu, 0x7fu, 0x7fu, 0x7fu
};

static const uint8_t
    TWX_GAME2048_TITLE_POINTER_RAM[TWX_GAME2048_TITLE_POINTER_BYTE_COUNT] = {
        0u, TWX_GAME2048_TITLE_POINTER_PAGE,
        0u, TWX_GAME2048_TITLE_POINTER_PAGE,
        0u, TWX_GAME2048_TITLE_POINTER_PAGE,
        0u, TWX_GAME2048_TITLE_POINTER_PAGE,
        0u, TWX_GAME2048_TITLE_POINTER_PAGE,
        0u, TWX_GAME2048_TITLE_POINTER_PAGE
    };

static const uint8_t
    TWX_GAME2048_TITLE_SCORE_RAM[TWX_GAME2048_TITLE_SCORE_BYTE_COUNT] = {
        0u, 0u, 0u, 0u, 0u, 0u
    };

#endif
