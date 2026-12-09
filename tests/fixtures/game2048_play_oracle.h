#ifndef TWX_GAME2048_PLAY_ORACLE_H
#define TWX_GAME2048_PLAY_ORACLE_H

#include "game2048_play_expectations.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum twx_game2048_direction {
    TWX_GAME2048_DIRECTION_UP = 0,
    TWX_GAME2048_DIRECTION_DOWN,
    TWX_GAME2048_DIRECTION_LEFT,
    TWX_GAME2048_DIRECTION_RIGHT
} twx_game2048_direction;

typedef struct twx_game2048_source_state {
    uint8_t cells[TWX_GAME2048_CELL_TABLE_SIZE];
    uint8_t random_number;
    uint8_t game_state;
    uint8_t animation_counter;
    uint8_t p0_score_bcd[3];
    uint8_t p1_score_bcd[3];
} twx_game2048_source_state;

typedef struct twx_game2048_move_result {
    bool moved;
    bool merged;
    uint8_t merge_count;
} twx_game2048_move_result;

typedef struct twx_game2048_spawn_result {
    bool attempted;
    bool inserted;
    uint8_t random_before;
    uint8_t relative_index;
    uint8_t table_offset;
    uint8_t tile;
} twx_game2048_spawn_result;

static uint8_t twx_game2048_cell_offset(unsigned row, unsigned column)
{
    return (uint8_t)(TWX_GAME2048_PLAYABLE_OFFSET +
                     row * TWX_GAME2048_ROW_STRIDE + column);
}

static uint8_t twx_game2048_line_offset(
    twx_game2048_direction direction,
    unsigned line,
    unsigned position)
{
    switch (direction) {
    case TWX_GAME2048_DIRECTION_LEFT:
        return twx_game2048_cell_offset(line, position);
    case TWX_GAME2048_DIRECTION_RIGHT:
        return twx_game2048_cell_offset(line, 3u - position);
    case TWX_GAME2048_DIRECTION_UP:
        return twx_game2048_cell_offset(position, line);
    case TWX_GAME2048_DIRECTION_DOWN:
        return twx_game2048_cell_offset(3u - position, line);
    }
    return 0u;
}

static bool twx_game2048_is_wall_offset(unsigned offset)
{
    return offset < 5u || offset == 9u || offset == 14u ||
           offset == 19u || offset == 24u || offset >= 25u;
}

static void twx_game2048_init_board(uint8_t cells[TWX_GAME2048_CELL_TABLE_SIZE])
{
    for (unsigned offset = 0u; offset < TWX_GAME2048_CELL_TABLE_SIZE; ++offset) {
        cells[offset] = twx_game2048_is_wall_offset(offset)
                            ? TWX_GAME2048_TILE_SENTINEL
                            : TWX_GAME2048_EMPTY;
    }
}

static bool twx_game2048_walls_unchanged(
    const uint8_t cells[TWX_GAME2048_CELL_TABLE_SIZE])
{
    for (unsigned offset = 0u; offset < TWX_GAME2048_CELL_TABLE_SIZE; ++offset) {
        if (twx_game2048_is_wall_offset(offset) &&
            cells[offset] != TWX_GAME2048_TILE_SENTINEL) {
            return false;
        }
    }
    return true;
}

static bool twx_game2048_extract_playable(
    const uint8_t cells[TWX_GAME2048_CELL_TABLE_SIZE],
    uint8_t output[16])
{
    unsigned cursor = 0u;

    for (unsigned row = 0u; row < 4u; ++row) {
        for (unsigned column = 0u; column < 4u; ++column) {
            output[cursor++] =
                cells[twx_game2048_cell_offset(row, column)];
        }
    }
    return cursor == 16u;
}

static bool twx_game2048_decode_swcha(
    uint8_t swcha,
    twx_game2048_direction *direction)
{
    const uint8_t input = (uint8_t)(swcha & TWX_GAME2048_JOY_MASK);

    if (input == TWX_GAME2048_JOY_UP_MASK) {
        *direction = TWX_GAME2048_DIRECTION_UP;
    } else if (input == TWX_GAME2048_JOY_DOWN_MASK) {
        *direction = TWX_GAME2048_DIRECTION_DOWN;
    } else if (input == TWX_GAME2048_JOY_LEFT_MASK) {
        *direction = TWX_GAME2048_DIRECTION_LEFT;
    } else if (input == TWX_GAME2048_JOY_RIGHT_MASK) {
        *direction = TWX_GAME2048_DIRECTION_RIGHT;
    } else {
        return false;
    }
    return true;
}

