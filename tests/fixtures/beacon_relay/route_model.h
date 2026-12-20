#ifndef TWX_BEACON_RELAY_ROUTE_MODEL_H
#define TWX_BEACON_RELAY_ROUTE_MODEL_H

#include "route_contract.h"

#include <stddef.h>

typedef struct twx_beacon_state {
    uint8_t board_id;
    uint8_t mode;
    uint8_t cursor;
    uint8_t collected;
    uint8_t target;
    uint8_t marker;
    uint8_t cue_frames;
    uint8_t previous_buttons;
} twx_beacon_state;

typedef struct twx_beacon_input {
    uint8_t buttons;
    uint8_t reset;
} twx_beacon_input;

enum {
    TWX_BEACON_EVENT_NONE = 0,
    TWX_BEACON_EVENT_START = 1,
    TWX_BEACON_EVENT_COLLECT = 2,
    TWX_BEACON_EVENT_COMPLETE = 3,
    TWX_BEACON_EVENT_RESET = 4,
    TWX_BEACON_AUDIO_AUDC = 0,
    TWX_BEACON_AUDIO_AUDF = 1,
    TWX_BEACON_AUDIO_AUDV = 2
};

static inline const twx_beacon_board_contract *
twx_beacon_board(uint8_t board_id)
{
    if (board_id >= TWX_BEACON_BOARD_COUNT) {
        return NULL;
    }
    return &twx_beacon_boards[board_id];
}

static inline int twx_beacon_contract_valid(uint8_t board_id)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    uint16_t seen = 0;
    uint8_t index;
    if (board == NULL || board->bank_count != board->target_count ||
        (board->target_count != TWX_BEACON_F6_BANKS &&
         board->target_count != TWX_BEACON_F4_BANKS)) {
        return 0;
    }
    for (index = 0; index < board->target_count; ++index) {
        const uint8_t target = board->targets[index];
        if (target >= TWX_BEACON_CELLS || (seen & (uint16_t)(1u << target)) != 0) {
            return 0;
        }
        seen |= (uint16_t)(1u << target);
    }
    return 1;
}

static inline int twx_beacon_route_valid(uint8_t board_id)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const twx_beacon_route_leg *legs;
    uint8_t leg_count;
    uint8_t cursor = 0;
    uint8_t index;
    uint16_t frames = 2; /* title idle and the fresh start edge */
    if (!twx_beacon_contract_valid(board_id)) {
        return 0;
    }
    if (board_id == TWX_BEACON_BOARD_F6_16K) {
        legs = twx_beacon_f6_route;
        leg_count = (uint8_t)(sizeof(twx_beacon_f6_route) /
                              sizeof(twx_beacon_f6_route[0]));
    } else {
        legs = twx_beacon_f4_route;
        leg_count = (uint8_t)(sizeof(twx_beacon_f4_route) /
                              sizeof(twx_beacon_f4_route[0]));
    }
    if (leg_count != board->target_count) {
        return 0;
    }
    for (index = 0; index < leg_count; ++index) {
        const twx_beacon_route_leg leg = legs[index];
        const uint8_t target = board->targets[index];
        const uint8_t distance = target > cursor ? (uint8_t)(target - cursor)
                                                  : (uint8_t)(cursor - target);
        if ((leg.direction != TWX_BEACON_INPUT_LEFT &&
             leg.direction != TWX_BEACON_INPUT_RIGHT) ||
            leg.pulses != distance || leg.checkpoint != (uint8_t)(index + 1)) {
            return 0;
        }
        frames = (uint16_t)(frames + 2u * leg.pulses);
        cursor = target;
    }
    return frames < TWX_BEACON_ROUTE_FRAME_BOUND &&
           frames <= TWX_BEACON_MAX_ROUTE_FRAMES;
}

