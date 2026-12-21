#ifndef TWX_TIA_OBJECT_PROBE_EXPECTATIONS_H
#define TWX_TIA_OBJECT_PROBE_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Hand-derived expectations for the authored "object-probe" recipe guest.
 *
 * These cells and anchors were derived from the frozen TIA object model
 * (tia_object_model.h rules and the Phase 19-23 policy labels), the cited
 * Stella Programmer's Guide (1979) and TIA Hardware Notes v1.0 rules, and the
 * probe's own authored write schedule below. They are
 * not produced by running the emulator; a later disagreement is resolved
 * from the frozen model and the cited sources, never by copying the
 * machine's output into this table.
 *
 * Table convention: RIOT RAM offset (address): value, with offset equal to
 * address minus $80. Cells not listed are zero. RIOT RAM starts at zero
 * (model policy); the guest writes every cell it later reads, so the result
 * does not depend on RAM contents at entry. The completion marker is a
 * separate constant at offset 0x20 (address $A0).
 *
 * Guest schedule. The guest runs on TWX_PROFILE_NTSC_COLOR with an unbanked
 * 4 KiB cartridge, a fixed all-released twx_input, and no host state. Each
 * observation line begins with a zero-page STA WSYNC. After the WSYNC store
 * releases the CPU at the next line's H=0 edge, the j-th post-release CPU
 * cycle completes at H = 3*(j-1) color clocks; a store's TIA write commits on
 * its last cycle and is visible from that sample onward. The authored
 * instruction map in diagnostic_recipe.c carries the exact byte offsets and
 * per-script cycle counts. Key derived write clocks:
 *   - blank-armed RESP/RESM/RESBL writes at H=6/H=15 set the player first
 *     pixel at x=3 and the missile/ball first pixel at x=2 (blank_end+3 and
 *     blank_end+2 on the normal 68-clock HBLANK);
 *   - the missile is displaced right by 8 clocks on each of two early-HMOVE
 *     lines (HMM0=$80, delta -8), landing at x=18 for the NUSIZ profile;
 *   - the legal mid-line GRP0 write completes at H=75 (x=7), so x=6 keeps the
 *     old latch and x=7..8 use the new latch.
 *
 * Every row below names the object family and the frozen rule that fixes it.
 * The same table applies after twx_machine_reset: the guest is deterministic
 * and re-writes every observed cell, so a reset/repeat run must reproduce
 * TWX_OBJECT_PROBE_RESET_REPEAT identical RAM bytes and anchors.
 *
 * No project-internal header is included. The video flag bits below mirror
 * the public twx_av_sample.video_flags definitions without depending on them.
 */

#define TWX_OBJECT_PROBE_MARKER_OFFSET 0x20u
#define TWX_OBJECT_PROBE_MARKER_VALUE 0xa5u
#define TWX_OBJECT_PROBE_RESULT_CELLS 32u
#define TWX_OBJECT_PROBE_RESET_REPEAT 1u

#define TWX_OBJECT_PROBE_CLOCKS_PER_LINE 228u
#define TWX_OBJECT_PROBE_HBLANK_CLOCKS 68u
#define TWX_OBJECT_PROBE_COMB_CLOCKS 76u

#define TWX_OBJECT_PROBE_VIDEO_HBLANK 0x01u
#define TWX_OBJECT_PROBE_VIDEO_VBLANK 0x02u
#define TWX_OBJECT_PROBE_VIDEO_VSYNC 0x04u

/* Anchors use the line-relative visible form line_start + 68 + x. */
#define TWX_OBJECT_PROBE_LINE_START(line) \
    ((uint64_t)(line) * (uint64_t)TWX_OBJECT_PROBE_CLOCKS_PER_LINE)
#define TWX_OBJECT_PROBE_ANCHOR(line, x) \
    (TWX_OBJECT_PROBE_LINE_START(line) + \
     (uint64_t)TWX_OBJECT_PROBE_HBLANK_CLOCKS + (uint64_t)(x))

/* Combed line: the first early HMOVE extends HBLANK to 76 clocks, so x 0-7
 * carry the HBLANK flag while the playfield region x 0-7 is blanked. */
#define TWX_OBJECT_PROBE_COMBED_LINE 1u
#define TWX_OBJECT_PROBE_COMBED_X0_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 0u)
#define TWX_OBJECT_PROBE_COMBED_X1_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 1u)
#define TWX_OBJECT_PROBE_COMBED_X2_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 2u)
#define TWX_OBJECT_PROBE_COMBED_X3_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 3u)
#define TWX_OBJECT_PROBE_COMBED_X4_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 4u)
#define TWX_OBJECT_PROBE_COMBED_X5_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 5u)
#define TWX_OBJECT_PROBE_COMBED_X6_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 6u)
#define TWX_OBJECT_PROBE_COMBED_X7_CLOCK TWX_OBJECT_PROBE_ANCHOR(1u, 7u)

