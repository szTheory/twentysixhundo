#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"
#include "beacon_relay/route_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 2048u
#define CLOCKS 1700u

/* Fixture record: original project-authored NMOS 6507 byte recipes, no copied
 * program or graphics. Authorship permits local tests; redistribution reserved.
 * Source SHA256 is printed below; --dump-pf writes the exact 2048-byte image
 * to stdout so its SHA256 is independently reproducible. Entry/reset=$f800.
 * Atari Stella Programmer's Guide (1979), sections 3/4/5, and TIA hardware
 * manual sections 3.2/3.3: PF0 D4..7, PF1 D7..0, PF2 D0..7; four clocks/bit,
 * 20 bits per half, repeat or reverse the right half. Public primary sources:
 * https://www.atarimania.com/documents/stella_system_training_manual.pdf
 * https://web.atari.org/stellaes.pdf (hardware section + original diagrams).
 * Exact bus/sample policy: 7 reset cycles, LDA #=2, STA zp=3, NOP=2,
 * BIT zp=3; a write at clock W first affects sample W (sample W-1 preceded
 * that bus commit). Expectations below are literal intervals, not renderer
 * logic or recorded emulator output. Raw seven-bit colors discard D0.
 * Player oracle frozen before implementation: hardware manual pp15-17,
 * Figure1 p21 (cross-load wiring), Figure4 p23 (visible-only counter and
 * parallel-to-serial decode), pp30-32 (NUSIZ/HMP/RESP/HMOVE). These establish
 * counter/latch organization, D7-first, copies, signed two's-complement HMP
 * (positive left), not a numerical RESP propagation delay. DOCUMENTED MODEL
 * (Phase 21): each object runs a four-phase counter that advances one phase
 * per visible clock from clock 68, holds through HBLANK and wraps modulo 160.
 * A visible reset starts a player at W+5 (one-clock copies) or W+6 (2x/4x),
 * and a missile or the ball at W+4; a blank-armed reset starts at
 * blank_end+3 (player) or blank_end+2 (missile/ball), where blank_end is 68
 * normally and 76 on a combed line. The normal-line W=69 player-1x start at
 * x=7 is a measured exception. HMOVE at k<74 is early: it extends HBLANK to
 * 76, blanks playfield x 0-7 and applies the signed nibble net at the write
 * clock; k=74 has no comb and applies -(HMxx+8); k=75/76 defer the move to
 * the next line as an early HMOVE. HMCLR clears the motion registers but not
 * the more-motion latch. The late-HMOVE staircase and the exact comb
 * set/clear clocks are labeled policy, not an exact silicon trace. Exact
 * silicon propagation, in-flight serial restrobes and the visible-line HMOVE
 * distortion are not qualified. Tests pin the documented rule and the
 * labeled policy consequences, not hardware measurements.
 * Generated 2KiB image SHA256 (--dump-{pf,players,latches,wrap,reset,blank}):
 * pf: b3a81674c55ea4a545d6330f8c8acdfc7482d6f5308963e00c440fb0a218c202
 * players: 7348efd979d65bf7434e484abc8af1f4f26fb0f376a5e86bc093b3ce5a72da41
 * latches: ac93be2e92e98d174c1ce2d3e76259ca5e1b9af1667ae6be5050debad8897088
 * wrap: d86d537a11ad1a9ad1dee07a9e60cf1fcd8c2307fcaa5681d4efc7d9534f3555
 * reset: d3346fe4fa5007fee81187ec10dee3f279c54061791737d8bd025004a9861a6c
 * blank: 941d640d6b0096ff091779f83d94d8aa2b3e76b2d845233f4e1b8819d265bda0
 */
typedef struct recipe {
    uint8_t bytes[ROM_SIZE];
    size_t used;
    unsigned int clock;
    unsigned int failed_clock;
    unsigned int failed_target;
    bool valid;
} recipe;

static void begin(recipe *r)
{
    memset(r->bytes, 0xea, sizeof(r->bytes));
    r->bytes[0x7fcu] = 0x00u;
    r->bytes[0x7fdu] = 0xf8u;
    r->used = 0u;
    r->clock = 21u;
    r->failed_clock = 0u;
    r->failed_target = 0u;
    r->valid = true;
}

static void byte(recipe *r, uint8_t b)
{
    if (r->used >= 0x7fcu) {
        r->valid = false;
        r->failed_clock = r->clock;
        r->failed_target = r->clock;
        return;
    }
    r->bytes[r->used++] = b;
}

static void write_now(recipe *r, uint8_t reg, uint8_t value)
{
    byte(r, 0xa9u); byte(r, value); byte(r, 0x85u); byte(r, reg);
    r->clock += 15u;
}

static void write_at(recipe *r, unsigned int clock, uint8_t reg, uint8_t v)
{
    if (clock < r->clock + 15u || (clock - r->clock) % 3u != 0u) {
        r->valid = false; r->failed_clock = r->clock;
        r->failed_target = clock; return;
    }
    while (r->clock + 15u < clock) {
        unsigned int left = clock - r->clock - 15u;
        if (left == 9u || left == 15u) {
            byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
        } else if (left >= 6u) {
            byte(r, 0xeau); r->clock += 6u;
        } else {
            r->valid = false; r->failed_clock = r->clock;
            r->failed_target = clock; return;
        }
    }
    write_now(r, reg, v);
}

/* Use a prepared accumulator when adjacent TIA strobes are only three CPU
 * cycles apart; write_at's LDA+STA form needs five. */
static void store_at(recipe *r, unsigned int clock, uint8_t reg)
{
    if (clock < r->clock + 9u || (clock - r->clock) % 3u != 0u) {
        r->valid = false;
        r->failed_clock = r->clock;
        r->failed_target = clock;
        return;
    }
    while (r->clock + 9u < clock) {
        unsigned int left = clock - r->clock - 9u;
        if (left == 9u || left == 15u) {
            byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
        } else if (left >= 6u) {
            byte(r, 0xeau); r->clock += 6u;
        } else {
            r->valid = false;
            r->failed_clock = r->clock;
            r->failed_target = clock;
            return;
        }
    }
    byte(r, 0x85u); byte(r, reg); r->clock += 9u;
}

static void store_x_at(recipe *r, unsigned int clock, uint8_t reg)
{
    if (clock < r->clock + 9u || (clock - r->clock) % 3u != 0u) {
        r->valid = false;
        r->failed_clock = r->clock;
        r->failed_target = clock;
        return;
    }
    while (r->clock + 9u < clock) {
        unsigned int left = clock - r->clock - 9u;
        if (left == 9u || left == 15u) {
            byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
        } else if (left >= 6u) {
            byte(r, 0xeau); r->clock += 6u;
        } else {
            r->valid = false;
            r->failed_clock = r->clock;
            r->failed_target = clock;
            return;
        }
    }
    byte(r, 0x86u); byte(r, reg); r->clock += 9u;
}

static void store_y_at(recipe *r, unsigned int clock, uint8_t reg)
{
    if (clock < r->clock + 9u || (clock - r->clock) % 3u != 0u) {
        r->valid = false;
        r->failed_clock = r->clock;
        r->failed_target = clock;
        return;
    }
    while (r->clock + 9u < clock) {
        unsigned int left = clock - r->clock - 9u;
        if (left == 9u || left == 15u) {
            byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
        } else if (left >= 6u) {
            byte(r, 0xeau); r->clock += 6u;
        } else {
            r->valid = false;
            r->failed_clock = r->clock;
            r->failed_target = clock;
            return;
        }
    }
    byte(r, 0x84u); byte(r, reg); r->clock += 9u;
}

static void store_abs_at(recipe *r, unsigned int clock, uint16_t address)
{
    if (clock < r->clock + 12u || (clock - r->clock) % 3u != 0u) {
        r->valid = false;
        r->failed_clock = r->clock;
        r->failed_target = clock;
        return;
    }
    while (r->clock + 12u < clock) {
        const unsigned int left = clock - r->clock - 12u;
        if (left == 9u || left == 15u) {
            byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
        } else if (left >= 6u) {
            byte(r, 0xeau); r->clock += 6u;
        } else {
            r->valid = false;
            r->failed_clock = r->clock;
            r->failed_target = clock;
            return;
        }
    }
    byte(r, 0x8du);
    byte(r, (uint8_t)address);
    byte(r, (uint8_t)(address >> 8u));
    r->clock += 12u;
}

static void pad_for_store(recipe *r, unsigned int clock)
{
    if (clock < r->clock + 9u || (clock - r->clock) % 3u != 0u) {
        r->valid = false;
        r->failed_clock = r->clock;
        r->failed_target = clock;
        return;
    }
    while (r->clock + 9u < clock) {
        const unsigned int left = clock - r->clock - 9u;
        if (left == 9u || left == 15u) {
            byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
        } else if (left >= 6u) {
            byte(r, 0xeau); r->clock += 6u;
        } else {
            r->valid = false;
            r->failed_clock = r->clock;
            r->failed_target = clock;
            return;
        }
    }
}

static void end(recipe *r)
{
    uint16_t address = (uint16_t)(0xf800u + r->used);
    byte(r, 0x4cu); byte(r, (uint8_t)address);
    byte(r, (uint8_t)(address >> 8));
}

static void playfield_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x03u); /* background=1 at36 */
    write_now(r, 0x08u, 0x45u); /* PF=34 at51 */
    write_now(r, 0x0du, 0x10u); /* left cell0 */
    write_now(r, 0x0eu, 0x82u); /* cells4,10 */
    write_now(r, 0x0fu, 0x41u); /* cells12,18 */
    write_at(r, 486u, 0x0au, 1u); /* line2 reflect */
    write_at(r, 606u, 0x08u, 0x67u); /* line2 h150: color51 */
    write_at(r, 783u, 0x0du, 0x80u); /* line3 h99: reverse half sees new PF0 */
    end(r);
}

static bool create(twx_machine **m, const recipe *r)
{
    return r->valid &&
           twx_machine_create(TWX_PROFILE_NTSC_COLOR, m) == TWX_OK &&
           twx_machine_load_cartridge(*m, TWX_CART_UNBANKED_2K,
                                     r->bytes, ROM_SIZE) == TWX_OK;
}

static bool run(twx_machine *m, uint64_t clocks, uint32_t mask,
                twx_av_sample *samples, twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {samples, mask == 0u ? 0u : (size_t)clocks,
                                 mask};
    return twx_machine_advance(m, &input, clocks, &output, result) == TWX_OK &&
           result->consumed_color_clocks == clocks &&
           result->stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result->valid_channels == mask &&
           result->samples_written == (mask == 0u ? 0u : (size_t)clocks);
}

static bool capture(const recipe *r, twx_av_sample samples[CLOCKS + 1u])
{
    twx_machine *m = NULL;
    twx_advance_result result;
    twx_av_sample canary;
    bool ok, created, advanced;
    memset(samples, 0xa5, (CLOCKS + 1u) * sizeof(*samples));
    canary = samples[CLOCKS];
    created = create(&m, r);
    advanced = created && run(m, CLOCKS, TWX_CAPTURE_VIDEO, samples, &result);
    ok = advanced && result.guest_color_clock_after == CLOCKS &&
         memcmp(&canary, &samples[CLOCKS], sizeof(canary)) == 0;
    if (!r->valid || !created || !advanced) {
        (void)printf("# CAPTURE_FAILURE: recipe=%u clock=%u failed_at=%u target=%u used=%zu created=%u advanced=%u\n",
                     r->valid ? 1u : 0u, r->clock, r->failed_clock,
                     r->failed_target, r->used,
                     created ? 1u : 0u, advanced ? 1u : 0u);
    }
    twx_machine_destroy(m);
    return ok;
}

/* Deliberately asymmetric literal intervals: left0..3,16..19,40..43,
 * 48..51,72..75; repeated right80..83,96..99,120..123,128..131,152..155;
 * reflected right84..87,108..111,116..119,140..143,156..159. */
static uint8_t pf_expected(unsigned int h, bool reflect)
{
    if (h < 68u) return 1u;
    if ((h >= 68u && h < 72u) || (h >= 84u && h < 88u) ||
        (h >= 108u && h < 112u) || (h >= 116u && h < 120u) ||
        (h >= 140u && h < 144u)) return 34u;
    if (!reflect && ((h >= 148u && h < 152u) ||
                    (h >= 164u && h < 168u) ||
                    (h >= 188u && h < 192u) ||
                    (h >= 196u && h < 200u) ||
                    (h >= 220u && h < 224u))) return 34u;
    if (reflect && ((h >= 152u && h < 156u) ||
                   (h >= 176u && h < 180u) ||
                   (h >= 184u && h < 188u) ||
                   (h >= 208u && h < 212u) ||
                   (h >= 224u && h < 228u))) return 34u;
    return 1u;
}

static bool check_pf(const twx_av_sample *s, const char *control)
{
    unsigned int g;
    for (g = 228u; g < 912u; g++) {
        unsigned int h = g % 228u;
        uint8_t expected = pf_expected(h, g >= 456u);
        if (g >= 783u && h >= 212u && h < 216u) expected = 34u;
        if (g >= 783u && h >= 224u) expected = 1u;
        if (g >= 606u && expected == 34u) expected = 51u;
        if (strcmp(control, "shifted-pf") == 0 && g == 300u) expected = 34u;
        if (strcmp(control, "reversed-pf") == 0 && g == 296u) expected = 1u;
        if (s[g].color_code != expected ||
            s[g].video_flags != (h < 68u ? TWX_VIDEO_HBLANK : 0u) ||
            s[g].audio_channel_0 != 0u || s[g].audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: %s clock=%u expected=%u actual=%u\n",
                         control, g, expected, s[g].color_code);
            return false;
        }
    }
    return true;
}

static void player_setup(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x03u);
    write_now(r, 0x08u, 0x45u);
    write_now(r, 0x06u, 0x23u);
    write_now(r, 0x07u, 0x67u);
}

static void double_size_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 5u);       /* one double-size player */
    write_now(r, 0x1bu, 0xa5u);    /* 10100101, D7 first */
    write_at(r, 318u, 0x10u, 0u); /* line 1 h90, first pixel h95 */
    end(r);
}

static void object_latch_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 5u);       /* one double-size player */
    write_now(r, 0x1bu, 0u);       /* keep the default x0 object dark */
    write_at(r, 303u, 0x1bu, 0xa5u); /* data for the later RESP start */
    write_at(r, 318u, 0x10u, 0u); /* line 1 h90 -> first pixel h95 */
    write_at(r, 333u, 0x1bu, 0u); /* live GRP changes during that object */
    write_at(r, 348u, 0x1bu, 0x80u);
    write_at(r, 363u, 0x10u, 0u); /* second start -> first pixel h140 */
    end(r);
}

static void ball_missile_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 0x15u); /* P0 double-size, M0 width two clocks */
    write_now(r, 0x0au, 0x31u); /* reflect PF; ball width eight clocks */
    write_now(r, 0x08u, 0x8eu); /* PF and ball foreground */
    write_now(r, 0x06u, 0x8eu); /* P0 and M0 foreground */
    write_now(r, 0x24u, 0x20u); /* HMBL +2 clocks, left */
    write_now(r, 0x22u, 0x00u); /* HMM0 no movement */
    write_now(r, 0x1fu, 0x00u); /* keep row 1 reset pulses dark */
    write_now(r, 0x1du, 0x00u);
    write_at(r, 411u, 0x14u, 0u); /* row 1 h183: RESBL */
    write_at(r, 435u, 0x12u, 0u); /* row 1 h207: RESM0 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 462u, 0x2au); /* row 2 h6: HMOVE */
    store_at(r, 471u, 0x1fu); /* row 2 h15: ENABL */
    store_at(r, 480u, 0x1du); /* row 2 h24: ENAM0 */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 699u, 0x1fu); /* row 3 h15: ENABL off */
    store_at(r, 708u, 0x1du); /* row 3 h24: ENAM0 off */
    end(r);
}

static void missile_width_recipe(recipe *r, unsigned int width_code)
{
    player_setup(r);
    write_now(r, 0x04u, (uint8_t)((width_code << 4u) | 5u));
    write_now(r, 0x06u, 0x8eu);
    write_now(r, 0x1du, 0u);
    write_at(r, 435u, 0x12u, 0u); /* row 1 h207: RESM0 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 480u, 0x1du);    /* row 2 h24: ENAM0 */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 708u, 0x1du);    /* row 3 h24: ENAM0 off */
    end(r);
}

static bool check_missile_width(const twx_av_sample *samples,
                                unsigned int width_code)
{
    static const unsigned int widths[4] = {1u, 2u, 4u, 8u};
    unsigned int clock;
    unsigned int run_start = CLOCKS;
    for (clock = 0u; clock < CLOCKS; clock++) {
        const unsigned int line = clock / 228u;
        const unsigned int h = clock % 228u;
        uint8_t expected = 1u;
        /* RESM0 at h207 arms W+4, so the first pixel is clock 211. */
        if (line == 2u && h >= 211u && h < 211u + widths[width_code]) {
            expected = 0x47u;
        }
        if (line == 0u) continue; /* The ROM is still configuring the TIA. */
        if (line == 2u && samples[clock].color_code == 0x47u &&
            run_start == CLOCKS) {
            run_start = h;
        } else if (line == 2u && samples[clock].color_code != 0x47u &&
                   run_start != CLOCKS) {
            (void)printf("# WIDTH_RUN: code=%u h=[%u,%u)\n",
                         width_code, run_start, h);
            run_start = CLOCKS;
        }
        if (samples[clock].color_code != expected ||
            samples[clock].video_flags !=
                (h < 68u ? TWX_VIDEO_HBLANK : 0u) ||
            samples[clock].audio_channel_0 != 0u ||
            samples[clock].audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: missile-width code=%u clock=%u expected=%u actual=%u\n",
                         width_code, clock, expected,
                         samples[clock].color_code);
            return false;
        }
    }
    if (run_start != CLOCKS) {
        (void)printf("# WIDTH_RUN: code=%u h=[%u,228)\n",
                     width_code, run_start);
    }
    return true;
}

static bool missile_width_codes(void)
{
    twx_av_sample samples[CLOCKS + 1u];
    unsigned int code;
    bool ok = true;
    for (code = 0u; code < 4u; code++) {
        recipe r;
        missile_width_recipe(&r, code);
        if (!capture(&r, samples)) return false;
        ok = check_missile_width(samples, code) && ok;
    }
    return ok;
}

static void beacon_dot_transition_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 0x15u); /* mode 5; two-clock P0 missile */
    write_now(r, 0x05u, 0x15u); /* mode 5; two-clock P1 missile */
    write_now(r, 0x0au, 0x11u); /* reflected PF; two-clock ball */
    write_now(r, 0x08u, 0x8eu);
    write_now(r, 0x06u, 0x8eu);
    write_now(r, 0x07u, 0x8eu);
    write_now(r, 0x24u, 0x10u); /* one-clock BL fine motion */
    write_now(r, 0x22u, 0x00u);
    write_now(r, 0x23u, 0x00u); /* no M1 motion at the measured position */
    write_now(r, 0x1fu, 0u);
    write_now(r, 0x1du, 0u);
    write_now(r, 0x1eu, 0u);
    byte(r, 0xa2u); byte(r, 0xc0u); r->clock += 6u; /* LDX #$C0 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 363u, 0x13u); /* row 1 h135: RESM1, preposition x73 */
    store_at(r, 384u, 0x14u); /* row 1 h156: RESBL, preposition x93 */
    store_at(r, 435u, 0x12u); /* row 1 h207: RESM0, preposition x145 */
    store_at(r, 462u, 0x2au); /* row 2 h6: HMOVE */
    store_x_at(r, 471u, 0x24u); /* row 2 h15: prepare row-3 ball motion */
    store_at(r, 480u, 0x1fu); /* row 2 h24: ENABL */
    store_at(r, 489u, 0x1eu); /* row 2 h33: ENAM1 */
    store_at(r, 498u, 0x1du); /* row 2 h42: ENAM0 */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 603u, 0x1eu); /* row 2 h147: ENAM1 off after its dot */
    byte(r, 0xa9u); byte(r, 0x03u); r->clock += 6u;
    store_at(r, 630u, 0x08u); /* row 2 h174: mask early BL with background */
    store_at(r, 639u, 0x14u); /* row 2 h183: position next-row BL */
    byte(r, 0xa9u); byte(r, 0x20u); r->clock += 6u;
    store_at(r, 654u, 0x24u); /* row 2 h198: correct delayed row-3 position */
    store_at(r, 690u, 0x2au); /* row 3 h6: HMOVE */
    byte(r, 0xa9u); byte(r, 0x8eu); r->clock += 6u;
    store_at(r, 705u, 0x08u); /* row 3 h21: restore ball/PF color */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 720u, 0x1fu); /* row 3 h36: re-enable ball */
    write_at(r, 735u, 0x0au, 0x31u); /* row 3 h51: ball width eight */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 885u, 0x1fu); /* row 3 h201: ENABL off */
    store_at(r, 906u, 0x1du); /* row 3 h222: ENAM0 off */
    end(r);
}

