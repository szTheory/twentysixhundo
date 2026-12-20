#ifndef TWX_TIA_OBJECT_ANCHORS_H
#define TWX_TIA_OBJECT_ANCHORS_H

#include <stddef.h>
#include <stdint.h>

/* Hand-derived frozen anchors for the independent TIA object model.
 *
 * Provenance and ranking
 * ----------------------
 * Every expectation below is a literal derived from documented rules or from
 * a published console measurement. The ranked sources are, strongest first:
 *
 *   1. Console-measured self-test (ajoneil/missingno-vcs-tests, MIT). The
 *      measured suite is PAL; horizontal geometry transfers to NTSC, so the
 *      NTSC evidence here is differential, not a second measurement.
 *   2. Schematic-derived mechanism (Andrew Towers, TIA Hardware Notes v1.0).
 *   3. Documented intent (Steve Wright, Stella Programmer's Guide, Atari 1979;
 *      dbhq-uk 2600 TIA facts; 2k6 specifications).
 *   4. Emulator implementation (Stella source, observed read-only).
 *
 * These cells were not produced by running this project's emulator or the
 * reference model. A later disagreement is resolved from the derivation and
 * the cited source, never by copying machine output into this table.
 *
 * Public sources:
 *   Stella Programmer's Guide (Atari, 1979):
 *     https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf
 *   TIA Hardware Notes v1.0 (Andrew Towers, 2003):
 *     https://www.atarihq.com/danb/files/TIA_HW_Notes.txt
 *   dbhq-uk 2600 TIA facts:
 *     https://www.dbhq-uk.com/2600/2600.html
 *   ajoneil/missingno-vcs-tests (MIT, console-measured, 2026):
 *     https://github.com/ajoneil/missingno-vcs-tests
 *
 * "Not derived" values (reset state, comb clocks, late-HMOVE staircase,
 * visible-line distortion, console revision) live only in
 * twx_tia_model_policy[], never in an anchor row. */

#define TWX_TIA_OBJECT_ANCHOR_COUNT \
    (sizeof(twx_tia_object_anchors) / sizeof(twx_tia_object_anchors[0]))
#define TWX_TIA_MODEL_POLICY_COUNT \
    (sizeof(twx_tia_model_policy) / sizeof(twx_tia_model_policy[0]))

/* Local copies of the frozen NTSC shape so this table stays readable without
 * the model header. */
#define TWX_TIA_ANCHOR_CLOCKS_PER_LINE 228u
#define TWX_TIA_ANCHOR_HBLANK_CLOCKS 68u
#define TWX_TIA_ANCHOR_COMB_CLOCKS 76u
#define TWX_TIA_ANCHOR_VISIBLE_CLOCKS 160u

enum {
    TWX_TIA_FAMILY_NUSIZ = 0,
    TWX_TIA_FAMILY_MISSILE_WIDTH = 1,
    TWX_TIA_FAMILY_BALL_WIDTH = 2,
    TWX_TIA_FAMILY_REFP = 3,
    TWX_TIA_FAMILY_VDEL = 4,
    TWX_TIA_FAMILY_COLLISION = 5,
    TWX_TIA_FAMILY_COUNTER = 6,
    TWX_TIA_FAMILY_RESET = 7,
    TWX_TIA_FAMILY_HMOVE = 8,
    TWX_TIA_FAMILY_PRIORITY = 9,
    TWX_TIA_FAMILY_PLAYFIELD = 10,
    TWX_TIA_FAMILY_MISSILE_COPY = 11,
    TWX_TIA_FAMILY_RESMP = 12,
    TWX_TIA_FAMILY_COUNT = 13
};

typedef struct twx_tia_object_anchor {
    const char *name;
    uint8_t family;
    uint8_t source_rank; /* 1 measured, 2 schematic, 3 documented, 4 emulator */
    const char *source;
    const char *derivation;
    uint8_t color;      /* raw color code of the lit object */
    uint8_t background; /* raw color code where nothing is lit */
    uint8_t hblank;     /* 68 normally, 76 on a combed line */
    uint8_t first_x;    /* first lit x of the first run */
    uint8_t run_width;  /* lit clocks per run */
    uint8_t copies;     /* number of runs; zero means nothing is lit */
    uint8_t spacing;    /* x distance between run starts */
    uint8_t tier;       /* winning class: 1 pf/ball, 2 p1/m1, 3 p0/m0 */
    uint16_t collisions; /* expected latch mask at the end of the measured line */
    uint8_t change_clock; /* 0xFF = no mid-line geometry change */
    uint8_t second_first_x;
    uint8_t second_run_width;
    uint8_t second_copies;
    uint8_t second_spacing;
    uint8_t counter_clock; /* 0xFF = no counter assertion */
    uint8_t expected_count;
    uint8_t expected_quarter;
} twx_tia_object_anchor;

