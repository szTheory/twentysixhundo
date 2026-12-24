#include "internal/twx_internal.h"

#include <string.h>

#define TIA_VSYNC 0x00u
#define TIA_WSYNC 0x02u
#define TIA_AUDC0 0x15u
#define TIA_AUDF0 0x17u
#define TIA_AUDV0 0x19u
#define TIA_AUDC1 0x16u
#define TIA_AUDF1 0x18u
#define TIA_AUDV1 0x1au
#define VSYNC_MASK 0x02u
#define VSYNC_REQUIRED_COMPLETE_LINES 3u
#define VSYNC_REQUIRED_COLOR_LINE_STARTS 3u
/* The 114-clock reference phase is maintained format-4 compatibility state. It
 * is never the generator timing source: the documented generator dispatches
 * from the serialized horizontal clock (A at 0/72, B at 32/144). */
#define AUDIO_REFERENCE_PERIOD 114u
#define AUDIO_DIVIDER_MASK 31u
#define AUDIO_NOISE_MASK 31u
#define AUDIO_PULSE_MASK 15u

/* One visible line is 160 object-counter clocks. Kept local to this file;
 * the public NTSC shape constant is TWX_COLOR_CLOCKS_PER_LINE. */
enum { TIA_VISIBLE_CLOCKS = 160 };

/* Documented reset-start x (0..159) for a RESP/RESM/RESBL write.
 *
 * Armed (visible) writes start `visible_latency` clocks after the write
 * clock, measured from the visible origin at clock 68. Blank-armed writes
 * (clock < blank_end) ignore the write clock and start `blank_latency`
 * clocks after the current blank end, which is 68 normally and 76 on a
 * combed line. The measured normal-line W=69 player-1x exception starts at
 * x=7; it is frozen as a measured value, not a general formula. */
static uint8_t object_reset_start(const twx_machine *machine, uint16_t clock,
                                  uint8_t visible_latency,
                                  uint8_t blank_latency,
                                  bool one_clock_player)
{
    const uint8_t blank_end = machine->tia_hblank_clocks;
    int start;

    if (clock < (uint16_t)blank_end) {
        start = (int)blank_end + (int)blank_latency -
                (int)TWX_HBLANK_COLOR_CLOCKS;
    } else {
        start = (int)clock + (int)visible_latency -
                (int)TWX_HBLANK_COLOR_CLOCKS;
        if (one_clock_player && clock == 69u) {
            start = 7; /* measured normal-line exception, player 1x only */
        }
    }
    if (start < 0) {
        start = 0;
    }
    if (start >= TIA_VISIBLE_CLOCKS) {
        start = TIA_VISIBLE_CLOCKS - 1;
    }
    return (uint8_t)start;
}

/* Set an object phase from the reset start and the write clock. The phase is
 * the object-relative visible counter: the object is lit while phase < its
 * width. For a visible write at clock c the phase must be
 * (c - 68 - start) mod 160, so that the first lit clock is c + latency. For
 * a blank-armed write the object holds through HBLANK and the phase is
 * (160 - start) mod 160. The phase-advance boundary stays clock 68 even on a
 * combed line, because the comb widens blanking but does not move objects. */
static void object_reset_phase(uint8_t *phase, uint16_t clock, uint8_t start)
{
    unsigned int value;

    if (clock >= TWX_HBLANK_COLOR_CLOCKS) {
        value = ((unsigned int)clock - TWX_HBLANK_COLOR_CLOCKS +
                 (unsigned int)TIA_VISIBLE_CLOCKS - start) %
                (unsigned int)TIA_VISIBLE_CLOCKS;
    } else {
        value = ((unsigned int)TIA_VISIBLE_CLOCKS - start) %
                (unsigned int)TIA_VISIBLE_CLOCKS;
    }
    *phase = (uint8_t)value;
}

/* Documented AUDC-selected pulse gate captured at phase A. L = AUDC & 3:
 * 1 for L 0/1, the N==8/N==24 decode for L 2, and N4 for L 3. */
static bool audio_gate(uint8_t control, uint8_t noise)
{
    const unsigned int l = (unsigned int)(control & 3u);

    if (l <= 1u) {
        return true;
    }
    if (l == 2u) {
        return noise == 8u || noise == 24u;
    }
    return ((noise >> 4u) & 1u) != 0u;
}

/* Documented noise-register input selected at an enabled phase B from the
 * pre-shift N and P. */
static uint8_t audio_noise_input(uint8_t control, uint8_t noise, uint8_t pulse)
{
    const unsigned int l = (unsigned int)(control & 3u);
    const unsigned int n4 = (unsigned int)((noise >> 4u) & 1u);
    const unsigned int n2 = (unsigned int)((noise >> 2u) & 1u);
    const unsigned int p3 = (unsigned int)((pulse >> 3u) & 1u);
    unsigned int value;

    if (control == 0u) {
        return 1u;
    }
    value = n4 ^ (l != 0u ? n2 : p3);
    if (noise == 0u && (l != 0u || pulse == 0u)) {
        value |= 1u;
    }
    return (uint8_t)(value & 1u);
}

/* Documented pulse-register input selected at an enabled phase B from the
 * pre-shift N and P. H = AUDC >> 2. */