static bool check_beacon_dot_transition(const twx_av_sample *samples)
{
    unsigned int clock;
    unsigned int line;
    for (line = 1u; line <= 4u; line++) {
        unsigned int h;
        unsigned int run_start = 228u;
        for (h = 68u; h < 228u; h++) {
            const uint8_t color = samples[line * 228u + h].color_code;
            if (color == 0x47u && run_start == 228u) {
                run_start = h;
            } else if (color != 0x47u && run_start != 228u) {
                (void)printf("# DOT_RUN: line=%u h=[%u,%u)\n",
                             line, run_start, h);
                run_start = 228u;
            }
        }
        if (run_start != 228u) {
            (void)printf("# DOT_RUN: line=%u h=[%u,228)\n",
                         line, run_start);
        }
    }
    for (clock = 228u; clock < CLOCKS; clock++) {
        const unsigned int line = clock / 228u;
        const unsigned int h = clock % 228u;
        /* Lines 2 and 3 write an early HMOVE, so their comb blanks x 0-7. */
        const unsigned int hblank_end =
            (line == 2u || line == 3u) ? 76u : 68u;
        uint8_t expected = 1u;
        /* RESM1 h135 -> x71 (h139-140); RESBL h156 -> x92, line-2 HMOVE
         * left one -> x91 (h159-160); RESM0 h207 -> x143 (h211-212). On
         * line 3 the ball restarts at x119 after the line-2 h183 RESBL and
         * the line-3 HMOVE moves it left two to x117 (h185-192). */
        if (line == 2u &&
            ((h >= 139u && h < 141u) || (h >= 159u && h < 161u) ||
             (h >= 211u && h < 213u))) {
            expected = 0x47u;
        } else if (line == 3u &&
                   ((h >= 185u && h < 193u) ||
                    (h >= 211u && h < 213u))) {
            expected = 0x47u;
        }
        if (samples[clock].color_code != expected ||
            samples[clock].video_flags !=
                (h < hblank_end ? TWX_VIDEO_HBLANK : 0u) ||
            samples[clock].audio_channel_0 != 0u ||
            samples[clock].audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: beacon-dot-transition line=%u h=%u expected=%u actual=%u\n",
                         line, h, expected, samples[clock].color_code);
            return false;
        }
    }
    return true;
}

static void beacon_title_row_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x03u); /* background color code 1 */
    write_now(r, 0x04u, 0x15u); /* mode 5; two-clock P0 missile */
    write_now(r, 0x05u, 0x15u); /* mode 5; two-clock P1 missile */
    write_now(r, 0x0au, 0x11u); /* reflected PF; two-clock ball */
    /* HMP stays at reset zero for this capture; isolate RESP offsets first. */
    write_now(r, 0x08u, 0x8eu);
    write_now(r, 0x06u, 0x8eu);
    write_now(r, 0x07u, 0x8eu);
    write_now(r, 0x24u, 0x10u); /* one-clock BL fine motion */
    write_now(r, 0x22u, 0x10u); /* one-clock M0 correction for x93 */
    write_now(r, 0x23u, 0x00u);
    /* The reset TIA starts players, missiles, ball, and PF disabled. */
    byte(r, 0xa2u); byte(r, 0x82u); r->clock += 6u; /* P0 row data */
    byte(r, 0xa0u); byte(r, 0x51u); r->clock += 6u; /* P1 row data */
    store_at(r, 303u, 0x10u); /* line 1 h75: dark P0 preposition */
    store_at(r, 321u, 0x11u); /* line 1 h93: dark P1 preposition */
    store_x_at(r, 339u, 0x1bu); /* line 1 h111: load P0 row data */
    byte(r, 0xa2u); byte(r, 0x20u); r->clock += 6u;
    store_y_at(r, 354u, 0x1cu); /* line 1 h126: load P1 row data */
    store_at(r, 363u, 0x13u); /* line 1 h135: RESM1 at x73 */
    byte(r, 0xa0u); byte(r, 0x03u); r->clock += 6u; /* Y: BL background color */
    store_at(r, 384u, 0x12u); /* line 1 h156: preposition M0 for x93 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 462u, 0x2au); /* line 2 h6: HMOVE */
    store_x_at(r, 471u, 0x24u); /* line 2 h15: row-3 ball motion */
    store_y_at(r, 480u, 0x08u); /* line 2 h24: hide ball/PF on row 2 */
    store_at(r, 495u, 0x1eu); /* line 2 h39: ENAM1 */
    store_at(r, 504u, 0x1du); /* line 2 h48: ENAM0 */
    store_at(r, 528u, 0x10u); /* P0 $82 window starts x9 */
    store_at(r, 546u, 0x11u); /* P1 $51 window starts x21 */
    store_at(r, 564u, 0x10u); /* P0 $82 window starts x45 */
    write_at(r, 579u, 0x1cu, 0x22u); /* P1 windows at x109/x117 */
    write_at(r, 594u, 0x1bu, 0x51u); /* P0 windows at x125/x129/x137 */
    store_x_at(r, 603u, 0x1eu); /* line 2 h147: ENAM1 off after dot */
    store_abs_at(r, 624u, 0x0011u); /* line 2 h168: P1 $22 window */
    store_at(r, 633u, 0x14u); /* line 2 h177: position next-row BL */
    store_at(r, 642u, 0x10u); /* line 2 h186: P0 $51 window */
    store_at(r, 663u, 0x12u); /* line 2 h207: M0 dot at x145 */
    byte(r, 0xa9u); byte(r, 0x8eu); r->clock += 6u;
    store_at(r, 690u, 0x2au); /* line 3 h6: HMOVE */
    byte(r, 0xa9u); byte(r, 0x8eu); r->clock += 6u;
    store_at(r, 705u, 0x08u); /* line 3 h21: restore ball/PF color */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 720u, 0x1fu); /* line 3 h36: enable ball after restore */
    write_at(r, 735u, 0x0au, 0x31u); /* line 3 h51: ball width eight */
    end(r);
}

/* Optimistic first-row kernel proof for the 12-character heading.  The
 * reflected playfield supplies three full 4-clock cells; seven latched
 * NUSIZ5 windows carry the remaining two-clock glyph groups, and M0 supplies
 * the one residual pair.  This test checks the independent frozen row mask. */
static void beacon_heading_row0_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x00u); /* black field */
    write_now(r, 0x08u, 0x8eu); /* PF secondary */
    write_now(r, 0x06u, 0x8eu); /* P0 secondary */
    write_now(r, 0x07u, 0x8eu); /* P1 secondary */
    write_now(r, 0x04u, 0x15u); /* P0 double-size, M0 two clocks */
    write_now(r, 0x05u, 0x15u); /* P1 double-size, M1 two clocks */
    write_now(r, 0x0au, 0x01u); /* reflected playfield */
    write_now(r, 0x22u, 0xc0u); /* M0 four-clock right correction */
    write_now(r, 0x1bu, 0x00u);
    write_now(r, 0x1cu, 0x00u);
    byte(r, 0xa2u); byte(r, 0xf3u); r->clock += 6u;
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    store_at(r, 303u, 0x10u); /* line 1 h75: dark P0 phase */
    store_at(r, 321u, 0x11u); /* line 1 h93: dark P1 phase */
    store_x_at(r, 339u, 0x1bu); /* line 1 h111: P0 window zero */
    byte(r, 0xa0u); byte(r, 0xceu); r->clock += 6u;
    store_y_at(r, 354u, 0x1cu); /* line 1 h126: P1 window one */
    write_at(r, 417u, 0x12u, 0u); /* line 1 h189: preposition M0 */
    byte(r, 0xa2u); byte(r, 0x93u); r->clock += 6u;
    byte(r, 0xa0u); byte(r, 0x1au); r->clock += 6u;
    byte(r, 0xa9u); byte(r, 0x51u); r->clock += 6u;
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    store_at(r, 462u, 0x2au); /* line 2 h6: apply M0 correction */
    store_x_at(r, 471u, 0x1du); /* line 2 h15: enable M0 */
    write_at(r, 486u, 0x0eu, 0x20u); /* line 2 h30: PF cell 6 */
    write_at(r, 501u, 0x0fu, 0x09u); /* line 2 h45: PF cells 12/15 */
    byte(r, 0xa9u); byte(r, 0x51u); r->clock += 6u;
    byte(r, 0xeau); r->clock += 6u;
    byte(r, 0xeau); r->clock += 6u;
    store_at(r, 528u, 0x10u); /* x9 P0: F3 already loaded */
    store_at(r, 537u, 0x1bu); /* P0 next window: 51 */
    store_at(r, 546u, 0x11u); /* x27 P1: CE already loaded */
    store_x_at(r, 555u, 0x1cu); /* P1 next window: 93 */
    store_at(r, 564u, 0x10u); /* x45 P0 */
    store_y_at(r, 573u, 0x1bu); /* P0 next window: 1A */
    store_at(r, 582u, 0x11u); /* x63 P1 */
    byte(r, 0xa9u); byte(r, 0xdau); r->clock += 6u;
    store_at(r, 597u, 0x1cu); /* P1 next window: DA */
    store_at(r, 606u, 0x10u); /* x87 P0 */
    store_x_at(r, 615u, 0x1bu); /* P0 next window: 93 */
    store_at(r, 624u, 0x11u); /* x105 P1 */
    byte(r, 0xa0u); byte(r, 0xceu); r->clock += 6u;
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    byte(r, 0xeau); r->clock += 6u;
    store_at(r, 654u, 0x10u); /* x135 P0 */
    byte(r, 0xeau); r->clock += 6u;
    byte(r, 0xeau); r->clock += 6u;
    byte(r, 0xeau); r->clock += 6u;
    store_at(r, 681u, 0x02u); /* line 2 h225: end at scanline boundary */
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u; /* preserve M0 phase */
    write_at(r, 705u, 0x1bu, 0xf3u); /* first P0 pattern */
    write_at(r, 720u, 0x1cu, 0xceu); /* first P1 pattern */
    byte(r, 0xa9u); byte(r, 0x51u); r->clock += 6u;
    byte(r, 0xa2u); byte(r, 0x93u); r->clock += 6u;
    byte(r, 0xa0u); byte(r, 0x1au); r->clock += 6u;
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    store_at(r, 756u, 0x10u); /* x9 P0 */
    store_at(r, 765u, 0x1bu); /* next P0 pattern */
    store_at(r, 774u, 0x11u); /* x27 P1 */
    store_x_at(r, 783u, 0x1cu); /* next P1 pattern */
    store_at(r, 792u, 0x10u); /* x45 P0 */
    store_y_at(r, 801u, 0x1bu); /* next P0 pattern */
    store_at(r, 810u, 0x11u); /* x63 P1 */
    byte(r, 0xa9u); byte(r, 0xdau); r->clock += 6u;
    store_at(r, 825u, 0x1cu); /* next P1 pattern */
    store_at(r, 834u, 0x10u); /* x87 P0 */
    store_x_at(r, 843u, 0x1bu); /* next P0 pattern */
    store_at(r, 852u, 0x11u); /* x105 P1 */
    byte(r, 0xa9u); byte(r, 0x20u); r->clock += 6u;
    store_at(r, 867u, 0x22u); /* M0 moves left two clocks after row 0 */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 882u, 0x10u); /* x135 P0 */
    store_at(r, 891u, 0x0eu); /* clear row-0 PF after its final cell */
    store_at(r, 900u, 0x0fu);
    store_at(r, 909u, 0x02u); /* line 3 h225: end repeated text row */
    store_at(r, 918u, 0x2au); /* line 4 h6: move the persistent M0 */
    write_at(r, 933u, 0x1bu, 0x9au); /* preload row-1 P0 in HBLANK */
    write_at(r, 948u, 0x1cu, 0x13u); /* preload row-1 P1 in HBLANK */
    byte(r, 0xa9u); byte(r, 0x9au); r->clock += 6u;
    byte(r, 0xa2u); byte(r, 0xdbu); r->clock += 6u;
    byte(r, 0xa0u); byte(r, 0x13u); r->clock += 6u;
    store_at(r, 984u, 0x10u); /* row 1, x9 P0 */
    store_at(r, 993u, 0x1bu);
    store_at(r, 1002u, 0x11u); /* x27 P1 */
    store_x_at(r, 1011u, 0x1cu);
    store_at(r, 1020u, 0x10u); /* x45 P0 */
    store_y_at(r, 1029u, 0x1bu);
    store_at(r, 1038u, 0x11u); /* x63 P1 */
    byte(r, 0xa9u); byte(r, 0x82u); r->clock += 6u;
    store_at(r, 1053u, 0x1cu);
    store_at(r, 1062u, 0x10u); /* x87 P0 */
    store_y_at(r, 1071u, 0x1bu);
    store_at(r, 1080u, 0x11u); /* x105 P1 */
    byte(r, 0xa9u); byte(r, 0xd3u); r->clock += 6u;
    store_at(r, 1095u, 0x1bu);
    store_at(r, 1110u, 0x10u); /* x135 P0 */
    store_at(r, 1137u, 0x02u); /* line 4 h225 */
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    write_at(r, 1161u, 0x1bu, 0x9au); /* row-1 repeat P0 preload */
    write_at(r, 1176u, 0x1cu, 0x13u); /* row-1 repeat P1 preload */
    byte(r, 0xa9u); byte(r, 0x9au); r->clock += 6u;
    byte(r, 0xa2u); byte(r, 0xdbu); r->clock += 6u;
    byte(r, 0xa0u); byte(r, 0x13u); r->clock += 6u;
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    store_at(r, 1212u, 0x10u); /* row 1 repeat, x9 P0 */
    store_at(r, 1221u, 0x1bu);
    store_at(r, 1230u, 0x11u); /* x27 P1 */
    store_x_at(r, 1239u, 0x1cu);
    store_at(r, 1248u, 0x10u); /* x45 P0 */
    store_y_at(r, 1257u, 0x1bu);
    store_at(r, 1266u, 0x11u); /* x63 P1 */
    byte(r, 0xa9u); byte(r, 0x82u); r->clock += 6u;
    store_at(r, 1281u, 0x1cu);
    store_at(r, 1290u, 0x10u); /* x87 P0 */
    store_y_at(r, 1299u, 0x1bu);
    store_at(r, 1308u, 0x11u); /* x105 P1 */
    byte(r, 0xa9u); byte(r, 0xd3u); r->clock += 6u;
    store_at(r, 1323u, 0x1bu);
    store_at(r, 1338u, 0x10u); /* x135 P0 */
    store_at(r, 1365u, 0x02u); /* line 5 h225 */
    end(r);
}

/* Source row 1 has no complete PF cells.  Seven latched player windows and
 * the already-positioned two-clock M0 residual implement the fixed glyphs.
 * The following line carries M0 forward without another HMOVE. */
static void beacon_heading_row1_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x00u);
    write_now(r, 0x08u, 0x8eu);
    write_now(r, 0x06u, 0x8eu);
    write_now(r, 0x07u, 0x8eu);
    write_now(r, 0x04u, 0x15u);
    write_now(r, 0x05u, 0x15u);
    write_now(r, 0x0au, 0x01u);
    write_now(r, 0x0eu, 0x00u);
    write_now(r, 0x0fu, 0x00u);
    write_now(r, 0x22u, 0xe0u); /* shift M0 two clocks earlier than row 0 */
    write_now(r, 0x1bu, 0x00u);
    write_now(r, 0x1cu, 0x00u);
    byte(r, 0xa2u); byte(r, 0x9au); r->clock += 6u;
    byte(r, 0xa0u); byte(r, 0x13u); r->clock += 6u;
    store_at(r, 303u, 0x10u); /* line 1 h75: dark P0 phase */
    store_at(r, 321u, 0x11u); /* line 1 h93: dark P1 phase */
    store_x_at(r, 339u, 0x1bu); /* P0 initial 9A */
    store_y_at(r, 354u, 0x1cu); /* P1 initial 13 */
    byte(r, 0xa2u); byte(r, 0xdbu); r->clock += 6u;
    byte(r, 0xa0u); byte(r, 0x13u); r->clock += 6u;
    byte(r, 0xa9u); byte(r, 0x9au); r->clock += 6u;
    store_at(r, 417u, 0x12u); /* line 1 h189: preposition M0 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    pad_for_store(r, 462u);
    store_at(r, 462u, 0x2au); /* line 2 h6: apply M0 correction */
    store_at(r, 471u, 0x1du); /* line 2 h15: enable M0 */
    byte(r, 0xa9u); byte(r, 0x9au); r->clock += 6u;
    pad_for_store(r, 528u);
    store_at(r, 528u, 0x10u); /* P0 x9 */
    store_at(r, 537u, 0x1bu); /* P0 9A, same glyph */
    store_at(r, 546u, 0x11u); /* P1 x27 */
    store_x_at(r, 555u, 0x1cu); /* P1 DB for x63 */
    store_at(r, 564u, 0x10u); /* P0 x45 */
    store_y_at(r, 573u, 0x1bu); /* P0 13 for x87 */
    store_at(r, 582u, 0x11u); /* P1 x63 */
    byte(r, 0xa9u); byte(r, 0x82u); r->clock += 6u;
    store_at(r, 597u, 0x1cu); /* P1 82 for x105 */
    store_at(r, 606u, 0x10u); /* P0 x87 */
    store_y_at(r, 615u, 0x1bu); /* P0 13 remains through x135 */
    store_at(r, 624u, 0x11u); /* P1 x105 */
    byte(r, 0xa9u); byte(r, 0xd3u); r->clock += 6u;
    store_at(r, 639u, 0x1bu); /* P0 D3 for x135 */
    store_at(r, 654u, 0x10u); /* P0 x135 */
    pad_for_store(r, 681u);
    store_at(r, 681u, 0x02u); /* line 2 h225: end at scanline boundary */
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u; /* M0 position persists */
    write_at(r, 705u, 0x1bu, 0x9au); /* restore P0 row data in HBLANK */
    write_at(r, 720u, 0x1cu, 0x13u); /* restore P1 row data in HBLANK */
    byte(r, 0xa9u); byte(r, 0x9au); r->clock += 6u;
    byte(r, 0xa2u); byte(r, 0xdbu); r->clock += 6u;
    byte(r, 0xa0u); byte(r, 0x13u); r->clock += 6u;
    byte(r, 0x24u); byte(r, 0x80u); r->clock += 9u;
    store_at(r, 756u, 0x10u); /* P0 x9 */
    store_at(r, 765u, 0x1bu); /* P0 9A */
    store_at(r, 774u, 0x11u); /* P1 x27 */
    store_x_at(r, 783u, 0x1cu); /* P1 DB */
    store_at(r, 792u, 0x10u); /* P0 x45 */
    store_y_at(r, 801u, 0x1bu); /* P0 13 */
    store_at(r, 810u, 0x11u); /* P1 x63 */
    byte(r, 0xa9u); byte(r, 0x82u); r->clock += 6u;
    store_at(r, 825u, 0x1cu); /* P1 82 */
    store_at(r, 834u, 0x10u); /* P0 x87 */
    store_y_at(r, 843u, 0x1bu); /* P0 13 */
    store_at(r, 852u, 0x11u); /* P1 x105 */
    byte(r, 0xa9u); byte(r, 0xd3u); r->clock += 6u;
    store_at(r, 867u, 0x1bu); /* P0 D3 */
    store_at(r, 882u, 0x10u); /* P0 x135 */
    pad_for_store(r, 909u);
    store_at(r, 909u, 0x02u); /* line 3 h225: end repeated text row */
    end(r);
}