static const twx_tia_object_anchor twx_tia_object_anchors[] = {
    {
        .name = "reset player 1x W=69 exception",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 1,
        .source = "ajoneil/missingno-vcs-tests (MIT), PAL console measurement",
        .derivation =
            "RESP0 at normal-line W=69 with NUSIZ=000 starts its first pixel "
            "at x=7; the arm rule predicts x=6, so this measured value is "
            "frozen as an exception, not a general formula.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 7,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz one copy",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=000 selects one copy; GRP=FF lights all eight clocks from "
            "the reset x=0 position.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz two close copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=001 selects two copies 16 clocks apart; GRP=FF lights each "
            "eight-clock copy.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 2,
        .spacing = 16,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz two medium copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=010 selects two copies 32 clocks apart; GRP=FF lights each "
            "eight-clock copy.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 2,
        .spacing = 32,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz three close copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=011 selects three copies 16 clocks apart; GRP=FF lights "
            "each eight-clock copy.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 3,
        .spacing = 16,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz two wide copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=100 selects two copies 64 clocks apart; GRP=FF lights each "
            "eight-clock copy.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 2,
        .spacing = 64,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz double width",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=101 selects one double-width copy; each GRP bit spans two "
            "clocks, so GRP=FF lights sixteen clocks.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 16,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz three medium copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=110 selects three copies 32 clocks apart; GRP=FF lights "
            "each eight-clock copy.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 3,
        .spacing = 32,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz quad width",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=111 selects one quad-width copy; each GRP bit spans four "
            "clocks, so GRP=FF lights thirty-two clocks.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 32,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile width 1",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ missile width",
        .derivation =
            "NUSIZ0 D5:D4=00 selects a one-clock missile; ENAM0 D1 enables it "
            "at the reset x=0 position.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile width 2",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ missile width",
        .derivation =
            "NUSIZ0 D5:D4=01 selects a two-clock missile; ENAM0 D1 enables it "
            "at the reset x=0 position.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 2,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile width 4",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ missile width",
        .derivation =
            "NUSIZ0 D5:D4=10 selects a four-clock missile; ENAM0 D1 enables "
            "it at the reset x=0 position.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 4,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile width 8",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ missile width",
        .derivation =
            "NUSIZ0 D5:D4=11 selects an eight-clock missile; ENAM0 D1 enables "
            "it at the reset x=0 position.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "ball width 1",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF ball width",
        .derivation =
            "CTRLPF D5:D4=00 selects a one-clock ball; ENABL D1 enables it at "
            "the reset x=0 position.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "ball width 2",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF ball width",
        .derivation =
            "CTRLPF D5:D4=01 selects a two-clock ball; ENABL D1 enables it at "
            "the reset x=0 position.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 2,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "ball width 4",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF ball width",
        .derivation =
            "CTRLPF D5:D4=10 selects a four-clock ball; ENABL D1 enables it at "
            "the reset x=0 position.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 4,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "ball width 8",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF ball width",
        .derivation =
            "CTRLPF D5:D4=11 selects an eight-clock ball; ENABL D1 enables it "
            "at the reset x=0 position.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "refp 00 player 0 normal",
        .family = TWX_TIA_FAMILY_REFP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide REFP",
        .derivation =
            "REFP0 D3=0, REFP1 D3=0; only P0 is enabled and GRP=80 serializes "
            "D7 first, so the lit pixel is at x=0.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "refp 01 player 1 reflected",
        .family = TWX_TIA_FAMILY_REFP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide REFP",
        .derivation =
            "REFP0 D3=0, REFP1 D3=1; only P1 is enabled and GRP=80 serializes "
            "D7 last, so the lit pixel is at x=7.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 7,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "refp 10 player 0 reflected",
        .family = TWX_TIA_FAMILY_REFP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide REFP",
        .derivation =
            "REFP0 D3=1, REFP1 D3=0; only P0 is enabled and GRP=80 serializes "
            "D7 last, so the lit pixel is at x=7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 7,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "refp 11 player 1 reflected",
        .family = TWX_TIA_FAMILY_REFP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide REFP",
        .derivation =
            "REFP0 D3=1, REFP1 D3=1; only P1 is enabled and GRP=80 serializes "
            "D7 last, so the lit pixel is at x=7.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 7,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 000 player 0 clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP0=0 displays each GRP0 write immediately, so GRP0=FF then "
            "GRP0=00 leaves P0 dark.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 001 ball delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELBL=1 delays ENABL; the GRP1 ball cross-load copies the "
            "enabled new latch to the display, so the ball stays lit after "
            "ENABL=00.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 010 player 1 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP1=1 delays GRP1; a GRP0 write copies the enabled new latch "
            "to the display, so P1 stays lit after GRP1=00.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 011 ball delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELBL=1 delays ENABL; the GRP1 ball cross-load keeps the ball "
            "enabled after the later ENABL=00 write.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 100 player 0 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP0=1 delays GRP0; a GRP1 write copies the enabled new latch "
            "to the display, so P0 stays lit after GRP0=00.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 101 player 1 clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP1=0 displays each GRP1 write immediately, so GRP1=FF then "
            "GRP1=00 leaves P1 dark.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 2,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 110 player 1 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP1=1 delays GRP1; the GRP0 cross-load keeps P1 lit after the "
            "later GRP1=00 write.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel 111 player 0 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP0=1 delays GRP0; the GRP1 cross-load keeps P0 lit after the "
            "later GRP0=00 write.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "counter visible 40x4",
        .family = TWX_TIA_FAMILY_COUNTER,
        .source_rank = 3,
        .source = "TIA Hardware Notes 40-count counter",
        .derivation =
            "Visible clocks advance one quarter each; clock 72 is the first "
            "clock of count 1, quarter 0 (68 -> 0/0, 72 -> 1/0).",
        .color = 0x00,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 0,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 72,
        .expected_count = 1,
        .expected_quarter = 0
    },
    {
        .name = "counter HBLANK pause",
        .family = TWX_TIA_FAMILY_COUNTER,
        .source_rank = 3,
        .source = "TIA Hardware Notes 40-count counter",
        .derivation =
            "The counter holds through HBLANK; after clocks 0-67 it is still "
            "count 0, quarter 0 rather than quarter 3.",
        .color = 0x00,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 0,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 67,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "counter 159 wrap",
        .family = TWX_TIA_FAMILY_COUNTER,
        .source_rank = 3,
        .source = "TIA Hardware Notes 40-count counter",
        .derivation =
            "160 visible clocks are 40 counts of four quarters; clock 227 is "
            "the last quarter of count 39, and the next tick wraps to 0/0.",
        .color = 0x00,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 0,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 227,
        .expected_count = 39,
        .expected_quarter = 3
    },
    {
        .name = "counter reset replant",
        .family = TWX_TIA_FAMILY_COUNTER,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESP counter reset",
        .derivation =
            "RESP0 at W=69 replants count 0 and quarter x&3=3; the next "
            "visible tick carries to count 1, quarter 0 at clock 70.",
        .color = 0x00,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 0,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 70,
        .expected_count = 1,
        .expected_quarter = 0
    },
    {
        .name = "counter next line reset",
        .family = TWX_TIA_FAMILY_COUNTER,
        .source_rank = 3,
        .source = "TIA Hardware Notes 40-count counter",
        .derivation =
            "Count 39 quarter 3 at clock 227 wraps to count 0 quarter 0; "
            "HBLANK pauses, so the next line's clock 68 is 0/0.",
        .color = 0x00,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 0,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 68,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset player 1x W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESP latency",
        .derivation =
            "Visible RESP0 at W=100 with NUSIZ=000 starts its first pixel at "
            "W+5 = 100+5-68 = 37.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 37,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset player 2x W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESP latency",
        .derivation =
            "Visible RESP0 at W=100 with NUSIZ=101 (double width) starts at "
            "W+6 = 100+6-68 = 38 and spans sixteen clocks.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 38,
        .run_width = 16,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset missile W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESM latency",
        .derivation =
            "Visible RESM0 at W=100 starts its first pixel at "
            "W+4 = 100+4-68 = 36.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 36,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset ball W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESBL latency",
        .derivation =
            "Visible RESBL at W=100 starts its first pixel at "
            "W+4 = 100+4-68 = 36.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 36,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset player blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 3,
        .source = "Stella Programmer's Guide blank-armed RESP",
        .derivation =
            "RESP0 during HBLANK starts at blank_end+3-68=3 on a normal line.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 3,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset missile blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 3,
        .source = "Stella Programmer's Guide blank-armed RESM",
        .derivation =
            "RESM0 during HBLANK starts at blank_end+2-68=2 on a normal line.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset player combed blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 2,
        .source = "TIA Hardware Notes HMOVE comb",
        .derivation =
            "An early HMOVE makes blank_end 76; a later HBLANK RESP0 starts at "
            "76+3-68=11.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 11,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "reset missile combed blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .source_rank = 2,
        .source = "TIA Hardware Notes HMOVE comb",
        .derivation =
            "An early HMOVE makes blank_end 76; a later HBLANK RESM0 starts at "
            "76+2-68=10.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 10,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove early net zero",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes HMOVE pulses and comb",
        .derivation =
            "RESP0 arms x=3; early HMOVE HMxx=0 leaves x=3; the comb blanks "
            "x 0-7, so GRP=FF is visible for x=8..10.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 8,
        .run_width = 3,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove early net one left",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes HMOVE pulses and comb",
        .derivation =
            "Early HMOVE HMxx=1 has net dx=-1, moving x=3 to x=2; the comb "
            "blanks x 0-7, so GRP=FF is visible for x=8..9.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 8,
        .run_width = 2,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove late k=74",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes late HMOVE",
        .derivation =
            "Late HMOVE at k=74 has no comb and dx=-(HMxx+8)=-8; the player "
            "counter wraps x=3 to x=155, leaving five visible clocks.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 3,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 74,
        .second_first_x = 155,
        .second_run_width = 5,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove k=75 next line",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes late HMOVE",
        .derivation =
            "HMOVE at k=75 acts as next-line early HMOVE: HMxx=0 keeps x=3 "
            "and the comb blanks x 0-7, leaving x=8..10 visible.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 8,
        .run_width = 3,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove k=76 next line",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes late HMOVE",
        .derivation =
            "HMOVE at k=76 acts as next-line early HMOVE: HMxx=0 keeps x=3 "
            "and the comb blanks x 0-7, leaving x=8..10 visible.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 8,
        .run_width = 3,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove HMCLR preserves motion",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes HMCLR and more-motion latches",
        .derivation =
            "HMOVE at k=75 defers HMxx=1; HMCLR zeroes the registers but not "
            "the more-motion latch, so the next line moves x=3 to x=2 and "
            "the comb leaves x=8..9 visible.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 8,
        .run_width = 2,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "priority normal p0 over p1",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide priority order",
        .derivation =
            "Normal priority ranks P0 over P1; both players overlap x=0..7, "
            "so P0's color and tier win and P0-P1 latches.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 1,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "priority pfp pf over p0",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF priority",
        .derivation =
            "PFP priority (CTRLPF D2) ranks playfield over players; PF x=0..15 "
            "wins over P0 x=0..7 and P0-PF latches.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 16,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 16,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "priority score left p0 over pf",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF score mode",
        .derivation =
            "Score mode ranks P0 over PF in the left half; P0 x=0..7 wins "
            "over PF x=0..3 and P0-PF latches.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 16,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "priority score right p1 over pf",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF score mode",
        .derivation =
            "Score mode ranks P1 over PF in the right half; P1 x=84..91 wins "
            "over PF x=84..87 and P1-PF latches.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 84,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 256,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p0 p1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P0 and P1 overlap at x=0..7; the pair latches in CXPPMM D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 1,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p0 m0",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P0 and M0 overlap at x=0..7; the pair latches in CXM0P D6.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 2,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p0 m1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P0 and M1 overlap at x=0..7; the pair latches in CXM1P D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 4,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p0 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P0 and BL overlap at x=0..7; the pair latches in CXP0FB D6.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 8,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p0 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P0 and PF overlap at x=0..7; the pair latches in CXP0FB D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 16,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p1 m0",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P1 and M0 overlap at x=0..7; the pair latches in CXM0P D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 32,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p1 m1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P1 and M1 overlap at x=0..7; the pair latches in CXM1P D6.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 64,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p1 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P1 and BL overlap at x=0..7; the pair latches in CXP1FB D6.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 128,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision p1 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "P1 and PF overlap at x=0..7; the pair latches in CXP1FB D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 256,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision m0 m1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "M0 and M1 overlap at x=0..7; the pair latches in CXPPMM D6.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 512,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision m0 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "M0 and BL overlap at x=0..7; the pair latches in CXM0FB D6.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 1024,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision m0 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "M0 and PF overlap at x=0..7; the pair latches in CXM0FB D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 2048,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision m1 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "M1 and BL overlap at x=0..7; the pair latches in CXM1FB D6.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 4096,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision m1 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "M1 and PF overlap at x=0..7; the pair latches in CXM1FB D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 8192,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "collision bl pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .source_rank = 3,
        .source = "Stella Programmer's Guide collision register map",
        .derivation =
            "BL and PF overlap at x=0..7; the pair latches in CXBLPF D7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 16384,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "playfield pf1 d7 first cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .source_rank = 3,
        .source = "Stella Programmer's Guide playfield bit order",
        .derivation =
            "PF1 is serialized D7 first, so PF1=80 lights cell 4: x=16..19 "
            "on the left half and, without reflection, x=96..99 on the right.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 16,
        .run_width = 4,
        .copies = 2,
        .spacing = 80,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "playfield pf1 d0 last cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .source_rank = 3,
        .source = "Stella Programmer's Guide playfield bit order",
        .derivation =
            "PF1 D0 is the last serialized bit, so PF1=01 lights cell 11: "
            "x=44..47 on the left half and x=124..127 on the right.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 44,
        .run_width = 4,
        .copies = 2,
        .spacing = 80,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "playfield pf2 d0 first cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .source_rank = 3,
        .source = "Stella Programmer's Guide playfield bit order",
        .derivation =
            "PF2 D0 fills cell 12, so PF2=01 lights x=48..51 on the left "
            "half and x=128..131 on the right.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 48,
        .run_width = 4,
        .copies = 2,
        .spacing = 80,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "playfield pf2 d7 last cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .source_rank = 3,
        .source = "Stella Programmer's Guide playfield bit order",
        .derivation =
            "PF2 D7 fills cell 19, so PF2=80 lights x=76..79 on the left "
            "half and x=156..159 on the right.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 76,
        .run_width = 4,
        .copies = 2,
        .spacing = 80,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove early HMxx=8 moves right",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes HMOVE pulses and comb",
        .derivation =
            "HMxx nibbles are two's complement: 8 means move right 8. RESP0 "
            "arms x=3; early HMOVE HMxx=8 moves x to 11 and the comb blanks "
            "x 0..7, leaving x=11..18 visible.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 11,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove early HMxx=F moves right one",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes HMOVE pulses and comb",
        .derivation =
            "HMxx=F is -1: move right one. RESP0 arms x=3; early HMOVE moves "
            "x to 4 and the comb blanks x 0..7, leaving x=8..11 visible.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 76,
        .first_x = 8,
        .run_width = 4,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove late HMxx=8 cancels the late extra",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes late HMOVE",
        .derivation =
            "Late HMOVE adds a leftward 8 and HMxx=8 is -8, so the net is "
            "zero: RESP0 x=3 stays x=3 with no comb, leaving x=3..10 visible.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 3,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "hmove late HMxx=F moves left seven",
        .family = TWX_TIA_FAMILY_HMOVE,
        .source_rank = 2,
        .source = "TIA Hardware Notes late HMOVE",
        .derivation =
            "Late HMOVE adds a leftward 8 and HMxx=F is -1, so the net is a "
            "leftward 7: x=3 wraps to x=156, leaving x=156..159 visible.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 3,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 74,
        .second_first_x = 156,
        .second_run_width = 4,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz midline grp0 write",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide GRP0 serial order",
        .derivation =
            "GRP0 D7 is the first serialized pixel. GRP0=FF lights x=0..7; a "
            "GRP0=F0 write at clock 70 (x=2) keeps D7..D4, so only x=2..3 "
            "remain lit after the write.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 2,
        .second_run_width = 2,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz midline second copy",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ=000 selects one copy. A NUSIZ=001 write at clock 70 (x=2) "
            "enables the +16 copy, whose first pixel is x=16 and still ahead "
            "of the raster; the first copy continues through x=7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 0,
        .second_run_width = 8,
        .second_copies = 2,
        .second_spacing = 16,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel midline ball disable",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 3,
        .source = "Stella Programmer's Guide ENABL",
        .derivation =
            "ENABL D1 enables an eight-clock ball at x=0. VDELBL is clear, so "
            "an ENABL=00 write at clock 70 (x=2) clears the display latch and "
            "the remaining x=2..7 stay dark.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "ball width midline ctrlpf write",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF ball width",
        .derivation =
            "CTRLPF D5:D4=00 selects a one-clock ball at x=0. A CTRLPF=30 "
            "write at clock 70 (x=2) widens it to eight clocks, so x=2..7 "
            "light for the remaining clocks.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 0,
        .second_run_width = 8,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz two wide second copy wraps past x=159",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table; TIA Hardware Notes "
                  "40-count counter",
        .derivation =
            "NUSIZ=100 selects two copies 64 clocks apart. RESP0 at visible "
            "W=193 starts the player at x=130 (W+5-68); the second copy start "
            "is 130+64=194, which wraps to x=34 because the visible counter "
            "is 40 counts of four clocks. GRP=FF lights x=130..137 and "
            "x=34..41 on the following line.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 130,
        .run_width = 8,
        .copies = 2,
        .spacing = 64,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "nusiz two wide second copy straddles x=159",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table; TIA Hardware Notes "
                  "40-count counter",
        .derivation =
            "NUSIZ=100 selects two copies 64 clocks apart. RESP0 at visible "
            "W=155 starts the player at x=92; the second copy starts at "
            "x=156 and its eight-clock window wraps through the line edge, "
            "lighting x=156..159 and x=0..3 on the following line.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 92,
        .run_width = 8,
        .copies = 2,
        .spacing = 64,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "priority score left playfield only",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF score mode",
        .derivation =
            "Score mode (CTRLPF D1) colors the left playfield half from "
            "COLUP0. PF0 D4 lights cell 0 (x=0..3) with no player or missile, "
            "and PF0 is cleared at clock 148 before the right-half repeat, so "
            "only x=0..3 are visible and they use COLUP0.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 4,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "priority score right playfield only",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide CTRLPF score mode",
        .derivation =
            "Score mode (CTRLPF D1) colors the right playfield half from "
            "COLUP1. PF0 D4 is written at clock 148 after the left half has "
            "been scanned, lighting cell 20 (x=80..83); with no player or "
            "missile those visible clocks use COLUP1.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 80,
        .run_width = 4,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel flip p0 set then clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP0=0 lets GRP0=FF set the P0 new latch. The GRP1=00 write "
            "unconditionally cross-loads P0 new=FF into P0 old. GRP0=00 then "
            "sets P0 new=00 while P0 old stays FF, and VDELP0=1 selects the "
            "old latch, so x=0..1 are lit. The VDELP0=0 write at clock 70 "
            "selects new=00 for x=2..7.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel flip p1 set then clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP1=0 lets GRP1=FF set the P1 new latch. The GRP0=00 write "
            "unconditionally cross-loads P1 new=FF into P1 old. GRP1=00 then "
            "sets P1 new=00 while P1 old stays FF, and VDELP1=1 selects the "
            "old latch, so x=0..1 are lit. The VDELP1=0 write at clock 70 "
            "selects new=00 for x=2..7.",
        .color = 0x1E,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 2,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel flip ball set then clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELBL=0 lets ENABL=02 set the ball new enable. The GRP1=00 "
            "write unconditionally cross-loads ball new=02 into the ball old "
            "enable. ENABL=00 then sets ball new=00 while the old enable "
            "stays 02, and VDELBL=1 selects the old enable, so x=0..1 are "
            "lit. The VDELBL=0 write at clock 70 selects new=00 for x=2..7.",
        .color = 0x17,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 8,
        .copies = 1,
        .spacing = 0,
        .tier = 1,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "vdel clear draws new with stale old",
        .family = TWX_TIA_FAMILY_VDEL,
        .source_rank = 2,
        .source = "TIA Hardware Notes VDEL cross-load",
        .derivation =
            "VDELP0=1 lets GRP0=FF set the P0 new latch. The GRP1=00 write "
            "unconditionally cross-loads P0 new=FF into P0 old. GRP0=00 then "
            "sets P0 new=00 while P0 old stays FF. VDELP0=0 at display time "
            "selects new=00, so nothing is lit even though the old latch is "
            "stale.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile two close copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ0 D2:D0=001 selects two copies 16 clocks apart; D5:D4=00 "
            "is a one-clock missile and the blank-armed RESM0 at clock 0 "
            "puts first_x at 2, so the copies light x=2 and x=18.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 2,
        .spacing = 16,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile two medium copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ0 D2:D0=010 selects two copies 32 clocks apart; D5:D4=00 "
            "is a one-clock missile and the blank-armed RESM0 at clock 0 "
            "puts first_x at 2, so the copies light x=2 and x=34.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 2,
        .spacing = 32,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile three close copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ0 D2:D0=011 selects three copies 16 clocks apart; "
            "D5:D4=00 is a one-clock missile and the blank-armed RESM0 at "
            "clock 0 puts first_x at 2, so the copies light x=2, x=18 and "
            "x=34.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 3,
        .spacing = 16,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile two wide copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ0 D2:D0=100 selects two copies 64 clocks apart; D5:D4=00 "
            "is a one-clock missile and the blank-armed RESM0 at clock 0 "
            "puts first_x at 2, so the copies light x=2 and x=66.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 2,
        .spacing = 64,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile mode 5 one unstretched copy",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ0 D2:D0=101 is the player double-width mode; for the "
            "missile the copy decode is one copy and no scale applies, and "
            "D5:D4=00 is one clock, so only x=2 is lit.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile three medium copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ0 D2:D0=110 selects three copies 32 clocks apart; "
            "D5:D4=00 is a one-clock missile and the blank-armed RESM0 at "
            "clock 0 puts first_x at 2, so the copies light x=2, x=34 and "
            "x=66.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 3,
        .spacing = 32,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile mode 7 one unstretched copy",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "NUSIZ0 D2:D0=111 is the player quad-width mode; for the "
            "missile the copy decode is one copy and no scale applies, and "
            "D5:D4=00 is one clock, so only x=2 is lit.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "missile copies change mid-line",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .source_rank = 3,
        .source = "Stella Programmer's Guide NUSIZ table",
        .derivation =
            "The missile starts in mode 000 (one copy) and NUSIZ0=001 is "
            "written at clock 70; from that clock the decode is two copies "
            "16 clocks apart. first_x=2, so the second copy lights x=18 "
            "(clock 86) and is dark if the write is ignored.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 2,
        .run_width = 1,
        .copies = 1,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 70,
        .second_first_x = 2,
        .second_run_width = 1,
        .second_copies = 2,
        .second_spacing = 16,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "resmp hides the missile",
        .family = TWX_TIA_FAMILY_RESMP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESMP; dbhq 2600 TIA facts",
        .derivation =
            "RESMP0 D1 set hides the missile while it stays locked to "
            "player 0; ENAM0 D1 remains enabled but no missile pixel is "
            "emitted, so copies=0.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 0xFF,
        .second_first_x = 0,
        .second_run_width = 0,
        .second_copies = 0,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "resmp release 1x",
        .family = TWX_TIA_FAMILY_RESMP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESMP; dbhq 2600 TIA facts",
        .derivation =
            "RESMP0 1->0 at clock 84 releases the missile to player first "
            "pixel +4. RESP0 at clock 83 starts the player at x=20 (W+5), "
            "so the released missile's first pixel is x=24 (clock 92).",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 92,
        .second_first_x = 24,
        .second_run_width = 1,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "resmp release 2x",
        .family = TWX_TIA_FAMILY_RESMP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESMP; dbhq 2600 TIA facts",
        .derivation =
            "NUSIZ0=101 makes the player double-width; RESP0 at clock 83 "
            "uses W+6 and starts it at x=21. RESMP0 1->0 at clock 84 "
            "releases the missile to x=21+6=27 (clock 95).",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 95,
        .second_first_x = 27,
        .second_run_width = 1,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "resmp release 4x",
        .family = TWX_TIA_FAMILY_RESMP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESMP; dbhq 2600 TIA facts",
        .derivation =
            "NUSIZ0=111 makes the player quad-width; RESP0 at clock 83 "
            "uses W+6 and starts it at x=21. RESMP0 1->0 at clock 84 "
            "releases the missile to x=21+10=31 (clock 99).",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 99,
        .second_first_x = 31,
        .second_run_width = 1,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "resmp release in HBLANK",
        .family = TWX_TIA_FAMILY_RESMP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESMP; dbhq 2600 TIA facts",
        .derivation =
            "RESMP0 1->0 at line 1 clock 60 is inside HBLANK, where the "
            "player position holds. RESP0 at line 0 clock 83 started the "
            "player at x=20, so the release plants x=20+4=24 (clock 92 on "
            "line 1).",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 92,
        .second_first_x = 24,
        .second_run_width = 1,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    },
    {
        .name = "resmp release follows the player",
        .family = TWX_TIA_FAMILY_RESMP,
        .source_rank = 3,
        .source = "Stella Programmer's Guide RESMP; dbhq 2600 TIA facts",
        .derivation =
            "The release reads the player's position at the 1->0 edge, not "
            "the missile's stale position. RESP0 at clock 120 moves the "
            "player to x=57 (W+5); RESMP0 1->0 at clock 121 releases the "
            "missile to x=57+4=61 (clock 129), so the earlier x=2+4 and "
            "x=20+4 positions stay dark.",
        .color = 0x0F,
        .background = 0x00,
        .hblank = 68,
        .first_x = 0,
        .run_width = 0,
        .copies = 0,
        .spacing = 0,
        .tier = 3,
        .collisions = 0,
        .change_clock = 129,
        .second_first_x = 61,
        .second_run_width = 1,
        .second_copies = 1,
        .second_spacing = 0,
        .counter_clock = 0xFF,
        .expected_count = 0,
        .expected_quarter = 0
    }
};