static uint8_t audio_pulse_input(uint8_t control, uint8_t noise, uint8_t pulse)
{
    unsigned int h;

    if (control == 0u) {
        return 1u;
    }
    h = (unsigned int)(control >> 2u);
    if (h == 0u) {
        const unsigned int p2 = (unsigned int)((pulse >> 2u) & 1u);
        const unsigned int p3 = (unsigned int)((pulse >> 3u) & 1u);

        return (uint8_t)((p2 ^ p3) | (pulse == 0u ? 1u : 0u));
    }
    if (h == 1u) {
        return (uint8_t)(((unsigned int)(pulse & 1u) ^ 1u) & 1u);
    }
    if (h == 2u) {
        return (uint8_t)((noise >> 4u) & 1u);
    }
    /* H 3: P & 7 in {0,1,2,3,5}. */
    return (uint8_t)(((pulse & 7u) <= 3u || (pulse & 7u) == 5u) ? 1u : 0u);
}

/* Phase A: latch AUDC/AUDF (AUDV is mirrored for the format-4 wire but read
 * live for the level), run the compare-first divider, and capture the gate from
 * the pre-shift registers. Equality clears the counter and enables the
 * following B; it never defers. */
static void audio_phase_a(twx_tia_audio_channel *channel)
{
    bool match;

    channel->effective_control = channel->pending_control;
    channel->effective_frequency = channel->pending_frequency;
    channel->effective_volume = channel->pending_volume;
    match = channel->divider_count == channel->effective_frequency;
    channel->divider_preres = channel->divider_res;
    if (match) {
        channel->divider_count = 0u;
        channel->divider_res = 1u;
    } else {
        channel->divider_count =
            (uint8_t)((channel->divider_count + 1u) & AUDIO_DIVIDER_MASK);
        channel->divider_res = 0u;
    }
    channel->audc_latch =
        audio_gate(channel->effective_control, channel->noise_register) ? 1u
                                                                        : 0u;
}

/* Phase B: when the divider reset latch is set, compute both inputs from the
 * pre-shift registers before either shift, then advance the noise register and
 * the gated pulse register. */
static void audio_phase_b(twx_tia_audio_channel *channel)
{
    uint8_t noise_input;
    uint8_t pulse_input;

    if (channel->divider_res == 0u) {
        return;
    }
    noise_input = audio_noise_input(channel->effective_control,
                                    channel->noise_register,
                                    channel->pulse_register);
    pulse_input = audio_pulse_input(channel->effective_control,
                                    channel->noise_register,
                                    channel->pulse_register);
    channel->noise_register =
        (uint8_t)(((channel->noise_register << 1u) | noise_input) &
                  AUDIO_NOISE_MASK);
    if (channel->audc_latch != 0u) {
        channel->pulse_register =
            (uint8_t)(((channel->pulse_register << 1u) | pulse_input) &
                      AUDIO_PULSE_MASK);
    }
}

/* The frozen NUSIZ D2:D0 decode: copy count and spacing in visible clocks,
 * plus the double/quad horizontal scale. Shared by the player and missile
 * predicates so one decode governs both composition and collisions. */
static const uint8_t copies_by_mode[8] = {1u, 2u, 2u, 3u,
                                          2u, 1u, 3u, 1u};
static const uint8_t spacing_by_mode[8] = {0u, 16u, 32u, 16u,
                                           64u, 0u, 32u, 0u};
static const uint8_t scale_by_mode[8] = {1u, 1u, 1u, 1u,
                                         1u, 2u, 1u, 4u};

/* Return the visible-clock index inside the first copy window that covers
 * the object, or -1. `width` is the object's lit window in visible clocks
 * (8*scale for the player, NUSIZ D5:D4 for the missile). The wrap
 * arithmetic is the frozen rule: a copy start is a phase offset, and the
 * subtraction is modulo 160 to carry a copy across the line wrap. */
static int copy_window_relative(uint8_t phase, unsigned int mode,
                                unsigned int width)
{
    const unsigned int copies = copies_by_mode[mode];
    const unsigned int spacing = spacing_by_mode[mode];
    unsigned int copy;

    for (copy = 0u; copy < copies; copy++) {
        const unsigned int offset = copy * spacing;
        const unsigned int relative =
            (unsigned int)(phase + 160u - offset % 160u) % 160u;
        if (relative < width) {
            return (int)relative;
        }
    }
    return -1;
}

static bool player_pixel(const twx_machine *machine, size_t player_index)
{
    const twx_tia_player *player = &machine->tia_players[player_index];
    const uint8_t mode =
        (uint8_t)(machine->tia_registers[0x04u + player_index] & 7u);
    /* VDELPn is read every pixel: clear selects the new latch, set selects
     * the old latch that only the opposite player's write cross-loads. */
    const uint8_t vdel =
        (uint8_t)(machine->tia_registers[0x25u + player_index] & 1u);
    const uint8_t graphics =
        vdel != 0u ? player->old_graphics : player->new_graphics;
    /* REFP D3 reverses the serialized bit order: D0 first when set. */
    const bool reflected =
        (machine->tia_registers[0x0bu + player_index] & 0x08u) != 0u;
    const unsigned int scale = scale_by_mode[mode];
    const unsigned int width = 8u * scale;
    const int relative = copy_window_relative(player->phase, mode, width);

    if (relative >= 0) {
        const unsigned int bit_index = (unsigned int)relative / scale;
        const unsigned int bit = reflected ? bit_index : 7u - bit_index;
        return (graphics & (1u << bit)) != 0u;
    }
    return false;
}