static bool twx_game2048_poll_joystick(
    twx_game2048_source_state *state,
    uint8_t swcha,
    twx_game2048_direction *direction)
{
    const uint8_t input = (uint8_t)(swcha & TWX_GAME2048_JOY_MASK);

    if (state->game_state == TWX_GAME2048_WAITING_JOY_RELEASE) {
        if (input == TWX_GAME2048_SWCHA_NEUTRAL) {
            state->game_state = TWX_GAME2048_WAITING_JOY_PRESS;
        }
        return false;
    }
    if (state->game_state != TWX_GAME2048_WAITING_JOY_PRESS) {
        return false;
    }
    if (!twx_game2048_decode_swcha(swcha, direction)) {
        return false;
    }
    state->game_state = TWX_GAME2048_SHIFTING;
    return true;
}

static twx_game2048_move_result twx_game2048_move(
    uint8_t cells[TWX_GAME2048_CELL_TABLE_SIZE],
    twx_game2048_direction direction)
{
    uint8_t before[TWX_GAME2048_CELL_TABLE_SIZE];
    twx_game2048_move_result result = { false, false, 0u };

    for (unsigned offset = 0u; offset < TWX_GAME2048_CELL_TABLE_SIZE; ++offset) {
        before[offset] = cells[offset];
    }

    for (unsigned line = 0u; line < 4u; ++line) {
        uint8_t compacted[4] = { 0u, 0u, 0u, 0u };
        unsigned count = 0u;

        for (unsigned position = 0u; position < 4u; ++position) {
            const uint8_t value =
                cells[twx_game2048_line_offset(direction, line, position)];
            if (value != TWX_GAME2048_EMPTY &&
                value != TWX_GAME2048_TILE_SENTINEL) {
                compacted[count++] = value;
            }
        }

        uint8_t output[4] = { 0u, 0u, 0u, 0u };
        unsigned input = 0u;
        unsigned produced = 0u;
        while (input < count) {
            if (input + 1u < count &&
                compacted[input] < TWX_GAME2048_MERGED_MASK &&
                compacted[input] == compacted[input + 1u]) {
                output[produced++] = (uint8_t)(
                    (compacted[input] + 1u) | TWX_GAME2048_MERGED_MASK);
                result.merged = true;
                ++result.merge_count;
                input += 2u;
            } else {
                output[produced++] = compacted[input++];
            }
        }

        for (unsigned position = 0u; position < 4u; ++position) {
            cells[twx_game2048_line_offset(direction, line, position)] =
                output[position];
        }
    }

    for (unsigned offset = 0u; offset < TWX_GAME2048_CELL_TABLE_SIZE; ++offset) {
        if (cells[offset] != before[offset]) {
            result.moved = true;
            break;
        }
    }
    return result;
}

static bool twx_game2048_is_valid_bcd(const uint8_t value[3])
{
    for (unsigned byte = 0u; byte < 3u; ++byte) {
        if ((value[byte] & 0x0fu) > 9u || (value[byte] >> 4u) > 9u) {
            return false;
        }
    }
    return true;
}

/* Valid packed-BCD decimal addition; the sixth-digit carry is discarded. */
static bool twx_game2048_add_bcd(uint8_t score[3], const uint8_t addend[3])
{
    unsigned carry = 0u;

    if (!twx_game2048_is_valid_bcd(score) ||
        !twx_game2048_is_valid_bcd(addend)) {
        return false;
    }
    for (unsigned digit = 0u; digit < 6u; ++digit) {
        const unsigned byte = 2u - digit / 2u;
        const unsigned shift = (digit % 2u) * 4u;
        const unsigned left = (score[byte] >> shift) & 0x0fu;
        const unsigned right = (addend[byte] >> shift) & 0x0fu;
        unsigned sum = left + right + carry;
        if (sum >= 10u) {
            sum -= 10u;
            carry = 1u;
        } else {
            carry = 0u;
        }
        score[byte] = (uint8_t)((score[byte] & (uint8_t)~(0x0fu << shift)) |
                                (uint8_t)(sum << shift));
    }
    return true;
}