static inline void twx_beacon_boot(twx_beacon_state *state, uint8_t board_id)
{
    if (state == NULL) {
        return;
    }
    state->board_id = board_id;
    state->mode = TWX_BEACON_MODE_TITLE;
    state->cursor = 0;
    state->collected = 0;
    state->target = 0xFF;
    state->marker = 0;
    state->cue_frames = 0;
    state->previous_buttons = 0;
}

static inline uint8_t twx_beacon_step(twx_beacon_state *state,
                                      twx_beacon_input input)
{
    const twx_beacon_board_contract *board;
    const uint8_t prior = state == NULL ? 0 : state->previous_buttons;
    uint8_t event = TWX_BEACON_EVENT_NONE;
    if (state == NULL) {
        return TWX_BEACON_EVENT_NONE;
    }
    board = twx_beacon_board(state->board_id);
    if (input.reset != 0) {
        const uint8_t board_id = state->board_id;
        twx_beacon_boot(state, board_id);
        state->previous_buttons = input.buttons;
        return TWX_BEACON_EVENT_RESET;
    }
    if (state->cue_frames != 0) {
        --state->cue_frames;
    }
    if (board == NULL || !twx_beacon_contract_valid(state->board_id)) {
        state->previous_buttons = input.buttons;
        return TWX_BEACON_EVENT_NONE;
    }
    if (state->mode == TWX_BEACON_MODE_TITLE) {
        if ((input.buttons & TWX_BEACON_INPUT_FIRE) != 0 &&
            (prior & TWX_BEACON_INPUT_FIRE) == 0) {
            state->mode = TWX_BEACON_MODE_ACTIVE;
            state->collected = 0;
            state->target = board->targets[0];
            state->marker = board->markers[0];
            event = TWX_BEACON_EVENT_START;
        }
    } else if (state->mode == TWX_BEACON_MODE_ACTIVE &&
               state->collected < board->target_count) {
        const uint8_t left = (uint8_t)((input.buttons & TWX_BEACON_INPUT_LEFT) != 0 &&
                                       (prior & TWX_BEACON_INPUT_LEFT) == 0);
        const uint8_t right = (uint8_t)((input.buttons & TWX_BEACON_INPUT_RIGHT) != 0 &&
                                        (prior & TWX_BEACON_INPUT_RIGHT) == 0);
        if ((input.buttons & (TWX_BEACON_INPUT_LEFT | TWX_BEACON_INPUT_RIGHT)) !=
            (TWX_BEACON_INPUT_LEFT | TWX_BEACON_INPUT_RIGHT)) {
            if (left != 0 && state->cursor != 0) {
                --state->cursor;
            } else if (right != 0 && state->cursor < TWX_BEACON_CELLS - 1) {
                ++state->cursor;
            }
        }
        if (state->cursor == state->target) {
            ++state->collected;
            state->cue_frames = TWX_BEACON_CUE_FRAMES;
            if (state->collected == board->target_count) {
                state->mode = TWX_BEACON_MODE_COMPLETE;
                state->target = 0xFF;
                event = TWX_BEACON_EVENT_COMPLETE;
            } else {
                state->target = board->targets[state->collected];
                state->marker = board->markers[state->collected];
                event = TWX_BEACON_EVENT_COLLECT;
            }
        }
    }
    state->previous_buttons = input.buttons;
    return event;
}

static inline uint8_t twx_beacon_ram_cell(const twx_beacon_state *state,
                                          uint8_t offset)
{
    if (state == NULL) {
        return 0;
    }
    switch (offset) {
    case TWX_BEACON_CELL_MODE: return state->mode;
    case TWX_BEACON_CELL_CURSOR: return state->cursor;
    case TWX_BEACON_CELL_COLLECTED: return state->collected;
    case TWX_BEACON_CELL_TARGET: return state->target;
    case TWX_BEACON_CELL_MARKER: return state->marker;
    case TWX_BEACON_CELL_CUE: return state->cue_frames;
    case TWX_BEACON_CELL_PREV: return state->previous_buttons;
    default: return 0;
    }
}

