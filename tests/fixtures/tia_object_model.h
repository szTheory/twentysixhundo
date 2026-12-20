#ifndef TWX_TIA_OBJECT_MODEL_H
#define TWX_TIA_OBJECT_MODEL_H

#include <stddef.h>
#include <stdint.h>

/* Independent, header-only reference model of the Atari 2600 TIA object
 * subsystem: players, missiles, the ball, playfield priority and the fifteen
 * collision pairs. It is written from the documented hardware rules (Stella
 * Programmer's Guide; Andrew Towers, TIA Hardware Notes v1.0; dbhq and 2k6
 * timing notes) and the frozen values in 19-RESEARCH.md. It knows nothing of
 * the project's emulator interface, of src/tia.c, or of any output an emulator
 * produced, and it includes no project header.
 *
 * The model deliberately owns a 40-count by 4-clock counter and explicit
 * new/old GRP and ENABL latches. That shape differs from the implementation's
 * phase/motion state so that a transcription error cannot hide behind a shared
 * representation.
 *
 * Caller contract: apply the writes for a color clock, call
 * twx_tia_model_sample_at, then call twx_tia_model_tick once. Positions and
 * counters advance only in tick. */

#define TWX_TIA_MODEL_CLOCKS_PER_LINE 228u
#define TWX_TIA_MODEL_HBLANK_CLOCKS 68u
#define TWX_TIA_MODEL_COMB_CLOCKS 76u
#define TWX_TIA_MODEL_VISIBLE_CLOCKS 160u
#define TWX_TIA_MODEL_COUNT_MAX 40u
#define TWX_TIA_MODEL_QUARTER_MAX 4u
#define TWX_TIA_MODEL_NONE 0xFFu

/* TIA write addresses used by the object contract. */
enum {
    TWX_TIA_REG_VBLANK = 0x01,
    TWX_TIA_REG_NUSIZ0 = 0x04,
    TWX_TIA_REG_NUSIZ1 = 0x05,
    TWX_TIA_REG_COLUP0 = 0x06,
    TWX_TIA_REG_COLUP1 = 0x07,
    TWX_TIA_REG_COLUPF = 0x08,
    TWX_TIA_REG_COLUBK = 0x09,
    TWX_TIA_REG_CTRLPF = 0x0A,
    TWX_TIA_REG_REFP0 = 0x0B,
    TWX_TIA_REG_REFP1 = 0x0C,
    TWX_TIA_REG_PF0 = 0x0D,
    TWX_TIA_REG_PF1 = 0x0E,
    TWX_TIA_REG_PF2 = 0x0F,
    TWX_TIA_REG_RESP0 = 0x10,
    TWX_TIA_REG_RESP1 = 0x11,
    TWX_TIA_REG_RESM0 = 0x12,
    TWX_TIA_REG_RESM1 = 0x13,
    TWX_TIA_REG_RESBL = 0x14,
    TWX_TIA_REG_GRP0 = 0x1B,
    TWX_TIA_REG_GRP1 = 0x1C,
    TWX_TIA_REG_ENAM0 = 0x1D,
    TWX_TIA_REG_ENAM1 = 0x1E,
    TWX_TIA_REG_ENABL = 0x1F,
    TWX_TIA_REG_HMP0 = 0x20,
    TWX_TIA_REG_HMP1 = 0x21,
    TWX_TIA_REG_HMM0 = 0x22,
    TWX_TIA_REG_HMM1 = 0x23,
    TWX_TIA_REG_HMB = 0x24,
    TWX_TIA_REG_VDELP0 = 0x25,
    TWX_TIA_REG_VDELP1 = 0x26,
    TWX_TIA_REG_VDELBL = 0x27,
    TWX_TIA_REG_RESMP0 = 0x28,
    TWX_TIA_REG_RESMP1 = 0x29,
    TWX_TIA_REG_HMOVE = 0x2A,
    TWX_TIA_REG_HMCLR = 0x2B,
    TWX_TIA_REG_CXCLR = 0x2C,
    TWX_TIA_REG_CXM0P = 0x30,
    TWX_TIA_REG_CXM1P = 0x31,
    TWX_TIA_REG_CXP0FB = 0x32,
    TWX_TIA_REG_CXP1FB = 0x33,
    TWX_TIA_REG_CXM0FB = 0x34,
    TWX_TIA_REG_CXM1FB = 0x35,
    TWX_TIA_REG_CXBLPF = 0x36,
    TWX_TIA_REG_CXPPMM = 0x37
};

