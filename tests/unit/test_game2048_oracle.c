#include "game2048_play_oracle.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef enum replay_control {
    REPLAY_CONTROL_NONE = 0,
    REPLAY_CONTROL_WRONG_BOARD,
    REPLAY_CONTROL_WRONG_SPAWN,
    REPLAY_CONTROL_WRONG_SCORE
} replay_control;

static int mismatch(const char *detail)
{
    (void)printf("ORACLE_MISMATCH: %s\n", detail);
    return 1;
}

#define REQUIRE(condition, detail) \
    do {                            \
        if (!(condition)) {         \
            return mismatch(detail); \
        }                           \
    } while (0)

static bool same_bytes(const uint8_t *actual,
                       const uint8_t *expected,
                       size_t count)
{
    return memcmp(actual, expected, count) == 0;
}

static int test_empty_single_and_noop(void)
{
    for (unsigned direction = 0u; direction < 4u; ++direction) {
        uint8_t cells[TWX_GAME2048_CELL_TABLE_SIZE];
        twx_game2048_init_board(cells);
        const twx_game2048_move_result empty =
            twx_game2048_move(cells, (twx_game2048_direction)direction);
        REQUIRE(!empty.moved && !empty.merged && empty.merge_count == 0u,
                "empty board invented a move or merge");
        REQUIRE(twx_game2048_walls_unchanged(cells),
                "empty-board move changed a sentinel");
    }

    uint8_t single[TWX_GAME2048_CELL_TABLE_SIZE];
    twx_game2048_init_board(single);
    single[twx_game2048_cell_offset(1u, 2u)] = TWX_GAME2048_TILE_4;
    const twx_game2048_move_result single_move =
        twx_game2048_move(single, TWX_GAME2048_DIRECTION_LEFT);
    REQUIRE(single_move.moved && !single_move.merged &&
                single_move.merge_count == 0u,
            "single tile did not move without scoring");
    REQUIRE(single[twx_game2048_cell_offset(1u, 0u)] ==
                TWX_GAME2048_TILE_4 &&
                single[twx_game2048_cell_offset(1u, 2u)] ==
                    TWX_GAME2048_EMPTY,
            "single tile moved to the wrong playable cell");
    REQUIRE(twx_game2048_walls_unchanged(single),
            "single-tile move changed a sentinel");

    uint8_t packed[TWX_GAME2048_CELL_TABLE_SIZE];
    twx_game2048_init_board(packed);
    packed[twx_game2048_cell_offset(0u, 0u)] = TWX_GAME2048_TILE_4;
    packed[twx_game2048_cell_offset(0u, 1u)] = TWX_GAME2048_TILE_2;
    const twx_game2048_move_result no_op =
        twx_game2048_move(packed, TWX_GAME2048_DIRECTION_LEFT);
    REQUIRE(!no_op.moved && !no_op.merged && no_op.merge_count == 0u,
            "already-packed unequal line was not a no-op");
    REQUIRE(packed[twx_game2048_cell_offset(0u, 0u)] ==
                TWX_GAME2048_TILE_4 &&
                packed[twx_game2048_cell_offset(0u, 1u)] ==
                    TWX_GAME2048_TILE_2,
            "no-op line changed tile order");

    twx_game2048_source_state no_op_game = { 0 };
    twx_game2048_init_board(no_op_game.cells);
    no_op_game.cells[twx_game2048_cell_offset(0u, 0u)] =
        TWX_GAME2048_TILE_4;
    no_op_game.cells[twx_game2048_cell_offset(0u, 1u)] =
        TWX_GAME2048_TILE_2;
    no_op_game.game_state = TWX_GAME2048_WAITING_JOY_PRESS;
    (void)twx_game2048_apply_direction(
        &no_op_game, TWX_GAME2048_DIRECTION_LEFT);
    const twx_game2048_spawn_result no_op_frame =
        twx_game2048_start_frame(&no_op_game);
    REQUIRE(!no_op_frame.attempted &&
                no_op_game.game_state == TWX_GAME2048_WAITING_JOY_RELEASE &&
                same_bytes(no_op_game.p0_score_bcd,
                           TWX_GAME2048_REPLAY_P0_SCORE_ZERO, 3u),
            "no-op move invented a spawn or score");
    return 0;
}

