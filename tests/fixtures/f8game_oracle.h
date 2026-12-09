#ifndef TWX_F8GAME_ORACLE_H
#define TWX_F8GAME_ORACLE_H

#include "f8game_expectations.h"

#include <stddef.h>
#include <stdint.h>

/* Reference model of the f8game rules. It is written from the rules prose and
 * the picture contract of f8game_expectations.h only; it knows nothing of the
 * guest's instruction sequence, of any emulator interface or of any output an
 * emulator produced. Every function is pure and bounded. */

typedef struct twx_f8game_state {
    uint8_t mode;
    uint8_t pos;
    uint8_t target;
    uint8_t score;
    uint8_t rng;
    uint8_t frame;
    uint8_t delay;
    uint8_t sound;
    uint8_t lastb;
    uint8_t speed;
    uint8_t logicbank;
    uint8_t pickbank;
    uint8_t drawbank;
} twx_f8game_state;

typedef struct twx_f8game_input {
    uint8_t right;
    uint8_t left;
    uint8_t fire;
    uint8_t reset;
    uint8_t select;
} twx_f8game_input;

/* State after the guest's Reset code, before the first call. */
static inline twx_f8game_state twx_f8game_boot(void)
{
    twx_f8game_state state = {0};

    state.lastb = 0xFFu;
    state.target = 3u;
    state.rng = 0xA5u;
    state.speed = 3u;
    return state;
}

/* One Galois LFSR step: shift right, exclusive-or $B8 when a 1 was shifted
 * out. */
static inline uint8_t twx_f8game_lfsr_step(uint8_t value)
{
    const uint8_t out = (uint8_t)(value & 1u);

    value = (uint8_t)(value >> 1);
    if (out != 0u) {
        value = (uint8_t)(value ^ 0xB8u);
    }
    return value;
}

/* The SWCHB value the input produces: unused lines high, Reset on D0 and
 * Select on D1, both active low. */
static inline uint8_t twx_f8game_switches(const twx_f8game_input *input)
{
    uint8_t value = 0xFFu;

    if (input->reset != 0u) {
        value = (uint8_t)(value & 0xFEu);
    }
    if (input->select != 0u) {
        value = (uint8_t)(value & 0xFDu);
    }
    return value;
}

/* One frame: the kernel records its bank, then the logic call runs. */
static inline void twx_f8game_step(twx_f8game_state *state,
                                   const twx_f8game_input *input)
{
    const uint8_t swchb = twx_f8game_switches(input);
    uint8_t moved = 0u;

    state->drawbank = TWX_F8GAME_SIG_BANK1;
    state->frame = (uint8_t)(state->frame + 1u);
    state->logicbank = TWX_F8GAME_SIG_BANK0;
    if ((swchb & 0x01u) == 0u) {
        state->mode = 0u;
        state->pos = 0u;
        state->target = 3u;
        state->score = 0u;
        state->rng = 0xA5u;
        state->delay = 0u;
        state->sound = 0u;
        state->speed = 3u;
        state->lastb = swchb;
        return;
    }
    if ((swchb & 0x02u) == 0u && (state->lastb & 0x02u) != 0u) {
        state->speed = (uint8_t)(state->speed ^ 0x02u);
    }
    state->lastb = swchb;
    if (state->mode == 0u) {
        if (input->fire != 0u) {
            state->mode = 1u;
        }
        return;
    }
    if (state->sound != 0u) {
        state->sound = (uint8_t)(state->sound - 1u);
    }
    if (state->delay != 0u) {
        state->delay = (uint8_t)(state->delay - 1u);
        return;
    }
    if (input->right != 0u && state->pos < 15u) {
        state->pos = (uint8_t)(state->pos + 1u);
        moved = 1u;
    } else if (input->left != 0u && state->pos > 0u) {
        state->pos = (uint8_t)(state->pos - 1u);
        moved = 1u;
    }
    if (moved == 0u) {
        return;
    }
    state->delay = state->speed;
    if (state->pos == state->target) {
        state->score = (uint8_t)(state->score + 1u);
        state->sound = 6u;
        state->pickbank = TWX_F8GAME_SIG_BANK1;
        state->rng = twx_f8game_lfsr_step(state->rng);
        state->target = (uint8_t)((state->pos + 1u + (state->rng & 7u)) & 15u);
    }
}

/* The logical input in effect at a call; neutral beyond the script. */
static inline void twx_f8game_script_input(unsigned call,
                                           twx_f8game_input *out)
{
    const uint8_t bits = call < TWX_F8GAME_SCRIPT_CALLS
        ? twx_f8game_script[call] : 0u;

    out->right = (bits & TWX_F8GAME_IN_RIGHT) != 0u;
    out->left = (bits & TWX_F8GAME_IN_LEFT) != 0u;
    out->fire = (bits & TWX_F8GAME_IN_FIRE) != 0u;
    out->select = (bits & TWX_F8GAME_IN_SELECT) != 0u;
    out->reset = (bits & TWX_F8GAME_IN_RESET) != 0u;
}

/* The thirteen cells in the order of f8game_contract.h. */
static inline void twx_f8game_cell_image(const twx_f8game_state *state,
                                         uint8_t out[TWX_F8GAME_CELL_COUNT])
{
    out[TWX_F8GAME_CELL_MODE] = state->mode;
    out[TWX_F8GAME_CELL_POS] = state->pos;
    out[TWX_F8GAME_CELL_TARGET] = state->target;
    out[TWX_F8GAME_CELL_SCORE] = state->score;
    out[TWX_F8GAME_CELL_RNG] = state->rng;
    out[TWX_F8GAME_CELL_FRAME] = state->frame;
    out[TWX_F8GAME_CELL_DELAY] = state->delay;
    out[TWX_F8GAME_CELL_SOUND] = state->sound;
    out[TWX_F8GAME_CELL_LASTB] = state->lastb;
    out[TWX_F8GAME_CELL_SPEED] = state->speed;
    out[TWX_F8GAME_CELL_LOGICBANK] = state->logicbank;
    out[TWX_F8GAME_CELL_PICKBANK] = state->pickbank;
    out[TWX_F8GAME_CELL_DRAWBANK] = state->drawbank;
}

/* Raw color code of the picture sample at kernel line 0..191 and picture x
 * 0..159, from the band, cell and color rules. */
static inline uint8_t twx_f8game_expected_color(const twx_f8game_state *state,
                                                unsigned kernel_line,
                                                unsigned x)
{
    const uint8_t background = state->mode == 0u
        ? TWX_F8GAME_CODE_TITLE_BG : TWX_F8GAME_CODE_BLACK;
    const unsigned pixel = (x % 80u) / 4u;
    unsigned cell;

    if (pixel < 4u) {
        return background;
    }
    cell = pixel - 4u;
    if (kernel_line < 32u) {
        return (cell < 8u && ((state->score >> (7u - cell)) & 1u) != 0u)
            ? TWX_F8GAME_CODE_SCORE : background;
    }
    if (kernel_line >= 48u && kernel_line < 96u) {
        return cell == state->pos ? TWX_F8GAME_CODE_PLAYER : background;
    }
    if (kernel_line >= 112u && kernel_line < 160u) {
        return cell == state->target ? TWX_F8GAME_CODE_TARGET : background;
    }
    return background;
}

/* Audio is active during a frame whose state has SOUND nonzero. */
static inline int twx_f8game_audio_active(const twx_f8game_state *state)
{
    return state->sound != 0u;
}

#endif