/* NUSIZ D2:D0 player copy modes. */
enum {
    TWX_TIA_NUSIZ_ONE_COPY = 0,
    TWX_TIA_NUSIZ_TWO_CLOSE = 1,
    TWX_TIA_NUSIZ_TWO_MEDIUM = 2,
    TWX_TIA_NUSIZ_THREE_CLOSE = 3,
    TWX_TIA_NUSIZ_TWO_WIDE = 4,
    TWX_TIA_NUSIZ_DOUBLE_WIDTH = 5,
    TWX_TIA_NUSIZ_THREE_MEDIUM = 6,
    TWX_TIA_NUSIZ_QUAD_WIDTH = 7
};

/* Collision-mask bit indices. The mask is the model's own ordering; reads map
 * it onto the eight CX registers below. */
enum {
    TWX_TIA_COLLISION_P0_P1 = 0,
    TWX_TIA_COLLISION_P0_M0 = 1,
    TWX_TIA_COLLISION_P0_M1 = 2,
    TWX_TIA_COLLISION_P0_BL = 3,
    TWX_TIA_COLLISION_P0_PF = 4,
    TWX_TIA_COLLISION_P1_M0 = 5,
    TWX_TIA_COLLISION_P1_M1 = 6,
    TWX_TIA_COLLISION_P1_BL = 7,
    TWX_TIA_COLLISION_P1_PF = 8,
    TWX_TIA_COLLISION_M0_M1 = 9,
    TWX_TIA_COLLISION_M0_BL = 10,
    TWX_TIA_COLLISION_M0_PF = 11,
    TWX_TIA_COLLISION_M1_BL = 12,
    TWX_TIA_COLLISION_M1_PF = 13,
    TWX_TIA_COLLISION_BL_PF = 14,
    TWX_TIA_COLLISION_COUNT = 15
};

/* Object class used by the priority tiers. */
enum {
    TWX_TIA_TIER_BACKGROUND = 0,
    TWX_TIA_TIER_PF_BALL = 1,
    TWX_TIA_TIER_P1_M1 = 2,
    TWX_TIA_TIER_P0_M0 = 3
};

typedef struct twx_tia_model_state {
    uint16_t clock; /* 0..227 color clock within the line */
    uint8_t count;  /* 0..39 visible 4-clock counts */
    uint8_t quarter; /* 0..3 phase within the count */
    uint8_t comb;   /* HMOVE comb extends HBLANK this line */
    uint8_t vblank; /* VBLANK D1: blanking and collision gate */

    uint8_t nusiz0;
    uint8_t nusiz1;
    uint8_t ctrlpf;
    uint8_t refp0;
    uint8_t refp1;
    uint8_t vdelp0;
    uint8_t vdelp1;
    uint8_t vdelbl;

    uint8_t grp0;     /* displayed (old) player 0 latch */
    uint8_t grp1;     /* displayed (old) player 1 latch */
    uint8_t grp0_new; /* pending new player 0 latch */
    uint8_t grp1_new; /* pending new player 1 latch */
    uint8_t enabl;    /* displayed (old) ball enable */
    uint8_t enabl_new; /* pending new ball enable */
    uint8_t enam0;
    uint8_t enam1;
    uint8_t resmp0; /* RESMP0 D1: the missile is hidden and locked */
    uint8_t resmp1;

    uint8_t pf0;
    uint8_t pf1;
    uint8_t pf2;
    uint8_t colup0;
    uint8_t colup1;
    uint8_t colupf;
    uint8_t colubk;

    uint8_t hmp0;
    uint8_t hmp1;
    uint8_t hmm0;
    uint8_t hmm1;
    uint8_t hmb;

    int16_t x0;
    int16_t x1;
    int16_t xm0;
    int16_t xm1;
    int16_t xb;

    uint16_t collisions;

    uint8_t pending_hmove; /* a k=75/76 HMOVE applied at the next line */
    uint8_t pending_hmp0;
    uint8_t pending_hmp1;
    uint8_t pending_hmm0;
    uint8_t pending_hmm1;
    uint8_t pending_hmb;
} twx_tia_model_state;

typedef struct twx_tia_model_sample {
    uint8_t color;      /* raw seven-bit color code emitted at this clock */
    uint8_t tier;       /* winning class: 0 bg, 1 pf/ball, 2 p1/m1, 3 p0/m0 */
    uint8_t blank;      /* HBLANK, comb blanking or VBLANK */
    uint8_t count;      /* observable 40-count counter */
    uint8_t quarter;    /* observable quarter phase */
    uint16_t collisions; /* latched collision mask including this clock */
} twx_tia_model_sample;

static inline uint8_t twx_tia_model_hblank_clocks(
    const twx_tia_model_state *state)
{
    if (state == NULL) {
        return (uint8_t)TWX_TIA_MODEL_HBLANK_CLOCKS;
    }
    return state->comb != 0u ? (uint8_t)TWX_TIA_MODEL_COMB_CLOCKS
                             : (uint8_t)TWX_TIA_MODEL_HBLANK_CLOCKS;
}