static inline uint8_t twx_beacon_audio_register_at(const twx_beacon_state *state,
                                                    uint8_t channel,
                                                    uint8_t reg)
{
    if (channel > 1 || state == NULL) {
        return 0;
    }
    if (reg == TWX_BEACON_AUDIO_AUDC) {
        return channel == 0 ? TWX_BEACON_AUDC0 : 0;
    }
    if (reg == TWX_BEACON_AUDIO_AUDF) {
        return channel == 0 ? TWX_BEACON_AUDF0 : 0;
    }
    if (reg == TWX_BEACON_AUDIO_AUDV) {
        return channel == 0 && state->cue_frames != 0 ? TWX_BEACON_AUDV0_CUE
                                                       : TWX_BEACON_AUDV0_QUIET;
    }
    return 0;
}

/* Digital-audio reference for the Beacon Relay cue, derived from the
 * documented 456-tick horizontal epoch and the authored kernel schedule.
 *
 * The kernel writes AUDC0=4 and AUDF0=0 every frame before the cue, and AUDV0
 * is 8 only while the six-frame cue is active. AUDF=0 matches at every A
 * phase, so every following B phase is enabled and mode 4 shifts the pulse
 * register at each B. Before the first AUDC0=4 latch the control is 0, which
 * also shifts the pulse register with an input of 1, so the register is all
 * ones when the first latch arrives. The first AUDC0=4/AUDF0=0 writes complete
 * on line 26 at h=33 (the kernel body runs on line 22 and the Logic call spans
 * to line 25), so the first A-phase latch is that line's h=72 A. From all ones
 * the mode-4 output settles to high on the B144->B32 half of each line, so the
 * high interval wraps the line boundary: [144,228) and [0,32). Lines 26-27 are
 * the settling transient and the steady state is exact from line 28. A frame
 * has 524 B events, so the phase repeats every frame and the level is a pure
 * function of the absolute clock.
 *
 * No sample here is captured from the emulator or copied from the retired
 * uniform-114 reference edge. */
static inline uint8_t twx_beacon_audio_at(const twx_beacon_state *state,
                                         uint64_t absolute_guest_clock,
                                         uint8_t channel)
{
    const uint64_t line =
        absolute_guest_clock / TWX_BEACON_CLOCKS_PER_LINE;
    const unsigned h =
        (unsigned)(absolute_guest_clock % TWX_BEACON_CLOCKS_PER_LINE);
    if (channel != 0 || state == NULL || state->cue_frames == 0) {
        return 0;
    }
    if (line < TWX_BEACON_AUDIO_FIRST_HIGH_LINE) {
        return 0;
    }
    return (h >= TWX_BEACON_AUDIO_HIGH_START ||
            h < TWX_BEACON_AUDIO_HIGH_END)
               ? TWX_BEACON_AUDV0_CUE : 0;
}

/* Live-latch title picture. The Phase 20 live GRP/ENABL rule changes the
 * player windows that the title kernel writes mid-window: the first four
 * clocks of a window keep the value present at the window start, and the
 * remaining clocks use the value written after the start decode. These rows
 * are derived from the documented live-latch rule applied to the ROM's
 * GRP0/GRP1 write schedule (see beacon_relay.asm), not from an emulator
 * capture. Row 0 is crop y=62 for the heading and y=101 for the start text. */