/* First pixel: NUSIZ=000, GRP0=$FF, blank-armed RESP0 gives x=3; x=2 is the
 * background and x=3 is COLUP0 (raw $1E >> 1 = $0F). */
#define TWX_OBJECT_PROBE_FIRST_PIXEL_LINE 4u
#define TWX_OBJECT_PROBE_BACKGROUND_X2_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(4u, 2u)
#define TWX_OBJECT_PROBE_FIRST_PIXEL_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(4u, 3u)

/* Copy boundary: NUSIZ=001 gives two close copies at x 3-10 and 19-26; x=18
 * is background and x=19 is the second copy's first COLUP0 pixel. */
#define TWX_OBJECT_PROBE_COPY_LINE 20u
#define TWX_OBJECT_PROBE_COPY_GAP_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(20u, 18u)
#define TWX_OBJECT_PROBE_COPY_BOUNDARY_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(20u, 19u)

/* Legal mid-line write: GRP0 changes from $00 to $FF at H=75 (x=7). x=6 keeps
 * the old dark latch; x=7 and x=8 use the new $FF latch (COLUP0 $0F). */
#define TWX_OBJECT_PROBE_MIDLINE_LINE 64u
#define TWX_OBJECT_PROBE_MIDLINE_BEFORE_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(64u, 6u)
#define TWX_OBJECT_PROBE_MIDLINE_WRITE_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(64u, 7u)
#define TWX_OBJECT_PROBE_MIDLINE_AFTER_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(64u, 8u)

/* Priority anchors: normal P0/M0 over P1/M1 over PF; PFP puts PF over P0;
 * score mode colors the left half from COLUP0 and the right half from
 * COLUP1. COLUP0 raw $1E -> $0F, COLUP1 raw $2E -> $17, COLUPF raw $3E ->
 * $1F. The score-half center x=80 is the first right-half cell. */
#define TWX_OBJECT_PROBE_NORMAL_LINE 85u
#define TWX_OBJECT_PROBE_NORMAL_OVERLAP_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(85u, 3u)
#define TWX_OBJECT_PROBE_PFP_LINE 86u
#define TWX_OBJECT_PROBE_PFP_OVERLAP_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(86u, 3u)
#define TWX_OBJECT_PROBE_SCORE_LINE 88u
#define TWX_OBJECT_PROBE_SCORE_LEFT_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(88u, 0u)
#define TWX_OBJECT_PROBE_SCORE_CENTER_CLOCK \
    TWX_OBJECT_PROBE_ANCHOR(88u, 80u)

typedef struct twx_object_probe_cell {
    uint8_t offset;
    uint8_t value;
} twx_object_probe_cell;

typedef struct twx_object_probe_av_anchor {
    uint64_t guest_clock;
    uint8_t color_code;
    uint8_t video_flags;
} twx_object_probe_av_anchor;

#if defined(__GNUC__)
#define TWX_OBJECT_PROBE_MAYBE_UNUSED __attribute__((unused))
#else
#define TWX_OBJECT_PROBE_MAYBE_UNUSED
#endif

/* Literal RIOT RAM result block $80-$9F (offsets 0x00-0x1F).
 *
 * Every cell is the value the guest stored after a zero-page `LDA $30-$37`
 * of a collision register. Under the last-driven-bus read model the return is
 * (driven & mask) | (latch & ~mask), and the latch at that read is the LDA
 * operand `$30-$37`. So the high driven bits below are the old collision
 * value and the low six bits are the read-address residue (operand & 0x3F).
 * CXBLPF drives D7 only (mask 0x80), so its bit 6 is the latch bit and is 0
 * for the `$36` operand; the cell is $36 (clear) or $B6 (set). This residue
 * is a deterministic model value, not a measured open-bus reading. */