static inline int16_t twx_tia_model_wrap_x(int16_t value)
{
    while (value < 0) {
        value = (int16_t)(value + (int16_t)TWX_TIA_MODEL_VISIBLE_CLOCKS);
    }
    while (value >= (int16_t)TWX_TIA_MODEL_VISIBLE_CLOCKS) {
        value = (int16_t)(value - (int16_t)TWX_TIA_MODEL_VISIBLE_CLOCKS);
    }
    return value;
}

/* Power-on/reset state is policy: every object starts at x=0, the background
 * code is zero, VBLANK is clear and the counter is at count 0, quarter 0. */
static inline void twx_tia_model_reset(twx_tia_model_state *state)
{
    if (state == NULL) {
        return;
    }
    *state = (twx_tia_model_state){0};
}

/* RESP/RESM/RESBL replant the shared 40-count counter and the object position.
 * The armed first-pixel latencies are the frozen documented values. The W=69
 * measured exception applies only to a one-clock player. */
static inline void twx_tia_model_replant(twx_tia_model_state *state,
                                         int16_t *position,
                                         uint8_t visible_latency,
                                         uint8_t blank_latency,
                                         uint8_t one_clock_player)
{
    const uint8_t blank_end = twx_tia_model_hblank_clocks(state);
    int16_t start;

    if (state->clock < (uint16_t)blank_end) {
        start = (int16_t)((int16_t)blank_end + (int16_t)blank_latency -
                          (int16_t)TWX_TIA_MODEL_HBLANK_CLOCKS);
    } else {
        start = (int16_t)((int16_t)state->clock + (int16_t)visible_latency -
                          (int16_t)TWX_TIA_MODEL_HBLANK_CLOCKS);
        if (one_clock_player != 0u && state->clock == 69u) {
            start = 7; /* measured normal-line exception, player 1x only */
        }
    }
    if (start < 0) {
        start = 0;
    }
    if (start >= (int16_t)TWX_TIA_MODEL_VISIBLE_CLOCKS) {
        start = (int16_t)(TWX_TIA_MODEL_VISIBLE_CLOCKS - 1u);
    }
    *position = start;
    state->count = 0;
    state->quarter = (uint8_t)(start & 3);
}

/* HMxx nibbles are two's complement: 0..7 move left, 8..15 move right.
 * Return the leftward displacement, so a negative value moves right. */
static inline int16_t twx_tia_model_hm_delta(uint8_t nibble)
{
    const int16_t value = (int16_t)(nibble & 0x0Fu);
    return (int16_t)(value < 8 ? value : value - 16);
}

static inline void twx_tia_model_apply_hmove(twx_tia_model_state *state,
                                             uint8_t early)
{
    const int16_t hm0 = twx_tia_model_hm_delta((uint8_t)(state->hmp0 >> 4));
    const int16_t hm1 = twx_tia_model_hm_delta((uint8_t)(state->hmp1 >> 4));
    const int16_t hmm0 = twx_tia_model_hm_delta((uint8_t)(state->hmm0 >> 4));
    const int16_t hmm1 = twx_tia_model_hm_delta((uint8_t)(state->hmm1 >> 4));
    const int16_t hmb = twx_tia_model_hm_delta((uint8_t)(state->hmb >> 4));
    const int16_t extra = early != 0u ? 0 : 8;

    state->x0 = twx_tia_model_wrap_x(
        (int16_t)(state->x0 - (hm0 + extra)));
    state->x1 = twx_tia_model_wrap_x(
        (int16_t)(state->x1 - (hm1 + extra)));
    state->xm0 = twx_tia_model_wrap_x(
        (int16_t)(state->xm0 - (hmm0 + extra)));
    state->xm1 = twx_tia_model_wrap_x(
        (int16_t)(state->xm1 - (hmm1 + extra)));
    state->xb = twx_tia_model_wrap_x(
        (int16_t)(state->xb - (hmb + extra)));

    if (early != 0u) {
        state->comb = 1;
    }
}

/* RESMP D1 hides and locks the missile to its player. On the stored-bit 1 to
 * new-bit 0 edge the missile position becomes the player's position +4 (1x),
 * +6 (2x) or +10 (4x) from the player's NUSIZ width mode. The model stores
 * positions directly, so the release is a single bounded assignment; a 1-to-1
 * or 0-to-1 write never plants. */