static bool check_beacon_heading_row0(const twx_av_sample *samples)
{
    /* Phase 21 re-derivation: the documented live-latch rule applied to the
     * row-0 recipe at the W+6 double-width start. Line 2 is the transition
     * row; line 3 is the stable source-row-0 raster. */
    static const char *const row2 =
        "0000000000011110011000001111111000110000111100001111111100111111110000110100110000000000000000111111111100111111111100110000000001101111110000110000111100000000";
    static const char *const row3 =
        "0000000000111100110000001111111000110000111100001111111100111111110000110100110000000000000000111111111100111111111100110000000001101111110000110000111100000000";
    unsigned int x;
    for (x = 0u; x < TWX_BEACON_CROP_WIDTH; ++x) {
        const twx_av_sample *sample = &samples[2u * 228u + 68u + x];
        const twx_av_sample *repeat = &samples[3u * 228u + 68u + x];
        const uint8_t expected = row2[x] == '1' ? 0x47u : 0u;
        const uint8_t expected_repeat = row3[x] == '1' ? 0x47u : 0u;
        if (sample->color_code != expected ||
            sample->video_flags !=
                (x < 8u ? TWX_VIDEO_HBLANK : 0u) ||
            sample->audio_channel_0 != 0u || sample->audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: beacon-heading-row0 x=%u expected=%u actual=%u flags=%u\n",
                         x, expected, sample->color_code,
                         sample->video_flags);
            return false;
        }
        if (repeat->color_code != expected_repeat ||
            repeat->video_flags != 0u || repeat->audio_channel_0 != 0u ||
            repeat->audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: beacon-heading-row0-repeat x=%u expected=%u actual=%u flags=%u\n",
                         x, expected_repeat, repeat->color_code,
                         repeat->video_flags);
            return false;
        }
    }
    return true;
}

static bool check_beacon_heading_transition(const twx_av_sample *samples)
{
    /* Phase 21 re-derivation for the row-0 recipe's source-row-1 lines. */
    static const char *const row4 =
        "0000000000011000011110011000000100111100111100110000110000111100111100111000110000000000000000110000111100110000000000110000000110000000111100110000111100000000";
    static const char *const row5 =
        "0000000000110000111100110000000100111100111100110000110000111100111100111000110000000000000000110000111100110000000000110000000110000000111100110000111100000000";
    unsigned int x;
    for (x = 0u; x < TWX_BEACON_CROP_WIDTH; ++x) {
        const twx_av_sample *first = &samples[4u * 228u + 68u + x];
        const twx_av_sample *repeat = &samples[5u * 228u + 68u + x];
        const uint8_t expected_first = row4[x] == '1' ? 0x47u : 0u;
        const uint8_t expected_repeat = row5[x] == '1' ? 0x47u : 0u;
        if (first->color_code != expected_first ||
            first->video_flags != (x < 8u ? TWX_VIDEO_HBLANK : 0u) ||
            first->audio_channel_0 != 0u || first->audio_channel_1 != 0u ||
            repeat->color_code != expected_repeat || repeat->video_flags != 0u ||
            repeat->audio_channel_0 != 0u || repeat->audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: beacon-heading-transition x=%u expected=%u/%u actual=%u/%u\n",
                         x, expected_first, expected_repeat,
                         first->color_code, repeat->color_code);
            return false;
        }
    }
    return true;
}

static bool check_beacon_heading_row1(const twx_av_sample *samples)
{
    /* Phase 21 re-derivation for the row-1 recipe at the W+6 start. */
    static const char *const row2 =
        "0000000000011000011110011000000100111100111100110000110000111100111100111000110000000000000000110000111100110000000000110000000110000000111100110000111100000000";
    static const char *const row3 =
        "0000000000110000111100110000000100111100111100110000110000111100111100111000110000000000000000110000111100110000000000110000000110000000111100110000111100000000";
    unsigned int x;
    for (x = 0u; x < TWX_BEACON_CROP_WIDTH; ++x) {
        const twx_av_sample *first = &samples[2u * 228u + 68u + x];
        const twx_av_sample *repeat = &samples[3u * 228u + 68u + x];
        const uint8_t expected_first = row2[x] == '1' ? 0x47u : 0u;
        const uint8_t expected_repeat = row3[x] == '1' ? 0x47u : 0u;
        if (first->color_code != expected_first ||
            first->video_flags != (x < 8u ? TWX_VIDEO_HBLANK : 0u) ||
            first->audio_channel_0 != 0u || first->audio_channel_1 != 0u ||
            repeat->color_code != expected_repeat || repeat->video_flags != 0u ||
            repeat->audio_channel_0 != 0u || repeat->audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: beacon-heading-row1 x=%u expected=%u/%u actual=%u/%u\n",
                         x, expected_first, expected_repeat,
                         first->color_code, repeat->color_code);
            return false;
        }
    }
    return true;
}

static bool check_beacon_title_row(const twx_av_sample *samples)
{
    /* Re-derived from the documented Phase 21 rule. Line 2's early HMOVE
     * makes the h72 RESP0 blank-armed at blank_end 76, so P0 starts at
     * x=11; the later visible resets use W+6 (P0 x46/x124, P1 x28/x106),
     * RESM1 arms x71, the line-2 HMOVE moves M0 to x91, and the h207 RESM0
     * arms x143. Runs are x intervals [first,last). */
    static const unsigned int runs[][2] = {
        {11u,13u}, {23u,25u}, {30u,32u}, {34u,36u}, {42u,44u},
        {46u,48u}, {58u,60u}, {71u,73u}, {91u,93u}, {110u,112u},
        {118u,120u}, {126u,128u}, {130u,132u}, {138u,140u}, {143u,145u}
    };
    unsigned int h;
    unsigned int run_start = 228u;
    for (h = 68u; h < 228u; h++) {
        const uint8_t color = samples[2u*228u + h].color_code;
        if (color == 0x47u && run_start == 228u) {
            run_start = h;
        } else if (color != 0x47u && run_start != 228u) {
            (void)printf("# TITLE_ACTUAL_RUN h=[%u,%u)\n", run_start, h);
            run_start = 228u;
        }
    }
    if (run_start != 228u) {
        (void)printf("# TITLE_ACTUAL_RUN h=[%u,228)\n", run_start);
    }
    for (h = 68u; h < 228u; h++) {
        uint8_t expected = 1u;
        size_t i;
        for (i = 0u; i < sizeof(runs)/sizeof(runs[0]); i++) {
            if (h >= runs[i][0] + 68u && h < runs[i][1] + 68u) {
                expected = 0x47u;
                break;
            }
        }
        if (samples[2u*228u + h].color_code != expected ||
            samples[2u*228u + h].video_flags !=
                (h < 76u ? TWX_VIDEO_HBLANK : 0u) ||
            samples[2u*228u + h].audio_channel_0 != 0u ||
            samples[2u*228u + h].audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: beacon-title-row h=%u expected=%u actual=%u\n",
                         h, expected,
                         samples[2u*228u + h].color_code);
            return false;
        }
    }
    return true;
}

static void beacon_heading_row6_objects_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x09u, 0x03u); /* black background */
    write_now(r, 0x04u, 0x15u); /* P0 mode5, M0 width2 */
    write_now(r, 0x05u, 0x15u); /* P1 mode5, M1 width2 */
    write_now(r, 0x0au, 0x21u); /* reflected PF, ball width4 */
    write_now(r, 0x08u, 0x8eu); /* ball/PF foreground */
    write_now(r, 0x07u, 0x8eu); /* M1 foreground */
    write_now(r, 0x24u, 0x00u); /* no ball motion */
    write_now(r, 0x23u, 0x50u); /* five phase steps left for M1 */
    write_now(r, 0x1fu, 0u);    /* ball disabled until output line */
    write_now(r, 0x1eu, 0u);    /* M1 disabled until output line */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 411u, 0x14u);     /* row1 h183: RESBL */
    store_at(r, 420u, 0x13u);     /* row1 h192: RESM1 */
    store_at(r, 429u, 0x2au);     /* row1 h201: HMOVE */
    store_at(r, 918u, 0x1fu);     /* row4 h6: ENABL */
    store_at(r, 927u, 0x1eu);     /* row4 h15: ENAM1 */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 1155u, 0x1fu);    /* row5 h15: ENABL off */
    store_at(r, 1164u, 0x1eu);    /* row5 h24: ENAM1 off */
    end(r);
}

static bool check_beacon_heading_row6_objects(const twx_av_sample *samples,
                                              const char *control)
{
    unsigned int clock;
    for (clock = 0u; clock < CLOCKS; clock++) {
        const unsigned int line = clock / 228u;
        const unsigned int h = clock % 228u;
        /* RESBL at h183 arms x119 and RESM1 at h192 arms x128; the h201
         * HMOVE moves M1 left five to x123, so the ball (width four) and M1
         * (width two) light clocks 187-192 on the output line. */
        uint8_t expected =
            line == 4u && h >= 187u && h < 193u ? 0x47u : 1u;
        if (strcmp(control, "wrong-row6-overlap") == 0 && line == 4u &&
            h == 186u) {
            expected = 0x47u;
        }
        if (line == 0u) continue; /* ROM setup is outside the recipe window. */
        if (samples[clock].color_code != expected ||
            samples[clock].video_flags !=
                (h < 68u ? TWX_VIDEO_HBLANK : 0u) ||
            samples[clock].audio_channel_0 != 0u ||
            samples[clock].audio_channel_1 != 0u) {
            (void)printf("# ORACLE_MISMATCH: beacon-heading-row6-objects line=%u h=%u expected=%u actual=%u\n",
                         line, h, expected, samples[clock].color_code);
            return false;
        }
    }
    return true;
}

/* Source row 6 of the 18-pixel heading.  The two player latches alternate
 * through VDEL to render seven NUSIZ5 windows; M0, the ball, and M1 fill the
 * three two-clock gaps at x25, x61, and x93.  Their positions are reset on the
 * preceding line while disabled, then enabled only for this row.  All expected
 * pixels come from the frozen route model. */
static void beacon_heading_row6_vdel_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x00u); /* route-model black code */
    write_now(r, 0x06u, 0x00u); /* blend P0 with black field preposition */
    write_now(r, 0x07u, 0x00u); /* blend P1 with black field preposition */
    write_now(r, 0x08u, 0x8eu); /* ball/PF color */
    write_now(r, 0x04u, 0x15u); /* P0 mode5, M0 width2 */
    write_now(r, 0x05u, 0x15u); /* P1 mode5, M1 width2 */
    write_now(r, 0x0au, 0x10u); /* ball width2 */
    write_now(r, 0x20u, 0x00u); /* no player motion */
    write_now(r, 0x21u, 0x00u);
    write_now(r, 0x22u, 0x30u); /* three phase steps left for M0 */
    write_now(r, 0x23u, 0x10u); /* one phase step left for M1 */
    write_now(r, 0x24u, 0x00u); /* no ball fine motion */
    write_now(r, 0x1fu, 0u);    /* disable ball */
    write_now(r, 0x1du, 0u);    /* disable M0 */
    write_now(r, 0x1eu, 0u);    /* disable M1 */
    write_now(r, 0x25u, 1u);    /* VDELP0 */
    write_now(r, 0x26u, 1u);    /* VDELP1 */
    write_now(r, 0x1bu, 0xf3u); /* delayed P0 first window */
    write_now(r, 0x1cu, 0xd3u); /* delayed P1 first window */
    write_now(r, 0x1bu, 0x71u); /* live P0; delayed P1 remains D3 */
    byte(r, 0xa2u); byte(r, 0x93u); r->clock += 6u; /* X: P1 mask 93 */
    byte(r, 0xa0u); byte(r, 0xfau); r->clock += 6u; /* Y: P1 mask FA */

    /* Previous line (line 3): phase resets for the next row.  M0 starts two
     * clocks late; late HMOVE applies the measured signed corrections while
     * all objects remain disabled. */
    store_at(r, 3u * 228u + 75u, 0x10u);  /* RESP0 */
    store_at(r, 3u * 228u + 90u, 0x12u);  /* RESM0: target x25 */
    store_at(r, 3u * 228u + 99u, 0x11u);  /* RESP1 */
    store_at(r, 3u * 228u + 123u, 0x14u); /* RESBL: target x61 */
    store_at(r, 3u * 228u + 156u, 0x13u); /* RESM1: target x93 */
    store_at(r, 3u * 228u + 165u, 0x2au); /* HMOVE */
    byte(r, 0xa9u); byte(r, 0x8eu); r->clock += 6u;
    store_at(r, 3u * 228u + 225u, 0x02u); /* WSYNC */

    /* Target row HBLANK: restore colors and enable all three correction
     * objects.  The data registers keep X/Y available for the VDEL stream. */
    store_at(r, 4u * 228u + 6u, 0x06u);  /* COLUP0 */
    store_at(r, 4u * 228u + 15u, 0x07u); /* COLUP1 */
    store_at(r, 4u * 228u + 24u, 0x08u); /* COLUPF */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 4u * 228u + 39u, 0x1fu); /* ENABL */
    store_at(r, 4u * 228u + 48u, 0x1du); /* ENAM0 */
    store_at(r, 4u * 228u + 57u, 0x1eu); /* ENAM1 */
    byte(r, 0xa9u); byte(r, 0xdfu); r->clock += 6u;

    /* Seven mode-5 starts.  Cross-load writes prime the delayed pattern for
     * the next player start without changing an object already in flight. */
    store_at(r, 4u * 228u + 72u, 0x10u); /* P0 F3 */
    store_at(r, 4u * 228u + 90u, 0x11u); /* P1 D3 */
    store_x_at(r, 4u * 228u + 99u, 0x1cu); /* P0 delayed F1; P1 live 93 */
    store_at(r, 4u * 228u + 108u, 0x10u); /* P0 F1 */
    store_at(r, 4u * 228u + 117u, 0x1bu); /* P1 delayed 93; P0 live DF */
    store_at(r, 4u * 228u + 126u, 0x11u); /* P1 93 */
    store_y_at(r, 4u * 228u + 135u, 0x1cu); /* P0 delayed DF; P1 live FA */
    byte(r, 0xa9u); byte(r, 0xccu); r->clock += 6u;
    store_abs_at(r, 4u * 228u + 153u, 0x011bu); /* P1 delayed FA; P0 live CC */
    store_at(r, 4u * 228u + 162u, 0x10u); /* P0 DF */
    store_y_at(r, 4u * 228u + 171u, 0x25u); /* select live P0=CC */
    store_at(r, 4u * 228u + 180u, 0x11u); /* P1 FA */
    store_at(r, 4u * 228u + 198u, 0x10u); /* P0 CC */

    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 4u * 228u + 225u, 0x02u); /* WSYNC */

    /* Disable objects and players before the next visible line. */
    store_at(r, 5u * 228u + 6u, 0x1fu);
    store_at(r, 5u * 228u + 15u, 0x1du);
    store_at(r, 5u * 228u + 24u, 0x1eu);
    store_at(r, 5u * 228u + 33u, 0x06u);
    store_at(r, 5u * 228u + 42u, 0x07u);
    end(r);
}

static bool check_beacon_heading_row6_vdel(const twx_av_sample *samples)
{
    /* Live VDEL cross-load re-derivation: the GRP1 writes unconditionally
     * copy P0 new to the P0 old latch, and the recipe clears VDELP0 at
     * 4*228+171 (h171, x=103). From h171 the display selects the live new0
     * latch 0xCC. Relative to the x=100 window start, 0xCC is dark where the
     * old 0xDF was lit at bit 4 (relative 6,7) and bits 1,0 (relative
     * 12-15): the 12-clock run. The literal is derived from that documented
     * rule and the clock arithmetic, not from observed emulator output. */
    static const char *const row6_live =
        "0000000000111111110000111100111100110000111100001111110000011100110000110000111100000000000110000000111100001111000000111111111100110000111100001111000000000000";
    twx_beacon_state state;
    bool all_ok = true;
    unsigned int line, h;
    twx_beacon_boot(&state, TWX_BEACON_BOARD_F6_16K);
    {
        unsigned int expected_start = 228u;
        unsigned int actual_start = 228u;
        for (h = 68u; h < 228u; ++h) {
            const uint8_t expected = twx_beacon_color_at(
                &state, (int)(h - 68u), 74);
            const uint8_t actual = samples[4u * 228u + h].color_code;
            if (expected == TWX_BEACON_CODE_SECONDARY &&
                expected_start == 228u) expected_start = h;
            if (expected != TWX_BEACON_CODE_SECONDARY &&
                expected_start != 228u) {
                (void)printf("# ROW6_EXPECTED_RUN h=[%u,%u)\n",
                             expected_start, h);
                expected_start = 228u;
            }
            if (actual == TWX_BEACON_CODE_SECONDARY &&
                actual_start == 228u) actual_start = h;
            if (actual != TWX_BEACON_CODE_SECONDARY &&
                actual_start != 228u) {
                (void)printf("# ROW6_ACTUAL_RUN h=[%u,%u)\n",
                             actual_start, h);
                actual_start = 228u;
            }
        }
        if (expected_start != 228u)
            (void)printf("# ROW6_EXPECTED_RUN h=[%u,228)\n", expected_start);
        if (actual_start != 228u)
            (void)printf("# ROW6_ACTUAL_RUN h=[%u,228)\n", actual_start);
    }
    for (line = 3u; line <= 5u; ++line) {
        for (h = 0u; h < 228u; ++h) {
            uint8_t expected = TWX_BEACON_CODE_BLACK;
            if (line == 4u && h >= 68u) {
                expected = row6_live[h - 68u] == '1'
                               ? TWX_BEACON_CODE_SECONDARY
                               : TWX_BEACON_CODE_BLACK;
            }
            if (samples[line * 228u + h].color_code != expected ||
                samples[line * 228u + h].video_flags !=
                    (h < 68u ? TWX_VIDEO_HBLANK : 0u) ||
                samples[line * 228u + h].audio_channel_0 != 0u ||
                samples[line * 228u + h].audio_channel_1 != 0u) {
                (void)printf("# ORACLE_MISMATCH: beacon-heading-row6-vdel line=%u h=%u expected=%u actual=%u flags=%u\n",
                             line, h, expected,
                             samples[line * 228u + h].color_code,
                             samples[line * 228u + h].video_flags);
                all_ok = false;
            }
        }
    }
    return all_ok;
}

static bool check_ball_missile(const twx_av_sample *s, const char *control)
{
    unsigned int line, h;
    bool all_ok = true;
    for (line = 1u; line <= 3u; line++) {
        unsigned int run_start = 228u;
        bool first_mismatch = true;
        /* Line 2 writes an early HMOVE, so its comb blanks x 0-7. */
        const unsigned int hblank_end = line == 2u ? 76u : 68u;
        for (h = 0u; h < 228u; h++) {
            uint8_t expected = 1u;
            /* RESBL at h183 arms W+4 (x=119); the line-2 HMOVE moves the
             * ball left two to x=117, so it lights h185-192. RESM0 at h207
             * arms x=143 and lights h211-212. */
            if (line == 2u &&
                ((h >= 185u && h < 193u) || (h >= 211u && h < 213u))) {
                expected = 0x47u;
            }
            if (strcmp(control, "missing-ball") == 0 && line == 2u &&
                h >= 185u && h < 193u) {
                expected = 1u;
            }
            if (strcmp(control, "missing-missile") == 0 && line == 2u &&
                h >= 211u && h < 213u) {
                expected = 1u;
            }
            if (s[line * 228u + h].color_code == 0x47u &&
                run_start == 228u) {
                run_start = h;
            } else if (s[line * 228u + h].color_code != 0x47u &&
                       run_start != 228u) {
                (void)printf("# BM_RUN: line=%u h=[%u,%u)\n",
                             line, run_start, h);
                run_start = 228u;
            }
            if (s[line * 228u + h].color_code != expected ||
                s[line * 228u + h].video_flags !=
                    (h < hblank_end ? TWX_VIDEO_HBLANK : 0u) ||
                s[line * 228u + h].audio_channel_0 != 0u ||
                s[line * 228u + h].audio_channel_1 != 0u) {
                if (first_mismatch) {
                    (void)printf("# ORACLE_MISMATCH: ball-missile line=%u h=%u expected=%u actual=%u\n",
                                 line, h, expected,
                                 s[line * 228u + h].color_code);
                    first_mismatch = false;
                }
                all_ok = false;
            }
        }
        if (run_start != 228u) {
            (void)printf("# BM_RUN: line=%u h=[%u,228)\n", line, run_start);
        }
    }
    return all_ok;
}