static const twx_object_probe_cell
    twx_object_probe_cells[] TWX_OBJECT_PROBE_MAYBE_UNUSED = {
    /* NUSIZ sweep: missile M0 at x=18 width 2 vs player copies.
     * Mode 000/010/100/110 have no copy at x=18-19 -> no P0-M0 latch;
     * 001/011 have the +16 copy at x=19; 101 (double width) spans x=3-18;
     * 111 (quad width) spans x=3-34. Read via `LDA $30` (CXM0P). */
    {0x00u, 0x30u}, /* NUSIZ=000 one copy; CXM0P D6 clear, residue $30 */
    {0x01u, 0x70u}, /* NUSIZ=001 two close at +16; CXM0P D6 set, residue $30 */
    {0x02u, 0x30u}, /* NUSIZ=010 two medium at +32; CXM0P D6 clear */
    {0x03u, 0x70u}, /* NUSIZ=011 three close at +16/+32; CXM0P D6 set */
    {0x04u, 0x30u}, /* NUSIZ=100 two wide at +64; CXM0P D6 clear */
    {0x05u, 0x70u}, /* NUSIZ=101 double width spans to x=18; D6 set */
    {0x06u, 0x30u}, /* NUSIZ=110 three medium at +32/+64; D6 clear */
    {0x07u, 0x70u}, /* NUSIZ=111 quad width spans to x=34; D6 set */
    /* REFP D3: GRP0=$80 lights x=3 when clear (P0-P1 latch set) and x=10
     * when set (no overlap with the P1 x=3 pixel). Read via `LDA $37`. */
    {0x08u, 0xb7u}, /* REFP0 clear: CXPPMM D7 P0-P1 set, residue $37 */
    {0x09u, 0x37u}, /* REFP0 D3 set: CXPPMM D7 clear, residue $37 */
    /* VDEL cross-loads, observed through the ball at x=0 width 8 (the guest
     * never writes RESBL before these lines, so the ball stays at its reset
     * position). A GRP0 write unconditionally copies P1 new to P1 old.
     * Read via `LDA $33` (CXP1FB). */
    {0x0au, 0x73u}, /* op_v0 GRP0 cross-loads stale P1 new $80; D6 set */
    {0x0bu, 0x73u}, /* op_v4 GRP0 cross-loads P1 new $FF; D6 set */
    /* A GRP1 write unconditionally copies P0 new to P0 old. `LDA $32`. */
    {0x0cu, 0x32u}, /* before GRP1 trigger: P0 old clear, CX P0FB D6 clear */
    {0x0du, 0x72u}, /* after GRP1 trigger: P0 old $FF, CX P0FB D6 set */
    /* A GRP1 write unconditionally copies the ball new enable to the old. */
    {0x0eu, 0x32u}, /* before GRP1 trigger: ball old hidden, P0FB D6 clear */
    {0x0fu, 0x72u}, /* after GRP1 trigger: ball old enabled, P0FB D6 set */
    /* Missile widths 1/2/4/8 vs playfield cell 5 (x=20-23), M0 at x=18:
     * widths 1 and 2 stop before x=20; widths 4 and 8 reach it.
     * Read via `LDA $34` (CXM0FB). */
    {0x10u, 0x34u}, /* NUSIZ0 D5:D4=00 width 1; CXM0FB D7 clear */
    {0x11u, 0x34u}, /* NUSIZ0 D5:D4=01 width 2; CXM0FB D7 clear */
    {0x12u, 0xb4u}, /* NUSIZ0 D5:D4=10 width 4; CXM0FB D7 set */
    {0x13u, 0xb4u}, /* NUSIZ0 D5:D4=11 width 8; CXM0FB D7 set */
    /* Ball widths 1/2/4/8 vs playfield cell 1 (x=4-7), ball at x=2:
     * widths 1 and 2 stop before x=4; widths 4 and 8 reach it.
     * Read via `LDA $36` (CXBLPF, D7 only, so bit 6 is the 0 latch bit). */
    {0x14u, 0x36u}, /* CTRLPF D5:D4=00 width 1; CXBLPF D7 clear */
    {0x15u, 0x36u}, /* CTRLPF D5:D4=01 width 2; CXBLPF D7 clear */
    {0x16u, 0xb6u}, /* CTRLPF D5:D4=10 width 4; CXBLPF D7 set */
    {0x17u, 0xb6u}, /* CTRLPF D5:D4=11 width 8; CXBLPF D7 set */
    /* Legal mid-line GRP0 write at H=75 (x=7): the turn-on line lights
     * x=7-10 into playfield cell 2, and the turn-off line keeps x=3-6 lit
     * into playfield cell 1; both latch P0-PF (CXP0FB D7). `LDA $32`. */
    {0x18u, 0xb2u}, /* turn-on write; CXP0FB D7 set */
    {0x19u, 0xb2u}, /* turn-off write; CXP0FB D7 set */
    /* HMCLR then early HMOVE: the zeroed HMM0 leaves M0 at x=18, so the
     * NUSIZ=001 second copy at x=19-26 does not reach it (CXM0P D6 clear).
     * Without HMCLR the HMM0=$80 would move M0 to x=26 and latch.
     * Read via `LDA $30`. */
    {0x1au, 0x30u}, /* HMCLR zeroed motion; CXM0P D6 clear */
    /* Collision pairs: P0/P1 at x=3 both $FF (CXPPMM D7); M0/M1 both at x=2
     * width 1 (CXPPMM D6); RESMP0 D1 hides M0 so M0-M1 clears. `LDA $37`. */
    {0x1bu, 0xb7u}, /* CXPPMM D7 P0-P1 set */
    {0x1cu, 0x77u}, /* CXPPMM D6 M0-M1 set */
    {0x1du, 0x37u}, /* RESMP0-hidden M0: CXPPMM D6 clear */
    /* CXCLR clears the persisted latch; a dark follow-up line latches
     * nothing, and a final CXCLR leaves CXM0P clear. `LDA $37` / `$30`. */
    {0x1eu, 0x37u}, /* after CXCLR and a dark line; CXPPMM clear */
    {0x1fu, 0x30u}, /* final CXCLR; CXM0P clear */
    {0x20u, 0xa5u}  /* $A0 completion marker */
};

