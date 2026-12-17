#include "route_model.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned twx_beacon_frame_count;

static int fail(const char *message)
{
    fprintf(stderr, "BEACON_MODEL_FAIL: %s\n", message);
    return 0;
}

static int expect_u8(const char *name, uint8_t actual, uint8_t expected)
{
    if (actual != expected) {
        fprintf(stderr, "BEACON_MODEL_FAIL: %s expected=%u actual=%u\n",
                name, (unsigned)expected, (unsigned)actual);
        return 0;
    }
    return 1;
}

static int expect_pixel(const char *name, const twx_beacon_state *state,
                        int x, int y, uint8_t expected)
{
    const uint8_t actual = twx_beacon_color_at(state, x, y);
    if (actual != expected) {
        fprintf(stderr,
                "BEACON_MODEL_FAIL: pixel=%s x=%d y=%d expected=%02x actual=%02x\n",
                name, x, y, (unsigned)expected, (unsigned)actual);
        return 0;
    }
    return 1;
}

static uint8_t step(twx_beacon_state *state, uint8_t buttons, uint8_t reset)
{
    const twx_beacon_input input = {buttons, reset};
    ++twx_beacon_frame_count;
    return twx_beacon_step(state, input);
}

static int state_is_title(const twx_beacon_state *state, uint8_t board_id,
                          uint8_t previous)
{
    return state->board_id == board_id && state->mode == TWX_BEACON_MODE_TITLE &&
           state->cursor == 0 && state->collected == 0 && state->target == 0xFF &&
           state->marker == 0 && state->cue_frames == 0 &&
           state->previous_buttons == previous;
}

static int state_equal(const twx_beacon_state *left,
                       const twx_beacon_state *right)
{
    return left->board_id == right->board_id && left->mode == right->mode &&
           left->cursor == right->cursor && left->collected == right->collected &&
           left->target == right->target && left->marker == right->marker &&
           left->cue_frames == right->cue_frames &&
           left->previous_buttons == right->previous_buttons;
}

static int check_board_literals(uint8_t board_id)
{
    static const uint8_t expected_f6_targets[4] = {3, 1, 9, 14};
    static const uint8_t expected_f6_markers[4] = {0x60, 0x61, 0x62, 0x63};
    static const uint8_t expected_f4_targets[8] = {2, 1, 6, 4, 11, 8, 13, 7};
    static const uint8_t expected_f4_markers[8] = {
        0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47
    };
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const uint8_t *targets = board_id == TWX_BEACON_BOARD_F6_16K
                                 ? expected_f6_targets : expected_f4_targets;
    const uint8_t *markers = board_id == TWX_BEACON_BOARD_F6_16K
                                 ? expected_f6_markers : expected_f4_markers;
    const uint8_t count = board_id == TWX_BEACON_BOARD_F6_16K ? 4 : 8;
    uint8_t index;
    if (board == NULL || !twx_beacon_contract_valid(board_id) ||
        !twx_beacon_route_valid(board_id)) {
        return fail("invalid board row or non-finite route schedule");
    }
    if (board->bank_count != count || board->target_count != count ||
        board->id != board_id ||
        strcmp(board->name, board_id == TWX_BEACON_BOARD_F6_16K
                                ? "f6-16k" : "f4-32k") != 0) {
        return fail("explicit board identity or bank count changed");
    }
    for (index = 0; index < count; ++index) {
        if (board->targets[index] != targets[index] ||
            board->markers[index] != markers[index]) {
            return fail("target or bank marker differs from hand-authored row");
        }
    }
    if (TWX_BEACON_BANK_SIZE != 4096 || TWX_BEACON_CELLS != 16 ||
        TWX_BEACON_CELL_MODE != 0 || TWX_BEACON_CELL_CURSOR != 1 ||
        TWX_BEACON_CELL_COLLECTED != 2 || TWX_BEACON_CELL_TARGET != 3 ||
        TWX_BEACON_CELL_MARKER != 4 || TWX_BEACON_CELL_CUE != 5 ||
        TWX_BEACON_CELL_PREV != 6 || TWX_BEACON_BOOT_BUDGET_CC != 200000 ||
        TWX_BEACON_CHUNK_CC != 4096 || TWX_BEACON_FRAME_CC != 59736 ||
        TWX_BEACON_ACTIVE_READOUT_X != 74 ||
        TWX_BEACON_ACTIVE_READOUT_Y != 35 ||
        TWX_BEACON_ACTIVE_READOUT_WIDTH != 11 ||
        TWX_BEACON_ACTIVE_READOUT_HEIGHT != 5 ||
        TWX_BEACON_ACTIVE_RESERVED_BAND_Y != 52 ||
        TWX_BEACON_ACTIVE_RESERVED_BAND_HEIGHT != 8) {
        return fail("RAM, bank, raster, or bounded boot constants changed");
    }
    return 1;
}