static void copy_latch_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 3u);       /* close copies at phases 0/16/32 */
    write_now(r, 0x1bu, 0u);       /* keep default phase0/16/32 copies dark */
    byte(r, 0xa2u); byte(r, 0x40u); r->clock += 6u; /* X: second copy */
    byte(r, 0xa0u); byte(r, 0x20u); r->clock += 6u; /* Y: third copy */
    write_at(r, 315u, 0x1bu, 0x81u); /* set data after default phase16 */
    byte(r, 0x85u); byte(r, 0x10u); r->clock += 9u; /* RESP0 at h96 */
    byte(r, 0x86u); byte(r, 0x1bu); r->clock += 9u; /* phase16 captures X */
    byte(r, 0xeau); r->clock += 6u;
    byte(r, 0x84u); byte(r, 0x1bu); r->clock += 9u; /* phase32 captures Y */
    end(r);
}

static bool pixel(const twx_av_sample *s, unsigned int g, uint8_t expected,
                  const char *dimension);

static bool check_double_size(const twx_av_sample *s)
{
    /* NUSIZ=5 arms W+6, so RESP0 at h90 starts at x=28 (clock 96). The
     * double-width A5 bits light clocks 96,97,100,101,106,107,110,111. */
    static const unsigned int lit[] = {
        96u, 97u, 100u, 101u, 106u, 107u, 110u, 111u
    };
    unsigned int line, h, i;
    for (line = 2u; line <= 6u; line++) {
        for (h = 0u; h < 228u; h++) {
            uint8_t expected = 1u;
            for (i = 0u; i < sizeof(lit) / sizeof(lit[0]); i++) {
                if (h == lit[i]) expected = 17u;
            }
            if (!pixel(s, line * 228u + h, expected,
                       "double-size-player-two-clock-bits")) return false;
            if (s[line * 228u + h].video_flags !=
                (h < 68u ? TWX_VIDEO_HBLANK : 0u)) return false;
        }
    }
    return true;
}

static bool check_object_latch(const twx_av_sample *s)
{
    /* Live GRP writes: GRP0=0xA5 at h75 lights the free-running double-width
     * window (h78,79,82,83); the h90 RESP restarts at x=28 (h96) and the h105
     * clear leaves h96,97,100,101; the h120 0x80 preload and h135 RESP
     * restart at x=73 (h141) light h141,142. Derived from the frozen
     * live-latch rule and the Phase 21 W+6 double-width latency, not from
     * observed output. */
    static const unsigned int lit[] = {78u, 79u, 82u, 83u, 96u, 97u,
                                       100u, 101u, 141u, 142u};
    unsigned int h, i;
    for (h = 68u; h < 228u; h++) {
        uint8_t expected = 1u;
        for (i = 0u; i < sizeof(lit) / sizeof(lit[0]); i++) {
            if (h == lit[i]) expected = 17u;
        }
        if (!pixel(s, 228u + h, expected,
                   "live-player-graphics-latch")) return false;
    }
    return true;
}

static bool check_copy_latch(const twx_av_sample *s)
{
    /* Live three-close decode: the h87 GRP0=0x81 preload lights the free
     * copy at h91; RESP0 at h96 restarts at h101 (D7); the h105 0x40 and
     * h120 0x20 writes light the phase16 D6 at h118 and phase32 D5 at h135.
     * Derived from the frozen live-latch rule, not from observed output. */
    static const unsigned int lit[] = {91u, 101u, 118u, 135u};
    unsigned int h, i;
    for (h = 68u; h < 228u; h++) {
        uint8_t expected = 1u;
        for (i = 0u; i < sizeof(lit) / sizeof(lit[0]); i++) {
            if (h == lit[i]) expected = 17u;
        }
        if (!pixel(s, 228u + h, expected,
                   "live-player-copy-graphics-latch")) return false;
    }
    return true;
}

static bool object_latch_snapshot_continuation(void)
{
    enum { SNAPSHOT_SIZE = 562, PREFIX_CLOCKS = 337, TAIL_CLOCKS = 80 };
    recipe r;
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    twx_av_sample prefix[PREFIX_CLOCKS];
    twx_av_sample source_tail[TAIL_CLOCKS];
    twx_av_sample target_tail[TAIL_CLOCKS];
    uint8_t snapshot[SNAPSHOT_SIZE + 1u];
    size_t snapshot_size = 0u;
    size_t written = 0u;
    twx_advance_result result;
    bool ok = false;

    object_latch_recipe(&r);
    (void)memset(snapshot, 0xa5, sizeof(snapshot));
    if (!create(&source, &r) || !create(&target, &r) ||
        !run(source, PREFIX_CLOCKS, TWX_CAPTURE_VIDEO, prefix, &result) ||
        twx_machine_snapshot_size(source, &snapshot_size) != TWX_OK ||
        snapshot_size != SNAPSHOT_SIZE ||
        twx_machine_save_snapshot(source, snapshot, SNAPSHOT_SIZE,
                                  &written) != TWX_OK ||
        written != SNAPSHOT_SIZE || snapshot[204u + 0x1bu] != 0u ||
        snapshot[SNAPSHOT_SIZE] != 0xa5u ||
        twx_machine_restore_snapshot(target, snapshot, SNAPSHOT_SIZE) !=
            TWX_OK ||
        !run(source, TAIL_CLOCKS, TWX_CAPTURE_VIDEO, source_tail, &result) ||
        !run(target, TAIL_CLOCKS, TWX_CAPTURE_VIDEO, target_tail, &result) ||
        memcmp(source_tail, target_tail, sizeof(source_tail)) != 0 ||
        source_tail[0].color_code != 1u ||
        source_tail[1].color_code != 1u ||
        source_tail[32].color_code != 17u ||
        source_tail[33].color_code != 17u) {
        (void)puts("# ORACLE_MISMATCH: mid-object snapshot lost live GRP latch");
    } else {
        ok = true;
    }
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

static void players_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x0du, 0xf0u); write_now(r, 0x0eu, 0xffu);
    write_now(r, 0x0fu, 0xffu); /* PF everywhere: explicit overlap */
    write_now(r, 0x04u, 3u); write_now(r, 0x05u, 2u);
    write_now(r, 0x1bu, 0xa1u); write_now(r, 0x1cu, 0xc2u);
    write_at(r, 318u, 0x10u, 0u); /* line1 h90 -> h95 */
    write_at(r, 333u, 0x11u, 0u); /* line1 h105 -> h110 */
    write_at(r, 540u, 0x20u, 0xe7u); /* E0 right2; low bits ignored */
    write_now(r, 0x21u, 0x1fu);     /* 10 left1 */
    byte(r, 0x85u); byte(r, 0x02u); /* WSYNC at564 */
    r->clock = 681u; /* next fetch at684, same-edge release */
    byte(r, 0x85u); byte(r, 0x2au); r->clock += 9u; /* HMOVE690 */
    write_at(r, 780u, 0x20u, 0xf0u);
    write_now(r, 0x21u, 0xe0u);
    byte(r, 0x85u); byte(r, 0x02u);
    r->clock = 909u;
    byte(r, 0x85u); byte(r, 0x2au); r->clock += 9u; /* HMOVE918 */
    write_at(r, 1008u, 0x20u, 0x10u);
    write_now(r, 0x21u, 0xf0u);
    byte(r, 0x85u); byte(r, 0x02u);
    r->clock = 1137u;
    byte(r, 0x85u); byte(r, 0x2au); r->clock += 9u; /* HMOVE1146 */
    end(r);
}

static bool pixel(const twx_av_sample *s, unsigned int g, uint8_t expected,
                  const char *dimension)
{
    if (s[g].color_code == expected) return true;
    (void)printf("# ORACLE_MISMATCH: %s clock=%u expected=%u actual=%u\n",
                 dimension, g, expected, s[g].color_code);
    return false;
}

static bool check_players(const twx_av_sample *s, const char *control)
{
    /* Literal h-coordinates from starts95/110, D7-first A1/C2, copies
     * +16/+32, and signed displacements (+2,-1), (+1,+2), (-1,+1).
     * Lists encode each lit bit; they do not share production bit logic. */
    static const unsigned int p0[4][9] = {
        {95,97,102,111,113,118,127,129,134},
        {97,99,104,113,115,120,129,131,136},
        {98,100,105,114,116,121,130,132,137},
        {97,99,104,113,115,120,129,131,136}
    };
    static const unsigned int p1[4][6] = {
        {110,111,116,142,143,148}, {109,110,115,141,142,147},
        {111,112,117,143,144,149}, {112,113,118,144,145,150}
    };
    unsigned int line, h, i;
    for (line = 2u; line <= 5u; line++) {
        /* Lines 3-5 write an early HMOVE, so their comb extends HBLANK and
         * blanks x 0-7; line 2 has no HMOVE and keeps HBLANK at 68. */
        const unsigned int hblank_end = line >= 3u ? 76u : 68u;
        for (h = 0u; h < 228u; h++) {
            uint8_t expected = h < hblank_end ? 1u : 34u;
            for (i = 0u; i < 6u; i++)
                if (h == p1[line-2u][i]) expected = 51u;
            for (i = 0u; i < 9u; i++)
                if (h == p0[line-2u][i]) expected = 17u;
            if (strcmp(control, "missing-copy") == 0 && line == 2u && h == 127u)
                expected = 34u;
            if (strcmp(control, "wrong-overlap") == 0 && line == 2u && h == 111u)
                expected = 51u;
            if (strcmp(control, "shifted-motion") == 0 && line == 3u && h == 97u)
                expected = 34u;
            if (!pixel(s, line*228u+h, expected, control)) return false;
            if (s[line*228u+h].video_flags !=
                (h < hblank_end ? TWX_VIDEO_HBLANK : 0u)) return false;
        }
    }
    /* Same-line RESP, before and after first pixel, including old position
     * having run already. One-clock mutation is a genuine edge control. */
    return pixel(s, 318u+4u, 34u, "resp-before") &&
           pixel(s, 318u+5u,
                 strcmp(control, "shifted-resp") == 0 ? 34u : 17u, control) &&
           pixel(s, 318u+6u, 34u, "resp-after");
}

static void latches_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 3u); write_now(r, 0x05u, 3u);
    write_now(r, 0x1bu, 0x80u); write_now(r, 0x1cu, 0x40u);
    write_now(r, 0x1bu, 0x20u); /* delayed P0=80, delayed P1=40 */
    write_now(r, 0x25u, 1u); write_now(r, 0x26u, 1u);
    write_at(r, 318u, 0x10u, 0u); /* h95 */
    write_at(r, 366u, 0x11u, 0u); /* h143 */
    write_at(r, 558u, 0x1cu, 0x10u); /* h102 loads P0 delayed=20 */
    write_at(r, 606u, 0x1bu, 0x08u); /* h150 loads P1 delayed=10 */
    write_at(r, 942u, 0x25u, 0u); /* line4 h30: live P0=08 */
    write_now(r, 0x26u, 0u); /* live P1=10 */
    end(r);
}

static bool check_latches(const twx_av_sample *s, const char *control)
{
    /* The display selects new or old at pixel time. On line 2 the P0 old
     * latch is 0x80 until the h102 GRP1 write cross-loads 0x20, so the
     * relative-0 clock h95 lights and the relative-2 clock h97 is dark.
     * Line 3 still reads old 0x20 (relative 2: h97/113/129). Line 4 clears
     * VDELP0 at h30, so the display reads the new latch 0x08 (relative 4:
     * h99/115/131). GRP1's old latch is 0x10, so P1 lights at relative
     * three. The reversed-latch control flips line 2 h113, which is in the
     * new lit set. */
    static const unsigned int p0[3][3] = {
        {95,113,129}, {97,113,129}, {99,115,131}
    };
    static const unsigned int p1[3][3] = {
        {144,162,178}, {146,162,178}, {146,162,178}
    };
    unsigned int line, h, i;
    for (line = 2u; line <= 4u; line++) {
        for (h = 68u; h < 228u; h++) {
            uint8_t expected = 1u;
            for (i = 0u; i < 3u; i++) {
                if (h == p0[line-2u][i]) expected = 17u;
                if (h == p1[line-2u][i]) expected = 51u;
            }
            if (strcmp(control, "reversed-latch") == 0 && line == 2u && h == 113u)
                expected = 1u;
            if (!pixel(s, line*228u+h, expected, control)) return false;
        }
    }
    return true;
}

/* Phase 20 focused live-GRP case: a mode-0 player preloaded with 0xF0 and
 * rewritten to 0x0F at phase four changes exactly the pixels not yet drawn. */
static void focus_live_grp_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 0u);
    write_now(r, 0x1bu, 0xf0u);
    byte(r, 0xa9u); byte(r, 0x0fu); r->clock += 6u;
    pad_for_store(r, 318u);
    store_at(r, 318u, 0x10u); /* RESP0 line 1 h90, first pixel h95 */
    store_at(r, 327u, 0x1bu); /* GRP0 0x0F at h99, phase four */
    end(r);
}

static bool check_focus_live_grp(const twx_av_sample *s)
{
    unsigned int h;
    for (h = 95u; h < 111u; h++) {
        const uint8_t expected = h <= 102u ? 17u : 1u;
        if (!pixel(s, 228u + h, expected, "focus-live-grp")) return false;
        if (s[228u + h].video_flags != 0u) return false;
    }
    return true;
}

/* A mid-line VDELP0 clear proves the corrected rule: GRP0 sets only the P0
 * new latch, the GRP1 write unconditionally cross-loads P0 new to P0 old,
 * and VDELP0 selects the old latch until the visible-line clear. */
static void vdel_flip_p0_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x25u, 0u);    /* VDELP0 clear for the writes */
    write_now(r, 0x1bu, 0xffu); /* P0 new=FF */
    write_now(r, 0x1cu, 0x00u); /* cross-load P0 old=FF */
    write_now(r, 0x1bu, 0x00u); /* P0 new=00, old stays FF */
    write_now(r, 0x25u, 1u);    /* VDELP0 set selects old=FF */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    pad_for_store(r, 318u);
    store_at(r, 318u, 0x10u); /* RESP0 line 1 h90, first pixel h95 */
    store_at(r, 327u, 0x25u); /* line 1 h99: clear selects new=00 */
    end(r);
}

static bool check_vdel_flip_p0(const twx_av_sample *s, const char *control)
{
    unsigned int h;
    /* The RESP0 reset at line 1 h90 fixes the first pixel at h95; the
     * default-positioned player before that reset is not part of this case
     * (the check_crossload precedent starts at the same clock). */
    for (h = 95u; h < 228u; h++) {
        uint8_t expected = (h >= 95u && h <= 98u) ? 17u : 1u;
        if (strcmp(control, "swapped-flip") == 0 && h == 99u) {
            /* The unmutated run is dark at h99, so this expectation must
             * fail and the --controls block rejects it. */
            expected = 17u;
        }
        if (!pixel(s, 228u + h, expected, control)) return false;
        if (s[228u + h].video_flags != 0u) return false;
        if (s[228u + h].audio_channel_0 != 0u) return false;
        if (s[228u + h].audio_channel_1 != 0u) return false;
    }
    return true;
}

/* The symmetric P1 flip: GRP1 sets only the P1 new latch, GRP0 unconditionally
 * cross-loads it to P1 old, and a visible-line VDELP1 clear switches to new. */
static void vdel_flip_p1_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x26u, 0u);    /* VDELP1 clear for the writes */
    write_now(r, 0x1cu, 0xffu); /* P1 new=FF */
    write_now(r, 0x1bu, 0x00u); /* cross-load P1 old=FF */
    write_now(r, 0x1cu, 0x00u); /* P1 new=00, old stays FF */
    write_now(r, 0x26u, 1u);    /* VDELP1 set selects old=FF */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    pad_for_store(r, 318u);
    store_at(r, 318u, 0x11u); /* RESP1 line 1 h90, first pixel h95 */
    store_at(r, 327u, 0x26u); /* line 1 h99: clear selects new=00 */
    end(r);
}

static bool check_vdel_flip_p1(const twx_av_sample *s, const char *control)
{
    unsigned int h;
    for (h = 95u; h < 228u; h++) {
        uint8_t expected = (h >= 95u && h <= 98u) ? 51u : 1u;
        if (strcmp(control, "swapped-p1-flip") == 0 && h == 99u)
            expected = 51u;
        if (!pixel(s, 228u + h, expected, control)) return false;
        if (s[228u + h].video_flags != 0u) return false;
        if (s[228u + h].audio_channel_0 != 0u) return false;
        if (s[228u + h].audio_channel_1 != 0u) return false;
    }
    return true;
}

/* The ball flip: ENABL sets only the ball new enable, GRP1 unconditionally
 * cross-loads it to the old enable, and a visible-line VDELBL clear switches
 * to new.  The RESBL timing matches midline_enable_recipe. */
static void vdel_flip_ball_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x03u);
    write_now(r, 0x08u, 0x8eu);
    write_now(r, 0x0au, 0x30u); /* ball width eight */
    write_now(r, 0x1fu, 0x02u); /* ball new=02 */
    write_now(r, 0x1cu, 0x00u); /* cross-load ball old=02 */
    write_now(r, 0x1fu, 0x00u); /* ball new=00, old stays 02 */
    write_now(r, 0x27u, 1u);    /* VDELBL set selects old=02 */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    write_at(r, 411u, 0x14u, 0u); /* RESBL line 1 h183 */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    pad_for_store(r, 648u);
    store_at(r, 648u, 0x27u); /* line 2 h192: clear selects new=00 */
    end(r);
}

static bool check_vdel_flip_ball(const twx_av_sample *s, const char *control)
{
    unsigned int h;
    for (h = 68u; h < 228u; h++) {
        uint8_t expected = (h >= 187u && h <= 191u) ? 0x47u : 1u;
        if (strcmp(control, "swapped-ball-flip") == 0 && h == 192u)
            expected = 0x47u;
        if (!pixel(s, 2u * 228u + h, expected, control)) return false;
        if (s[2u * 228u + h].video_flags != 0u) return false;
        if (s[2u * 228u + h].audio_channel_0 != 0u) return false;
        if (s[2u * 228u + h].audio_channel_1 != 0u) return false;
    }
    return true;
}

/* VDELP0 clear at display time draws the new latch even though the old latch
 * is stale, so the whole line stays background. */
static void vdel_stale_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x25u, 1u);    /* VDELP0 set for the writes */
    write_now(r, 0x1bu, 0xffu); /* P0 new=FF */
    write_now(r, 0x1cu, 0x00u); /* cross-load P0 old=FF */
    write_now(r, 0x1bu, 0x00u); /* P0 new=00, old stays FF */
    write_now(r, 0x25u, 0u);    /* clear selects new=00: nothing lit */
    write_at(r, 318u, 0x10u, 0u); /* RESP0 line 1 h90 */
    end(r);
}

static bool check_vdel_stale(const twx_av_sample *s, const char *control)
{
    unsigned int h;
    for (h = 68u; h < 228u; h++) {
        uint8_t expected = 1u;
        if (strcmp(control, "swapped-stale") == 0 && h == 95u)
            expected = 17u;
        if (!pixel(s, 228u + h, expected, control)) return false;
        if (s[228u + h].video_flags != 0u) return false;
        if (s[228u + h].audio_channel_0 != 0u) return false;
        if (s[228u + h].audio_channel_1 != 0u) return false;
    }
    return true;
}

/* Phase 20 focused ball-enable restore: ENABL is set before the visible ball
 * window, a mid-line snapshot restores into a second machine, and both tails
 * agree with at least one lit ball pixel after restore. */
static void focus_ball_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x03u); /* background code 1 */
    write_now(r, 0x08u, 0x8eu); /* ball/PF color 0x47 */
    write_now(r, 0x0au, 0x10u); /* ball width two */
    write_now(r, 0x1fu, 0x00u);
    write_at(r, 411u, 0x14u, 0u); /* RESBL line 1 h183, first pixel h188 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 462u, 0x1fu); /* line 2 h6: ENABL */
    end(r);
}