static void object_tick(twx_tia_object *object, uint16_t horizontal_clock)
{
    /* The visible counter advances one phase per visible clock from clock 68
     * and holds through HBLANK, so a positioned object keeps the same first
     * pixel on consecutive lines. The boundary stays 68 on a combed line:
     * the comb widens blanking but does not move the counter. */
    unsigned int phase = object->phase;
    if (horizontal_clock >= TWX_HBLANK_COLOR_CLOCKS) {
        phase = (phase + 1u) % (unsigned int)TIA_VISIBLE_CLOCKS;
    }
    object->phase = (uint8_t)phase;
}

static void objects_tick(twx_machine *machine)
{
    size_t i;
    for (i = 0u; i < 2u; i++) {
        object_tick(&machine->tia_missiles[i], machine->horizontal_clock);
    }
    object_tick(&machine->tia_ball, machine->horizontal_clock);
}

static bool missile_pixel(const twx_machine *machine, size_t missile_index)
{
    /* Missiles reuse the player copy decode (NUSIZ D2:D0) with no stretch:
     * modes 5 and 7 are one unstretched copy. Width comes from NUSIZ D5:D4
     * (00/01/10/11 = 1/2/4/8 clocks) in every mode, so the helper's width
     * argument is already the full lit window and scale never applies. */
    static const uint8_t widths[4] = {1u, 2u, 4u, 8u};
    const uint8_t nusiz = machine->tia_registers[0x04u + missile_index];
    const unsigned int mode = (unsigned int)(nusiz & 7u);
    const unsigned int width = widths[(nusiz >> 4u) & 3u];
    const twx_tia_object *missile = &machine->tia_missiles[missile_index];
    const uint8_t enable = machine->tia_registers[0x1du + missile_index];
    /* RESMP D1 hides the missile at its player and suppresses emission. */
    if ((machine->tia_registers[0x28u + missile_index] & 0x02u) != 0u) {
        return false;
    }
    if ((enable & 2u) == 0u) {
        return false;
    }
    return copy_window_relative(missile->phase, mode, width) >= 0;
}

static bool ball_pixel(const twx_machine *machine)
{
    static const uint8_t widths[4] = {1u, 2u, 4u, 8u};
    const unsigned int width_code =
        (machine->tia_registers[0x0au] >> 4u) & 3u;
    /* VDELBL is read every pixel: clear selects the new enable, set selects
     * the old enable that only a GRP1 write cross-loads. */
    const uint8_t enable =
        (machine->tia_registers[0x27u] & 1u) != 0u
            ? machine->tia_ball.old_enable
            : machine->tia_ball.new_enable;
    return (enable & 2u) != 0u &&
           machine->tia_ball.phase < widths[width_code];
}

/* The shared playfield emit predicate. It decodes the 20-cell half-line from
 * the PF0/PF1/PF2 registers and the CTRLPF repeat/reflect bit. Only valid on
 * a visible clock (horizontal_clock >= HBLANK); the cell index counts from
 * clock 68, so the comb's extra blanking does not shift the field. */
static bool playfield_pixel(const twx_machine *machine)
{
    unsigned int cell;
    unsigned int bit;
    uint8_t graphics;

    if (machine->horizontal_clock < TWX_HBLANK_COLOR_CLOCKS) {
        return false;
    }
    cell = (machine->horizontal_clock - TWX_HBLANK_COLOR_CLOCKS) / 4u;

    if (cell >= 20u) {
        cell = (machine->tia_registers[0x0au] & 1u) != 0u
                   ? 39u - cell : cell - 20u;
    }
    if (cell < 4u) {
        graphics = machine->tia_registers[0x0du];
        bit = cell + 4u;
    } else if (cell < 12u) {
        graphics = machine->tia_registers[0x0eu];
        bit = 11u - cell;
    } else {
        graphics = machine->tia_registers[0x0fu];
        bit = cell - 12u;
    }
    return (graphics & (1u << bit)) != 0u;
}

/* The documented compositor tier order. Normal: P0/M0 over P1/M1 over BL/PF
 * over BK. PFP (CTRLPF D2): PF/BL over P0/M0 over P1/M1. Score (CTRLPF D1)
 * splits at the visible half: left P0/M0 over PF/BL over P1/M1, right P1/M1
 * over PF/BL over P0/M0, with the playfield half colored COLUP0 on the left
 * and COLUP1 on the right. Missiles join their player's tier and the ball
 * joins the playfield tier, which removes the old M1-over-M0 and P1-over-M0
 * draw-order inversion. `x` is the visible column. */
static uint8_t composition_color(const twx_machine *machine,
                                 bool p0, bool p1, bool pf,
                                 bool m0, bool m1, bool bl, unsigned int x)
{
    const bool c3 = p0 || m0;
    const bool c2 = p1 || m1;
    const bool c1 = pf || bl;
    const uint8_t ctrlpf = machine->tia_registers[0x0au];

    if ((ctrlpf & 0x04u) != 0u) { /* playfield priority (PFP) */
        if (c1) return machine->tia_registers[0x08u];
        if (c3) return machine->tia_registers[0x06u];
        if (c2) return machine->tia_registers[0x07u];
    } else if ((ctrlpf & 0x02u) != 0u) { /* score mode */
        if (x < 80u) {
            if (c3) return machine->tia_registers[0x06u];
            if (c1) {
                /* A lit ball returns COLUPF; otherwise the left playfield
                 * half uses COLUP0. */
                return bl ? machine->tia_registers[0x08u]
                          : machine->tia_registers[0x06u];
            }
            if (c2) return machine->tia_registers[0x07u];
        } else {
            if (c2) return machine->tia_registers[0x07u];
            if (c1) {
                return bl ? machine->tia_registers[0x08u]
                          : machine->tia_registers[0x07u];
            }
            if (c3) return machine->tia_registers[0x06u];
        }
    } else { /* normal */
        if (c3) return machine->tia_registers[0x06u];
        if (c2) return machine->tia_registers[0x07u];
        if (c1) return machine->tia_registers[0x08u];
    }
    return machine->tia_registers[0x09u];
}