static int check_title_and_input_edges(uint8_t board_id)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    twx_beacon_state state;
    twx_beacon_state before;
    uint8_t event;
    twx_beacon_boot(&state, board_id);
    if (!state_is_title(&state, board_id, 0) ||
        !expect_u8("title mode cell", twx_beacon_ram_cell(&state, 0), 0) ||
        !expect_u8("title cursor cell", twx_beacon_ram_cell(&state, 1), 0) ||
        !expect_u8("title collected cell", twx_beacon_ram_cell(&state, 2), 0) ||
        !expect_u8("title target cell", twx_beacon_ram_cell(&state, 3), 0xFF) ||
        !expect_u8("title marker cell", twx_beacon_ram_cell(&state, 4), 0) ||
        !expect_u8("title cue cell", twx_beacon_ram_cell(&state, 5), 0) ||
        !expect_u8("title input latch", twx_beacon_ram_cell(&state, 6), 0)) {
        return fail("boot title state is not the literal contract state");
    }
    if (!expect_pixel("title heading", &state, 11, TWX_BEACON_TITLE_Y,
                      TWX_BEACON_CODE_SECONDARY) ||
        !expect_pixel("title body", &state, 12, TWX_BEACON_START_Y,
                      TWX_BEACON_CODE_SECONDARY) ||
        !expect_pixel("title negative space", &state, 0, 0,
                      TWX_BEACON_CODE_BLACK) ||
        !expect_pixel("title hides stage", &state, 46, 34,
                      TWX_BEACON_CODE_BLACK) ||
        !expect_pixel("title hides cursor", &state, 16, 80,
                      TWX_BEACON_CODE_BLACK)) {
        return 0;
    }
    if (step(&state, 0, 0) != TWX_BEACON_EVENT_NONE ||
        !state_is_title(&state, board_id, 0)) {
        return fail("neutral title frame changed state");
    }
    event = step(&state, TWX_BEACON_INPUT_FIRE, 0);
    if (event != TWX_BEACON_EVENT_START || state.mode != TWX_BEACON_MODE_ACTIVE ||
        state.cursor != 0 || state.collected != 0 ||
        state.target != board->targets[0] || state.marker != board->markers[0]) {
        return fail("fresh title fire did not start without moving");
    }
    before = state;
    if (step(&state, TWX_BEACON_INPUT_FIRE, 0) != TWX_BEACON_EVENT_NONE ||
        !state_equal(&state, &(twx_beacon_state){
            before.board_id, before.mode, before.cursor, before.collected,
            before.target, before.marker, before.cue_frames,
            TWX_BEACON_INPUT_FIRE})) {
        return fail("held fire changed active state or re-started play");
    }
    if (step(&state, 0, 0) != TWX_BEACON_EVENT_NONE ||
        step(&state, TWX_BEACON_INPUT_FIRE, 0) != TWX_BEACON_EVENT_NONE ||
        state.mode != TWX_BEACON_MODE_ACTIVE || state.cursor != 0) {
        return fail("fire was not inert during active play");
    }
    return 1;
}