static int test_line_merges(void)
{
    for (unsigned direction = 0u; direction < 4u; ++direction) {
        for (unsigned tile_count = 3u; tile_count <= 4u; ++tile_count) {
            uint8_t cells[TWX_GAME2048_CELL_TABLE_SIZE];
            twx_game2048_init_board(cells);
            for (unsigned position = 0u; position < tile_count; ++position) {
                cells[twx_game2048_line_offset(
                    (twx_game2048_direction)direction, 0u, position)] =
                    TWX_GAME2048_TILE_2;
            }

            const twx_game2048_move_result result =
                twx_game2048_move(cells, (twx_game2048_direction)direction);
            REQUIRE(result.moved && result.merged,
                    "equal triple/quad did not move and merge");
            REQUIRE(result.merge_count == (tile_count == 3u ? 1u : 2u),
                    "triple/quad merged an incorrect number of pairs");

            const uint8_t first =
                cells[twx_game2048_line_offset(
                    (twx_game2048_direction)direction, 0u, 0u)];
            const uint8_t second =
                cells[twx_game2048_line_offset(
                    (twx_game2048_direction)direction, 0u, 1u)];
            const uint8_t third =
                cells[twx_game2048_line_offset(
                    (twx_game2048_direction)direction, 0u, 2u)];
            const uint8_t fourth =
                cells[twx_game2048_line_offset(
                    (twx_game2048_direction)direction, 0u, 3u)];
            REQUIRE(first == (uint8_t)(TWX_GAME2048_TILE_4 |
                                       TWX_GAME2048_MERGED_MASK),
                    "merge result did not carry the source merged bit");
            if (tile_count == 3u) {
                REQUIRE(second == TWX_GAME2048_TILE_2 &&
                            third == TWX_GAME2048_EMPTY &&
                            fourth == TWX_GAME2048_EMPTY,
                        "triple traversal order differs from source");
            } else {
                REQUIRE(second == (uint8_t)(TWX_GAME2048_TILE_4 |
                                            TWX_GAME2048_MERGED_MASK) &&
                            third == TWX_GAME2048_EMPTY &&
                            fourth == TWX_GAME2048_EMPTY,
                        "quadruple merged one result twice");
            }
            REQUIRE(twx_game2048_walls_unchanged(cells),
                    "directional merge changed a sentinel");
        }
    }

    uint8_t pair[TWX_GAME2048_CELL_TABLE_SIZE];
    twx_game2048_init_board(pair);
    pair[twx_game2048_cell_offset(2u, 0u)] = TWX_GAME2048_TILE_2;
    pair[twx_game2048_cell_offset(2u, 1u)] = TWX_GAME2048_TILE_2;
    const twx_game2048_move_result equal_pair =
        twx_game2048_move(pair, TWX_GAME2048_DIRECTION_LEFT);
    REQUIRE(equal_pair.merge_count == 1u &&
                pair[twx_game2048_cell_offset(2u, 0u)] ==
                    (uint8_t)(TWX_GAME2048_TILE_4 |
                              TWX_GAME2048_MERGED_MASK),
            "equal neighbors did not merge once");

    uint8_t unequal[TWX_GAME2048_CELL_TABLE_SIZE];
    twx_game2048_init_board(unequal);
    unequal[twx_game2048_cell_offset(3u, 0u)] = TWX_GAME2048_TILE_2;
    unequal[twx_game2048_cell_offset(3u, 1u)] = TWX_GAME2048_TILE_4;
    const twx_game2048_move_result unequal_result =
        twx_game2048_move(unequal, TWX_GAME2048_DIRECTION_LEFT);
    REQUIRE(!unequal_result.merged &&
                unequal[twx_game2048_cell_offset(3u, 0u)] ==
                    TWX_GAME2048_TILE_2 &&
                unequal[twx_game2048_cell_offset(3u, 1u)] ==
                    TWX_GAME2048_TILE_4,
            "unequal neighbors merged or changed order");

    for (unsigned direction = 0u; direction < 4u; ++direction) {
        uint8_t marked[TWX_GAME2048_CELL_TABLE_SIZE];
        twx_game2048_init_board(marked);
        const twx_game2048_direction way = (twx_game2048_direction)direction;
        marked[twx_game2048_line_offset(way, 0u, 0u)] = 0x82u;
        marked[twx_game2048_line_offset(way, 0u, 1u)] = 0x02u;
        const twx_game2048_move_result marked_result =
            twx_game2048_move(marked, way);
        REQUIRE(!marked_result.merged && !marked_result.moved &&
                    marked[twx_game2048_line_offset(way, 0u, 0u)] == 0x82u &&
                    marked[twx_game2048_line_offset(way, 0u, 1u)] == 0x02u,
                "already-merged target was merged again or lost its marker");
    }
    return 0;
}