/* The 15 documented collision pairs, in the frozen model's bit order. */
enum tia_collision_bit {
    TIA_COLLISION_P0_P1 = 0,
    TIA_COLLISION_P0_M0,
    TIA_COLLISION_P0_M1,
    TIA_COLLISION_P0_BL,
    TIA_COLLISION_P0_PF,
    TIA_COLLISION_P1_M0,
    TIA_COLLISION_P1_M1,
    TIA_COLLISION_P1_BL,
    TIA_COLLISION_P1_PF,
    TIA_COLLISION_M0_M1,
    TIA_COLLISION_M0_BL,
    TIA_COLLISION_M0_PF,
    TIA_COLLISION_M1_BL,
    TIA_COLLISION_M1_PF,
    TIA_COLLISION_BL_PF,
    TIA_COLLISION_COUNT
};

/* Sample the collision pairs for the current color clock from the same emit
 * predicates composition uses, so a pixel that cannot compose cannot
 * collide. Gated only by VBLANK D1 and the comb-extended blank region; the
 * latches persist until CXCLR or a restart. */
static void tia_latch_collisions(twx_machine *machine)
{
    uint16_t mask = 0u;
    bool p0;
    bool p1;
    bool pf;
    bool m0;
    bool m1;
    bool bl;

    if ((machine->tia_registers[0x01u] & 0x02u) != 0u ||
        machine->horizontal_clock < machine->tia_hblank_clocks) {
        return;
    }
    p0 = player_pixel(machine, 0u);
    p1 = player_pixel(machine, 1u);
    pf = playfield_pixel(machine);
    m0 = missile_pixel(machine, 0u);
    m1 = missile_pixel(machine, 1u);
    bl = ball_pixel(machine);

    if (p0 && p1) mask |= (uint16_t)(1u << TIA_COLLISION_P0_P1);
    if (p0 && m0) mask |= (uint16_t)(1u << TIA_COLLISION_P0_M0);
    if (p0 && m1) mask |= (uint16_t)(1u << TIA_COLLISION_P0_M1);
    if (p0 && bl) mask |= (uint16_t)(1u << TIA_COLLISION_P0_BL);
    if (p0 && pf) mask |= (uint16_t)(1u << TIA_COLLISION_P0_PF);
    if (p1 && m0) mask |= (uint16_t)(1u << TIA_COLLISION_P1_M0);
    if (p1 && m1) mask |= (uint16_t)(1u << TIA_COLLISION_P1_M1);
    if (p1 && bl) mask |= (uint16_t)(1u << TIA_COLLISION_P1_BL);
    if (p1 && pf) mask |= (uint16_t)(1u << TIA_COLLISION_P1_PF);
    if (m0 && m1) mask |= (uint16_t)(1u << TIA_COLLISION_M0_M1);
    if (m0 && bl) mask |= (uint16_t)(1u << TIA_COLLISION_M0_BL);
    if (m0 && pf) mask |= (uint16_t)(1u << TIA_COLLISION_M0_PF);
    if (m1 && bl) mask |= (uint16_t)(1u << TIA_COLLISION_M1_BL);
    if (m1 && pf) mask |= (uint16_t)(1u << TIA_COLLISION_M1_PF);
    if (bl && pf) mask |= (uint16_t)(1u << TIA_COLLISION_BL_PF);
    machine->tia_collisions |= mask;
}

/* Which bits each decoded read register drives. Reads decode A0-A3 only, so
 * index is address & 0x0F: $00-$07 are the CX registers, $08-$0D the input
 * ports and $0E/$0F are no register. Collision registers drive D7/D6 except
 * CXBLPF, whose D6 is undriven (policy); input registers drive D7 only. The
 * remaining bits follow the shared bus latch. */
static const uint8_t tia_driven_mask[16] = {
    0xc0u, 0xc0u, 0xc0u, 0xc0u, 0xc0u, 0xc0u, 0x80u, 0xc0u,
    0x80u, 0x80u, 0x80u, 0x80u, 0x80u, 0x80u, 0x00u, 0x00u
};

/* The helper drives only the documented collision bits; twx_tia_read fills the
 * rest from the bus latch. A read never clears the latches. */
