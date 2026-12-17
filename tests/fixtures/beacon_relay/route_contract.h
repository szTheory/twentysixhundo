#ifndef TWX_BEACON_RELAY_ROUTE_CONTRACT_H
#define TWX_BEACON_RELAY_ROUTE_CONTRACT_H

/* Hand-authored Beacon Relay rules and literal anchors.  This contract is
 * intentionally independent of guest source, ROM bytes, and emulator output.
 * Public crop/timing policy is documented in docs/hardware-timing.md and the
 * Phase 15 UI contract. */

#include <stddef.h>
#include <stdint.h>

enum {
    TWX_BEACON_BOARD_F6_16K = 0,
    TWX_BEACON_BOARD_F4_32K = 1,
    TWX_BEACON_BOARD_COUNT = 2,
    TWX_BEACON_CELLS = 16,
    TWX_BEACON_BANK_SIZE = 4096,
    TWX_BEACON_F6_BANKS = 4,
    TWX_BEACON_F4_BANKS = 8,
    TWX_BEACON_MODE_TITLE = 0,
    TWX_BEACON_MODE_ACTIVE = 1,
    TWX_BEACON_MODE_COMPLETE = 2,
    TWX_BEACON_CELL_MODE = 0,
    TWX_BEACON_CELL_CURSOR = 1,
    TWX_BEACON_CELL_COLLECTED = 2,
    TWX_BEACON_CELL_TARGET = 3,
    TWX_BEACON_CELL_MARKER = 4,
    TWX_BEACON_CELL_CUE = 5,
    TWX_BEACON_CELL_PREV = 6,
    TWX_BEACON_CELL_COUNT = 7,
    TWX_BEACON_CUE_FRAMES = 6,
    TWX_BEACON_BOOT_BUDGET_CC = 200000,
    TWX_BEACON_CHUNK_CC = 4096,
    TWX_BEACON_LINES_PER_FRAME = 262,
    TWX_BEACON_CLOCKS_PER_LINE = 228,
    TWX_BEACON_FRAME_CC = 59736,
    TWX_BEACON_CROP_X = 68,
    TWX_BEACON_CROP_WIDTH = 160,
    TWX_BEACON_CROP_RAW_Y = 38,
    TWX_BEACON_CROP_HEIGHT = 192,
    TWX_BEACON_CROP_CLOCK_FIRST = 68,
    TWX_BEACON_CROP_CLOCK_LAST = 227,
    TWX_BEACON_CROP_ROW_FIRST = 38,
    TWX_BEACON_CROP_ROW_LAST = 229,
    TWX_BEACON_AUDIO_EPOCH_CC = 456,
    TWX_BEACON_AUDIO_WINDOW_ROW = 140,
    TWX_BEACON_AUDIO_WINDOW_CC = 456,
    /* Documented 456-tick horizontal epoch: A at color clocks 0/72 and B at
     * 32/144. The beacon kernel writes AUDC0=4 and AUDF0=0 every frame, so
     * AUDF=0 matches at every A and every following B is enabled; mode 4 then
     * shifts the pulse register at each B. The first AUDC0=4/AUDF0=0 writes
     * complete on line 26 at h=33 (the kernel body runs on line 22 and the
     * Logic call spans to line 25), so the first A latch is that line's h=72
     * A, not the next line's h=0. From all ones the mode-4 output settles to
     * high on the B144->B32 half of each line, so the high interval wraps the
     * line boundary: [144,228) and [0,32). Lines 26-27 are the settling
     * transient; the steady state is exact from line 28. The six-frame cue is
     * zero until the first collection, far later, so no checked sample
     * depends on the transient. */
    TWX_BEACON_AUDIO_HIGH_START = 144,
    TWX_BEACON_AUDIO_HIGH_END = 32,
    TWX_BEACON_AUDIO_FIRST_HIGH_LINE = 28,
    TWX_BEACON_MAX_ROUTE_FRAMES = 80,
    TWX_BEACON_INPUT_LEFT = 1u << 0,
    TWX_BEACON_INPUT_RIGHT = 1u << 1,
    TWX_BEACON_INPUT_FIRE = 1u << 2,
    TWX_BEACON_CODE_BLACK = 0x00,
    TWX_BEACON_CODE_SECONDARY = 0x47,
    TWX_BEACON_CODE_CURSOR = 0x0F,
    TWX_BEACON_CODE_TARGET = 0x2F,
    TWX_BEACON_AUDC0 = 4,
    TWX_BEACON_AUDF0 = 0,
    TWX_BEACON_AUDV0_QUIET = 0,
    TWX_BEACON_AUDV0_CUE = 8,
    TWX_BEACON_STAGE_BAND_Y = 28,
    TWX_BEACON_ACTIVE_READOUT_X = 74,
    TWX_BEACON_ACTIVE_READOUT_Y = 35,
    TWX_BEACON_ACTIVE_READOUT_WIDTH = 11,
    TWX_BEACON_ACTIVE_READOUT_HEIGHT = 5,
    TWX_BEACON_ACTIVE_RESERVED_BAND_Y = 52,
    TWX_BEACON_ACTIVE_RESERVED_BAND_HEIGHT = 8,
    TWX_BEACON_TITLE_Y = 62,
    TWX_BEACON_START_Y = 101,
    TWX_BEACON_CURSOR_Y = 80,
    TWX_BEACON_TARGET_Y = 120,
    TWX_BEACON_COMPLETE_Y = 74,
    TWX_BEACON_TERMINAL_METER_Y = 104,
    TWX_BEACON_RAIL_LEFT = 16,
    TWX_BEACON_RAIL_RIGHT = 96,
    TWX_BEACON_RAIL_CELL_WIDTH = 4,
    TWX_BEACON_METER_PITCH = 8,
    TWX_BEACON_METER_WIDTH = 4,
    TWX_BEACON_ROUTE_FRAME_BOUND = 80
};