static inline void twx_tia_model_resmp_write(int16_t *position,
                                             uint8_t previous_bit,
                                             uint8_t new_bit,
                                             int16_t player_x,
                                             uint8_t player_nusiz)
{
    const uint8_t mode = (uint8_t)(player_nusiz & 7u);
    const int16_t offset = mode == TWX_TIA_NUSIZ_DOUBLE_WIDTH ? 6
                         : (mode == TWX_TIA_NUSIZ_QUAD_WIDTH ? 10 : 4);

    if (previous_bit != 0u && new_bit == 0u) {
        *position = twx_tia_model_wrap_x((int16_t)(player_x + offset));
    }
}

static inline void twx_tia_model_write(twx_tia_model_state *state, uint8_t reg,
                                       uint8_t value)
{
    if (state == NULL || reg > 0x3Fu) {
        return;
    }
    switch (reg) {
    case TWX_TIA_REG_VBLANK:
        state->vblank = (uint8_t)((value >> 1) & 1u);
        break;
    case TWX_TIA_REG_NUSIZ0:
        state->nusiz0 = (uint8_t)(value & 0x3Fu);
        break;
    case TWX_TIA_REG_NUSIZ1:
        state->nusiz1 = (uint8_t)(value & 0x3Fu);
        break;
    case TWX_TIA_REG_COLUP0:
        state->colup0 = value;
        break;
    case TWX_TIA_REG_COLUP1:
        state->colup1 = value;
        break;
    case TWX_TIA_REG_COLUPF:
        state->colupf = value;
        break;
    case TWX_TIA_REG_COLUBK:
        state->colubk = value;
        break;
    case TWX_TIA_REG_CTRLPF:
        state->ctrlpf = value;
        break;
    case TWX_TIA_REG_REFP0:
        state->refp0 = (uint8_t)((value >> 3) & 1u);
        break;
    case TWX_TIA_REG_REFP1:
        state->refp1 = (uint8_t)((value >> 3) & 1u);
        break;
    case TWX_TIA_REG_PF0:
        state->pf0 = value;
        break;
    case TWX_TIA_REG_PF1:
        state->pf1 = value;
        break;
    case TWX_TIA_REG_PF2:
        state->pf2 = value;
        break;
    case TWX_TIA_REG_RESP0: {
        const uint8_t mode = (uint8_t)(state->nusiz0 & 7u);
        const uint8_t wide = (uint8_t)((mode == TWX_TIA_NUSIZ_DOUBLE_WIDTH ||
                                        mode == TWX_TIA_NUSIZ_QUAD_WIDTH)
                                           ? 1u
                                           : 0u);
        twx_tia_model_replant(state, &state->x0,
                              (uint8_t)(wide != 0u ? 6u : 5u), 3u,
                              (uint8_t)(wide == 0u ? 1u : 0u));
        break;
    }
    case TWX_TIA_REG_RESP1: {
        const uint8_t mode = (uint8_t)(state->nusiz1 & 7u);
        const uint8_t wide = (uint8_t)((mode == TWX_TIA_NUSIZ_DOUBLE_WIDTH ||
                                        mode == TWX_TIA_NUSIZ_QUAD_WIDTH)
                                           ? 1u
                                           : 0u);
        twx_tia_model_replant(state, &state->x1,
                              (uint8_t)(wide != 0u ? 6u : 5u), 3u,
                              (uint8_t)(wide == 0u ? 1u : 0u));
        break;
    }
    case TWX_TIA_REG_RESM0:
        twx_tia_model_replant(state, &state->xm0, 4u, 2u, 0u);
        break;
    case TWX_TIA_REG_RESM1:
        twx_tia_model_replant(state, &state->xm1, 4u, 2u, 0u);
        break;
    case TWX_TIA_REG_RESBL:
        twx_tia_model_replant(state, &state->xb, 4u, 2u, 0u);
        break;
    case TWX_TIA_REG_GRP0:
        state->grp0_new = value;
        state->grp1 = state->grp1_new; /* unconditional cross-load */
        break;
    case TWX_TIA_REG_GRP1:
        state->grp1_new = value;
        state->grp0 = state->grp0_new;   /* unconditional cross-load */
        state->enabl = state->enabl_new; /* unconditional ball cross-load */
        break;
    case TWX_TIA_REG_ENAM0:
        state->enam0 = value;
        break;
    case TWX_TIA_REG_ENAM1:
        state->enam1 = value;
        break;
    case TWX_TIA_REG_ENABL:
        state->enabl_new = value;
        break;
    case TWX_TIA_REG_HMP0:
        state->hmp0 = value;
        break;
    case TWX_TIA_REG_HMP1:
        state->hmp1 = value;
        break;
    case TWX_TIA_REG_HMM0:
        state->hmm0 = value;
        break;
    case TWX_TIA_REG_HMM1:
        state->hmm1 = value;
        break;
    case TWX_TIA_REG_HMB:
        state->hmb = value;
        break;
    case TWX_TIA_REG_VDELP0:
        state->vdelp0 = (uint8_t)(value & 1u);
        break;
    case TWX_TIA_REG_VDELP1:
        state->vdelp1 = (uint8_t)(value & 1u);
        break;
    case TWX_TIA_REG_VDELBL:
        state->vdelbl = (uint8_t)(value & 1u);
        break;
    case TWX_TIA_REG_RESMP0: {
        const uint8_t new_bit = (uint8_t)((value >> 1) & 1u);

        twx_tia_model_resmp_write(&state->xm0, state->resmp0, new_bit,
                                  state->x0, state->nusiz0);
        state->resmp0 = new_bit;
        break;
    }
    case TWX_TIA_REG_RESMP1: {
        const uint8_t new_bit = (uint8_t)((value >> 1) & 1u);

        twx_tia_model_resmp_write(&state->xm1, state->resmp1, new_bit,
                                  state->x1, state->nusiz1);
        state->resmp1 = new_bit;
        break;
    }
    case TWX_TIA_REG_HMOVE:
        if (state->clock == 75u || state->clock == 76u) {
            state->pending_hmove = 1;
            state->pending_hmp0 = state->hmp0;
            state->pending_hmp1 = state->hmp1;
            state->pending_hmm0 = state->hmm0;
            state->pending_hmm1 = state->hmm1;
            state->pending_hmb = state->hmb;
        } else if (state->clock == 74u) {
            twx_tia_model_apply_hmove(state, 0u);
        } else {
            twx_tia_model_apply_hmove(state, 1u);
        }
        break;
    case TWX_TIA_REG_HMCLR:
        state->hmp0 = 0u;
        state->hmp1 = 0u;
        state->hmm0 = 0u;
        state->hmm1 = 0u;
        state->hmb = 0u;
        /* A deferred motion is not cleared. */
        break;
    case TWX_TIA_REG_CXCLR:
        state->collisions = 0u;
        break;
    default:
        break;
    }
}