static uint8_t tia_collision_read(const twx_machine *machine, uint8_t index)
{
    const uint16_t c = machine->tia_collisions;
    uint8_t value = 0u;

    switch (index) {
    case 0x30u: /* CXM0P: D7 P1-M0, D6 P0-M0 */
        if ((c & (1u << TIA_COLLISION_P1_M0)) != 0u) value |= 0x80u;
        if ((c & (1u << TIA_COLLISION_P0_M0)) != 0u) value |= 0x40u;
        break;
    case 0x31u: /* CXM1P: D7 P0-M1, D6 P1-M1 */
        if ((c & (1u << TIA_COLLISION_P0_M1)) != 0u) value |= 0x80u;
        if ((c & (1u << TIA_COLLISION_P1_M1)) != 0u) value |= 0x40u;
        break;
    case 0x32u: /* CXP0FB: D7 P0-PF, D6 P0-BL */
        if ((c & (1u << TIA_COLLISION_P0_PF)) != 0u) value |= 0x80u;
        if ((c & (1u << TIA_COLLISION_P0_BL)) != 0u) value |= 0x40u;
        break;
    case 0x33u: /* CXP1FB: D7 P1-PF, D6 P1-BL */
        if ((c & (1u << TIA_COLLISION_P1_PF)) != 0u) value |= 0x80u;
        if ((c & (1u << TIA_COLLISION_P1_BL)) != 0u) value |= 0x40u;
        break;
    case 0x34u: /* CXM0FB: D7 M0-PF, D6 M0-BL */
        if ((c & (1u << TIA_COLLISION_M0_PF)) != 0u) value |= 0x80u;
        if ((c & (1u << TIA_COLLISION_M0_BL)) != 0u) value |= 0x40u;
        break;
    case 0x35u: /* CXM1FB: D7 M1-PF, D6 M1-BL */
        if ((c & (1u << TIA_COLLISION_M1_PF)) != 0u) value |= 0x80u;
        if ((c & (1u << TIA_COLLISION_M1_BL)) != 0u) value |= 0x40u;
        break;
    case 0x36u: /* CXBLPF: D7 BL-PF */
        if ((c & (1u << TIA_COLLISION_BL_PF)) != 0u) value |= 0x80u;
        break;
    case 0x37u: /* CXPPMM: D7 P0-P1, D6 M0-M1 */
        if ((c & (1u << TIA_COLLISION_P0_P1)) != 0u) value |= 0x80u;
        if ((c & (1u << TIA_COLLISION_M0_M1)) != 0u) value |= 0x40u;
        break;
    default:
        break;
    }
    return value;
}

/* HMxx nibbles are two's complement: 0..7 move left, 8..15 move right. The
 * returned value is the leftward displacement, so a negative value moves the
 * object right. The documented pulse train is HMxx+8 pulses on the
 * c = 1 (mod 4) grid from the first c >= W+7; each HBLANK pulse moves one
 * pixel left, the early pulses fall inside the extended HBLANK, and only the
 * net displacement is observable. The late k=74 intermediate staircase is
 * labeled policy, not an exact silicon trace. */
static int hmove_delta(uint8_t nibble)
{
    const int value = (int)(nibble & 0x0Fu);

    return value < 8 ? value : value - 16;
}

static void hmove_apply_phase(uint8_t *phase, int delta)
{
    int value = (int)*phase + (int)TIA_VISIBLE_CLOCKS + delta;

    value %= TIA_VISIBLE_CLOCKS;
    if (value < 0) {
        value += TIA_VISIBLE_CLOCKS;
    }
    *phase = (uint8_t)value;
}

static void hmove_apply(twx_tia_object *object, int delta)
{
    hmove_apply_phase(&object->phase, delta);
}

static void hmove_defer_fields(uint8_t *remaining, uint8_t *delay,
                               bool *left, int delta)
{
    *remaining = (uint8_t)(delta < 0 ? -delta : delta);
    *left = delta >= 0;
    *delay = 1u; /* applied as an early HMOVE at the next line start */
}

static void hmove_defer(twx_tia_object *object, int delta)
{
    hmove_defer_fields(&object->motion_remaining, &object->motion_delay,
                       &object->motion_left, delta);
}

static void hmove_apply_all(twx_machine *machine, const int delta[5])
{
    hmove_apply_phase(&machine->tia_players[0].phase, delta[0]);
    hmove_apply_phase(&machine->tia_players[1].phase, delta[1]);
    hmove_apply_phase(&machine->tia_missiles[0].phase, delta[2]);
    hmove_apply_phase(&machine->tia_missiles[1].phase, delta[3]);
    hmove_apply_phase(&machine->tia_ball.phase, delta[4]);
}

static void hmove_defer_all(twx_machine *machine, const int delta[5])
{
    hmove_defer_fields(&machine->tia_players[0].motion_remaining,
                       &machine->tia_players[0].motion_delay,
                       &machine->tia_players[0].motion_left, delta[0]);
    hmove_defer_fields(&machine->tia_players[1].motion_remaining,
                       &machine->tia_players[1].motion_delay,
                       &machine->tia_players[1].motion_left, delta[1]);
    hmove_defer_fields(&machine->tia_missiles[0].motion_remaining,
                       &machine->tia_missiles[0].motion_delay,
                       &machine->tia_missiles[0].motion_left, delta[2]);
    hmove_defer_fields(&machine->tia_missiles[1].motion_remaining,
                       &machine->tia_missiles[1].motion_delay,
                       &machine->tia_missiles[1].motion_left, delta[3]);
    hmove_defer_fields(&machine->tia_ball.motion_remaining,
                       &machine->tia_ball.motion_delay,
                       &machine->tia_ball.motion_left, delta[4]);
}

/* Apply every deferred (k=75/76) more-motion latch as an early HMOVE at the
 * line wrap and return whether the comb is active on the new line. HMCLR
 * leaves these latches untouched. */