static const char *const twx_beacon_live_title[18] = {
    "0000000000011110011000001111111000110000111100001111111100111111110000110100110000000000000000111111111100111111111100110000000001101111110000110000111100000000",
    "0000000000111100110000001111111000110000111100001111111100111111110000110100110000000000000000111111111100111111111100110000000001101111110000110000111100000000",
    "0000000000011000011110011000000100111100111100110000110000111100111100111000110000000000000000110000111100110000000000110000000110000000111100110000111100000000",
    "0000000000110000111100110000000100111100111100110000110000111100111100111000110000000000000000110000111100110000000000110000000110000000111100110000111100000000",
    "0000000000110000000000110000000100111111111100110000110000111100111000000000110000000000000100001111110000110000000000110000000110000000111100001111110000000000",
    "0000000000110000000000110000000100111111111100110000110000111100111000000000110000000000000100001111110000110000000000110000000110000000111100001111110000000000",
    "0000000000111000000000111111110100110011111100110000111111110000111100110000110000000000000000111111110000111111110000110000000111001111111100001111000000000000",
    "0000000000111000000000111111110100110011111100110000111111110000111100110000110000000000000000111111110000111111110000110000000111001111111100001111000000000000",
    "0000000000110000000000110000000100110000111100110000111111000000111000000000110000000000000000111111000000110000000000110000000110000000111100001111000000000000",
    "0000000000110000000000110000000100110000111100110000111111000000111000000000110000000000000000111111000000110000000000110000000110000000111100001111000000000000",
    "0000000000110000111100110000000100110000111100110000110011110000111100110000110000000000000000110011110000110000000000110000000110000000111100001111000000000000",
    "0000000000110000111100110000000100110000111100110000110011110000111100110000110000000000000000110011110000110000000000110000000110000000111100001111000000000000",
    "0000000000011111111000001111111000110000111100001100111111111111110000110000111100000000000110000000111100111111111100111111111110110000111100001111000000000000",
    "0000000000111111110000001111111000110000111100001100111111111111110000110000111100000000000110000000111100111111111100111111111110110000111100001111000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
};

static const char *const twx_beacon_live_start[18] = {
    "0000000000001111111100111111110000001111110111111110000000111111111100000000000000000000000111110000111100111111111100001111110000111100110000111111111100000000",
    "0000000000001111111100111111110000001111110111111110000000111111111100000000000000000000000111110000111100111111111100001111110000111100110000111111111100000000",
    "0000000000001111111100111111110000001111110111111110000000111111111100000000000000000000000111110000111100111111111100001111110000111100110000111111111100000000",
    "0000000000110000000000110000001100110000001100110000001100110000000000000011000000000000000110000000000000000011000000110000001100110000001100011000000000000000",
    "0000000000110000000000110000001100110000001100110000001100110000000000000011000000000000000110000000000000000011000000110000001100110000001100011000000000000000",
    "0000000000110000000000110000001100110000001100110000000000110000000000000011000000000000000110000000000000000011000000110000001100110000001100011000000000000000",
    "0000000000011000000000011000001100110000001100110000000000110000000000000011000000000000000110000000000000000011000000110000001100110000001100011000000000000000",
    "0000000000000111111000011111000000111111111100110000000000111111110000000000000000000000000000001111110100000011000000111111111100111100110000011011000000000000",
    "0000000000000111111000011111000000111111111100110000000000111111110000000000000000000000000000001111110100000011000000111111111100111100110000011011000000000000",
    "0000000000000000001100110000000000110000001100110000000000110000000000011000000000000000000000000000001100000011000000110000001100111000000000011000000000000000",
    "0000000000000000001100110000000000110000001100110000000000110000000000011000000000000000000000000000001100000011000000110000001100111000000000011000000000000000",
    "0000000000000000001100110000000000110000001100110000000000110000000000011000000000000000000000000000001100011011000000110000001100111000000000011000000000000000",
    "0000000000000000000110011000000000110000001100110000001100110000000000000011000000000000000000000000001000011100000000110000001100110110000000011000000000000000",
    "0000000000000000001100110000000000110000001100110000001100110000000000000011000000000000000000000000001000011100000000110111110000110110000000011000000000000000",
    "0000000000111111110000000000000111111100000000001111110000111111111100000000000000000000000000111000001100011000000000110000001100110000001100011000000000000000",
    "0000000000111111110000000000000111111100000000001111110000111111111100000000000000000000000000111000001100011000000000110000001100110000001100011000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
};