static int check_movement_edges_and_clamps(uint8_t board_id)
{
    twx_beacon_state state;
    twx_beacon_state before;
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    uint8_t index;
    twx_beacon_boot(&state, board_id);
    (void)step(&state, TWX_BEACON_INPUT_FIRE, 0);
    before = state;
    (void)step(&state, TWX_BEACON_INPUT_LEFT, 0);
    if (state.cursor != 0) {
        return fail("left clamp failed at cell zero");
    }
    (void)step(&state, TWX_BEACON_INPUT_LEFT, 0);
    if (state.cursor != 0) {
        return fail("held left moved more than once");
    }
    (void)step(&state, 0, 0);
    (void)step(&state, TWX_BEACON_INPUT_LEFT, 0);
    if (state.cursor != 0) {
        return fail("fresh left at cell zero did not clamp");
    }
    twx_beacon_boot(&state, board_id);
    (void)step(&state, TWX_BEACON_INPUT_FIRE, 0);
    before = state;
    (void)step(&state, TWX_BEACON_INPUT_LEFT | TWX_BEACON_INPUT_RIGHT, 0);
    if (state.cursor != before.cursor) {
        return fail("simultaneous directions moved the cursor");
    }
    (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    if (state.cursor != 0) {
        return fail("held direction became fresh while the other was released");
    }
    (void)step(&state, 0, 0);
    (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    if (state.cursor != 1) {
        return fail("release followed by fresh right did not move once");
    }
    for (index = 0; index < 3; ++index) {
        (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    }
    if (state.cursor != 1) {
        return fail("multi-frame held right repeated movement");
    }
    (void)step(&state, 0, 0);
    (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    if (state.cursor != 2) {
        return fail("second fresh right press did not move once");
    }
    /* Move to the first target, then enter stage 2 whose target is left of
     * the retained cursor; that route lets the right clamp be reached without
     * collecting another target on the way. */
    while (state.cursor < board->targets[0]) {
        (void)step(&state, 0, 0);
        (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    }
    if (state.collected == 0) {
        (void)step(&state, 0, 0);
        (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    }
    if (state.collected != 1 || state.target >= state.cursor) {
        return fail("stage 2 target was not left of retained cursor");
    }
    while (state.cursor < 15) {
        (void)step(&state, 0, 0);
        (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    }
    (void)step(&state, 0, 0);
    before = state;
    (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    (void)step(&state, TWX_BEACON_INPUT_RIGHT, 0);
    if (state.cursor != 15 || state.collected != before.collected ||
        state.target != before.target) {
        return fail("right clamp or hold changed stage-2 state at cell 15");
    }
    return 1;
}

static int check_meter(const twx_beacon_state *state, uint8_t count,
                       uint8_t fills, uint8_t top)
{
    const int left = (160 - ((int)count - 1) * 8 - 4) / 2;
    uint8_t slot;
    for (slot = 0; slot < count; ++slot) {
        const int x = left + slot * 8;
        const uint8_t center = slot < fills ? TWX_BEACON_CODE_SECONDARY
                                             : TWX_BEACON_CODE_BLACK;
        if (!expect_pixel("meter outline", state, x, top + 3,
                          TWX_BEACON_CODE_SECONDARY) ||
            !expect_pixel("meter fill", state, x + 1, top + 3, center)) {
            return 0;
        }
    }
    return 1;
}

static int check_active_readout(const twx_beacon_state *state,
                                const twx_beacon_board_contract *board)
{
    /* Phase 21 readout layout: the numerator player occupies x 74-76, the
     * one-pixel ball slash moves two pixels left to x 76-78 (W+4 instead of
     * W+6), and the denominator player occupies x 82-84. Each row is an
     * 11-column bitmask. */
    static const char *const expected_f6[4][5] = {
        {"01001000101", "11001000101", "01010000111", "01100000001", "11100000001"},
        {"11101000101", "00101000101", "11110000111", "10100000001", "11100000001"},
        {"11101000101", "00101000101", "11110000111", "00100000001", "11100000001"},
        {"10101000101", "10101000101", "11110000111", "00100000001", "00100000001"},
    };
    static const char *const expected_f4[8][5] = {
        {"01001000111", "11001000101", "01010000111", "01100000101", "11100000111"},
        {"11101000111", "00101000101", "11110000111", "10100000101", "11100000111"},
        {"11101000111", "00101000101", "11110000111", "00100000101", "11100000111"},
        {"10101000111", "10101000101", "11110000111", "00100000101", "00100000111"},
        {"11101000111", "10001000101", "11110000111", "00100000101", "11100000111"},
        {"11101000111", "10001000101", "11110000111", "10100000101", "11100000111"},
        {"11101000111", "00101000101", "01010000111", "01100000101", "01100000111"},
        {"11101000111", "10101000101", "11110000111", "10100000101", "11100000111"},
    };
    const char *const *expected_rows;
    int x, y;
    if (state->collected >= board->target_count) {
        return fail("active readout stage exceeds the explicit route total");
    }
    expected_rows = board->id == TWX_BEACON_BOARD_F6_16K
                        ? expected_f6[state->collected]
                        : expected_f4[state->collected];
    for (y = 34; y <= 40; ++y) {
        for (x = 0; x < TWX_BEACON_CROP_WIDTH; ++x) {
            uint8_t expected = TWX_BEACON_CODE_BLACK;
            if (y >= 35 && y <= 39 && x >= 74 && x <= 84) {
                const char bit = expected_rows[y - 35][x - 74];
                if (bit == '1') {
                    expected = TWX_BEACON_CODE_SECONDARY;
                } else if (bit != '0' && bit != ' ') {
                    return fail("hand-authored active readout row has invalid width/data");
                }
            }
            if (!expect_pixel("active n/N raster", state, x, y, expected)) {
                return 0;
            }
        }
    }
    for (y = TWX_BEACON_ACTIVE_RESERVED_BAND_Y;
         y < TWX_BEACON_ACTIVE_RESERVED_BAND_Y +
                 TWX_BEACON_ACTIVE_RESERVED_BAND_HEIGHT; ++y) {
        for (x = 0; x < TWX_BEACON_CROP_WIDTH; ++x) {
            if (!expect_pixel("removed active slot band", state, x, y,
                              TWX_BEACON_CODE_BLACK)) {
                return 0;
            }
        }
    }
    return 1;
}

static int check_active_picture(const twx_beacon_state *state,
                                const twx_beacon_board_contract *board)
{
    const int cursor_left = TWX_BEACON_RAIL_LEFT + state->cursor * 4;
    const int cursor_right = TWX_BEACON_RAIL_RIGHT + state->cursor * 4;
    const int target_left = TWX_BEACON_RAIL_LEFT + state->target * 4;
    if (!check_active_readout(state, board) ||
        !expect_pixel("left rail cursor", state, cursor_left, 80,
                      TWX_BEACON_CODE_CURSOR) ||
        !expect_pixel("mirrored rail cursor", state, cursor_right, 80,
                      TWX_BEACON_CODE_CURSOR) ||
        !expect_pixel("current target", state, target_left, 120,
                      TWX_BEACON_CODE_TARGET) ||
        !expect_pixel("rail guide", state, 20, 87,
                      TWX_BEACON_CODE_SECONDARY) ||
        !expect_pixel("active blank", state, 0, 0,
                      TWX_BEACON_CODE_BLACK)) {
        return 0;
    }
    return 1;
}

static int check_pcm_window(const twx_beacon_state *state)
{
    static const uint16_t run_lengths[5] = {76, 116, 112, 116, 36};
    static const uint8_t run_values[5] = {0, 8, 0, 8, 0};
    const uint64_t start = TWX_BEACON_ROW140_START_CC;
    uint16_t sample = 0;
    uint8_t run;
    if (start != UINT64_C(40652) || state->cue_frames != 6 ||
        twx_beacon_audio_register_at(state, 0, TWX_BEACON_AUDIO_AUDC) != 4 ||
        twx_beacon_audio_register_at(state, 0, TWX_BEACON_AUDIO_AUDF) != 0 ||
        twx_beacon_audio_register_at(state, 0, TWX_BEACON_AUDIO_AUDV) != 8 ||
        twx_beacon_audio_register_at(state, 1, TWX_BEACON_AUDIO_AUDC) != 0 ||
        twx_beacon_audio_register_at(state, 1, TWX_BEACON_AUDIO_AUDF) != 0 ||
        twx_beacon_audio_register_at(state, 1, TWX_BEACON_AUDIO_AUDV) != 0) {
        return fail("collection sound-register tuple differs from literal");
    }
    for (run = 0; run < 5; ++run) {
        uint16_t offset;
        for (offset = 0; offset < run_lengths[run]; ++offset) {
            const uint8_t actual0 = twx_beacon_audio_at(state, start + sample, 0);
            const uint8_t actual1 = twx_beacon_audio_at(state, start + sample, 1);
            if (actual0 != run_values[run] || actual1 != 0) {
                fprintf(stderr,
                        "BEACON_MODEL_FAIL: pcm sample=%u guest_clock=%" PRIu64
                        " expected=(%u,0) actual=(%u,%u)\n",
                        (unsigned)sample, start + sample,
                        (unsigned)run_values[run], (unsigned)actual0,
                        (unsigned)actual1);
                return 0;
            }
            ++sample;
        }
    }
    return sample == TWX_BEACON_AUDIO_WINDOW_CC ||
           fail("row-140 PCM run lengths do not total 456 color-clock samples");
}

static int check_cue_decay_and_reset(uint8_t board_id,
                                     const twx_beacon_state *first_collection)
{
    twx_beacon_state state = *first_collection;
    twx_beacon_state reset_state;
    uint8_t remaining;
    for (remaining = 5; remaining != 0xFF; --remaining) {
        const uint8_t event = step(&state, 0, 0);
        if (event != TWX_BEACON_EVENT_NONE || state.cue_frames != remaining ||
            state.mode != TWX_BEACON_MODE_ACTIVE ||
            twx_beacon_audio_at(&state, (TWX_BEACON_ROW140_START_CC + UINT64_C(76)), 0) !=
                (remaining != 0 ? 8 : 0)) {
            return fail("six-frame cue failed its no-collection decay");
        }
        if (remaining == 0) {
            break;
        }
    }
    if (state.cue_frames != 0 ||
        twx_beacon_audio_register_at(&state, 0, TWX_BEACON_AUDIO_AUDV) != 0 ||
        twx_beacon_audio_at(&state, (TWX_BEACON_ROW140_START_CC + UINT64_C(76)), 0) != 0 ||
        twx_beacon_audio_at(&state, (TWX_BEACON_ROW140_START_CC + UINT64_C(76)), 1) != 0) {
        return fail("cue tail was not silent after six frames");
    }
    reset_state = *first_collection;
    if (step(&reset_state, TWX_BEACON_INPUT_RIGHT | TWX_BEACON_INPUT_FIRE, 1) !=
            TWX_BEACON_EVENT_RESET ||
        !state_is_title(&reset_state, board_id,
                        TWX_BEACON_INPUT_RIGHT | TWX_BEACON_INPUT_FIRE) ||
        twx_beacon_audio_at(&reset_state, (TWX_BEACON_ROW140_START_CC + UINT64_C(76)), 0) != 0) {
        return fail("guest Reset during cue did not return to silent title");
    }
    if (step(&reset_state, TWX_BEACON_INPUT_RIGHT | TWX_BEACON_INPUT_FIRE, 0) !=
            TWX_BEACON_EVENT_NONE || reset_state.mode != TWX_BEACON_MODE_TITLE) {
        return fail("Reset did not latch held controls");
    }
    (void)step(&reset_state, 0, 0);
    if (step(&reset_state, TWX_BEACON_INPUT_FIRE, 0) != TWX_BEACON_EVENT_START ||
        reset_state.mode != TWX_BEACON_MODE_ACTIVE || reset_state.cursor != 0 ||
        reset_state.collected != 0) {
        return fail("fresh start after Reset did not restart stage one");
    }
    return 1;
}

static int check_first_collection_anchor(const twx_beacon_state *actual,
                                          uint8_t board_id,
                                          const char *wrong_control)
{
    const twx_beacon_first_collection_anchor *anchor =
        &twx_beacon_first_collection_anchors[board_id];
    uint8_t expected_cursor = anchor->cursor;
    uint8_t index;
    uint8_t expected_mismatch = 0;
    if (wrong_control != NULL && strcmp(wrong_control, "state") == 0 &&
        board_id == TWX_BEACON_BOARD_F6_16K) {
        ++expected_cursor;
    }
    if (actual->board_id != anchor->board_id || actual->mode != anchor->mode ||
        actual->cursor != expected_cursor || actual->collected != anchor->collected ||
        actual->target != anchor->target || actual->marker != anchor->marker ||
        actual->cue_frames != anchor->cue_frames) {
        if (wrong_control != NULL && strcmp(wrong_control, "state") == 0 &&
            board_id == TWX_BEACON_BOARD_F6_16K && actual->cursor == anchor->cursor &&
            actual->mode == anchor->mode && actual->collected == anchor->collected &&
            actual->target == anchor->target && actual->marker == anchor->marker &&
            actual->cue_frames == anchor->cue_frames) {
            fprintf(stderr,
                    "ORACLE_MISMATCH: beacon state field=cursor expected=%u actual=%u\n",
                    (unsigned)expected_cursor, (unsigned)actual->cursor);
            return 2;
        }
        return fail("first-collection state differs from hand-derived tuple");
    }
    for (index = 0; index < anchor->pixel_count; ++index) {
        const uint8_t expected = wrong_control != NULL &&
                                         strcmp(wrong_control, "raster") == 0 &&
                                         board_id == TWX_BEACON_BOARD_F6_16K && index == 0
                                     ? TWX_BEACON_CODE_TARGET
                                     : anchor->pixels[index].color;
        const uint8_t color = twx_beacon_color_at(actual, anchor->pixels[index].x,
                                                   anchor->pixels[index].y);
        if (color != expected) {
            if (wrong_control != NULL && strcmp(wrong_control, "raster") == 0 &&
                board_id == TWX_BEACON_BOARD_F6_16K && index == 0 &&
                color == anchor->pixels[index].color) {
                fprintf(stderr,
                        "ORACLE_MISMATCH: beacon raster field=first_collection_pixel "
                        "expected=%02x actual=%02x\n",
                        (unsigned)expected, (unsigned)color);
                return 2;
            }
            return fail("first-collection raster differs from literal pixel anchor");
        }
    }
    for (index = 0; index < anchor->audio_count; ++index) {
        const uint8_t expected = wrong_control != NULL &&
                                         strcmp(wrong_control, "pcm") == 0 &&
                                         board_id == TWX_BEACON_BOARD_F6_16K && index == 1
                                     ? 0 : anchor->audio[index].channel0;
        const uint64_t clock = TWX_BEACON_ROW140_START_CC +
                               anchor->audio[index].relative_cc;
        const uint8_t actual0 = twx_beacon_audio_at(actual, clock, 0);
        const uint8_t actual1 = twx_beacon_audio_at(actual, clock, 1);
        if (actual0 != expected || actual1 != anchor->audio[index].channel1) {
            if (wrong_control != NULL && strcmp(wrong_control, "pcm") == 0 &&
                board_id == TWX_BEACON_BOARD_F6_16K && index == 1 &&
                actual0 == anchor->audio[index].channel0 && actual1 == 0) {
                fprintf(stderr,
                        "ORACLE_MISMATCH: beacon pcm field=row140_sample "
                        "expected=%u actual=%u\n",
                        (unsigned)expected, (unsigned)actual0);
                return 2;
            }
            return fail("first-collection PCM differs from literal sample anchor");
        }
    }
    (void)expected_mismatch;
    return 1;
}

static int play_route(uint8_t board_id, twx_beacon_state *first_collection)
{
    const twx_beacon_board_contract *board = twx_beacon_board(board_id);
    const twx_beacon_route_leg *legs;
    const uint8_t count = board->target_count;
    const uint8_t leg_count = count;
    twx_beacon_state state;
    unsigned route_frames = 0;
    uint8_t leg_index;
    twx_beacon_boot(&state, board_id);
    if (step(&state, 0, 0) != TWX_BEACON_EVENT_NONE ||
        step(&state, TWX_BEACON_INPUT_FIRE, 0) != TWX_BEACON_EVENT_START) {
        return fail("authored route did not start from title");
    }
    route_frames += 2;
    if (board_id == TWX_BEACON_BOARD_F6_16K) {
        legs = twx_beacon_f6_route;
    } else {
        legs = twx_beacon_f4_route;
    }
    if (!check_active_picture(&state, board)) {
        return 0;
    }
    for (leg_index = 0; leg_index < leg_count; ++leg_index) {
        const twx_beacon_route_leg leg = legs[leg_index];
        uint8_t pulse;
        if (state.mode != TWX_BEACON_MODE_ACTIVE || state.collected != leg_index ||
            state.target != board->targets[leg_index] ||
            state.marker != board->markers[leg_index] ||
            !check_active_picture(&state, board)) {
            return fail("stage arrival did not expose its explicit target and marker");
        }
        for (pulse = 0; pulse < leg.pulses; ++pulse) {
            const uint8_t previous_cursor = state.cursor;
            const uint8_t final_pulse = (uint8_t)(pulse + 1 == leg.pulses);
            const uint8_t expected_event = final_pulse
                ? (leg_index + 1 == leg_count ? TWX_BEACON_EVENT_COMPLETE
                                              : TWX_BEACON_EVENT_COLLECT)
                : TWX_BEACON_EVENT_NONE;
            const uint8_t event = step(&state, leg.direction, 0);
            const uint8_t expected_cursor = leg.direction == TWX_BEACON_INPUT_RIGHT
                                                ? (uint8_t)(previous_cursor + 1)
                                                : (uint8_t)(previous_cursor - 1);
            ++route_frames;
            if (state.cursor != expected_cursor || event != expected_event) {
                return fail("route pulse skipped, repeated, or missed a target");
            }
            if (final_pulse) {
                if (state.collected != (uint8_t)(leg_index + 1) ||
                    state.cue_frames != TWX_BEACON_CUE_FRAMES ||
                    state.cursor != board->targets[leg_index]) {
                    return fail("collection did not advance exactly one stage");
                }
                if (leg_index == 0) {
                    *first_collection = state;
                }
                if (leg_index + 1 == leg_count) {
                    if (state.mode != TWX_BEACON_MODE_COMPLETE ||
                        state.target != 0xFF || state.marker != board->markers[count - 1]) {
                        return fail("terminal state lost final marker or cursor");
                    }
                } else if (state.target != board->targets[leg_index + 1] ||
                           state.marker != board->markers[leg_index + 1]) {
                    return fail("stage advance did not switch target and marker together");
                }
            }
            (void)step(&state, 0, 0);
            ++route_frames;
        }
    }
    if (route_frames > TWX_BEACON_MAX_ROUTE_FRAMES ||
        state.mode != TWX_BEACON_MODE_COMPLETE || state.collected != count ||
        state.target != 0xFF || state.marker != board->markers[count - 1] ||
        state.cursor != board->targets[count - 1] ||
        !check_meter(&state, count, count, TWX_BEACON_TERMINAL_METER_Y) ||
        !expect_pixel("terminal label", &state, 36, TWX_BEACON_COMPLETE_Y,
                      TWX_BEACON_CODE_TARGET) ||
        !expect_pixel("terminal removes cursor", &state, 16 + state.cursor * 4, 90,
                      TWX_BEACON_CODE_BLACK) ||
        !expect_pixel("terminal removes target", &state, 16 + state.cursor * 4, 120,
                      TWX_BEACON_CODE_BLACK)) {
        return fail("terminal screen, meter, or declared route bound failed");
    }
    {
        twx_beacon_state complete = state;
        uint8_t index;
        for (index = 0; index < 5; ++index) {
            (void)step(&complete, 0, 0);
        }
        if (complete.mode != TWX_BEACON_MODE_COMPLETE || complete.collected != count ||
            complete.cursor != board->targets[count - 1] || complete.cue_frames != 0) {
            return fail("completion changed while the final cue expired");
        }
        if (step(&complete, TWX_BEACON_INPUT_FIRE, 0) != TWX_BEACON_EVENT_NONE ||
            complete.mode != TWX_BEACON_MODE_COMPLETE ||
            complete.collected != count) {
            return fail("Space changed terminal state");
        }
        if (step(&complete, TWX_BEACON_INPUT_FIRE, 1) != TWX_BEACON_EVENT_RESET ||
            !state_is_title(&complete, board_id, TWX_BEACON_INPUT_FIRE) ||
            twx_beacon_audio_at(&complete, (TWX_BEACON_ROW140_START_CC + UINT64_C(76)), 0) != 0) {
            return fail("Reset after completion did not restore silent title");
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    const char *wrong_control = NULL;
    twx_beacon_state first[TWX_BEACON_BOARD_COUNT];
    int board;
    int expected_control = 0;
    if (argc == 2 && strcmp(argv[1], "--wrong-state") == 0) {
        wrong_control = "state";
    } else if (argc == 2 && strcmp(argv[1], "--wrong-raster") == 0) {
        wrong_control = "raster";
    } else if (argc == 2 && strcmp(argv[1], "--wrong-pcm") == 0) {
        wrong_control = "pcm";
    } else if (argc != 1) {
        fprintf(stderr, "usage: %s [--wrong-state|--wrong-raster|--wrong-pcm]\n",
                argv[0]);
        return 2;
    }
    if (twx_beacon_board(TWX_BEACON_BOARD_COUNT) != NULL ||
        twx_beacon_contract_valid(TWX_BEACON_BOARD_COUNT) ||
        twx_beacon_route_valid(TWX_BEACON_BOARD_COUNT)) {
        return fail("invalid board id was accepted");
    }
    for (board = 0; board < TWX_BEACON_BOARD_COUNT; ++board) {
        if (!check_board_literals((uint8_t)board) ||
            !check_title_and_input_edges((uint8_t)board) ||
            !check_movement_edges_and_clamps((uint8_t)board) ||
            !play_route((uint8_t)board, &first[board]) ||
            !check_pcm_window(&first[board]) ||
            !check_cue_decay_and_reset((uint8_t)board, &first[board])) {
            return 1;
        }
    }
    for (board = 0; board < TWX_BEACON_BOARD_COUNT; ++board) {
        const int result = check_first_collection_anchor(&first[board],
                                                          (uint8_t)board,
                                                          wrong_control);
        if (result == 0) {
            return 1;
        }
        if (result == 2) {
            expected_control = 1;
            break;
        }
    }
    if (wrong_control != NULL && expected_control == 0) {
        return fail("negative control failed to perturb its expected literal");
    }
    if (wrong_control == NULL) {
        puts("BEACON_MODEL_PASS: f6-16k and f4-32k routes, raster and PCM anchors");
    }
    return 0;
}