static bool hmove_apply_deferred(twx_machine *machine)
{
    bool comb = false;
    size_t i;

    for (i = 0u; i < 2u; i++) {
        twx_tia_player *player = &machine->tia_players[i];
        twx_tia_object *missile = &machine->tia_missiles[i];

        if (player->motion_delay == 1u) {
            const int delta = player->motion_left
                ? (int)player->motion_remaining
                : -(int)player->motion_remaining;
            hmove_apply_phase(&player->phase, delta);
            player->motion_remaining = 0u;
            player->motion_delay = 0u;
            comb = true;
        }
        if (missile->motion_delay == 1u) {
            const int delta = missile->motion_left
                ? (int)missile->motion_remaining
                : -(int)missile->motion_remaining;
            hmove_apply_phase(&missile->phase, delta);
            missile->motion_remaining = 0u;
            missile->motion_delay = 0u;
            comb = true;
        }
    }
    if (machine->tia_ball.motion_delay == 1u) {
        const int delta = machine->tia_ball.motion_left
            ? (int)machine->tia_ball.motion_remaining
            : -(int)machine->tia_ball.motion_remaining;
        hmove_apply_phase(&machine->tia_ball.phase, delta);
        machine->tia_ball.motion_remaining = 0u;
        machine->tia_ball.motion_delay = 0u;
        comb = true;
    }
    return comb;
}

static void players_tick(twx_machine *machine)
{
    size_t i;
    for (i = 0u; i < 2u; i++) {
        twx_tia_player *player = &machine->tia_players[i];
        unsigned int phase = player->phase;
        if (machine->horizontal_clock >= TWX_HBLANK_COLOR_CLOCKS) {
            phase = (phase + 1u) % (unsigned int)TIA_VISIBLE_CLOCKS;
        }
        player->phase = (uint8_t)phase;
    }
}

uint8_t twx_tia_color(const twx_machine *machine)
{
    uint8_t color = machine->tia_registers[0x09u];

    /* An early HMOVE extends blanking to clock 76 for the rest of the line,
     * so the comb blanks visible playfield x 0-7. The playfield cell index
     * still counts from clock 68: the extra eight clocks are blank, not a
     * shift of the visible field. */
    if (machine->horizontal_clock >= machine->tia_hblank_clocks) {
        const unsigned int x =
            machine->horizontal_clock - TWX_HBLANK_COLOR_CLOCKS;
        color = composition_color(machine,
                                  player_pixel(machine, 0u),
                                  player_pixel(machine, 1u),
                                  playfield_pixel(machine),
                                  missile_pixel(machine, 0u),
                                  missile_pixel(machine, 1u),
                                  ball_pixel(machine),
                                  x);
    }
    return (uint8_t)(color >> 1);
}

static void twx_tia_audio_tick(twx_machine *machine)
{
    size_t channel_index;

    /* Keep the format-4 reference phase advancing on every color clock with no
     * early return, so tia_audio_reference_phase == guest_color_clock % 114
     * continues to hold. It is compatibility state, not generator timing. */
    machine->tia_audio_reference_phase++;
    if (machine->tia_audio_reference_phase >= AUDIO_REFERENCE_PERIOD) {
        machine->tia_audio_reference_phase = 0u;
    }

    /* The documented 456-master-tick epoch maps to the serialized color clock:
     * A at 0 and 72, B at 32 and 144. Both channels run every event. */
    if (machine->horizontal_clock == 0u || machine->horizontal_clock == 72u) {
        for (channel_index = 0u; channel_index < 2u; channel_index++) {
            audio_phase_a(&machine->tia_audio_channels[channel_index]);
        }
    } else if (machine->horizontal_clock == 32u ||
               machine->horizontal_clock == 144u) {
        for (channel_index = 0u; channel_index < 2u; channel_index++) {
            audio_phase_b(&machine->tia_audio_channels[channel_index]);
        }
    }
}

void twx_tia_restart(twx_machine *machine)
{
    memset(machine->tia_registers, 0, sizeof(machine->tia_registers));
    memset(machine->tia_audio_channels, 0,
           sizeof(machine->tia_audio_channels));
    {
        size_t channel_index;
        for (channel_index = 0u; channel_index < 2u; channel_index++) {
            machine->tia_audio_channels[channel_index].poly4_state = 0x0fu;
            machine->tia_audio_channels[channel_index].poly9_state = 0x1ffu;
        }
    }
    memset(machine->tia_players, 0, sizeof(machine->tia_players));
    memset(machine->tia_missiles, 0, sizeof(machine->tia_missiles));
    memset(&machine->tia_ball, 0, sizeof(machine->tia_ball));
    machine->tia_collisions = 0u;
    machine->tia_audio_reference_phase = 0u;
    machine->horizontal_clock = 0u;
    machine->tia_hblank_clocks = (uint8_t)TWX_HBLANK_COLOR_CLOCKS;
    machine->tia_wsync_wait = false;
    machine->vsync_complete_lines = 0u;
    machine->vsync_color_line_starts = 0u;
    machine->vsync_line_high_entire = false;
    machine->frame_boundaries = 0u;
}