static const char *const twx_beacon_live_complete[18] = {
    "0000000000000000000000000000000000001111110000111000110000111111111100111111111100111100000000111111111100111111111100111100111100000000000000000000000000000000",
    "0000000000000000000000000000000000001111110000111000110000111111111100111111111100111100000000111111111100111111111100111100111100000000000000000000000000000000",
    "0000000000000000000000000000000000110000111100110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000110000111100110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000110000111100110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000110000111100110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000110111110000110000111000111111110000111111000000111100000000111111110000001111000000111100110000000000000000000000000000000000",
    "0000000000000000000000000000000000110111110000110000111000111111110000111111000000111100000000111111110000001111000000111100110000000000000000000000000000000000",
    "0000000000000000000000000000000000110000000000110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000110000000000110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000110000000000110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000110000000000110000111000110000000000110111000000110000000000110000000000001111000000110000000000000000000000000000000000000000",
    "0000000000000000000000000000000000001000000000111100110100111111111100110111000000111100111100111111111100001111000000111100111100000000000000000000000000000000",
    "0000000000000000000000000000000000001000000000111100110100111111111100110111000000111100111100111111111100001111000000111100111100000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
    "0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000",
};

/* Terminal-meter geometry, derived from the ROM's TerminalMeterPosition write
 * schedule, the documented reset latencies and the shared NUSIZ D2:D0 copy
 * decode. The terminal kernel positions two players and two missiles, writes
 * NUSIZ0/NUSIZ1, and lights GRP=$F0 (the first four of eight player clocks)
 * with ENAM=2 (missile width NUSIZ D5:D4=2, four clocks).
 *
 * f4 (count 8): NUSIZ=$23 selects three copies at 16-clock spacing. The
 *   writes are RESP0 h105, RESP1 h120, RESM0 h153, RESM1 h168 and HMOVE
 *   h177 with HMP0=$80/HMP1=$F0/HMM0=$90/HMM1=0. The documented player 1x
 *   latency W+5 and missile latency W+4, together with the HMOVE deltas
 *   P0 -8, P1 -1, M0 -7, M1 0, place the first pixels at P0=50, P1=58,
 *   M0=96, M1=104. Each object repeats its three copies, so the meter draws
 *   12 runs: 50,66,82 | 58,74,90 | 96,112,128 | 104,120,136.
 *
 * f6 (count 4): NUSIZ=$20 selects one copy. The writes are RESP0 h123,
 *   RESP1 h132, RESM0 h141, RESM1 h150 and HMOVE h159 with HMP0=$A0/
 *   HMP1=$B0/HMM0=$D0/HMM1=$E0, placing the first pixels at P0=66, P1=74,
 *   M0=80, M1=88. One copy each, so the meter draws four runs:
 *   66 | 74 | 80 | 88.
 *
 * The two players draw the first count-2 runs on the centered 8-clock grid.
 * The two missiles draw the last two slots and repeat the same copy count,
 * so the missile tail is 2*copies runs and the total is 2*(count-2). No value
 * here is sampled from a guest. */
static inline uint8_t twx_beacon_meter_copies(uint8_t count)
{
    return (uint8_t)((count - 2u) / 2u);
}

static inline uint8_t twx_beacon_meter_run_count(uint8_t count)
{
    return (uint8_t)(2u * (count - 2u));
}

static inline int twx_beacon_meter_missile_first(uint8_t count,
                                                 uint8_t missile)
{
    /* Derived first pixels from the RESM write clocks, the W+4 latency and
     * the HMOVE deltas recorded above. */
    if (count == (uint8_t)TWX_BEACON_F4_BANKS) {
        return missile == 0u ? 96 : 104;
    }
    return missile == 0u ? 80 : 88;
}