static inline uint8_t twx_tia_model_reverse_byte(uint8_t value)
{
    value = (uint8_t)(((value & 0xF0u) >> 4) | ((value & 0x0Fu) << 4));
    value = (uint8_t)(((value & 0xCCu) >> 2) | ((value & 0x33u) << 2));
    value = (uint8_t)(((value & 0xAAu) >> 1) | ((value & 0x55u) << 1));
    return value;
}

/* The 20-cell half-line in hardware order. PF0 D4..D7 fill cells 0..3, PF1
 * is serialized D7 first so its reversed byte fills cells 4..11, and PF2
 * D0..D7 fill cells 12..19. A uint32_t holds all twenty bits. */
static inline uint32_t twx_tia_model_playfield_bits(
    const twx_tia_model_state *state)
{
    uint32_t bits = (uint32_t)((state->pf0 >> 4) & 0x0Fu);

    bits |= (uint32_t)twx_tia_model_reverse_byte(state->pf1) << 4;
    bits |= (uint32_t)state->pf2 << 12;
    return bits;
}

static inline uint8_t twx_tia_model_playfield_lit(
    const twx_tia_model_state *state, uint8_t x)
{
    const uint32_t bits = twx_tia_model_playfield_bits(state);
    uint8_t cell = (uint8_t)((x % 80u) / 4u);

    if (x >= 80u) {
        cell = (state->ctrlpf & 1u) != 0u ? (uint8_t)(19u - cell) : cell;
    }
    return (uint8_t)((bits >> cell) & 1u);
}