/* Literal raw A/V anchors. color_code is the raw seven-bit model code and
 * video_flags the public HBLANK/VBLANK/VSYNC bits at that guest clock. */
static const twx_object_probe_av_anchor
    twx_object_probe_av_anchors[] TWX_OBJECT_PROBE_MAYBE_UNUSED = {
    /* Combed line x 0-7: the early HMOVE sets the 76-clock comb, so the
     * HBLANK flag is set and the blank color is COLUBK $00 >> 1. */
    {TWX_OBJECT_PROBE_COMBED_X0_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    {TWX_OBJECT_PROBE_COMBED_X1_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    {TWX_OBJECT_PROBE_COMBED_X2_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    {TWX_OBJECT_PROBE_COMBED_X3_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    {TWX_OBJECT_PROBE_COMBED_X4_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    {TWX_OBJECT_PROBE_COMBED_X5_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    {TWX_OBJECT_PROBE_COMBED_X6_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    {TWX_OBJECT_PROBE_COMBED_X7_CLOCK, 0x00u, TWX_OBJECT_PROBE_VIDEO_HBLANK},
    /* First pixel: x=2 background, x=3 COLUP0. */
    {TWX_OBJECT_PROBE_BACKGROUND_X2_CLOCK, 0x00u, 0u},
    {TWX_OBJECT_PROBE_FIRST_PIXEL_CLOCK, 0x0fu, 0u},
    /* Copy boundary: x=18 background, x=19 second copy COLUP0. */
    {TWX_OBJECT_PROBE_COPY_GAP_CLOCK, 0x00u, 0u},
    {TWX_OBJECT_PROBE_COPY_BOUNDARY_CLOCK, 0x0fu, 0u},
    /* Mid-line write: before is background, the write clock and the clock
     * after are COLUP0. */
    {TWX_OBJECT_PROBE_MIDLINE_BEFORE_CLOCK, 0x00u, 0u},
    {TWX_OBJECT_PROBE_MIDLINE_WRITE_CLOCK, 0x0fu, 0u},
    {TWX_OBJECT_PROBE_MIDLINE_AFTER_CLOCK, 0x0fu, 0u},
    /* Priority: normal P0 over P1, PFP PF over P0, score left COLUP0 and
     * score right-half center COLUP1. */
    {TWX_OBJECT_PROBE_NORMAL_OVERLAP_CLOCK, 0x0fu, 0u},
    {TWX_OBJECT_PROBE_PFP_OVERLAP_CLOCK, 0x1fu, 0u},
    {TWX_OBJECT_PROBE_SCORE_LEFT_CLOCK, 0x0fu, 0u},
    {TWX_OBJECT_PROBE_SCORE_CENTER_CLOCK, 0x17u, 0u}
};

_Static_assert(sizeof(twx_object_probe_cells) /
                       sizeof(twx_object_probe_cells[0]) ==
                   TWX_OBJECT_PROBE_RESULT_CELLS + 1u,
               "the result table must hold 32 cells plus the marker row");
_Static_assert(TWX_OBJECT_PROBE_MARKER_OFFSET < 128u,
               "the marker must be a RIOT RAM offset");
_Static_assert(TWX_OBJECT_PROBE_MARKER_OFFSET == TWX_OBJECT_PROBE_RESULT_CELLS,
               "the marker follows the 32-cell result block");
_Static_assert(sizeof(twx_object_probe_av_anchors) /
                       sizeof(twx_object_probe_av_anchors[0]) >= 8u,
               "the A/V anchor table must not be empty");

#endif