static inline uint8_t twx_beacon_meter_run_color(uint8_t run, uint8_t count,
                                                 uint8_t filled, int x, int y,
                                                 uint8_t top)
{
    const int left = (TWX_BEACON_CROP_WIDTH -
                      ((int)count - 1) * TWX_BEACON_METER_PITCH -
                      TWX_BEACON_METER_WIDTH) / 2;
    const uint8_t player_runs = (uint8_t)(count - 2u);
    int run_left;

    if (run < player_runs) {
        run_left = left + (int)run * TWX_BEACON_METER_PITCH;
    } else {
        const uint8_t tail = (uint8_t)(run - player_runs);
        const uint8_t missile = (uint8_t)(tail % 2u);
        const uint8_t copy = (uint8_t)(tail / 2u);
        /* The two players interleave at the 8-clock pitch, so a NUSIZ copy
         * spacing of 16 clocks is two pitches. */
        run_left = twx_beacon_meter_missile_first(count, missile) +
                   (int)copy * 2 * TWX_BEACON_METER_PITCH;
    }

    {
        const int local_x = x - run_left;
        const int local_y = y - top;
        if (local_x < 0 || local_x >= TWX_BEACON_METER_WIDTH ||
            local_y < 0 || local_y >= 8) {
            return TWX_BEACON_CODE_BLACK;
        }
    }
    if (filled != 0 || x - run_left == 0 || x - run_left == 3 ||
        y - top == 0 || y - top == 7) {
        return TWX_BEACON_CODE_SECONDARY;
    }
    return TWX_BEACON_CODE_BLACK;
}

static inline uint8_t twx_beacon_active_readout_pixel(
    const twx_beacon_state *state, const twx_beacon_board_contract *board,
    int x, int y)
{
    const int local_x = x - TWX_BEACON_ACTIVE_READOUT_X;
    const int local_y = y - TWX_BEACON_ACTIVE_READOUT_Y;
    uint8_t lit = 0u;
    if (state == NULL || board == NULL || local_x < 0 ||
        local_x >= TWX_BEACON_ACTIVE_READOUT_WIDTH || local_y < 0 ||
        local_y >= TWX_BEACON_ACTIVE_READOUT_HEIGHT ||
        state->collected >= board->target_count) {
        return TWX_BEACON_CODE_BLACK;
    }
    /* Phase 21: the slash is drawn by the one-pixel ball, whose armed reset
     * latency is W+4 rather than the earlier bounded W+6, so the slash sits
     * two pixels left of its old column and overlaps the numerator's last
     * column. The digits are single-size players and do not move. */
    if (local_x < 3) {
        const uint8_t glyph = (uint8_t)(state->collected + 1);
        if ((twx_beacon_active_glyphs[glyph][local_y] &
             (uint8_t)(1u << (2u - (unsigned)local_x))) != 0u) {
            lit = 1u;
        }
    }
    if (local_x >= 2 && local_x < 5) {
        if ((twx_beacon_active_glyphs[9][local_y] &
             (uint8_t)(1u << (2u - (unsigned)(local_x - 2)))) != 0u) {
            lit = 1u;
        }
    }
    if (local_x >= 8) {
        const uint8_t glyph = board->target_count;
        if ((twx_beacon_active_glyphs[glyph][local_y] &
             (uint8_t)(1u << (2u - (unsigned)(local_x - 8)))) != 0u) {
            lit = 1u;
        }
    }
    return lit != 0u ? TWX_BEACON_CODE_SECONDARY : TWX_BEACON_CODE_BLACK;
}