static int test_direction_masks_and_release_gate(void)
{
    static const uint8_t conflict_masks[] = {
        0x60u, 0x50u, 0xa0u, 0x30u, 0x20u, 0x90u
    };
    twx_game2048_direction direction = TWX_GAME2048_DIRECTION_UP;

    REQUIRE(twx_game2048_decode_swcha(0xe0u, &direction) &&
                direction == TWX_GAME2048_DIRECTION_UP,
            "exact Up mask was not recognized");
    REQUIRE(twx_game2048_decode_swcha(0x7fu, &direction) &&
                direction == TWX_GAME2048_DIRECTION_RIGHT,
            "exact Right mask did not survive low-nibble noise");
    REQUIRE(twx_game2048_decode_swcha(0xdfu, &direction) &&
                direction == TWX_GAME2048_DIRECTION_DOWN,
            "exact Down mask was not recognized");
    REQUIRE(twx_game2048_decode_swcha(0xb0u, &direction) &&
                direction == TWX_GAME2048_DIRECTION_LEFT,
            "exact Left mask was not recognized");
    for (size_t index = 0u;
         index < sizeof(conflict_masks) / sizeof(conflict_masks[0]);
         ++index) {
        REQUIRE(!twx_game2048_decode_swcha(conflict_masks[index], &direction),
                "conflicting direction mask matched a source equality check");
    }

    twx_game2048_source_state state = { 0 };
    state.game_state = TWX_GAME2048_WAITING_JOY_RELEASE;
    REQUIRE(!twx_game2048_poll_joystick(
                &state, TWX_GAME2048_SWCHA_RIGHT, &direction) &&
                state.game_state == TWX_GAME2048_WAITING_JOY_RELEASE,
            "held direction bypassed the required neutral release");
    REQUIRE(!twx_game2048_poll_joystick(
                &state, TWX_GAME2048_SWCHA_RIGHT, &direction) &&
                state.game_state == TWX_GAME2048_WAITING_JOY_RELEASE,
            "continued held direction bypassed the neutral release");
    REQUIRE(!twx_game2048_poll_joystick(
                &state, TWX_GAME2048_SWCHA_NEUTRAL, &direction) &&
                state.game_state == TWX_GAME2048_WAITING_JOY_PRESS,
            "neutral sample did not arm the next direction");
    REQUIRE(twx_game2048_poll_joystick(
                &state, TWX_GAME2048_SWCHA_RIGHT, &direction) &&
                state.game_state == TWX_GAME2048_SHIFTING &&
                direction == TWX_GAME2048_DIRECTION_RIGHT,
            "direction after neutral release was not accepted");
    REQUIRE(!twx_game2048_poll_joystick(
                &state, TWX_GAME2048_SWCHA_RIGHT, &direction),
            "held direction was accepted again while shifting");
    return 0;
}