static bool focus_ball_snapshot_continuation(void)
{
    enum { SNAPSHOT_SIZE = 562, PREFIX_CLOCKS = 566, TAIL_CLOCKS = 90 };
    recipe r;
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    twx_av_sample prefix[PREFIX_CLOCKS];
    twx_av_sample source_tail[TAIL_CLOCKS];
    twx_av_sample target_tail[TAIL_CLOCKS];
    uint8_t snapshot[SNAPSHOT_SIZE + 1u];
    size_t snapshot_size = 0u;
    size_t written = 0u;
    twx_advance_result result;
    bool ok = false;
    unsigned int i;
    bool lit = false;

    focus_ball_recipe(&r);
    (void)memset(snapshot, 0xa5, sizeof(snapshot));
    if (!create(&source, &r) || !create(&target, &r) ||
        !run(source, PREFIX_CLOCKS, TWX_CAPTURE_VIDEO, prefix, &result) ||
        twx_machine_snapshot_size(source, &snapshot_size) != TWX_OK ||
        snapshot_size != SNAPSHOT_SIZE ||
        twx_machine_save_snapshot(source, snapshot, SNAPSHOT_SIZE,
                                  &written) != TWX_OK ||
        written != SNAPSHOT_SIZE || snapshot[SNAPSHOT_SIZE] != 0xa5u ||
        twx_machine_restore_snapshot(target, snapshot, SNAPSHOT_SIZE) !=
            TWX_OK ||
        !run(source, TAIL_CLOCKS, TWX_CAPTURE_VIDEO, source_tail, &result) ||
        !run(target, TAIL_CLOCKS, TWX_CAPTURE_VIDEO, target_tail, &result) ||
        memcmp(source_tail, target_tail, sizeof(source_tail)) != 0) {
        (void)puts("# ORACLE_MISMATCH: ball-enable snapshot continuation");
        goto done;
    }
    for (i = 0u; i < TAIL_CLOCKS; i++) {
        if (source_tail[i].color_code == 0x47u) lit = true;
    }
    if (!lit) {
        (void)puts("# ORACLE_MISMATCH: restored ball never lit");
        goto done;
    }
    ok = true;
done:
    twx_machine_destroy(target);
    twx_machine_destroy(source);
    return ok;
}

/* All eight NUSIZ modes, mode-relative copies from the RESP-restarted phase. */
static void nusiz_recipe(recipe *r, unsigned int mode)
{
    player_setup(r);
    write_now(r, 0x04u, (uint8_t)mode);
    write_now(r, 0x1bu, 0xffu);
    write_at(r, 318u, 0x10u, 0u); /* RESP0 line 1 h90, first pixel h95 */
    end(r);
}

static bool check_nusiz_mode(const twx_av_sample *s, unsigned int mode,
                             int control)
{
    /* Literal lit intervals for each of the eight NUSIZ modes. RESP0 at
     * line-1 h90 starts the player at x=27, so the first copy covers
     * h=95..102. The remaining intervals are the documented spacings
     * (16/32/64 clocks) and widths (8/16/32 clocks), listed by hand rather
     * than recomputed from the production copy/scale tables. */
    static const struct {
        uint8_t first;
        uint8_t last;
    } lit[8][3] = {
        [0] = {{95u, 102u}},
        [1] = {{95u, 102u}, {111u, 118u}},
        [2] = {{95u, 102u}, {127u, 134u}},
        [3] = {{95u, 102u}, {111u, 118u}, {127u, 134u}},
        [4] = {{95u, 102u}, {159u, 166u}},
        [5] = {{96u, 111u}},
        [6] = {{95u, 102u}, {127u, 134u}, {159u, 166u}},
        [7] = {{96u, 127u}}
    };
    static const uint8_t counts[8] = {1u, 2u, 2u, 3u, 2u, 1u, 3u, 1u};
    unsigned int h;
    unsigned int i;
    for (h = 95u; h < 228u; h++) {
        uint8_t expected = 1u;
        for (i = 0u; i < counts[mode]; i++) {
            unsigned int first = lit[mode][i].first;
            unsigned int last = lit[mode][i].last;
            if (control == 1) { /* one-clock-shifted expectation */
                ++first;
                ++last;
            }
            if (control == 2 && i == 1u) {
                continue; /* missing second copy */
            }
            if (h >= first && h <= last) expected = 17u;
        }
        if (!pixel(s, 228u + h, expected, "nusiz-mode")) return false;
        if (s[228u + h].video_flags != 0u) return false;
    }
    return true;
}

static bool nusiz_modes(int control)
{
    twx_av_sample samples[CLOCKS + 1u];
    recipe r;
    unsigned int mode;
    for (mode = 0u; mode < 8u; mode++) {
        nusiz_recipe(&r, mode);
        if (!capture(&r, samples)) return false;
        if (!check_nusiz_mode(samples, mode, control)) return false;
    }
    return true;
}

/* Missile copies reuse the same NUSIZ D2:D0 decode as the player, with no
 * stretch in modes 5 and 7. RESM0 at line-0 h126 arms W+4, so the first
 * pixel is x=62 (clock 130); copy starts are +spacing visible clocks. */
static void missile_copy_recipe(recipe *r, unsigned int mode)
{
    player_setup(r);
    write_now(r, 0x04u, (uint8_t)mode);
    write_now(r, 0x1du, 0x02u);
    write_at(r, 126u, 0x12u, 0x00u); /* line 0 h126: first pixel x=62 */
    end(r);
}

static bool check_missile_copy(const twx_av_sample *s, unsigned int mode,
                               int control)
{
    /* Literal lit clocks on line 1 (clocks 228..455): the phase is
     * x - first_pixel and the absolute clock is 68 + x, so copy c lights at
     * 130 + c*spacing. Modes 5 and 7 are one unstretched copy. Control 1 is
     * the required bypassed-copy negative: only the single mode-0 run may
     * light, so modes 1, 2, 3, 4 and 6 must be rejected. */
    static const unsigned int runs[8][3] = {
        {130u, 0u, 0u},
        {130u, 146u, 0u},
        {130u, 162u, 0u},
        {130u, 146u, 162u},
        {130u, 194u, 0u},
        {130u, 0u, 0u},
        {130u, 162u, 194u},
        {130u, 0u, 0u}
    };
    static const unsigned int counts[8] = {1u, 2u, 2u, 3u, 2u, 1u, 3u, 1u};
    const unsigned int count = control == 1 ? 1u : counts[mode];
    unsigned int h;
    unsigned int i;

    for (h = 0u; h < 228u; h++) {
        uint8_t expected = 1u;
        for (i = 0u; i < count; i++) {
            if (h == runs[mode][i]) expected = 0x11u;
        }
        if (!pixel(s, 228u + h, expected, "missile-nusiz-copy")) return false;
    }
    return true;
}

static bool missile_copy_modes(int control)
{
    twx_av_sample samples[CLOCKS + 1u];
    recipe r;
    unsigned int mode;

    for (mode = 0u; mode < 8u; mode++) {
        missile_copy_recipe(&r, mode);
        if (!capture(&r, samples)) return false;
        if (!check_missile_copy(samples, mode, control)) return false;
    }
    return true;
}

/* Ball widths 1/2/4/8 from CTRLPF D5:D4; the line-2 ball phase zero is h188. */
static void ball_width_recipe(recipe *r, unsigned int width_code)
{
    begin(r);
    write_now(r, 0x09u, 0x03u);
    write_now(r, 0x08u, 0x8eu);
    write_now(r, 0x0au, (uint8_t)(width_code << 4u));
    write_now(r, 0x1fu, 0x00u);
    write_at(r, 411u, 0x14u, 0u); /* RESBL line 1 h183 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 462u, 0x1fu); /* line 2 h6: ENABL */
    end(r);
}

static bool ball_widths(void)
{
    static const unsigned int widths[4] = {1u, 2u, 4u, 8u};
    twx_av_sample samples[CLOCKS + 1u];
    recipe r;
    unsigned int code, h;
    for (code = 0u; code < 4u; code++) {
        ball_width_recipe(&r, code);
        if (!capture(&r, samples)) return false;
        for (h = 68u; h < 228u; h++) {
            /* RESBL at h183 arms W+4, so the first pixel is clock 187. */
            const uint8_t expected =
                h >= 187u && h < 187u + widths[code] ? 0x47u : 1u;
            if (!pixel(samples, 2u * 228u + h, expected, "ball-width"))
                return false;
        }
    }
    return true;
}

/* REFP D3 selects D0-first reflected serialization. GRP=0x01 therefore lights
 * phase zero when reflected and phase seven otherwise. */
static void refp_recipe(recipe *r, unsigned int player, bool reflected)
{
    player_setup(r);
    write_now(r, (uint8_t)(0x04u + player), 0u);
    write_now(r, (uint8_t)(0x0bu + player), reflected ? 0x08u : 0x00u);
    write_now(r, (uint8_t)(0x1bu + player), 0x01u);
    write_at(r, 318u, (uint8_t)(0x10u + player), 0u);
    end(r);
}

static bool check_refp(const twx_av_sample *s, unsigned int player,
                       bool reflected, int control)
{
    const uint8_t color = player == 0u ? 17u : 51u;
    unsigned int lit = reflected ? 95u : 102u;
    unsigned int h;
    if (control == 3) lit = reflected ? 102u : 95u;
    for (h = 95u; h < 111u; h++) {
        const uint8_t expected = h == lit ? color : 1u;
        if (!pixel(s, 228u + h, expected, "refp-d3")) return false;
        if (s[228u + h].video_flags != 0u) return false;
    }
    return true;
}

static bool refp_modes(void)
{
    twx_av_sample samples[CLOCKS + 1u];
    recipe r;
    unsigned int player;
    for (player = 0u; player < 2u; player++) {
        int reflected;
        for (reflected = 0; reflected < 2; reflected++) {
            refp_recipe(&r, player, reflected != 0);
            if (!capture(&r, samples)) return false;
            if (!check_refp(samples, player, reflected != 0, 0)) return false;
        }
    }
    return true;
}

/* The three cross-loads: GRP0 copies P1 new to old, GRP1 copies P0 new to old
 * and the ball new enable to old, all while the VDEL bits select the old
 * latch. The pre-cross-load old latches are zero, so the lit windows prove
 * each copy happened. */
static void crossload_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 0u);
    write_now(r, 0x05u, 0u);
    write_now(r, 0x08u, 0x8eu); /* ball color 0x47 */
    write_now(r, 0x0au, 0x00u); /* ball width one */
    write_now(r, 0x25u, 1u);    /* VDELP0 */
    write_now(r, 0x26u, 1u);    /* VDELP1 */
    write_now(r, 0x27u, 1u);    /* VDELBL */
    write_now(r, 0x1cu, 0xffu); /* P1 new=FF; P0 old=P0 new=0 */
    write_now(r, 0x1bu, 0xffu); /* P0 new=FF; P1 old=P1 new=FF */
    write_now(r, 0x1fu, 0x02u); /* ball new=02, old=0 */
    write_now(r, 0x1cu, 0x00u); /* P1 new=0, old stays FF; P0 old=FF;
                                 * ball old=new=02 */
    write_at(r, 318u, 0x10u, 0u); /* RESP0 h90 */
    write_at(r, 366u, 0x11u, 0u); /* RESP1 h138 */
    write_at(r, 411u, 0x14u, 0u); /* RESBL h183 */
    end(r);
}

static bool check_crossload(const twx_av_sample *s, int control)
{
    unsigned int h;
    for (h = 95u; h < 228u; h++) {
        uint8_t expected = 1u;
        if (h >= 95u && h <= 102u) expected = 17u;   /* P0 old=FF */
        if (h >= 143u && h <= 150u) expected = 51u;  /* P1 old=FF */
        if (h == 187u) expected = 0x47u;             /* ball old=02 */
        if (control == 4 &&
            ((h >= 95u && h <= 102u) || (h >= 143u && h <= 150u) ||
             h == 187u)) {
            expected = 1u; /* swapped VDEL: pre-cross-load old latches */
        }
        if (!pixel(s, 228u + h, expected, "vdel-crossload")) return false;
        if (s[228u + h].video_flags != 0u) return false;
    }
    return true;
}

/* A mid-line ENABL clear at phase four ends an eight-clock ball after four
 * clocks, proving only the undrawn clocks are affected. */
static void midline_enable_recipe(recipe *r)
{
    begin(r);
    write_now(r, 0x09u, 0x03u);
    write_now(r, 0x08u, 0x8eu);
    write_now(r, 0x0au, 0x30u); /* ball width eight */
    write_now(r, 0x1fu, 0x00u);
    write_at(r, 411u, 0x14u, 0u); /* RESBL line 1 h183 */
    byte(r, 0xa9u); byte(r, 0x02u); r->clock += 6u;
    store_at(r, 462u, 0x1fu); /* line 2 h6: ENABL on */
    byte(r, 0xa9u); byte(r, 0x00u); r->clock += 6u;
    store_at(r, 648u, 0x1fu); /* line 2 h192, phase four: ENABL off */
    end(r);
}

static bool check_midline_enable(const twx_av_sample *s)
{
    unsigned int h;
    for (h = 68u; h < 228u; h++) {
        /* RESBL at h183 arms x119 (clock 187); the phase-four clear at h192
         * ends the eight-clock ball after five drawn clocks. */
        const uint8_t expected =
            h >= 187u && h < 192u ? 0x47u : 1u;
        if (!pixel(s, 2u * 228u + h, expected, "midline-enable")) return false;
    }
    return true;
}

static void wrap_recipe(recipe *r)
{
    player_setup(r);
    write_now(r, 0x04u, 2u);
    write_now(r, 0x1bu, 0xa1u);
    write_now(r, 0x1cu, 0x80u);
    write_at(r, 240u, 0x11u, 0u); /* early HBLANK -> h71 */
    write_at(r, 450u, 0x10u, 0u); /* h222 +5 -> h227, wrap */
    write_at(r, 780u, 0x20u, 0xe0u); /* x159+2 -> x1 */
    byte(r, 0x85u); byte(r, 0x02u);
    r->clock = 909u;
    byte(r, 0x85u); byte(r, 0x2au); r->clock += 9u;
    write_at(r, 1008u, 0x20u, 0x10u); /* x1-1 -> x0 */
    byte(r, 0x85u); byte(r, 0x02u);
    r->clock = 1137u;
    byte(r, 0x85u); byte(r, 0x2au); r->clock += 9u;
    byte(r, 0x85u); byte(r, 0x02u);
    r->clock = 1365u;
    byte(r, 0x85u); byte(r, 0x2au); r->clock += 9u; /* x0-1 -> x159 */
    end(r);
}

static bool check_wrap(const twx_av_sample *s)
{
    static const unsigned int bits[4][6] = {
        {227,69,74,99,101,106}, {69,71,76,101,103,108},
        {68,70,75,100,102,107}, {227,69,74,99,101,106}
    };
    static const unsigned int lines[] = {2,4,5,6};
    unsigned int h, row, i;
    for (row = 0u; row < 4u; row++) {
        /* Lines 4-6 write an early HMOVE, so their comb blanks x 0-7.
         * RESP1 at h12 is blank-armed at blank_end+3-68=3, so P1 lights
         * clock 71 on the normal line 2 only. */
        const unsigned int hblank_end = lines[row] >= 4u ? 76u : 68u;
        for (h = 0u; h < 228u; h++) {
            uint8_t expected = 1u;
            if (h >= hblank_end) {
                if (h == 71u) expected = 51u;
                for (i=0u; i<6u; i++) if (h==bits[row][i]) expected=17u;
            }
            if (!pixel(s, lines[row]*228u+h, expected,
                       "hblank-reset-signed-motion-modulo160")) return false;
        }
    }
    return true;
}

static void reset_recipe(recipe *r)
{
    begin(r);
    write_now(r,0x25u,1u); write_now(r,0x26u,1u);
    write_now(r,0x06u,0x23u); write_now(r,0x07u,0x67u);
    write_now(r,0x11u,0u); /* W96 -> h101, distinct from P0 h68 */
    write_at(r,318u,0x1bu,0xffu); write_now(r,0x1cu,0xffu);
    write_now(r,0x1bu,0xffu); end(r);
}

static void blank_recipe(recipe *r)
{
    begin(r);
    write_now(r,0x25u,1u); write_now(r,0x26u,1u);
    write_now(r,0x06u,0x23u); write_now(r,0x07u,0x67u);
    end(r);
}

static bool progression(void)
{
    recipe r, blank;
    twx_machine *machines[4] = {NULL,NULL,NULL,NULL};
    twx_av_sample baseline[CLOCKS+1u], actual[CLOCKS+1u];
    twx_av_sample tail[256], other_tail[256];
    twx_advance_result result, reference;
    uint8_t ram[128], other_ram[128];
    unsigned int mask, g;
    bool ok;
    players_recipe(&r);
    ok = capture(&r, baseline);
    for (mask = 0u; ok && mask < 4u; mask++) {
        ok = create(&machines[mask], &r);
        if (!ok) break;
        if (mask == 3u) {
            /* Cuts immediately around RESP, first pixel, HMOVE, and wrap. */
            static const unsigned int cuts[] = {1,67,68,227,228,317,318,
                322,323,324,453,456,689,690,691,757,758,CLOCKS};
            unsigned int previous = 0u;
            size_t i;
            uint64_t boundaries = 0u;
            for (i = 0u; ok && i < sizeof(cuts)/sizeof(cuts[0]); i++) {
                ok = run(machines[mask], cuts[i]-previous, mask,
                         actual+previous, &result);
                boundaries += result.observed_frame_boundaries;
                previous = cuts[i];
            }
            result.observed_frame_boundaries = boundaries;
        } else {
            ok = run(machines[mask], CLOCKS, mask,
                     mask == 0u ? NULL : actual, &result);
        }
        ok = ok && result.guest_color_clock_after == CLOCKS &&
             result.observed_frame_boundaries == 0u &&
             twx_machine_read_riot_ram(machines[mask],0u,other_ram,128u)==TWX_OK;
        for (g=0u; ok && mask != 0u && g<CLOCKS; g++) {
            ok = actual[g].color_code == ((mask&1u) ? baseline[g].color_code : 0u) &&
                 actual[g].video_flags == ((mask&1u) ? baseline[g].video_flags : 0u) &&
                 actual[g].audio_channel_0 == 0u && actual[g].audio_channel_1 == 0u;
        }
        if (mask == 0u) {
            memcpy(ram,other_ram,128u);
            ok = ok && run(machines[mask],256u,3u,tail,&reference);
        } else {
            ok = ok && memcmp(ram,other_ram,128u)==0 &&
                 run(machines[mask],256u,3u,other_tail,&result) &&
                 result.guest_color_clock_after == reference.guest_color_clock_after &&
                 result.observed_frame_boundaries == reference.observed_frame_boundaries &&
                 memcmp(tail,other_tail,sizeof(tail))==0;
        }
    }
    /* Reset and accepted replacement erase old live/delayed/motion state. */
    ok = ok && twx_machine_reset(machines[0]) == TWX_OK &&
         run(machines[0],690u,0u,NULL,&result) && /* pending HMOVE at h6 */
         twx_machine_reset(machines[0]) == TWX_OK &&
         run(machines[0],CLOCKS,1u,actual,&result) &&
         memcmp(baseline,actual,CLOCKS*sizeof(*actual))==0;
    /* Boot with VDEL selected before any GRP write. The cold run must be
     * dark until the late writes prime both delayed latches. A second reset
     * must reproduce that initial darkness even though both latches were FF. */
    reset_recipe(&r);
    ok = ok && twx_machine_load_cartridge(machines[0],TWX_CART_UNBANKED_2K,
                  r.bytes,ROM_SIZE)==TWX_OK &&
         run(machines[0],CLOCKS,1u,baseline,&result) &&
         twx_machine_reset(machines[0])==TWX_OK &&
         run(machines[0],CLOCKS,1u,actual,&result) &&
         memcmp(baseline,actual,CLOCKS*sizeof(*actual))==0;
    for (g=0u; ok && g<318u; g++) ok = baseline[g].color_code==0u;
    ok = ok && pixel(baseline,524u,17u,"primed-delayed-P0") &&
         pixel(baseline,557u,51u,"primed-delayed-P1");
    blank_recipe(&blank);
    ok = ok && twx_machine_load_cartridge(machines[0], TWX_CART_UNBANKED_2K,
                  blank.bytes,ROM_SIZE)==TWX_OK &&
         run(machines[0],CLOCKS,1u,actual,&result);
    for (g=0u; ok && g<CLOCKS; g++) ok = actual[g].color_code==0u;
    for (mask=0u; mask<4u; mask++) twx_machine_destroy(machines[mask]);
    return ok;
}