static inline uint8_t twx_beacon_color_at(const twx_beacon_state *state,
                                          int x, int y)
{
    const twx_beacon_board_contract *board;
    uint8_t index;
    if (state == NULL || x < 0 || x >= TWX_BEACON_CROP_WIDTH ||
        y < 0 || y >= TWX_BEACON_CROP_HEIGHT) {
        return TWX_BEACON_CODE_BLACK;
    }
    board = twx_beacon_board(state->board_id);
    if (state->mode == TWX_BEACON_MODE_TITLE) {
        if (y >= TWX_BEACON_TITLE_Y && y < TWX_BEACON_TITLE_Y + 18) {
            return twx_beacon_live_title[y - TWX_BEACON_TITLE_Y][x] == '1'
                       ? TWX_BEACON_CODE_SECONDARY
                       : TWX_BEACON_CODE_BLACK;
        }
        if (y >= TWX_BEACON_START_Y && y < TWX_BEACON_START_Y + 18) {
            return twx_beacon_live_start[y - TWX_BEACON_START_Y][x] == '1'
                       ? TWX_BEACON_CODE_SECONDARY
                       : TWX_BEACON_CODE_BLACK;
        }
        return TWX_BEACON_CODE_BLACK;
    }
    if (state->mode == TWX_BEACON_MODE_COMPLETE) {
        uint8_t pixel;
        if (y >= TWX_BEACON_COMPLETE_Y &&
            y < TWX_BEACON_COMPLETE_Y + 18) {
            return twx_beacon_live_complete[y - TWX_BEACON_COMPLETE_Y][x] == '1'
                       ? TWX_BEACON_CODE_TARGET
                       : TWX_BEACON_CODE_BLACK;
        }
        if (board != NULL) {
            const uint8_t runs =
                twx_beacon_meter_run_count(board->target_count);
            for (index = 0; index < runs; ++index) {
                pixel = twx_beacon_meter_run_color(index, board->target_count,
                                                   1, x, y,
                                                   TWX_BEACON_TERMINAL_METER_Y);
                if (pixel != TWX_BEACON_CODE_BLACK) {
                    return pixel;
                }
            }
        }
        return TWX_BEACON_CODE_BLACK;
    }
    if (state->mode != TWX_BEACON_MODE_ACTIVE || board == NULL) {
        return TWX_BEACON_CODE_BLACK;
    }
    if (x >= TWX_BEACON_ACTIVE_READOUT_X &&
        x < TWX_BEACON_ACTIVE_READOUT_X + TWX_BEACON_ACTIVE_READOUT_WIDTH &&
        y >= TWX_BEACON_ACTIVE_READOUT_Y &&
        y < TWX_BEACON_ACTIVE_READOUT_Y + TWX_BEACON_ACTIVE_READOUT_HEIGHT) {
        return twx_beacon_active_readout_pixel(state, board, x, y);
    }
    if ((y == 87 || y == 88 || y == 127 || y == 128) &&
        ((x >= TWX_BEACON_RAIL_LEFT && x < TWX_BEACON_RAIL_LEFT + 64) ||
         (x >= TWX_BEACON_RAIL_RIGHT && x < TWX_BEACON_RAIL_RIGHT + 64)) &&
        ((x - TWX_BEACON_RAIL_LEFT) % 4 != 3) &&
        ((x < TWX_BEACON_RAIL_RIGHT) ||
         ((x - TWX_BEACON_RAIL_RIGHT) % 4 != 3))) {
        return TWX_BEACON_CODE_SECONDARY;
    }
    for (index = 0; index < 2; ++index) {
        const int origin = index == 0 ? TWX_BEACON_RAIL_LEFT : TWX_BEACON_RAIL_RIGHT;
        const int cursor_x = origin + (int)state->cursor * 4;
        if (x >= cursor_x && x < cursor_x + 4 &&
            y >= TWX_BEACON_CURSOR_Y && y < TWX_BEACON_CURSOR_Y + 16) {
            return TWX_BEACON_CODE_CURSOR;
        }
        if (state->target < TWX_BEACON_CELLS) {
            const int target_x = origin + (int)state->target * 4;
            if (x >= target_x && x < target_x + 4 &&
                y >= TWX_BEACON_TARGET_Y && y < TWX_BEACON_TARGET_Y + 16) {
                return TWX_BEACON_CODE_TARGET;
            }
        }
    }
    return TWX_BEACON_CODE_BLACK;
}

#endif