static int test_spawning_boundaries(void)
{
    static const uint8_t remap_random[] = { 4u, 9u, 14u };
    static const uint8_t remap_index[] = { 16u, 17u, 18u };
    static const uint8_t remap_offset[] = { 21u, 22u, 23u };

    for (size_t index = 0u; index < 3u; ++index) {
        twx_game2048_source_state state = { 0 };
        twx_game2048_init_board(state.cells);
        state.random_number = remap_random[index];
        state.game_state = TWX_GAME2048_ADDING_RANDOM_TILE;
        const twx_game2048_spawn_result result =
            twx_game2048_start_frame(&state);
        REQUIRE(result.attempted && result.inserted &&
                    result.relative_index == remap_index[index] &&
                    result.table_offset == remap_offset[index] &&
                    result.tile == TWX_GAME2048_TILE_2,
                "spawn wall nibble remap differs from source");
        REQUIRE(state.cells[remap_offset[index]] == TWX_GAME2048_TILE_2,
                "remapped spawn was not written to the playable cell");
    }

    twx_game2048_source_state retry = { 0 };
    twx_game2048_init_board(retry.cells);
    retry.random_number = 4u;
    retry.cells[21] = TWX_GAME2048_TILE_2;
    retry.game_state = TWX_GAME2048_ADDING_RANDOM_TILE;
    const twx_game2048_spawn_result occupied =
        twx_game2048_start_frame(&retry);
    REQUIRE(occupied.attempted && !occupied.inserted &&
                occupied.table_offset == 21u &&
                retry.random_number == 5u &&
                retry.game_state == TWX_GAME2048_ADDING_RANDOM_TILE,
            "occupied spawn did not retry on the next frame counter");
    const twx_game2048_spawn_result retry_success =
        twx_game2048_start_frame(&retry);
    REQUIRE(retry_success.attempted && retry_success.inserted &&
                retry_success.random_before == 5u &&
                retry_success.table_offset == 10u &&
                retry.random_number == 6u,
            "occupied spawn retry did not use the next random value");

    static const uint8_t threshold_random[] = { 229u, 230u, 231u };
    static const uint8_t threshold_tile[] = {
        TWX_GAME2048_TILE_2, TWX_GAME2048_TILE_4, TWX_GAME2048_TILE_4
    };
    for (size_t index = 0u; index < 3u; ++index) {
        twx_game2048_source_state state = { 0 };
        twx_game2048_init_board(state.cells);
        state.random_number = threshold_random[index];
        state.game_state = TWX_GAME2048_ADDING_RANDOM_TILE;
        const twx_game2048_spawn_result result =
            twx_game2048_start_frame(&state);
        REQUIRE(result.inserted && result.tile == threshold_tile[index],
                "spawn threshold 229/230/231 differs from source");
    }

    twx_game2048_source_state wrap = { 0 };
    twx_game2048_init_board(wrap.cells);
    wrap.random_number = 255u;
    wrap.game_state = TWX_GAME2048_ADDING_RANDOM_TILE;
    const twx_game2048_spawn_result wrapped =
        twx_game2048_start_frame(&wrap);
    REQUIRE(wrapped.inserted && wrapped.relative_index == 15u &&
                wrapped.table_offset == 20u &&
                wrapped.tile == TWX_GAME2048_TILE_4 &&
                wrap.random_number == 0u,
            "8-bit random counter did not wrap 255 to 0");
    return 0;
}

static int test_bcd_source_addition(void)
{
    uint8_t across_99[3] = { 0x00u, 0x00u, 0x98u };
    const uint8_t add_four[3] = { 0x00u, 0x00u, 0x04u };
    REQUIRE(twx_game2048_add_bcd(across_99, add_four) &&
                across_99[0] == 0x00u && across_99[1] == 0x01u &&
                across_99[2] == 0x02u,
            "valid BCD carry across 99 differs from source ADC");

    uint8_t across_9999[3] = { 0x00u, 0x99u, 0x96u };
    REQUIRE(twx_game2048_add_bcd(across_9999, add_four) &&
                across_9999[0] == 0x01u && across_9999[1] == 0x00u &&
                across_9999[2] == 0x00u,
            "valid BCD carry across 9999 differs from source ADC");

    uint8_t six_digit_wrap[3] = { 0x99u, 0x99u, 0x96u };
    REQUIRE(twx_game2048_add_bcd(six_digit_wrap, add_four) &&
                six_digit_wrap[0] == 0x00u && six_digit_wrap[1] == 0x00u &&
                six_digit_wrap[2] == 0x00u,
            "source six-digit packed-BCD wrap did not discard final carry");

    uint8_t source_tile_score[3] = { 0x00u, 0x00u, 0x00u };
    REQUIRE(twx_game2048_add_tile_score(source_tile_score, 2u) &&
                same_bytes(source_tile_score,
                           TWX_GAME2048_REPLAY_P0_SCORE_FOUR, 3u),
            "merged exponent-2 tile did not add source BCD score 4");
    return 0;
}