void twx_tia_tick(twx_machine *machine)
{
    const bool vsync_high =
        (machine->tia_registers[TIA_VSYNC] & VSYNC_MASK) != 0u;
    const uint32_t caps = twx_profile_capabilities(machine->profile_id);

    if ((caps & TWX_PROFILE_CAP_COLOR_OBJECTS) != 0u) {
        tia_latch_collisions(machine);
        players_tick(machine);
        objects_tick(machine);
        if (!vsync_high) {
            machine->vsync_color_line_starts = 0u;
        } else if (machine->horizontal_clock == 0u &&
                   machine->vsync_color_line_starts <
                       VSYNC_REQUIRED_COLOR_LINE_STARTS) {
            machine->vsync_color_line_starts++;
        }
    }

    if (machine->horizontal_clock == TWX_COLOR_CLOCKS_PER_LINE - 1u) {
        if ((caps & TWX_PROFILE_CAP_DIAGNOSTIC_PATH) != 0u && vsync_high) {
            if (machine->vsync_line_high_entire &&
                machine->vsync_complete_lines <
                    VSYNC_REQUIRED_COMPLETE_LINES) {
                machine->vsync_complete_lines++;
            }
        }
        machine->horizontal_clock = 0u;
        /* A deferred k=75/76 HMOVE runs as an early HMOVE at the line start;
         * otherwise the new line begins with the normal 68-clock HBLANK. */
        machine->tia_hblank_clocks = (uint8_t)TWX_HBLANK_COLOR_CLOCKS;
        if (hmove_apply_deferred(machine)) {
            machine->tia_hblank_clocks = 76u;
        }
        machine->tia_wsync_wait = false;
        machine->vsync_line_high_entire =
            (machine->tia_registers[TIA_VSYNC] & VSYNC_MASK) != 0u;
    } else {
        machine->horizontal_clock++;
    }
    twx_tia_audio_tick(machine);
}

void twx_tia_write(twx_machine *machine, uint8_t address, uint8_t value)
{
    const uint8_t index = (uint8_t)(address & 0x3fu);
    const uint32_t caps = twx_profile_capabilities(machine->profile_id);
    twx_tia_audio_channel *channel = NULL;

    if (index == 0x2cu) {
        /* CXCLR clears all fifteen collision latches. */
        machine->tia_collisions = 0u;
    }

    if ((caps & TWX_PROFILE_CAP_COLOR_OBJECTS) != 0u) {
        if (index == 0x1bu) {
            /* A GRP0 write sets only the P0 new latch and unconditionally
             * cross-loads the P1 new latch into the P1 old latch. No VDEL
             * bit gates the cross-load; the display selects new or old. */
            twx_tia_player *p0 = &machine->tia_players[0];
            p0->new_graphics = value;
            machine->tia_players[1].old_graphics =
                machine->tia_players[1].new_graphics;
        } else if (index == 0x1cu) {
            /* A GRP1 write sets only the P1 new latch and unconditionally
             * cross-loads P0 new into P0 old and the ball new enable into
             * the ball old enable. */
            twx_tia_player *p1 = &machine->tia_players[1];
            p1->new_graphics = value;
            machine->tia_players[0].old_graphics =
                machine->tia_players[0].new_graphics;
            machine->tia_ball.old_enable = machine->tia_ball.new_enable;
        } else if (index == 0x1fu) {
            /* An ENABL write sets only the ball new latch. */
            machine->tia_ball.new_enable = value;
        } else if (index == 0x10u || index == 0x11u) {
            /* Player reset: the armed first pixel is W+5 for one-clock
             * copies and W+6 for the 2x/4x width modes (NUSIZ D2:D0 5/7);
             * the blank-armed start is blank_end+3. The W=69 one-clock
             * exception is measured, not a formula. */
            const size_t player_index = (size_t)(index - 0x10u);
            const uint8_t mode = (uint8_t)(
                machine->tia_registers[0x04u + player_index] & 7u);
            const bool wide = mode == 5u || mode == 7u;
            const uint8_t start = object_reset_start(
                machine, machine->horizontal_clock,
                (uint8_t)(wide ? 6u : 5u), 3u, !wide);

            object_reset_phase(&machine->tia_players[player_index].phase,
                               machine->horizontal_clock, start);
        } else if (index == 0x12u || index == 0x13u) {
            /* Missile reset: armed W+4, blank-armed blank_end+2. */
            const size_t missile_index = (size_t)(index - 0x12u);
            const uint8_t start = object_reset_start(
                machine, machine->horizontal_clock, 4u, 2u, false);

            object_reset_phase(&machine->tia_missiles[missile_index].phase,
                               machine->horizontal_clock, start);
        } else if (index == 0x14u) {
            /* Ball reset: armed W+4, blank-armed blank_end+2. */
            const uint8_t start = object_reset_start(
                machine, machine->horizontal_clock, 4u, 2u, false);

            object_reset_phase(&machine->tia_ball.phase,
                               machine->horizontal_clock, start);
        } else if (index == 0x28u || index == 0x29u) {
            /* RESMP D1 hides and locks the missile to its player. On the
             * 1->0 release the missile phase is planted so its first pixel
             * is the player's first pixel +4 (1x), +6 (2x) or +10 (4x).
             * The phase counts visible clocks since the object's first
             * pixel, so the offset subtracts. */
            const size_t missile_index = (size_t)(index - 0x28u);
            const uint8_t player_mode = (uint8_t)(
                machine->tia_registers[0x04u + missile_index] & 7u);
            const unsigned int offset = player_mode == 5u ? 6u
                                     : (player_mode == 7u ? 10u : 4u);

            if ((machine->tia_registers[index] & 0x02u) != 0u &&
                (value & 0x02u) == 0u) {
                machine->tia_missiles[missile_index].phase = (uint8_t)(
                    ((unsigned int)machine->tia_players[missile_index].phase +
                     (unsigned int)TIA_VISIBLE_CLOCKS - offset) %
                    (unsigned int)TIA_VISIBLE_CLOCKS);
            }
        } else if (index == 0x2au) {
            /* HMOVE: read the five HMxx high nibbles and either apply the
             * net displacement now or defer it to the next line start. An
             * early HMOVE (any clock before k=74) also extends this line's
             * HBLANK to 76, which blanks playfield x 0-7. A k=74 write has
             * no comb and adds the late leftward 8. A k=75/76 write stores
             * the more-motion latches for an early HMOVE on the next line. */
            static const uint8_t hm_registers[5] = {
                0x20u, 0x21u, 0x22u, 0x23u, 0x24u
            };
            int delta[5];
            size_t i;

            for (i = 0u; i < 5u; i++) {
                delta[i] = hmove_delta((uint8_t)(
                    machine->tia_registers[hm_registers[i]] >> 4u));
            }
            if (machine->horizontal_clock == 75u ||
                machine->horizontal_clock == 76u) {
                hmove_defer_all(machine, delta);
            } else if (machine->horizontal_clock == 74u) {
                for (i = 0u; i < 5u; i++) {
                    delta[i] += 8;
                }
                hmove_apply_all(machine, delta);
            } else {
                hmove_apply_all(machine, delta);
                machine->tia_hblank_clocks = 76u;
            }
        } else if (index == 0x2bu) {
            /* HMCLR zeroes the five motion registers but leaves any deferred
             * more-motion latch intact, so a k=75/76 move still applies. */
            machine->tia_registers[0x20u] = 0u;
            machine->tia_registers[0x21u] = 0u;
            machine->tia_registers[0x22u] = 0u;
            machine->tia_registers[0x23u] = 0u;
            machine->tia_registers[0x24u] = 0u;
        }
    }

    switch (index) {
    case TIA_AUDC0:
    case TIA_AUDF0:
    case TIA_AUDV0:
        channel = &machine->tia_audio_channels[0];
        break;
    case TIA_AUDC1:
    case TIA_AUDF1:
    case TIA_AUDV1:
        channel = &machine->tia_audio_channels[1];
        break;
    default:
        break;
    }
    if (channel != NULL) {
        switch (index) {
        case TIA_AUDC0:
        case TIA_AUDC1:
            channel->pending_control = (uint8_t)(value & 0x0fu);
            break;
        case TIA_AUDF0:
        case TIA_AUDF1:
            channel->pending_frequency = (uint8_t)(value & 0x1fu);
            break;
        case TIA_AUDV0:
        case TIA_AUDV1:
            channel->pending_volume = (uint8_t)(value & 0x0fu);
            break;
        default:
            break;
        }
    }

    if (index == TIA_VSYNC) {
        const bool was_high =
            (machine->tia_registers[TIA_VSYNC] & VSYNC_MASK) != 0u;
        const bool will_be_high = (value & VSYNC_MASK) != 0u;
        if ((caps & TWX_PROFILE_CAP_COLOR_OBJECTS) != 0u) {
            if (!was_high && will_be_high) {
                machine->vsync_color_line_starts = 0u;
            } else if (was_high && !will_be_high) {
                if (machine->vsync_color_line_starts >=
                    VSYNC_REQUIRED_COLOR_LINE_STARTS) {
                    machine->frame_boundaries++;
                }
                machine->vsync_color_line_starts = 0u;
            }
        } else {
            if (was_high != will_be_high) {
                machine->vsync_line_high_entire =
                    machine->horizontal_clock == 0u && will_be_high;
            }
            if (was_high && !will_be_high) {
                if (machine->vsync_complete_lines >=
                    VSYNC_REQUIRED_COMPLETE_LINES) {
                    machine->frame_boundaries++;
                }
                machine->vsync_complete_lines = 0u;
            } else if (!was_high && will_be_high) {
                machine->vsync_complete_lines = 0u;
            }
        }
    }
    if (index == TIA_WSYNC) {
        machine->tia_wsync_wait = true;
    }
    machine->tia_registers[index] = value;
}