static inline uint8_t twx_tia_model_player_lit(
    const twx_tia_model_state *state, uint8_t player, uint8_t x)
{
    const uint8_t nusiz = player == 0u ? state->nusiz0 : state->nusiz1;
    const uint8_t refp = player == 0u ? state->refp0 : state->refp1;
    const uint8_t vdel = player == 0u ? state->vdelp0 : state->vdelp1;
    const uint8_t grp = vdel != 0u
                            ? (player == 0u ? state->grp0 : state->grp1)
                            : (player == 0u ? state->grp0_new : state->grp1_new);
    const int16_t base = player == 0u ? state->x0 : state->x1;
    const uint8_t mode = (uint8_t)(nusiz & 7u);
    uint8_t copies = 1u;
    uint8_t spacing = 0u;
    uint8_t scale = 1u;
    uint8_t copy;

    switch (mode) {
    case TWX_TIA_NUSIZ_TWO_CLOSE:
        copies = 2u;
        spacing = 16u;
        break;
    case TWX_TIA_NUSIZ_TWO_MEDIUM:
        copies = 2u;
        spacing = 32u;
        break;
    case TWX_TIA_NUSIZ_THREE_CLOSE:
        copies = 3u;
        spacing = 16u;
        break;
    case TWX_TIA_NUSIZ_TWO_WIDE:
        copies = 2u;
        spacing = 64u;
        break;
    case TWX_TIA_NUSIZ_DOUBLE_WIDTH:
        scale = 2u;
        break;
    case TWX_TIA_NUSIZ_THREE_MEDIUM:
        copies = 3u;
        spacing = 32u;
        break;
    case TWX_TIA_NUSIZ_QUAD_WIDTH:
        scale = 4u;
        break;
    default:
        break;
    }

    for (copy = 0u; copy < copies; ++copy) {
        /* Copies are fixed offsets from the object position. The player
         * counter is 40 counts of four visible clocks, so a copy start at or
         * past x=159 wraps to (start mod 160) and a window may straddle the
         * line edge. Reduce both the start and the distance from it modulo
         * 160, matching the documented counter wrap. */
        const int16_t start = twx_tia_model_wrap_x(
            (int16_t)(base + (int16_t)(copy * spacing)));
        const int16_t width = (int16_t)(8u * scale);
        const int16_t rel = twx_tia_model_wrap_x(
            (int16_t)((int16_t)x - start));
        if (rel < width) {
            const uint8_t bit_index = (uint8_t)(rel / scale);
            const uint8_t bit =
                refp != 0u ? bit_index : (uint8_t)(7u - bit_index);
            if (((grp >> bit) & 1u) != 0u) {
                return 1u;
            }
        }
    }
    return 0u;
}

static inline uint8_t twx_tia_model_missile_lit(
    const twx_tia_model_state *state, uint8_t index, uint8_t x)
{
    const uint8_t enam = index == 0u ? state->enam0 : state->enam1;
    const uint8_t nusiz = index == 0u ? state->nusiz0 : state->nusiz1;
    const uint8_t resmp = index == 0u ? state->resmp0 : state->resmp1;
    const int16_t base = index == 0u ? state->xm0 : state->xm1;
    const uint8_t mode = (uint8_t)(nusiz & 7u);
    const uint8_t width = (uint8_t)(1u << ((nusiz >> 4) & 3u));
    uint8_t copies = 1u;
    uint8_t spacing = 0u;
    uint8_t copy;

    if (((enam >> 1) & 1u) == 0u) {
        return 0u;
    }
    if (resmp != 0u) {
        return 0u;
    }
    /* Missiles reuse the player NUSIZ D2:D0 copy decode with no stretch:
     * modes 5 and 7 are one unstretched copy. Width is D5:D4 in every mode. */
    switch (mode) {
    case TWX_TIA_NUSIZ_TWO_CLOSE:
        copies = 2u;
        spacing = 16u;
        break;
    case TWX_TIA_NUSIZ_TWO_MEDIUM:
        copies = 2u;
        spacing = 32u;
        break;
    case TWX_TIA_NUSIZ_THREE_CLOSE:
        copies = 3u;
        spacing = 16u;
        break;
    case TWX_TIA_NUSIZ_TWO_WIDE:
        copies = 2u;
        spacing = 64u;
        break;
    case TWX_TIA_NUSIZ_THREE_MEDIUM:
        copies = 3u;
        spacing = 32u;
        break;
    default:
        break;
    }

    for (copy = 0u; copy < copies; ++copy) {
        const int16_t start = twx_tia_model_wrap_x(
            (int16_t)(base + (int16_t)(copy * spacing)));
        const int16_t rel = twx_tia_model_wrap_x((int16_t)(x - start));

        if (rel < (int16_t)width) {
            return 1u;
        }
    }
    return 0u;
}

static inline uint8_t twx_tia_model_ball_lit(
    const twx_tia_model_state *state, uint8_t x)
{
    const uint8_t width = (uint8_t)(1u << ((state->ctrlpf >> 4) & 3u));

    if ((((state->vdelbl != 0u ? state->enabl : state->enabl_new) >> 1) & 1u) == 0u) {
        return 0u;
    }
    return (uint8_t)((int16_t)x >= state->xb &&
                     (int16_t)x < (int16_t)(state->xb + (int16_t)width));
}