static bool check_replay_state(
    const char *name,
    const twx_game2048_source_state *state,
    const uint8_t expected_board[16],
    const uint8_t expected_p0[3],
    const uint8_t expected_p1[3],
    uint8_t expected_game_state,
    uint8_t expected_animation)
{
    uint8_t actual_board[16];
    if (!twx_game2048_walls_unchanged(state->cells) ||
        !twx_game2048_extract_playable(state->cells, actual_board) ||
        !same_bytes(actual_board, expected_board, sizeof(actual_board))) {
        (void)printf("ORACLE_MISMATCH: %s board checkpoint\n", name);
        return false;
    }
    if (state->game_state != expected_game_state) {
        (void)printf("ORACLE_MISMATCH: %s state checkpoint\n", name);
        return false;
    }
    if (state->animation_counter != expected_animation) {
        (void)printf("ORACLE_MISMATCH: %s animation checkpoint\n", name);
        return false;
    }
    if (!same_bytes(state->p0_score_bcd, expected_p0, 3u) ||
        !same_bytes(state->p1_score_bcd, expected_p1, 3u)) {
        (void)printf("ORACLE_MISMATCH: %s score checkpoint\n", name);
        return false;
    }
    return true;
}

static bool check_spawn(
    const char *name,
    const twx_game2048_spawn_result *spawn,
    uint8_t expected_before,
    uint8_t expected_index,
    uint8_t expected_offset,
    uint8_t expected_tile)
{
    if (!spawn->attempted || !spawn->inserted ||
        spawn->random_before != expected_before ||
        spawn->relative_index != expected_index ||
        spawn->table_offset != expected_offset ||
        spawn->tile != expected_tile) {
        (void)printf("ORACLE_MISMATCH: %s spawn checkpoint\n", name);
        return false;
    }
    return true;
}