static bool twx_game2048_add_tile_score(uint8_t score[3], uint8_t exponent)
{
    static const uint8_t source_score_bcd[14][3] = {
        { 0x00u, 0x00u, 0x00u }, { 0x00u, 0x00u, 0x00u },
        { 0x00u, 0x00u, 0x04u }, { 0x00u, 0x00u, 0x08u },
        { 0x00u, 0x00u, 0x16u }, { 0x00u, 0x00u, 0x32u },
        { 0x00u, 0x00u, 0x64u }, { 0x00u, 0x01u, 0x28u },
        { 0x00u, 0x02u, 0x56u }, { 0x00u, 0x05u, 0x12u },
        { 0x00u, 0x10u, 0x24u }, { 0x00u, 0x20u, 0x48u },
        { 0x00u, 0x40u, 0x96u }, { 0x00u, 0x81u, 0x92u }
    };

    if (exponent < 2u || exponent >= 14u) {
        return false;
    }
    return twx_game2048_add_bcd(score, source_score_bcd[exponent]);
}

static bool twx_game2048_commit_merged_score(twx_game2048_source_state *state)
{
    for (unsigned row = 0u; row < 4u; ++row) {
        for (unsigned column = 0u; column < 4u; ++column) {
            const uint8_t offset = twx_game2048_cell_offset(row, column);
            const uint8_t cell = state->cells[offset];
            if ((cell & TWX_GAME2048_MERGED_MASK) != 0u) {
                const uint8_t exponent =
                    (uint8_t)(cell & (uint8_t)~TWX_GAME2048_MERGED_MASK);
                if (!twx_game2048_add_tile_score(state->p0_score_bcd, exponent)) {
                    return false;
                }
                state->cells[offset] = exponent;
            }
        }
    }
    return true;
}

static twx_game2048_spawn_result twx_game2048_attempt_spawn(
    twx_game2048_source_state *state)
{
    twx_game2048_spawn_result result = {
        false, false, state->random_number, 0u, 0u, 0u
    };

    if (state->game_state != TWX_GAME2048_ADDING_RANDOM_TILE) {
        return result;
    }

    result.attempted = true;
    result.relative_index = (uint8_t)(state->random_number & 0x0fu);
    if (result.relative_index == 4u) {
        result.relative_index = 16u;
    } else if (result.relative_index == 9u) {
        result.relative_index = 17u;
    } else if (result.relative_index == 14u) {
        result.relative_index = 18u;
    }
    result.table_offset =
        (uint8_t)(TWX_GAME2048_PLAYABLE_OFFSET + result.relative_index);

    if (state->cells[result.table_offset] == TWX_GAME2048_EMPTY) {
        result.tile = state->random_number >= 230u
                          ? TWX_GAME2048_TILE_4
                          : TWX_GAME2048_TILE_2;
        state->cells[result.table_offset] = result.tile;
        state->game_state = TWX_GAME2048_WAITING_JOY_RELEASE;
        result.inserted = true;
    }
    return result;
}

static twx_game2048_spawn_result twx_game2048_start_frame(
    twx_game2048_source_state *state)
{
    twx_game2048_spawn_result spawn = twx_game2048_attempt_spawn(state);
    ++state->random_number;

    if (state->game_state == TWX_GAME2048_SHOWING_MERGED) {
        if (state->animation_counter > 0u) {
            --state->animation_counter;
        }
        if (state->animation_counter == 0u) {
            state->game_state = TWX_GAME2048_ADDING_RANDOM_TILE;
            if (!twx_game2048_commit_merged_score(state)) {
                spawn.attempted = false;
            }
        }
    } else {
        state->animation_counter = TWX_GAME2048_ANIMATION_FRAMES;
    }
    return spawn;
}

static twx_game2048_move_result twx_game2048_apply_direction(
    twx_game2048_source_state *state,
    twx_game2048_direction direction)
{
    const twx_game2048_move_result result =
        twx_game2048_move(state->cells, direction);
    state->game_state = result.moved
                            ? TWX_GAME2048_SHOWING_MERGED
                            : TWX_GAME2048_WAITING_JOY_RELEASE;
    return result;
}

#endif