static inline uint8_t twx_tia_model_priority(const twx_tia_model_state *state,
                                             uint8_t p0, uint8_t p1,
                                             uint8_t pf, uint8_t m0,
                                             uint8_t m1, uint8_t bl,
                                             uint8_t x)
{
    const uint8_t c3 = (uint8_t)((p0 != 0u || m0 != 0u) ? 1u : 0u);
    const uint8_t c2 = (uint8_t)((p1 != 0u || m1 != 0u) ? 1u : 0u);
    const uint8_t c1 = (uint8_t)((pf != 0u || bl != 0u) ? 1u : 0u);

    if ((state->ctrlpf & 0x04u) != 0u) { /* playfield priority (PFP) */
        if (c1 != 0u) {
            return TWX_TIA_TIER_PF_BALL;
        }
        if (c3 != 0u) {
            return TWX_TIA_TIER_P0_M0;
        }
        if (c2 != 0u) {
            return TWX_TIA_TIER_P1_M1;
        }
    } else if ((state->ctrlpf & 0x02u) != 0u) { /* score mode */
        if (x < 80u) {
            if (c3 != 0u) {
                return TWX_TIA_TIER_P0_M0;
            }
            if (c1 != 0u) {
                return TWX_TIA_TIER_PF_BALL;
            }
            if (c2 != 0u) {
                return TWX_TIA_TIER_P1_M1;
            }
        } else {
            if (c2 != 0u) {
                return TWX_TIA_TIER_P1_M1;
            }
            if (c1 != 0u) {
                return TWX_TIA_TIER_PF_BALL;
            }
            if (c3 != 0u) {
                return TWX_TIA_TIER_P0_M0;
            }
        }
    } else { /* normal */
        if (c3 != 0u) {
            return TWX_TIA_TIER_P0_M0;
        }
        if (c2 != 0u) {
            return TWX_TIA_TIER_P1_M1;
        }
        if (c1 != 0u) {
            return TWX_TIA_TIER_PF_BALL;
        }
    }
    return TWX_TIA_TIER_BACKGROUND;
}

static inline uint8_t twx_tia_model_blank_at(const twx_tia_model_state *state)
{
    return (uint8_t)(state->vblank != 0u ||
                     state->clock <
                         (uint16_t)twx_tia_model_hblank_clocks(state));
}

static inline uint16_t twx_tia_model_collision_mask_at(
    const twx_tia_model_state *state)
{
    uint16_t mask = 0u;
    uint8_t x;
    uint8_t p0;
    uint8_t p1;
    uint8_t pf;
    uint8_t m0;
    uint8_t m1;
    uint8_t bl;

    if (twx_tia_model_blank_at(state) != 0u) {
        return 0u;
    }
    x = (uint8_t)(state->clock - (uint16_t)TWX_TIA_MODEL_HBLANK_CLOCKS);
    p0 = twx_tia_model_player_lit(state, 0u, x);
    p1 = twx_tia_model_player_lit(state, 1u, x);
    pf = twx_tia_model_playfield_lit(state, x);
    m0 = twx_tia_model_missile_lit(state, 0u, x);
    m1 = twx_tia_model_missile_lit(state, 1u, x);
    bl = twx_tia_model_ball_lit(state, x);

    if (p0 != 0u && p1 != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P0_P1));
    }
    if (p0 != 0u && m0 != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P0_M0));
    }
    if (p0 != 0u && m1 != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P0_M1));
    }
    if (p0 != 0u && bl != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P0_BL));
    }
    if (p0 != 0u && pf != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P0_PF));
    }
    if (p1 != 0u && m0 != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P1_M0));
    }
    if (p1 != 0u && m1 != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P1_M1));
    }
    if (p1 != 0u && bl != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P1_BL));
    }
    if (p1 != 0u && pf != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_P1_PF));
    }
    if (m0 != 0u && m1 != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_M0_M1));
    }
    if (m0 != 0u && bl != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_M0_BL));
    }
    if (m0 != 0u && pf != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_M0_PF));
    }
    if (m1 != 0u && bl != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_M1_BL));
    }
    if (m1 != 0u && pf != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_M1_PF));
    }
    if (bl != 0u && pf != 0u) {
        mask = (uint16_t)(mask | (1u << TWX_TIA_COLLISION_BL_PF));
    }
    return mask;
}