typedef struct twx_beacon_board_contract {
    const char *name;
    uint8_t id;
    uint8_t bank_count;
    uint8_t target_count;
    const uint8_t *targets;
    const uint8_t *markers;
} twx_beacon_board_contract;

static const uint8_t twx_beacon_f6_targets[TWX_BEACON_F6_BANKS] = {
    3, 1, 9, 14
};
static const uint8_t twx_beacon_f6_markers[TWX_BEACON_F6_BANKS] = {
    0x60, 0x61, 0x62, 0x63
};
static const uint8_t twx_beacon_f4_targets[TWX_BEACON_F4_BANKS] = {
    2, 1, 6, 4, 11, 8, 13, 7
};
static const uint8_t twx_beacon_f4_markers[TWX_BEACON_F4_BANKS] = {
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47
};

/* Literal 3x5 active HUD glyphs, ordered by "012345678/". Each row's low
 * three bits are the left-to-right pixels. The slash is drawn as one pixel
 * per row by the ball in the guest; this table remains a pure raster source. */
static const uint8_t twx_beacon_active_glyphs[10][5] = {
    {7, 5, 5, 5, 7}, /* 0: 111 / 101 / 101 / 101 / 111 */
    {2, 6, 2, 2, 7}, /* 1: 010 / 110 / 010 / 010 / 111 */
    {7, 1, 7, 4, 7}, /* 2: 111 / 001 / 111 / 100 / 111 */
    {7, 1, 7, 1, 7}, /* 3: 111 / 001 / 111 / 001 / 111 */
    {5, 5, 7, 1, 1}, /* 4: 101 / 101 / 111 / 001 / 001 */
    {7, 4, 7, 1, 7}, /* 5: 111 / 100 / 111 / 001 / 111 */
    {7, 4, 7, 5, 7}, /* 6: 111 / 100 / 111 / 101 / 111 */
    {7, 1, 2, 2, 2}, /* 7: 111 / 001 / 010 / 010 / 010 */
    {7, 5, 7, 5, 7}, /* 8: 111 / 101 / 111 / 101 / 111 */
    {1, 1, 2, 4, 4}, /* /: 001 / 001 / 010 / 100 / 100 */
};

static const twx_beacon_board_contract twx_beacon_boards[
    TWX_BEACON_BOARD_COUNT] = {
        {"f6-16k", TWX_BEACON_BOARD_F6_16K, TWX_BEACON_F6_BANKS,
         TWX_BEACON_F6_BANKS, twx_beacon_f6_targets, twx_beacon_f6_markers},
        {"f4-32k", TWX_BEACON_BOARD_F4_32K, TWX_BEACON_F4_BANKS,
         TWX_BEACON_F4_BANKS, twx_beacon_f4_targets, twx_beacon_f4_markers},
};

/* A route leg is an explicit finite logical-input schedule: every pulse is
 * followed by a neutral frame so the next press is a fresh edge.  The leg
 * checkpoint is the 1-based stage reached by its final pulse. */
typedef struct twx_beacon_route_leg {
    uint8_t direction;
    uint8_t pulses;
    uint8_t checkpoint;
} twx_beacon_route_leg;