typedef struct twx_tia_policy_entry {
    const char *name;
    const char *treatment;
} twx_tia_policy_entry;

/* Non-derived values are policy, not hardware. A policy value must never be
 * promoted into an anchor row. */
static const twx_tia_policy_entry twx_tia_model_policy[] = {
    {
        .name = "power-on/reset state",
        .treatment =
            "Every object starts at x=0 with a zero background code, VBLANK "
            "clear, and the counter at count 0, quarter 0."
    },
    {
        .name = "comb set/clear clocks",
        .treatment =
            "An early HMOVE sets the comb and the next line start clears it; "
            "the comb extends HBLANK from 68 to 76 clocks and blanks x 0-7."
    },
    {
        .name = "late-HMOVE staircase",
        .treatment =
            "Only the net late displacement is frozen; intermediate staircase "
            "outputs are policy."
    },
    {
        .name = "visible-line HMOVE distortion not modeled",
        .treatment =
            "Visible-line HMOVE distortion, including missile width changes "
            "at x mod 4, is measured but not modeled in v0.6."
    },
    {
        .name = "one selected NTSC profile",
        .treatment =
            "Console-revision quirks are out of scope; one selected NTSC "
            "profile is frozen."
    },
    {
        .name = "RESP first pixel",
        .treatment =
            "RESP/RESM/RESBL first lit pixel, blank-armed offsets and the "
            "measured W=69 exception are frozen expectations."
    },
    {
        .name = "cycle-23 timing",
        .treatment =
            "Cycle-23 timing is labeled policy where the cited sources "
            "disagree."
    },
    {
        .name = "late-HMOVE artifacts",
        .treatment =
            "Late-HMOVE artifacts are labeled policy, not hardware."
    }
};

_Static_assert(228u == TWX_TIA_ANCHOR_CLOCKS_PER_LINE,
               "NTSC Color lines are 228 color clocks");
_Static_assert(68u == TWX_TIA_ANCHOR_HBLANK_CLOCKS,
               "normal HBLANK is 68 color clocks");
_Static_assert(76u == TWX_TIA_ANCHOR_COMB_CLOCKS,
               "the HMOVE comb extends HBLANK to 76 color clocks");
_Static_assert(160u == TWX_TIA_ANCHOR_VISIBLE_CLOCKS,
               "the visible line is 160 color clocks");
_Static_assert(TWX_TIA_MODEL_POLICY_COUNT >= 8u,
               "the policy table freezes at least eight labels");

#endif /* TWX_TIA_OBJECT_ANCHORS_H */