static inline twx_tia_model_sample twx_tia_model_sample_at(
    const twx_tia_model_state *state)
{
    twx_tia_model_sample sample = {0u, 0u, 0u, 0u, 0u, 0u};

    sample.count = state->count;
    sample.quarter = state->quarter;
    sample.collisions = (uint16_t)(state->collisions |
                                   twx_tia_model_collision_mask_at(state));
    sample.blank = twx_tia_model_blank_at(state);
    if (sample.blank != 0u) {
        sample.color = (uint8_t)(state->colubk >> 1);
        sample.tier = TWX_TIA_TIER_BACKGROUND;
        return sample;
    }

    {
        const uint8_t x =
            (uint8_t)(state->clock - (uint16_t)TWX_TIA_MODEL_HBLANK_CLOCKS);
        const uint8_t p0 = twx_tia_model_player_lit(state, 0u, x);
        const uint8_t p1 = twx_tia_model_player_lit(state, 1u, x);
        const uint8_t pf = twx_tia_model_playfield_lit(state, x);
        const uint8_t m0 = twx_tia_model_missile_lit(state, 0u, x);
        const uint8_t m1 = twx_tia_model_missile_lit(state, 1u, x);
        const uint8_t bl = twx_tia_model_ball_lit(state, x);
        const uint8_t tier = twx_tia_model_priority(state, p0, p1, pf, m0, m1,
                                                    bl, x);

        sample.tier = tier;
        switch (tier) {
        case TWX_TIA_TIER_P0_M0:
            sample.color = (uint8_t)(state->colup0 >> 1);
            break;
        case TWX_TIA_TIER_P1_M1:
            sample.color = (uint8_t)(state->colup1 >> 1);
            break;
        case TWX_TIA_TIER_PF_BALL:
            /* Score mode colors a playfield-only pixel by half: COLUP0 on
             * the left, COLUP1 on the right (Stella Programmer's Guide,
             * CTRLPF score mode). A lit ball returns COLUPF; that
             * ball-versus-playfield order is policy. */
            if ((state->ctrlpf & 0x02u) != 0u &&
                (state->ctrlpf & 0x04u) == 0u && bl == 0u) {
                sample.color =
                    (uint8_t)((x < 80u ? state->colup0 : state->colup1) >> 1);
            } else {
                sample.color = (uint8_t)(state->colupf >> 1);
            }
            break;
        default:
            sample.color = (uint8_t)(state->colubk >> 1);
            break;
        }
    }
    return sample;
}

static inline void twx_tia_model_tick(twx_tia_model_state *state)
{
    if (state == NULL) {
        return;
    }

    if (twx_tia_model_blank_at(state) == 0u) {
        state->collisions =
            (uint16_t)(state->collisions |
                       twx_tia_model_collision_mask_at(state));
    }
    if (state->clock >= (uint16_t)twx_tia_model_hblank_clocks(state)) {
        state->quarter = (uint8_t)((state->quarter + 1u) & 3u);
        if (state->quarter == 0u) {
            state->count =
                (uint8_t)((state->count + 1u) % TWX_TIA_MODEL_COUNT_MAX);
        }
    }
    state->clock = (uint16_t)(state->clock + 1u);
    if (state->clock >= (uint16_t)TWX_TIA_MODEL_CLOCKS_PER_LINE) {
        state->clock = 0u;
        state->comb = 0u;
        if (state->pending_hmove != 0u) {
            state->hmp0 = state->pending_hmp0;
            state->hmp1 = state->pending_hmp1;
            state->hmm0 = state->pending_hmm0;
            state->hmm1 = state->pending_hmm1;
            state->hmb = state->pending_hmb;
            state->pending_hmove = 0u;
            twx_tia_model_apply_hmove(state, 1u);
        }
    }
}

static inline uint8_t twx_tia_model_read(const twx_tia_model_state *state,
                                         uint8_t reg)
{
    uint8_t value = 0u;

    if (state == NULL) {
        return 0u;
    }
    switch (reg) {
    case TWX_TIA_REG_CXM0P:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P1_M0)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P0_M0)) != 0u) {
            value = (uint8_t)(value | 0x40u);
        }
        break;
    case TWX_TIA_REG_CXM1P:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P0_M1)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P1_M1)) != 0u) {
            value = (uint8_t)(value | 0x40u);
        }
        break;
    case TWX_TIA_REG_CXP0FB:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P0_PF)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P0_BL)) != 0u) {
            value = (uint8_t)(value | 0x40u);
        }
        break;
    case TWX_TIA_REG_CXP1FB:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P1_PF)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P1_BL)) != 0u) {
            value = (uint8_t)(value | 0x40u);
        }
        break;
    case TWX_TIA_REG_CXM0FB:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_M0_PF)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        if ((state->collisions & (1u << TWX_TIA_COLLISION_M0_BL)) != 0u) {
            value = (uint8_t)(value | 0x40u);
        }
        break;
    case TWX_TIA_REG_CXM1FB:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_M1_PF)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        if ((state->collisions & (1u << TWX_TIA_COLLISION_M1_BL)) != 0u) {
            value = (uint8_t)(value | 0x40u);
        }
        break;
    case TWX_TIA_REG_CXBLPF:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_BL_PF)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        break;
    case TWX_TIA_REG_CXPPMM:
        if ((state->collisions & (1u << TWX_TIA_COLLISION_P0_P1)) != 0u) {
            value = (uint8_t)(value | 0x80u);
        }
        if ((state->collisions & (1u << TWX_TIA_COLLISION_M0_M1)) != 0u) {
            value = (uint8_t)(value | 0x40u);
        }
        break;
    default:
        break;
    }
    return value;
}

#endif /* TWX_TIA_OBJECT_MODEL_H */