/* Phase 21 focused lane: a direct per-color-clock harness. The recipe path
 * can only write at clocks that are multiples of three and at least 21, so
 * it cannot reach the reset clocks 0, 69, 100 or 193 or the HMOVE clocks
 * 6, 74, 75 and 76. This harness builds a bare machine and drives every
 * write directly, then reads the public color output. */
enum {
    FOCUS21_CLOCKS_PER_LINE = 228,
    FOCUS21_MAX_LINES = 2
};

typedef struct focus21_write {
    unsigned line;
    unsigned clock;
    uint8_t reg;
    uint8_t value;
} focus21_write;

typedef struct focus21_interval {
    unsigned first;
    unsigned last;
} focus21_interval;

static bool focus21_run(const focus21_write *writes, size_t write_count,
                        unsigned lines, uint8_t *colors)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    unsigned char *fired = (unsigned char *)calloc(
        write_count == 0u ? 1u : write_count, 1u);
    unsigned line;
    unsigned clock;
    size_t i;
    bool ok = true;

    if (machine == NULL || fired == NULL) {
        (void)puts("# HARNESS_FAILURE: focus21 allocation");
        free(fired);
        free(machine);
        return false;
    }
    machine->profile_id = TWX_PROFILE_NTSC_COLOR;
    twx_tia_restart(machine);
    for (line = 0u; line < lines; line++) {
        for (clock = 0u; clock < (unsigned)FOCUS21_CLOCKS_PER_LINE; clock++) {
            for (i = 0u; i < write_count; i++) {
                if (writes[i].line == line && writes[i].clock == clock) {
                    twx_tia_write(machine, writes[i].reg, writes[i].value);
                    fired[i] = 1u;
                }
            }
            colors[line * (unsigned)FOCUS21_CLOCKS_PER_LINE + clock] =
                twx_tia_color(machine);
            twx_tia_tick(machine);
        }
    }
    for (i = 0u; i < write_count; i++) {
        if (fired[i] == 0u) {
            (void)printf("# HARNESS_FAILURE: focus21 write %zu never fired\n",
                         i);
            ok = false;
        }
    }
    free(fired);
    free(machine);
    return ok;
}

/* Assert that exactly the listed clock intervals are lit and every other
 * clock on the line is background. */
static bool focus21_expect(const char *name, const focus21_write *writes,
                           size_t write_count, unsigned line,
                           const focus21_interval *runs, size_t run_count,
                           uint8_t lit, uint8_t background)
{
    uint8_t colors[FOCUS21_MAX_LINES * FOCUS21_CLOCKS_PER_LINE];
    unsigned h;
    size_t i;

    if (line >= (unsigned)FOCUS21_MAX_LINES) {
        (void)printf("# HARNESS_FAILURE: %s line out of range\n", name);
        return false;
    }
    if (!focus21_run(writes, write_count, line + 1u, colors)) {
        return false;
    }
    for (h = 0u; h < (unsigned)FOCUS21_CLOCKS_PER_LINE; h++) {
        uint8_t expected = background;
        const uint8_t actual =
            colors[line * (unsigned)FOCUS21_CLOCKS_PER_LINE + h];
        for (i = 0u; i < run_count; i++) {
            if (h >= runs[i].first && h <= runs[i].last) {
                expected = lit;
            }
        }
        if (actual != expected) {
            (void)printf(
                "# ORACLE_MISMATCH: %s clock=%u expected=%u actual=%u\n",
                name, h, (unsigned)expected, (unsigned)actual);
            return false;
        }
    }
    return true;
}

typedef struct reset_offset_case {
    const char *name;
    unsigned clock;
    uint8_t reset_reg;
    uint8_t nusiz_mode; /* 0xFF: not a player */
    uint8_t enable_reg; /* 0: no enable write */
    uint8_t enable_value;
    uint8_t color_reg;
    uint8_t color_value;
    bool comb; /* early HMOVE at clock 6 */
    unsigned first;
    unsigned last;
    uint8_t lit;
} reset_offset_case;

/* Build the documented reset case: the object is dark until the reset clock,
 * then its first pixel appears at the derived start. */
static bool reset_offsets_case(const reset_offset_case *c)
{
    focus21_write writes[8];
    focus21_interval run;
    size_t count = 0u;

    writes[count++] = (focus21_write){0u, 0u, 0x09u, 0x03u}; /* bg code 1 */
    if (c->nusiz_mode != 0xFFu) {
        writes[count++] = (focus21_write){0u, 0u, 0x04u, c->nusiz_mode};
    }
    if (c->comb) {
        writes[count++] = (focus21_write){0u, 6u, 0x2Au, 0x00u};
    }
    writes[count++] = (focus21_write){0u, c->clock, c->color_reg,
                                      c->color_value};
    if (c->enable_reg != 0u) {
        writes[count++] = (focus21_write){0u, c->clock, c->enable_reg,
                                          c->enable_value};
    }
    if (c->reset_reg == 0x10u || c->reset_reg == 0x11u) {
        writes[count++] = (focus21_write){0u, c->clock, 0x1Bu, 0xFFu};
    }
    writes[count++] = (focus21_write){0u, c->clock, c->reset_reg, 0x00u};
    run.first = c->first;
    run.last = c->last;
    return focus21_expect(c->name, writes, count, 0u, &run, 1u, c->lit, 1u);
}

static bool check_reset_offsets(void)
{
    /* Derived from the documented reset rule: armed player 1x W+5, player
     * 2x/4x W+6, missile and ball W+4; blank-armed player blank_end+3 and
     * missile/ball blank_end+2 with blank_end 68 on a normal line; and the
     * measured normal-line W=69 player-1x exception at x=7 (clock 75). */
    static const reset_offset_case cases[] = {
        {"reset-player-1x-w100", 100u, 0x10u, 0u, 0u, 0u, 0x06u, 0x1Eu,
         false, 105u, 112u, 0x0Fu},
        {"reset-player-2x-w100", 100u, 0x10u, 5u, 0u, 0u, 0x06u, 0x1Eu,
         false, 106u, 121u, 0x0Fu},
        {"reset-missile-w100", 100u, 0x12u, 0xFFu, 0x1Du, 0x02u, 0x06u, 0x1Eu,
         false, 104u, 104u, 0x0Fu},
        {"reset-ball-w100", 100u, 0x14u, 0xFFu, 0x1Fu, 0x02u, 0x08u, 0x2Eu,
         false, 104u, 104u, 0x17u},
        {"reset-player-1x-w69", 69u, 0x10u, 0u, 0u, 0u, 0x06u, 0x1Eu,
         false, 75u, 82u, 0x0Fu},
        {"reset-resp0-clock0", 0u, 0x10u, 0u, 0u, 0u, 0x06u, 0x1Eu,
         false, 71u, 78u, 0x0Fu},
        {"reset-resm0-clock0", 0u, 0x12u, 0xFFu, 0x1Du, 0x02u, 0x06u, 0x1Eu,
         false, 70u, 70u, 0x0Fu},
        {"reset-resbl-clock0", 0u, 0x14u, 0xFFu, 0x1Fu, 0x02u, 0x08u, 0x2Eu,
         false, 70u, 70u, 0x17u},
        /* Combed-line blank-armed starts: blank_end is 76, so a player
         * starts at 76+3-68=11 (clock 79) and a missile at 76+2-68=10
         * (clock 78). */
        {"reset-player-combed-w10", 10u, 0x10u, 0u, 0u, 0u, 0x06u, 0x1Eu,
         true, 79u, 86u, 0x0Fu},
        {"reset-missile-combed-w10", 10u, 0x12u, 0xFFu, 0x1Du, 0x02u, 0x06u,
         0x1Eu, true, 78u, 78u, 0x0Fu}
    };
    size_t i;
    bool ok = true;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ok = reset_offsets_case(&cases[i]) && ok;
    }
    return ok;
}

/* One HMOVE case: a mode-0 player armed at x=3 by a blank-armed RESP0 at
 * clock 0, then HMOVE at the requested clock. The expected intervals are
 * derived from the signed nibble displacement and the comb. */
static bool hmove_case(const char *name, uint8_t nibble, unsigned hmove_clock,
                       bool clear_after, unsigned check_line,
                       const focus21_interval *runs, size_t run_count)
{
    focus21_write writes[8];
    size_t count = 0u;

    writes[count++] = (focus21_write){0u, 0u, 0x09u, 0x03u};
    writes[count++] = (focus21_write){0u, 0u, 0x06u, 0x1Eu};
    writes[count++] = (focus21_write){0u, 0u, 0x20u, (uint8_t)(nibble << 4u)};
    writes[count++] = (focus21_write){0u, 0u, 0x10u, 0x00u}; /* RESP0 x=3 */
    writes[count++] = (focus21_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus21_write){0u, hmove_clock, 0x2Au, 0x00u};
    if (clear_after) {
        writes[count++] = (focus21_write){0u, 76u, 0x2Bu, 0x00u};
    }
    return focus21_expect(name, writes, count, check_line, runs, run_count,
                          0x0Fu, 1u);
}

static bool check_hmove_cases(void)
{
    /* Early net displacements: x=3 stays 3 (HMxx=0), moves to 2 (HMxx=1),
     * to 11 (HMxx=8), and to 4 (HMxx=F); the comb blanks x 0-7. Late k=74
     * applies -(HMxx+8) with no comb. k=75/76 defer to an early HMOVE on
     * the next line. */
    static const focus21_interval early_zero[] = {{76u, 78u}};
    static const focus21_interval early_one[] = {{76u, 77u}};
    static const focus21_interval early_eight[] = {{79u, 86u}};
    static const focus21_interval early_f[] = {{76u, 79u}};
    static const focus21_interval late_zero[] = {{71u, 73u}, {223u, 227u}};
    static const focus21_interval late_eight[] = {{71u, 78u}};
    static const focus21_interval late_f[] = {{71u, 73u}, {224u, 227u}};
    static const focus21_interval line0_x3[] = {{71u, 78u}};
    static const focus21_interval line1_x3_combed[] = {{76u, 78u}};
    static const focus21_interval line1_x2_combed[] = {{76u, 77u}};
    bool ok = true;

    ok = hmove_case("hmove-early-hm0", 0u, 6u, false, 0u, early_zero, 1u) && ok;
    ok = hmove_case("hmove-early-hm1", 1u, 6u, false, 0u, early_one, 1u) && ok;
    ok = hmove_case("hmove-early-hm8", 8u, 6u, false, 0u, early_eight, 1u) && ok;
    ok = hmove_case("hmove-early-hmf", 15u, 6u, false, 0u, early_f, 1u) && ok;
    ok = hmove_case("hmove-late-k74-hm0", 0u, 74u, false, 0u, late_zero, 2u) &&
         ok;
    ok = hmove_case("hmove-late-k74-hm8", 8u, 74u, false, 0u, late_eight, 1u) &&
         ok;
    ok = hmove_case("hmove-late-k74-hmf", 15u, 74u, false, 0u, late_f, 2u) && ok;
    ok = hmove_case("hmove-k75-line0", 0u, 75u, false, 0u, line0_x3, 1u) && ok;
    ok = hmove_case("hmove-k75-line1", 0u, 75u, false, 1u, line1_x3_combed, 1u) &&
         ok;
    ok = hmove_case("hmove-k76-line0", 0u, 76u, false, 0u, line0_x3, 1u) && ok;
    ok = hmove_case("hmove-k76-line1", 0u, 76u, false, 1u, line1_x3_combed, 1u) &&
         ok;
    ok = hmove_case("hmove-hmclr-line0", 1u, 75u, true, 0u, line0_x3, 1u) && ok;
    ok = hmove_case("hmove-hmclr-line1", 1u, 75u, true, 1u, line1_x2_combed,
                    1u) && ok;
    return ok;
}

/* Counter cases: the 40-count counter advances one phase per visible clock
 * from 68, holds through HBLANK so a positioned object keeps the same first
 * pixel on the next line, and wraps modulo 160. */
static bool counter_advance_case(void)
{
    /* RESP0 at W=69 replants the measured x=7 exception, so GRP=FF lights
     * clocks 75-82 on both the write line and the next line without a new
     * reset. */
    static const focus21_write writes[] = {
        {0u, 0u, 0x09u, 0x03u},
        {0u, 0u, 0x06u, 0x1Eu},
        {0u, 69u, 0x1Bu, 0xFFu},
        {0u, 69u, 0x10u, 0x00u}
    };
    uint8_t colors[2u * FOCUS21_CLOCKS_PER_LINE];
    unsigned line;
    unsigned h;

    if (!focus21_run(writes, sizeof(writes) / sizeof(writes[0]), 2u, colors)) {
        return false;
    }
    for (line = 0u; line < 2u; line++) {
        for (h = 0u; h < (unsigned)FOCUS21_CLOCKS_PER_LINE; h++) {
            const uint8_t expected =
                (h >= 75u && h <= 82u) ? 0x0Fu : 1u;
            const uint8_t actual =
                colors[line * (unsigned)FOCUS21_CLOCKS_PER_LINE + h];
            if (actual != expected) {
                (void)printf(
                    "# ORACLE_MISMATCH: counter-advance line=%u clock=%u "
                    "expected=%u actual=%u\n",
                    line, h, (unsigned)expected, (unsigned)actual);
                return false;
            }
        }
    }
    return true;
}

static bool counter_wrap_case(void)
{
    /* NUSIZ=4 places copy 1 at x=130+64=194, which wraps to x=34. RESP0 at
     * clock 193 starts copy 0 at x=130, so line 0 lights clocks 198-205
     * only and line 1 lights 102-109 (copy 1) and 198-205 (copy 0). */
    static const focus21_write writes[] = {
        {0u, 0u, 0x09u, 0x03u},
        {0u, 193u, 0x04u, 4u},
        {0u, 193u, 0x06u, 0x1Eu},
        {0u, 193u, 0x1Bu, 0xFFu},
        {0u, 193u, 0x10u, 0x00u}
    };
    uint8_t colors[2u * FOCUS21_CLOCKS_PER_LINE];
    unsigned h;

    if (!focus21_run(writes, sizeof(writes) / sizeof(writes[0]), 2u, colors)) {
        return false;
    }
    for (h = 0u; h < (unsigned)FOCUS21_CLOCKS_PER_LINE; h++) {
        uint8_t expected = (h >= 198u && h <= 205u) ? 0x0Fu : 1u;
        if (colors[h] != expected) {
            (void)printf(
                "# ORACLE_MISMATCH: counter-wrap line=0 clock=%u expected=%u "
                "actual=%u\n",
                h, (unsigned)expected, (unsigned)colors[h]);
            return false;
        }
        expected = ((h >= 102u && h <= 109u) ||
                    (h >= 198u && h <= 205u)) ? 0x0Fu : 1u;
        if (colors[(unsigned)FOCUS21_CLOCKS_PER_LINE + h] != expected) {
            (void)printf(
                "# ORACLE_MISMATCH: counter-wrap line=1 clock=%u expected=%u "
                "actual=%u\n",
                h, (unsigned)expected,
                (unsigned)colors[(unsigned)FOCUS21_CLOCKS_PER_LINE + h]);
            return false;
        }
    }
    return true;
}

static bool check_counter_cases(void)
{
    return counter_advance_case() && counter_wrap_case();
}

/* Phase 22 focused lane: a direct per-color-clock priority and collision
 * harness. It drives a bare Color machine clock by clock, recording the
 * public color before each tick and the eight CX reads after it. */
enum {
    FOCUS22_CLOCKS_PER_LINE = 228,
    FOCUS22_MAX_LINES = 2,
    FOCUS22_CX_COUNT = 8
};

typedef enum focus22_control {
    FOCUS22_CONTROL_NONE = 0,
    FOCUS22_CONTROL_SWAPPED_PRIORITY,
    FOCUS22_CONTROL_M0_M1_OVERLAP,
    FOCUS22_CONTROL_MISSING_LATCH,
    FOCUS22_CONTROL_CLEAR_ON_READ,
    FOCUS22_CONTROL_SCORE_HALF_SWAP
} focus22_control;

/* The five named controls that must each be rejected after the unmutated
 * cases pass, with the diagnostic name each prints if ever accepted. */
static const struct {
    focus22_control control;
    const char *name;
} focus22_controls[] = {
    {FOCUS22_CONTROL_SWAPPED_PRIORITY, "swapped-priority"},
    {FOCUS22_CONTROL_M0_M1_OVERLAP, "m0-m1-overlap"},
    {FOCUS22_CONTROL_MISSING_LATCH, "missing-latch"},
    {FOCUS22_CONTROL_CLEAR_ON_READ, "clear-on-read"},
    {FOCUS22_CONTROL_SCORE_HALF_SWAP, "score-half-swap"}
};

typedef struct focus22_write {
    unsigned line;
    unsigned clock;
    uint8_t reg;
    uint8_t value;
} focus22_write;

typedef struct focus22_capture {
    uint8_t colors[FOCUS22_MAX_LINES * FOCUS22_CLOCKS_PER_LINE];
    uint8_t cx[FOCUS22_MAX_LINES * FOCUS22_CLOCKS_PER_LINE][FOCUS22_CX_COUNT];
} focus22_capture;

static unsigned focus22_index(unsigned line, unsigned clock)
{
    return line * (unsigned)FOCUS22_CLOCKS_PER_LINE + clock;
}

/* Drive the scenario and return the live machine (caller frees) so controls
 * can perturb its state. NULL means the run or a scheduled write failed. */
static twx_machine *focus22_drive(const focus22_write *writes, size_t count,
                                  unsigned lines, focus22_capture *cap)
{
    twx_machine *machine = (twx_machine *)calloc(1u, sizeof(*machine));
    unsigned char *fired = (unsigned char *)calloc(
        count == 0u ? 1u : count, 1u);
    unsigned line;
    unsigned clock;
    size_t i;
    bool ok = true;

    if (machine == NULL || fired == NULL) {
        (void)puts("# HARNESS_FAILURE: focus22 allocation");
        free(fired);
        free(machine);
        return NULL;
    }
    machine->profile_id = TWX_PROFILE_NTSC_COLOR;
    twx_tia_restart(machine);
    for (line = 0u; line < lines; line++) {
        for (clock = 0u; clock < (unsigned)FOCUS22_CLOCKS_PER_LINE; clock++) {
            const unsigned idx = focus22_index(line, clock);
            size_t k;
            for (i = 0u; i < count; i++) {
                if (writes[i].line == line && writes[i].clock == clock) {
                    twx_tia_write(machine, writes[i].reg, writes[i].value);
                    fired[i] = 1u;
                }
            }
            cap->colors[idx] = twx_tia_color(machine);
            twx_tia_tick(machine);
            for (k = 0u; k < FOCUS22_CX_COUNT; k++) {
                cap->cx[idx][k] = twx_tia_read(machine, (uint8_t)(0x30u + k));
            }
        }
    }
    for (i = 0u; i < count; i++) {
        if (fired[i] == 0u) {
            (void)printf("# HARNESS_FAILURE: focus22 write %zu never fired\n",
                         i);
            ok = false;
        }
    }
    free(fired);
    if (!ok) {
        free(machine);
        return NULL;
    }
    return machine;
}

/* Frozen scenario color literals (raw register values and post-shift codes). */
enum {
    F22_COLUP0 = 0x1Eu,
    F22_COLUP1 = 0x3Cu,
    F22_COLUPF = 0x2Eu,
    F22_COLUP0_CODE = 0x0Fu,
    F22_COLUP1_CODE = 0x1Eu,
    F22_COLUPF_CODE = 0x17u
};