static bool run_fixed_replay(replay_control control)
{
    twx_game2048_source_state state = { 0 };
    twx_game2048_direction direction = TWX_GAME2048_DIRECTION_UP;
    uint8_t mutated_board[16];
    uint8_t mutated_score[3];
    twx_game2048_init_board(state.cells);
    state.random_number = TWX_GAME2048_FIRST_RANDOM;
    state.game_state = TWX_GAME2048_ADDING_RANDOM_TILE;

    twx_game2048_spawn_result spawn = twx_game2048_start_frame(&state);
    if (!check_spawn("G0", &spawn, 1u, 1u, 6u, TWX_GAME2048_TILE_2)) {
        return false;
    }
    if (twx_game2048_poll_joystick(
            &state, TWX_GAME2048_SWCHA_NEUTRAL, &direction) ||
        state.game_state != TWX_GAME2048_WAITING_JOY_PRESS) {
        (void)printf("ORACLE_MISMATCH: G0 release state\n");
        return false;
    }
    memcpy(mutated_board, TWX_GAME2048_REPLAY_G0_BOARD, sizeof(mutated_board));
    if (control == REPLAY_CONTROL_WRONG_BOARD) {
        mutated_board[0] = 1u;
    }
    if (!check_replay_state(
            control == REPLAY_CONTROL_WRONG_BOARD ? "wrong-board" : "G0",
            &state, mutated_board, TWX_GAME2048_REPLAY_P0_SCORE_ZERO,
            TWX_GAME2048_REPLAY_P1_SCORE_ZERO,
            TWX_GAME2048_G0_EXPECTED_STATE,
            TWX_GAME2048_ANIMATION_FRAMES)) {
        return false;
    }

    (void)twx_game2048_start_frame(&state);
    if (!twx_game2048_poll_joystick(
            &state, TWX_GAME2048_SWCHA_RIGHT, &direction) ||
        direction != TWX_GAME2048_DIRECTION_RIGHT) {
        (void)printf("ORACLE_MISMATCH: G1 fixed Right input\n");
        return false;
    }
    const twx_game2048_move_result right =
        twx_game2048_apply_direction(&state, direction);
    if (!right.moved || right.merged ||
        !check_replay_state(
            "G1", &state, TWX_GAME2048_REPLAY_G1_BOARD,
            TWX_GAME2048_REPLAY_P0_SCORE_ZERO,
            TWX_GAME2048_REPLAY_P1_SCORE_ZERO,
            TWX_GAME2048_G1_EXPECTED_STATE,
            TWX_GAME2048_ANIMATION_FRAMES)) {
        if (!right.moved || right.merged) {
            (void)printf("ORACLE_MISMATCH: G1 source move result\n");
        }
        return false;
    }

    for (unsigned frame = 2u; frame <= 12u; ++frame) {
        (void)twx_game2048_start_frame(&state);
        if (twx_game2048_poll_joystick(
                &state, TWX_GAME2048_SWCHA_NEUTRAL, &direction)) {
            (void)printf("ORACLE_MISMATCH: G%u accepted input during animation\n",
                         frame);
            return false;
        }
    }
    if (state.random_number != 14u ||
        state.game_state != TWX_GAME2048_ADDING_RANDOM_TILE ||
        state.animation_counter != 0u) {
        (void)printf("ORACLE_MISMATCH: G12 animation expiry\n");
        return false;
    }

    spawn = twx_game2048_start_frame(&state);
    uint8_t expected_spawn_offset = TWX_GAME2048_G13_SPAWN_OFFSET;
    if (control == REPLAY_CONTROL_WRONG_SPAWN) {
        --expected_spawn_offset;
    }
    if (!check_spawn("G13", &spawn,
                     TWX_GAME2048_G13_RANDOM_BEFORE,
                     TWX_GAME2048_G13_SPAWN_RELATIVE_INDEX,
                     expected_spawn_offset,
                     TWX_GAME2048_TILE_2)) {
        if (control == REPLAY_CONTROL_WRONG_SPAWN) {
            (void)printf("ORACLE_MISMATCH: wrong-spawn expected checkpoint\n");
        }
        return false;
    }
    if (twx_game2048_poll_joystick(
            &state, TWX_GAME2048_SWCHA_NEUTRAL, &direction) ||
        state.game_state != TWX_GAME2048_WAITING_JOY_PRESS) {
        (void)printf("ORACLE_MISMATCH: G13 neutral release\n");
        return false;
    }
    if (!check_replay_state(
            "G13", &state, TWX_GAME2048_REPLAY_G13_BOARD,
            TWX_GAME2048_REPLAY_P0_SCORE_ZERO,
            TWX_GAME2048_REPLAY_P1_SCORE_ZERO,
            TWX_GAME2048_G13_EXPECTED_STATE,
            TWX_GAME2048_G13_EXPECTED_ANIMATION)) {
        return false;
    }

    (void)twx_game2048_start_frame(&state);
    if (!twx_game2048_poll_joystick(
            &state, TWX_GAME2048_SWCHA_UP, &direction) ||
        direction != TWX_GAME2048_DIRECTION_UP) {
        (void)printf("ORACLE_MISMATCH: G14 fixed Up input\n");
        return false;
    }
    const twx_game2048_move_result up =
        twx_game2048_apply_direction(&state, direction);
    if (!up.moved || !up.merged || up.merge_count != 1u ||
        !check_replay_state(
            "G14", &state, TWX_GAME2048_REPLAY_G14_BOARD,
            TWX_GAME2048_REPLAY_P0_SCORE_ZERO,
            TWX_GAME2048_REPLAY_P1_SCORE_ZERO,
            TWX_GAME2048_G14_EXPECTED_STATE,
            TWX_GAME2048_G14_EXPECTED_ANIMATION)) {
        if (!up.moved || !up.merged || up.merge_count != 1u) {
            (void)printf("ORACLE_MISMATCH: G14 merge result\n");
        }
        return false;
    }

    for (unsigned frame = 15u; frame <= 25u; ++frame) {
        (void)twx_game2048_start_frame(&state);
        if (twx_game2048_poll_joystick(
                &state, TWX_GAME2048_SWCHA_NEUTRAL, &direction)) {
            (void)printf("ORACLE_MISMATCH: G%u accepted input during merge animation\n",
                         frame);
            return false;
        }
    }
    if (state.random_number != 27u ||
        state.game_state != TWX_GAME2048_ADDING_RANDOM_TILE ||
        state.animation_counter != TWX_GAME2048_G25_EXPECTED_ANIMATION) {
        (void)printf("ORACLE_MISMATCH: G25 score-commit boundary\n");
        return false;
    }
    memcpy(mutated_score, TWX_GAME2048_REPLAY_P0_SCORE_FOUR,
           sizeof(mutated_score));
    if (control == REPLAY_CONTROL_WRONG_SCORE) {
        mutated_score[2] = 0x05u;
    }
    if (!check_replay_state(
            control == REPLAY_CONTROL_WRONG_SCORE ? "wrong-score" : "G25",
            &state, TWX_GAME2048_REPLAY_G25_BOARD, mutated_score,
            TWX_GAME2048_REPLAY_P1_SCORE_ZERO,
            TWX_GAME2048_G25_EXPECTED_STATE,
            TWX_GAME2048_G25_EXPECTED_ANIMATION)) {
        if (control == REPLAY_CONTROL_WRONG_SCORE) {
            (void)printf("ORACLE_MISMATCH: wrong-score expected checkpoint\n");
        }
        return false;
    }

    spawn = twx_game2048_start_frame(&state);
    if (!check_spawn("G26", &spawn,
                     TWX_GAME2048_G26_RANDOM_BEFORE,
                     11u, 16u, TWX_GAME2048_TILE_2)) {
        return false;
    }
    (void)twx_game2048_poll_joystick(
        &state, TWX_GAME2048_SWCHA_NEUTRAL, &direction);
    if (state.game_state != TWX_GAME2048_WAITING_JOY_PRESS ||
        !check_replay_state(
            "G26", &state, TWX_GAME2048_REPLAY_G26_BOARD,
            TWX_GAME2048_REPLAY_P0_SCORE_FOUR,
            TWX_GAME2048_REPLAY_P1_SCORE_ZERO,
            TWX_GAME2048_G26_EXPECTED_STATE,
            TWX_GAME2048_G26_EXPECTED_ANIMATION)) {
        return false;
    }

    return true;
}