static const twx_beacon_route_leg twx_beacon_f6_route[] = {
    {TWX_BEACON_INPUT_RIGHT, 3, 1},
    {TWX_BEACON_INPUT_LEFT, 2, 2},
    {TWX_BEACON_INPUT_RIGHT, 8, 3},
    {TWX_BEACON_INPUT_RIGHT, 5, 4},
};
static const twx_beacon_route_leg twx_beacon_f4_route[] = {
    {TWX_BEACON_INPUT_RIGHT, 2, 1},
    {TWX_BEACON_INPUT_LEFT, 1, 2},
    {TWX_BEACON_INPUT_RIGHT, 5, 3},
    {TWX_BEACON_INPUT_LEFT, 2, 4},
    {TWX_BEACON_INPUT_RIGHT, 7, 5},
    {TWX_BEACON_INPUT_LEFT, 3, 6},
    {TWX_BEACON_INPUT_RIGHT, 5, 7},
    {TWX_BEACON_INPUT_LEFT, 6, 8},
};

typedef struct twx_beacon_audio_anchor {
    uint16_t relative_cc;
    uint8_t channel0;
    uint8_t channel1;
} twx_beacon_audio_anchor;

/* First collection: the cursor reaches F6 cell 3 or F4 cell 2.  Collection
 * advances to stage 2 while retaining that cursor; these are hand-derived
 * literals for the visible result, not values sampled from a guest.  The
 * audio anchors are the derived mode-4 transitions of the documented 456-tick
 * schedule across the 456-sample window that starts at row 140 clock 68: the
 * level is low at relative 0 (h68), rises at 76 (B144), falls at 192 (next
 * B32), rises at 304 (next B144) and falls at 420 (next B32). */
typedef struct twx_beacon_first_collection_anchor {
    uint8_t board_id;
    uint8_t mode;
    uint8_t cursor;
    uint8_t collected;
    uint8_t target;
    uint8_t marker;
    uint8_t cue_frames;
    uint8_t pixel_count;
    struct { uint8_t x, y, color; } pixels[8];
    uint8_t audio_count;
    twx_beacon_audio_anchor audio[5];
} twx_beacon_first_collection_anchor;

#define TWX_BEACON_ROW140_START_CC \
    ((uint64_t)(TWX_BEACON_CROP_ROW_FIRST + TWX_BEACON_AUDIO_WINDOW_ROW) * \
     TWX_BEACON_CLOCKS_PER_LINE + TWX_BEACON_CROP_CLOCK_FIRST)

static const twx_beacon_first_collection_anchor
    twx_beacon_first_collection_anchors[TWX_BEACON_BOARD_COUNT] = {
        {TWX_BEACON_BOARD_F6_16K, TWX_BEACON_MODE_ACTIVE, 3, 1, 1, 0x61, 6,
         8,
         {{16 + 4 * 3, 80, 0x0F}, {96 + 4 * 3, 80, 0x0F},
          {16 + 4 * 1, 120, 0x2F}, {96 + 4 * 1, 120, 0x2F},
          {74, 35, 0x47}, {77, 35, 0x00}, {94, 34, 0x00}, {67, 55, 0x00}},
         5, {{0, 0, 0}, {76, 8, 0}, {192, 0, 0},
             {304, 8, 0}, {420, 0, 0}}},
        {TWX_BEACON_BOARD_F4_32K, TWX_BEACON_MODE_ACTIVE, 2, 1, 1, 0x41, 6,
         8,
         {{16 + 4 * 2, 80, 0x0F}, {96 + 4 * 2, 80, 0x0F},
          {16 + 4 * 1, 120, 0x2F}, {96 + 4 * 1, 120, 0x2F},
          {74, 35, 0x47}, {77, 35, 0x00}, {94, 34, 0x00}, {51, 55, 0x00}},
         5, {{0, 0, 0}, {76, 8, 0}, {192, 0, 0},
             {304, 8, 0}, {420, 0, 0}}},
};

_Static_assert(TWX_BEACON_CELL_COUNT == 7, "the route contract owns seven RAM cells");
_Static_assert(TWX_BEACON_FRAME_CC ==
                   TWX_BEACON_LINES_PER_FRAME * TWX_BEACON_CLOCKS_PER_LINE,
               "NTSC Color frame shape is fixed");
_Static_assert(TWX_BEACON_AUDIO_WINDOW_CC == TWX_BEACON_AUDIO_EPOCH_CC,
               "PCM capture spans one documented 456-tick horizontal epoch");
_Static_assert(TWX_BEACON_AUDIO_HIGH_END <= TWX_BEACON_AUDIO_HIGH_START &&
                   TWX_BEACON_AUDIO_HIGH_START <= TWX_BEACON_CLOCKS_PER_LINE,
               "mode-4 high interval wraps the line boundary");

#endif