typedef struct focus22_objects {
    bool p0;
    bool p1;
    bool m0;
    bool m1;
    bool bl;
    bool pf;
    uint8_t ctrlpf;
} focus22_objects;

/* Build the register writes that place the requested objects at x=0 (phase 0)
 * and select the color/priority registers. */
static size_t focus22_build_objects(const focus22_objects *o,
                                    focus22_write *writes)
{
    size_t count = 0u;

    writes[count++] = (focus22_write){0u, 0u, 0x06u, F22_COLUP0};
    writes[count++] = (focus22_write){0u, 0u, 0x07u, F22_COLUP1};
    writes[count++] = (focus22_write){0u, 0u, 0x08u, F22_COLUPF};
    if (o->ctrlpf != 0u) {
        writes[count++] = (focus22_write){0u, 0u, 0x0Au, o->ctrlpf};
    }
    if (o->pf) {
        writes[count++] = (focus22_write){0u, 0u, 0x0Du, 0x10u}; /* PF0 D4 */
    }
    if (o->p0) writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    if (o->p1) writes[count++] = (focus22_write){0u, 0u, 0x1Cu, 0xFFu};
    if (o->m0) writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    if (o->m1) writes[count++] = (focus22_write){0u, 0u, 0x1Eu, 0x02u};
    if (o->bl) writes[count++] = (focus22_write){0u, 0u, 0x1Fu, 0x02u};
    return count;
}

static bool focus22_expect_color(focus22_objects o, unsigned clock,
                                 uint8_t expected)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;
    uint8_t actual;

    (void)memset(&cap, 0, sizeof(cap));
    count = focus22_build_objects(&o, writes);
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    free(machine);
    actual = cap.colors[focus22_index(0u, clock)];
    if (actual != expected) {
        (void)printf("# ORACLE_MISMATCH: focus22 color clock=%u "
                     "expected=%u actual=%u\n", clock, (unsigned)expected,
                     (unsigned)actual);
        return false;
    }
    return true;
}

static bool focus22_priority_cases(focus22_control control)
{
    const bool swapped = control == FOCUS22_CONTROL_SWAPPED_PRIORITY;
    const bool m0m1_swap = control == FOCUS22_CONTROL_M0_M1_OVERLAP;
    const bool half_swap = control == FOCUS22_CONTROL_SCORE_HALF_SWAP;
    bool ok = true;

    /* P0/M0 outranks P1/M1: an overlap renders COLUP0, never COLUP1. */
    ok = focus22_expect_color(
             (focus22_objects){true, true, false, false, false, false, 0u},
             68u, swapped ? F22_COLUP1_CODE : F22_COLUP0_CODE) && ok;
    /* M0 joins the P0 tier and M1 the P1 tier: M1 cannot outrank M0. */
    ok = focus22_expect_color(
             (focus22_objects){false, false, true, true, false, false, 0u},
             68u, (m0m1_swap || swapped) ? F22_COLUP1_CODE
                                         : F22_COLUP0_CODE) && ok;
    /* M0 (P0 tier) outranks P1: the old P1-over-M0 inversion is gone. */
    ok = focus22_expect_color(
             (focus22_objects){false, true, true, false, false, false, 0u},
             68u, swapped ? F22_COLUP1_CODE : F22_COLUP0_CODE) && ok;
    /* PFP: playfield/ball outranks the player/missile tiers. */
    ok = focus22_expect_color(
             (focus22_objects){true, false, false, false, false, true, 0x04u},
             68u, F22_COLUPF_CODE) && ok;
    /* Score left: the left playfield half is colored COLUP0. */
    ok = focus22_expect_color(
             (focus22_objects){false, false, false, false, false, true, 0x02u},
             68u, half_swap ? F22_COLUP1_CODE : F22_COLUP0_CODE) && ok;
    /* Score right: the right playfield half is colored COLUP1. */
    ok = focus22_expect_color(
             (focus22_objects){false, false, false, false, false, true, 0x02u},
             148u, half_swap ? F22_COLUP0_CODE : F22_COLUP1_CODE) && ok;
    /* Score ball-versus-playfield policy: a lit ball returns COLUPF. */
    ok = focus22_expect_color(
             (focus22_objects){false, false, false, false, true, true, 0x02u},
             68u, F22_COLUPF_CODE) && ok;
    return ok;
}

static bool focus22_latch_cases(focus22_control control)
{
    static const struct {
        bool p0, p1, m0, m1, bl, pf;
        uint8_t reg;
        uint8_t value;
    } cases[] = {
        {true, true, false, false, false, false, 7u, 0x80u},  /* P0-P1 */
        {true, false, true, false, false, false, 0u, 0x40u},  /* P0-M0 */
        {true, false, false, true, false, false, 1u, 0x80u},  /* P0-M1 */
        {true, false, false, false, true, false, 2u, 0x40u},  /* P0-BL */
        {true, false, false, false, false, true, 2u, 0x80u},  /* P0-PF */
        {false, true, true, false, false, false, 0u, 0x80u},  /* P1-M0 */
        {false, true, false, true, false, false, 1u, 0x40u},  /* P1-M1 */
        {false, true, false, false, true, false, 3u, 0x40u},  /* P1-BL */
        {false, true, false, false, false, true, 3u, 0x80u},  /* P1-PF */
        {false, false, true, true, false, false, 7u, 0x40u},  /* M0-M1 */
        {false, false, true, false, true, false, 4u, 0x40u},  /* M0-BL */
        {false, false, true, false, false, true, 4u, 0x80u},  /* M0-PF */
        {false, false, false, true, true, false, 5u, 0x40u},  /* M1-BL */
        {false, false, false, true, false, true, 5u, 0x80u},  /* M1-PF */
        {false, false, false, false, true, true, 6u, 0x80u}   /* BL-PF */
    };
    size_t i;
    bool ok = true;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const focus22_objects o = {cases[i].p0, cases[i].p1, cases[i].m0,
                                   cases[i].m1, cases[i].bl, cases[i].pf, 0u};
        focus22_capture cap;
        focus22_write writes[12];
        twx_machine *machine;
        size_t count;
        uint8_t actual;

        (void)memset(&cap, 0, sizeof(cap));
        count = focus22_build_objects(&o, writes);
        machine = focus22_drive(writes, count, 1u, &cap);
        if (machine == NULL) return false;
        if (control == FOCUS22_CONTROL_MISSING_LATCH) {
            machine->tia_collisions = 0u;
        }
        actual = twx_tia_read(machine, (uint8_t)(0x30u + cases[i].reg));
        free(machine);
        if (actual != cases[i].value) {
            (void)printf("# ORACLE_MISMATCH: focus22 latch case=%zu reg=%u "
                         "expected=%u actual=%u\n", i,
                         (unsigned)(0x30u + cases[i].reg),
                         (unsigned)cases[i].value, (unsigned)actual);
            ok = false;
        }
    }
    return ok;
}

static bool focus22_vblank_cases(void)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;
    bool ok = true;

    /* VBLANK D1 gates the latch: a P0/P1 overlap latches nothing. */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x01u, 0x02u};
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Cu, 0xFFu};
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (twx_tia_read(machine, 0x37u) != 0u) {
        (void)printf("# ORACLE_MISMATCH: focus22 vblank-gate-on latched\n");
        ok = false;
    }
    free(machine);

    /* With VBLANK clear the same overlap latches P0-P1. */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Cu, 0xFFu};
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (twx_tia_read(machine, 0x37u) != 0x80u) {
        (void)printf("# ORACLE_MISMATCH: focus22 vblank-gate-off expected=128 "
                     "actual=%u\n", (unsigned)twx_tia_read(machine, 0x37u));
        ok = false;
    }
    free(machine);
    return ok;
}

static bool focus22_persistence_cases(void)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;

    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    free(machine);
    /* Latched at clock 68; still set at clock 100 after the objects separate. */
    if (cap.cx[focus22_index(0u, 68u)][0u] != 0x40u ||
        cap.cx[focus22_index(0u, 100u)][0u] != 0x40u) {
        (void)printf("# ORACLE_MISMATCH: focus22 persistence 68=%u 100=%u\n",
                     (unsigned)cap.cx[focus22_index(0u, 68u)][0u],
                     (unsigned)cap.cx[focus22_index(0u, 100u)][0u]);
        return false;
    }
    return true;
}

static bool focus22_cxclr_case(void)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;

    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    writes[count++] = (focus22_write){0u, 100u, 0x2Cu, 0x00u}; /* CXCLR */
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (cap.cx[focus22_index(0u, 68u)][0u] != 0x40u ||
        cap.cx[focus22_index(0u, 100u)][0u] != 0u ||
        twx_tia_read(machine, 0x30u) != 0u) {
        (void)printf("# ORACLE_MISMATCH: focus22 cxclr 68=%u 100=%u\n",
                     (unsigned)cap.cx[focus22_index(0u, 68u)][0u],
                     (unsigned)cap.cx[focus22_index(0u, 100u)][0u]);
        free(machine);
        return false;
    }
    free(machine);
    return true;
}

static bool focus22_read_case(focus22_control control)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;
    uint8_t first;
    uint8_t second;

    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    first = twx_tia_read(machine, 0x30u);
    if (control == FOCUS22_CONTROL_CLEAR_ON_READ) {
        twx_tia_write(machine, 0x2Cu, 0x00u);
    }
    second = twx_tia_read(machine, 0x30u);
    free(machine);
    if (first != 0x40u || second != first) {
        (void)printf("# ORACLE_MISMATCH: focus22 read-clears first=%u "
                     "second=%u\n", (unsigned)first, (unsigned)second);
        return false;
    }
    return true;
}

static bool focus22_restart_case(void)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;
    size_t k;
    bool ok = true;

    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (twx_tia_read(machine, 0x30u) != 0x40u) {
        (void)printf("# ORACLE_MISMATCH: focus22 restart no latch\n");
        ok = false;
    }
    twx_tia_restart(machine);
    for (k = 0u; k < FOCUS22_CX_COUNT; k++) {
        if (twx_tia_read(machine, (uint8_t)(0x30u + k)) != 0u) {
            (void)printf("# ORACLE_MISMATCH: focus22 restart-clears reg=%zu\n",
                         k);
            ok = false;
        }
    }
    free(machine);
    return ok;
}

static bool focus22_resmp_case(void)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;
    bool ok = true;

    /* A RESMP-hidden missile renders nothing even when enabled. */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u}; /* ENAM0 */
    writes[count++] = (focus22_write){0u, 0u, 0x28u, 0x02u}; /* RESMP0 */
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (cap.colors[focus22_index(0u, 68u)] != 0x00u ||
        twx_tia_read(machine, 0x30u) != 0u) {
        (void)printf("# ORACLE_MISMATCH: focus22 resmp renders/latches\n");
        ok = false;
    }
    free(machine);

    /* It also latches no P0-M0 even with P0 lit at the same x. */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu}; /* GRP0 */
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u}; /* ENAM0 */
    writes[count++] = (focus22_write){0u, 0u, 0x28u, 0x02u}; /* RESMP0 */
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (twx_tia_read(machine, 0x30u) != 0u) {
        (void)printf("# ORACLE_MISMATCH: focus22 resmp latched p0-m0\n");
        ok = false;
    }
    free(machine);
    return ok;
}

static bool focus22_comb_case(void)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count;
    bool ok = true;

    /* Normal line: P0 and M0 overlap at x=0 and latch P0-M0. */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x2Cu, 0x00u}; /* CXCLR */
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (twx_tia_read(machine, 0x30u) != 0x40u) {
        (void)printf("# ORACLE_MISMATCH: focus22 comb-normal no latch\n");
        ok = false;
    }
    free(machine);

    /* Combed line (early HMOVE at clock 6, HMxx=0): clocks 68-75 are blank,
     * and by clock 76 the objects have advanced past their width, so nothing
     * latches. */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x2Cu, 0x00u}; /* CXCLR */
    writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0xFFu};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    writes[count++] = (focus22_write){0u, 6u, 0x2Au, 0x00u}; /* HMOVE */
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (twx_tia_read(machine, 0x30u) != 0u) {
        (void)printf("# ORACLE_MISMATCH: focus22 comb swallowed latch\n");
        ok = false;
    }
    free(machine);

    /* Combed line, positive half: the comb blanks only x 0-7. Objects placed
     * at x=20 on the same combed line must still latch, so an implementation
     * that suppresses every collision for the whole combed line fails.
     * RESP0 at clock 83 starts P0 at x=20; RESM0 at clock 84 starts M0 at
     * x=20; the P0-M0 pair latches at clock 88 (x=20, visible and >= 8). */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x06u, F22_COLUP0}; /* color */
    writes[count++] = (focus22_write){0u, 0u, 0x2Cu, 0x00u}; /* CXCLR */
    writes[count++] = (focus22_write){0u, 6u, 0x2Au, 0x00u}; /* HMOVE comb */
    writes[count++] = (focus22_write){0u, 83u, 0x10u, 0x00u}; /* RESP0 x=20 */
    writes[count++] = (focus22_write){0u, 83u, 0x1Bu, 0xFFu}; /* GRP0 */
    writes[count++] = (focus22_write){0u, 84u, 0x12u, 0x00u}; /* RESM0 x=20 */
    writes[count++] = (focus22_write){0u, 84u, 0x1Du, 0x02u}; /* ENAM0 */
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (cap.colors[focus22_index(0u, 88u)] != 0x0Fu ||
        cap.cx[focus22_index(0u, 88u)][0u] != 0x40u) {
        (void)printf("# ORACLE_MISMATCH: focus22 comb-x20 color=%u cx=%u\n",
                     (unsigned)cap.colors[focus22_index(0u, 88u)],
                     (unsigned)cap.cx[focus22_index(0u, 88u)][0u]);
        ok = false;
    }
    free(machine);
    return ok;
}

static bool focus22_all(focus22_control control)
{
    return focus22_priority_cases(control) &&
           focus22_latch_cases(control) &&
           focus22_vblank_cases() &&
           focus22_persistence_cases() &&
           focus22_cxclr_case() &&
           focus22_read_case(control) &&
           focus22_restart_case() &&
           focus22_resmp_case() &&
           focus22_comb_case();
}

static bool focus22_focus(void)
{
    size_t i;

    if (!focus22_all(FOCUS22_CONTROL_NONE)) {
        (void)puts("PHASE22_FOCUS_FAIL");
        return false;
    }
    for (i = 0u; i < sizeof(focus22_controls) / sizeof(focus22_controls[0]);
         i++) {
        if (focus22_all(focus22_controls[i].control)) {
            (void)printf("PHASE22_CONTROL_ACCEPTED: %s\n",
                         focus22_controls[i].name);
            return false;
        }
    }
    (void)puts("PHASE22_FOCUS_PASS: priority score collision cxclr resmp "
               "comb controls rejected");
    return true;
}

/* Missile copies collide because composition and collisions share the emit
 * predicate. M0 is placed at x=62 (RESM0 at line-0 h126, W+4) and M1 at
 * x=65 (RESM1 at h129), then HMM1=0x20 with an early HMOVE at h138 moves M1
 * left two to x=63. A one-clock missile at x=62 cannot reach M1; an
 * eight-clock missile (NUSIZ0 D5:D4=11) does. Modes 5 and 7 stay one
 * unstretched clock, so they must not reach M1 either. */
static bool missile_copy_cxppmm_case(int control)
{
    static const struct {
        uint8_t nusiz0;
        bool set;
    } cases[] = {
        {0x00u, false}, {0x05u, false}, {0x07u, false},
        {0x30u, true}, {0x35u, true}, {0x37u, true}
    };
    size_t i;
    bool ok = true;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        focus22_capture cap;
        focus22_write writes[12];
        twx_machine *machine;
        size_t count = 0u;
        uint8_t cx;
        bool expect = cases[i].set;

        (void)memset(&cap, 0, sizeof(cap));
        writes[count++] = (focus22_write){0u, 0u, 0x06u, F22_COLUP0};
        writes[count++] = (focus22_write){0u, 0u, 0x1Bu, 0x00u}; /* dark P0 */
        writes[count++] = (focus22_write){0u, 0u, 0x04u, cases[i].nusiz0};
        writes[count++] = (focus22_write){0u, 0u, 0x05u, 0x00u}; /* NUSIZ1 */
        writes[count++] = (focus22_write){0u, 0u, 0x23u, 0x20u}; /* HMM1 -2 */
        writes[count++] = (focus22_write){0u, 126u, 0x12u, 0x00u}; /* M0 x62 */
        writes[count++] = (focus22_write){0u, 129u, 0x13u, 0x00u}; /* M1 x65 */
        writes[count++] = (focus22_write){0u, 138u, 0x2Au, 0x00u}; /* HMOVE */
        /* Enable only after both missiles are positioned so the default
         * x=0 overlap at the first visible clock cannot latch M0-M1. */
        writes[count++] = (focus22_write){0u, 180u, 0x1Du, 0x02u}; /* ENAM0 */
        writes[count++] = (focus22_write){0u, 180u, 0x1Eu, 0x02u}; /* ENAM1 */
        machine = focus22_drive(writes, count, 2u, &cap);
        if (machine == NULL) return false;
        cx = twx_tia_read(machine, 0x37u);
        free(machine);
        /* Negative control: expect modes 5 and 7 to stretch into M1. */
        if (control == 1 &&
            (cases[i].nusiz0 == 0x05u || cases[i].nusiz0 == 0x07u)) {
            expect = true;
        }
        if (((cx & 0x40u) != 0u) != expect) {
            (void)printf("# ORACLE_MISMATCH: missile-cxppmm nusiz0=%u "
                         "expected=%u actual=%u\n",
                         (unsigned)cases[i].nusiz0, expect ? 1u : 0u,
                         (cx & 0x40u) != 0u ? 1u : 0u);
            ok = false;
        }
    }
    return ok;
}

/* RESMP hides the missile, locks it to the player, and on the 1->0 edge
 * plants it at player-first-pixel +4 (1x), +6 (2x) or +10 (4x). The release
 * reads the player phase at release time, so the missile follows a player
 * repositioned after the lock. Every clock is derived from phase = x -
 * first_pixel and clock = 68 + x; the run only confirms. */
static bool resmp_release_case(uint8_t nusiz0, unsigned lit, int control)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count = 0u;
    unsigned expected_lit = lit;
    uint8_t color;
    bool ok = true;

    (void)memset(&cap, 0, sizeof(cap));
    writes[count++] = (focus22_write){0u, 0u, 0x06u, F22_COLUP0};
    if (nusiz0 != 0u) {
        writes[count++] = (focus22_write){0u, 0u, 0x04u, nusiz0};
    }
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u}; /* ENAM0 */
    writes[count++] = (focus22_write){0u, 0u, 0x28u, 0x02u}; /* RESMP0 set */
    writes[count++] = (focus22_write){0u, 83u, 0x10u, 0x00u}; /* RESP0 */
    writes[count++] = (focus22_write){0u, 84u, 0x28u, 0x00u}; /* release */
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    free(machine);
    if (control == 1) {
        /* Offset-0 negative: expect the player's first pixel. */
        expected_lit = nusiz0 == 0u ? 88u : 89u;
    } else if (control == 2) {
        /* Plus-sign negative: expect the missile offset to the left. */
        expected_lit = nusiz0 == 0x05u ? 83u
                     : (nusiz0 == 0x07u ? 79u : 84u);
    }
    color = cap.colors[focus22_index(0u, expected_lit)];
    if (color != F22_COLUP0_CODE) {
        (void)printf("# ORACLE_MISMATCH: resmp-release nusiz0=%u clock=%u "
                     "expected=%u actual=%u\n", (unsigned)nusiz0,
                     expected_lit, (unsigned)F22_COLUP0_CODE,
                     (unsigned)color);
        ok = false;
    }
    color = cap.colors[focus22_index(0u, expected_lit - 1u)];
    if (color != 0u) {
        (void)printf("# ORACLE_MISMATCH: resmp-release-before nusiz0=%u "
                     "clock=%u expected=0 actual=%u\n", (unsigned)nusiz0,
                     expected_lit - 1u, (unsigned)color);
        ok = false;
    }
    return ok;
}