uint8_t twx_tia_read(twx_machine *machine, uint8_t address)
{
    const uint8_t reg = (uint8_t)(address & 0x0fu);
    const uint8_t mask = tia_driven_mask[reg];
    uint8_t driven = 0u;

    if (reg <= 0x07u) {
        driven = tia_collision_read(machine, (uint8_t)(reg | 0x30u));
    } else if (reg <= 0x0du) {
        if (reg == 0x0cu) {
            if ((machine->tia_registers[0x01u] & 0x40u) != 0u) {
                /* VBLANK D6 input latching is enabled. The latched input is
                 * unmodeled, so keep the documented high-D7 limit and let the
                 * low seven bits follow the latch. */
                driven = 0x80u;
            } else {
                /* INPT4 bit 7 is live fire (0 pressed, 1 released). */
                driven = machine->input_snapshot.joystick_fire ? 0x00u : 0x80u;
            }
        } else {
            /* INPT0-INPT3 and INPT5 have no connected paddle or P1 source in
             * this profile; a high D7 is deterministic profile policy. */
            driven = 0x80u;
        }
    }
    /* Only the driven bits come from the register; every undriven bit is the
     * last value the guest bus drove. The cast guards integer promotion. */
#ifdef TWX_ENABLE_IO_COUNTERS
    /* Phase 54 INST-01: a register with no driven bits ($0E/$0F) is the TIA
     * no-register read fallback. Only that site is counted; a modeled read
     * with any driven bit counts zero. */
    if (mask == 0u) {
        machine->tia_no_register_reads++;
    }
#endif
    return (uint8_t)((driven & mask) |
                     (machine->bus_latch & (uint8_t)~mask));
}