static int run_vectors(void)
{
    if (test_empty_single_and_noop() != 0) {
        return 1;
    }
    if (test_line_merges() != 0) {
        return 1;
    }
    if (test_direction_masks_and_release_gate() != 0) {
        return 1;
    }
    if (test_spawning_boundaries() != 0) {
        return 1;
    }
    if (test_bcd_source_addition() != 0) {
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    replay_control control = REPLAY_CONTROL_NONE;

    if (argc == 2 && strcmp(argv[1], "--wrong-board") == 0) {
        control = REPLAY_CONTROL_WRONG_BOARD;
    } else if (argc == 2 && strcmp(argv[1], "--wrong-spawn") == 0) {
        control = REPLAY_CONTROL_WRONG_SPAWN;
    } else if (argc == 2 && strcmp(argv[1], "--wrong-score") == 0) {
        control = REPLAY_CONTROL_WRONG_SCORE;
    } else if (argc != 1) {
        (void)printf("HARNESS_FAILURE: unknown oracle control\n");
        return 2;
    }

    if (control == REPLAY_CONTROL_NONE && run_vectors() != 0) {
        return 1;
    }
    if (!run_fixed_replay(control)) {
        return 1;
    }
    if (control != REPLAY_CONTROL_NONE) {
        (void)printf("CONTROL_FAILURE: mutated replay expectation was accepted\n");
        return 2;
    }

    (void)puts("GAME2048_ORACLE_PASS: literal source vectors and fixed replay checkpoints");
    return 0;
}