static bool resmp_hide_lock_release_case(int control)
{
    focus22_capture cap;
    focus22_write writes[12];
    twx_machine *machine;
    size_t count = 0u;
    bool ok = true;

    /* Hide: RESMP set keeps the missile dark even though RESM0 arms it at
     * x=2 (clock 70), and no collision may latch. */
    (void)memset(&cap, 0, sizeof(cap));
    writes[count++] = (focus22_write){0u, 0u, 0x06u, F22_COLUP0};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    writes[count++] = (focus22_write){0u, 0u, 0x28u, 0x02u};
    writes[count++] = (focus22_write){0u, 0u, 0x12u, 0x00u};
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    if (cap.colors[focus22_index(0u, 70u)] != 0u) {
        (void)printf("# ORACLE_MISMATCH: resmp-hide clock=70 expected=0 "
                     "actual=%u\n",
                     (unsigned)cap.colors[focus22_index(0u, 70u)]);
        ok = false;
    }
    if (twx_tia_read(machine, 0x30u) != 0u ||
        twx_tia_read(machine, 0x37u) != 0u) {
        (void)printf("# ORACLE_MISMATCH: resmp-hide collision latch\n");
        ok = false;
    }
    free(machine);

    /* Release 1x/2x/4x: RESP0 at h83 starts the player at x=20 (1x) or
     * x=21 (2x/4x, W+6), so the released missile lights at 92/95/99. */
    ok = resmp_release_case(0x00u, 92u, control) && ok;
    ok = resmp_release_case(0x05u, 95u, control) && ok;
    ok = resmp_release_case(0x07u, 99u, control) && ok;

    /* Lock follows the player: RESP0 again at h120 moves the player to
     * x=57 and the release at h121 plants the missile at x=61 (clock 129).
     * The stale missile x=2 +4 (clock 74) and the lock-time player x=20 +4
     * (clock 92) stay background. */
    (void)memset(&cap, 0, sizeof(cap));
    count = 0u;
    writes[count++] = (focus22_write){0u, 0u, 0x06u, F22_COLUP0};
    writes[count++] = (focus22_write){0u, 0u, 0x1Du, 0x02u};
    writes[count++] = (focus22_write){0u, 0u, 0x12u, 0x00u}; /* RESM0 x2 */
    writes[count++] = (focus22_write){0u, 0u, 0x28u, 0x02u}; /* lock */
    writes[count++] = (focus22_write){0u, 83u, 0x10u, 0x00u}; /* player x20 */
    writes[count++] = (focus22_write){0u, 120u, 0x10u, 0x00u}; /* player x57 */
    writes[count++] = (focus22_write){0u, 121u, 0x28u, 0x00u}; /* release */
    machine = focus22_drive(writes, count, 1u, &cap);
    if (machine == NULL) return false;
    free(machine);
    if (cap.colors[focus22_index(0u, 129u)] != F22_COLUP0_CODE ||
        cap.colors[focus22_index(0u, 74u)] != 0u ||
        cap.colors[focus22_index(0u, 92u)] != 0u) {
        (void)printf("# ORACLE_MISMATCH: resmp-follow 129=%u 74=%u 92=%u\n",
                     (unsigned)cap.colors[focus22_index(0u, 129u)],
                     (unsigned)cap.colors[focus22_index(0u, 74u)],
                     (unsigned)cap.colors[focus22_index(0u, 92u)]);
        ok = false;
    }
    return ok;
}

/* The public HBLANK flag must agree with the color path on a combed line:
 * clocks 0-75 are flagged and background-colored, clocks 76-227 are not. */
static bool comb_flag_case(const twx_av_sample *samples)
{
    unsigned h;
    for (h = 0u; h < 228u; h++) {
        const twx_av_sample *sample = &samples[2u * 228u + h];
        const bool expected_hblank = h < 76u;
        if (((sample->video_flags & TWX_VIDEO_HBLANK) != 0u) !=
            expected_hblank) {
            (void)printf(
                "# ORACLE_MISMATCH: comb-flag h=%u flags=%u expected=%u\n",
                h, sample->video_flags, expected_hblank ? 1u : 0u);
            return false;
        }
        if (h >= 68u && h < 76u && sample->color_code != 1u) {
            (void)printf(
                "# ORACLE_MISMATCH: comb-color h=%u expected=1 actual=%u\n",
                h, sample->color_code);
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv)
{
    recipe r;
    twx_av_sample samples[CLOCKS + 1u];
    bool ok, players, double_size, object_latch, copy_latch, latches, wrap;
    bool ball_missile, missile_widths, beacon_dots, beacon_title_row;
    bool beacon_heading_row0, beacon_heading_row1, beacon_heading_transition;
    bool beacon_heading_row6_objects;
    bool beacon_heading_row6_vdel;
    bool object_snapshot, masks;
    bool focus_grp, focus_ball, nusiz_all, ball_width_all, refp_all;
    bool missile_copy;
    bool missile_cxppmm, resmp_offsets;
    bool crossload_ok, midline_ok;
    bool vdel_flips;
    bool counter_advance, counter_wrap;
    const char *control = argc == 2 ? argv[1] : "playfield";
    if (strcmp(control, "--focus22") == 0) {
        return focus22_focus() ? 0 : 1;
    }
    if (argc > 2) return 2;
    playfield_recipe(&r);
    if (strcmp(control, "--dump-pf") == 0)
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    if (strcmp(control, "--dump-players") == 0) {
        players_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-double-size") == 0) {
        double_size_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-object-latch") == 0) {
        object_latch_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-copy-latch") == 0) {
        copy_latch_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-ball-missile") == 0) {
        ball_missile_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-title-row") == 0) {
        beacon_title_row_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-heading-row0") == 0) {
        beacon_heading_row0_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-heading-row1") == 0) {
        beacon_heading_row1_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--dump-latches") == 0 ||
        strcmp(control, "--dump-wrap") == 0 ||
        strcmp(control, "--dump-reset") == 0 ||
        strcmp(control, "--dump-blank") == 0) {
        if (strcmp(control, "--dump-latches") == 0) latches_recipe(&r);
        else if (strcmp(control, "--dump-wrap") == 0) wrap_recipe(&r);
        else if (strcmp(control, "--dump-reset") == 0) reset_recipe(&r);
        else blank_recipe(&r);
        return fwrite(r.bytes, 1u, ROM_SIZE, stdout) == ROM_SIZE ? 0 : 2;
    }
    if (strcmp(control, "--focus") == 0) {
        bool focus_grp, focus_ball;
        focus_live_grp_recipe(&r);
        if (!capture(&r, samples)) {
            (void)puts("HARNESS_FAILURE: focus-live-grp"); return 2;
        }
        focus_grp = check_focus_live_grp(samples);
        focus_ball = focus_ball_snapshot_continuation();
        if (focus_grp && focus_ball) {
            (void)puts("PHASE20_FOCUS_PASS");
            return 0;
        }
        return 1;
    }
    if (strcmp(control, "--focus21") == 0) {
        if (!check_reset_offsets() || !check_hmove_cases() ||
            !check_counter_cases()) return 1;
        /* A reachable recipe line exercises the public HBLANK flag: line 2
         * clock 6 is an early HMOVE, so clocks 0-75 must be flagged. */
        player_setup(&r);
        byte(&r, 0xa9u); byte(&r, 0x02u); r.clock += 6u;
        store_at(&r, 462u, 0x2au); /* line 2 h6: HMOVE */
        if (!capture(&r, samples)) {
            (void)puts("HARNESS_FAILURE: comb-flag");
            return 2;
        }
        if (!comb_flag_case(samples)) return 1;
        (void)puts("PHASE21_FOCUS_PASS");
        return 0;
    }
    if (argc > 2 || (argc == 2 && strcmp(control, "--controls") != 0))
        return 2;
    if (!capture(&r, samples)) { (void)puts("HARNESS_FAILURE"); return 2; }
    ok = check_pf(samples, "playfield");
    players_recipe(&r);
    if (!capture(&r,samples)) { (void)puts("HARNESS_FAILURE: players"); return 2; }
    players = check_players(samples,"players-copies-motion");
    double_size_recipe(&r);
    if (!capture(&r,samples)) { (void)puts("HARNESS_FAILURE: double-size"); return 2; }
    double_size = check_double_size(samples);
    object_latch_recipe(&r);
    if (!capture(&r,samples)) { (void)puts("HARNESS_FAILURE: object-latch"); return 2; }
    object_latch = check_object_latch(samples);
    copy_latch_recipe(&r);
    if (!capture(&r,samples)) { (void)puts("HARNESS_FAILURE: copy-latch"); return 2; }
    copy_latch = check_copy_latch(samples);
    ball_missile_recipe(&r);
    if (!capture(&r,samples)) {
        (void)puts("HARNESS_FAILURE: ball-missile"); return 2;
    }
    ball_missile = check_ball_missile(samples, "ball-missile");
    missile_widths = missile_width_codes();
    beacon_dot_transition_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: beacon-dot-transition"); return 2;
    }
    beacon_dots = check_beacon_dot_transition(samples);
    beacon_title_row_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: beacon-title-row"); return 2;
    }
    beacon_title_row = check_beacon_title_row(samples);
    beacon_heading_row0_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: beacon-heading-row0"); return 2;
    }
    beacon_heading_row0 = check_beacon_heading_row0(samples);
    beacon_heading_row1_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: beacon-heading-row1"); return 2;
    }
    beacon_heading_row1 = check_beacon_heading_row1(samples);
    beacon_heading_row0_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: beacon-heading-transition"); return 2;
    }
    beacon_heading_transition = check_beacon_heading_transition(samples);
    beacon_heading_row6_objects_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: beacon-heading-row6-objects"); return 2;
    }
    beacon_heading_row6_objects =
        check_beacon_heading_row6_objects(samples, "row6-objects");
    beacon_heading_row6_vdel_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: beacon-heading-row6-vdel"); return 2;
    }
    beacon_heading_row6_vdel = check_beacon_heading_row6_vdel(samples);
    object_snapshot = object_latch_snapshot_continuation();
    focus_live_grp_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: focus-live-grp"); return 2;
    }
    focus_grp = check_focus_live_grp(samples);
    focus_ball = focus_ball_snapshot_continuation();
    nusiz_all = nusiz_modes(0);
    missile_copy = missile_copy_modes(0);
    missile_cxppmm = missile_copy_cxppmm_case(0);
    resmp_offsets = resmp_hide_lock_release_case(0);
    ball_width_all = ball_widths();
    refp_all = refp_modes();
    crossload_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: crossload"); return 2;
    }
    crossload_ok = check_crossload(samples, 0);
    vdel_flip_p0_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: vdel-flip-p0"); return 2;
    }
    vdel_flips = check_vdel_flip_p0(samples, "p0-flip");
    vdel_flip_p1_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: vdel-flip-p1"); return 2;
    }
    vdel_flips = check_vdel_flip_p1(samples, "p1-flip") && vdel_flips;
    vdel_flip_ball_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: vdel-flip-ball"); return 2;
    }
    vdel_flips = check_vdel_flip_ball(samples, "ball-flip") && vdel_flips;
    vdel_stale_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: vdel-stale"); return 2;
    }
    vdel_flips = check_vdel_stale(samples, "stale") && vdel_flips;
    midline_enable_recipe(&r);
    if (!capture(&r, samples)) {
        (void)puts("HARNESS_FAILURE: midline-enable"); return 2;
    }
    midline_ok = check_midline_enable(samples);
    counter_advance = counter_advance_case();
    counter_wrap = counter_wrap_case();
    if (argc == 2) {
        static const char *controls[] = {"missing-copy","wrong-overlap",
            "shifted-motion","shifted-resp"};
        size_t i;
        if (!ok || !players || !double_size || !object_latch || !copy_latch ||
            !ball_missile || !beacon_heading_row6_objects ||
            !focus_grp || !focus_ball || !nusiz_all || !ball_width_all ||
            !refp_all || !crossload_ok || !midline_ok || !vdel_flips) {
            (void)puts("HARNESS_FAILURE: unmutated oracle"); return 2;
        }
        players_recipe(&r);
        if (!capture(&r,samples)) {
            (void)puts("HARNESS_FAILURE: controls players"); return 2;
        }
        for (i=0u; ok && i<sizeof(controls)/sizeof(controls[0]); i++)
            ok = !check_players(samples,controls[i]);
        ball_missile_recipe(&r);
        if (!capture(&r,samples)) {
            (void)puts("HARNESS_FAILURE: controls ball-missile"); return 2;
        }
        ok = ok && check_ball_missile(samples,"ball-missile") &&
             !check_ball_missile(samples,"missing-ball") &&
             !check_ball_missile(samples,"missing-missile");
        beacon_heading_row6_objects_recipe(&r);
        if (!capture(&r,samples)) {
            (void)puts("HARNESS_FAILURE: controls row6-objects"); return 2;
        }
        ok = ok && check_beacon_heading_row6_objects(samples,"row6-objects") &&
             !check_beacon_heading_row6_objects(samples,"wrong-row6-overlap");
        latches_recipe(&r);
        ok = ok && capture(&r,samples) && check_latches(samples,"latches") &&
             !check_latches(samples,"reversed-latch");
        playfield_recipe(&r);
        ok = ok && capture(&r,samples) && !check_pf(samples, "shifted-pf") &&
             !check_pf(samples, "reversed-pf");
        /* Phase 20 controls: one-clock shift, missing copy, reversed REFP and
         * swapped VDEL each perturb an unmutated check that passes first. */
        nusiz_recipe(&r, 3u);
        ok = ok && capture(&r,samples) && check_nusiz_mode(samples,3u,0) &&
             !check_nusiz_mode(samples,3u,1) &&
             !check_nusiz_mode(samples,3u,2);
        ok = ok && missile_copy_modes(0) && !missile_copy_modes(1);
        ok = ok && missile_copy_cxppmm_case(0) &&
             !missile_copy_cxppmm_case(1);
        ok = ok && resmp_hide_lock_release_case(0) &&
             !resmp_hide_lock_release_case(1) &&
             !resmp_hide_lock_release_case(2);
        refp_recipe(&r, 0u, true);
        ok = ok && capture(&r,samples) && check_refp(samples,0u,true,0) &&
             !check_refp(samples,0u,true,3);
        crossload_recipe(&r);
        ok = ok && capture(&r,samples) && check_crossload(samples,0) &&
             !check_crossload(samples,4);
        vdel_flip_p0_recipe(&r);
        ok = ok && capture(&r,samples) &&
             check_vdel_flip_p0(samples,"p0-flip") &&
             !check_vdel_flip_p0(samples,"swapped-flip");
        vdel_flip_p1_recipe(&r);
        ok = ok && capture(&r,samples) &&
             check_vdel_flip_p1(samples,"p1-flip") &&
             !check_vdel_flip_p1(samples,"swapped-p1-flip");
        vdel_flip_ball_recipe(&r);
        ok = ok && capture(&r,samples) &&
             check_vdel_flip_ball(samples,"ball-flip") &&
             !check_vdel_flip_ball(samples,"swapped-ball-flip");
        vdel_stale_recipe(&r);
        ok = ok && capture(&r,samples) &&
             check_vdel_stale(samples,"stale") &&
             !check_vdel_stale(samples,"swapped-stale");
        (void)puts(ok ? "PASS: semantic controls rejected" : "CONTROL_ACCEPTED");
        return ok ? 0 : 1;
    }
    latches_recipe(&r);
    latches = capture(&r,samples) && check_latches(samples,"latches");
    wrap_recipe(&r);
    wrap = capture(&r,samples) && check_wrap(samples);
    masks = progression();
    (void)printf("1..31\n# recipe-source-sha256: %s\n%s 1 - playfield_public_timed_pixels\n",
                 TWX_COMPOSITOR_SOURCE_SHA256, ok ? "ok" : "not ok");
    (void)printf("%s 2 - players_public_copies_resp_signed_motion\n",players?"ok":"not ok");
    (void)printf("%s 3 - players_double_size_two_clock_bits\n",double_size?"ok":"not ok");
    (void)printf("%s 4 - player_graphics_latch_at_start_decode\n",
                 object_latch?"ok":"not ok");
    (void)printf("%s 5 - player_copy_start_decodes_capture_new_graphics\n",
                 copy_latch?"ok":"not ok");
    (void)printf("%s 6 - player_object_latch_snapshot_continuation\n",
                 object_snapshot?"ok":"not ok");
    (void)printf("%s 7 - players_crossloaded_delayed_latches\n",latches?"ok":"not ok");
    (void)printf("%s 8 - players_hblank_reset_and_wrap\n",wrap?"ok":"not ok");
    (void)printf("%s 9 - capture_split_instances_reset_replacement\n",masks?"ok":"not ok");
    (void)printf("%s 10 - ball_missile_reset_hmove_enable_width\n",
                 ball_missile ? "ok" : "not ok");
    (void)printf("%s 11 - missile_nusiz_width_codes_1_2_4_8\n",
                 missile_widths ? "ok" : "not ok");
    (void)printf("%s 12 - beacon_title_row2_dots_and_row3_ball_transition\n",
                 beacon_dots ? "ok" : "not ok");
    (void)printf("%s 13 - beacon_title_row2_nusiz5_windows_and_dot_masks\n",
                 beacon_title_row ? "ok" : "not ok");
    (void)printf("%s 14 - beacon_title_heading_source_row0_exact_mask\n",
                 beacon_heading_row0 ? "ok" : "not ok");
    (void)printf("%s 15 - beacon_title_heading_source_row1_exact_mask\n",
                 beacon_heading_row1 ? "ok" : "not ok");
    (void)printf("%s 16 - beacon_title_heading_row0_to_row1_exact_transition\n",
                 beacon_heading_transition ? "ok" : "not ok");
    (void)printf("%s 17 - beacon_title_heading_row6_ball_missile_composition\n",
                 beacon_heading_row6_objects ? "ok" : "not ok");
    (void)printf("%s 18 - beacon_title_heading_row6_vdel_and_three_gap_objects\n",
                 beacon_heading_row6_vdel ? "ok" : "not ok");
    (void)printf("%s 19 - focus_live_grp_write_changes_only_undrawn_pixels\n",
                 focus_grp ? "ok" : "not ok");
    (void)printf("%s 20 - focus_ball_enable_snapshot_continuation\n",
                 focus_ball ? "ok" : "not ok");
    (void)printf("%s 21 - nusiz_eight_modes_copy_spacing_scale\n",
                 nusiz_all ? "ok" : "not ok");
    (void)printf("%s 22 - ball_ctrlpf_widths_1_2_4_8\n",
                 ball_width_all ? "ok" : "not ok");
    (void)printf("%s 23 - refp_d3_reflected_serialization\n",
                 refp_all ? "ok" : "not ok");
    (void)printf("%s 24 - vdel_crossload_grp0_grp1_ball\n",
                 crossload_ok ? "ok" : "not ok");
    (void)printf("%s 25 - midline_enabl_affects_remaining_clocks\n",
                 midline_ok ? "ok" : "not ok");
    (void)printf("%s 26 - counter_advance_hblank_pause_two_lines\n",
                 counter_advance ? "ok" : "not ok");
    (void)printf("%s 27 - counter_wrap_two_wide_second_copy\n",
                 counter_wrap ? "ok" : "not ok");
    (void)printf("%s 28 - vdel_flip_and_stale_cases\n",
                 vdel_flips ? "ok" : "not ok");
    (void)printf("%s 29 - missile_nusiz_copy_spacing_unstretched_5_7\n",
                 missile_copy ? "ok" : "not ok");
    (void)printf("%s 30 - missile_copy_1px_8px_cxppmm\n",
                 missile_cxppmm ? "ok" : "not ok");
    (void)printf("%s 31 - resmp_hide_lock_release_offsets\n",
                 resmp_offsets ? "ok" : "not ok");
    return ok && players && double_size && object_latch && copy_latch &&
           object_snapshot && latches && wrap && masks && ball_missile &&
           missile_widths && beacon_dots && beacon_title_row &&
           beacon_heading_row0 && beacon_heading_row1 &&
           beacon_heading_transition && beacon_heading_row6_objects &&
           beacon_heading_row6_vdel && focus_grp && focus_ball && nusiz_all &&
           missile_copy && missile_cxppmm && resmp_offsets &&
           ball_width_all && refp_all && crossload_ok && midline_ok &&
           vdel_flips && counter_advance && counter_wrap ? 0 : 1;
}
