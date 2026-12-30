#include "presentation.h"
#include "palette_pal_expectations.h"
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define REQUIRE(x, message) \
    do { \
        if (!(x)) { \
            fprintf(stderr, "PAL_PRESENTATION_MISMATCH: %s\n", message); \
            return 1; \
        } \
    } while (0)

/* The published plane is sized for the PAL crop; TWX_HOST_WIDTH is the shared
 * picture width for both regions. */
#define PAL_PLANE_PIXELS (TWX_HOST_WIDTH * TWX_PRESENTATION_MAX_HEIGHT)
#define PAL_CHUNK 4096u
#define CLOCKS_PER_LINE 228u
#define HBLANK_CLOCKS 68u

/* The PAL source schedule: 312 lines of 228 clocks with the qualified VSYNC
 * fall at h12 of line 4, exactly the NTSC synthetic signal's shape. The crop
 * origin is fall-relative: TWX_PAL_CROP_TOP (45) counts from the fall, so
 * window row 0 is source line PAL_ANCHOR_LINE + TWX_PAL_CROP_TOP = 49. */
#define PAL_SOURCE_LINES 312u
#define PAL_ANCHOR_LINE 4u
#define PAL_WINDOW_FIRST (PAL_ANCHOR_LINE + TWX_PAL_CROP_TOP)
/* The first drawn line of the PAL picture in this synthetic schedule. The real
 * diagnostic's 3 VSYNC + 45 VBLANK lines put it at 48; this schedule's
 * qualified fall is one line later (line 4, not 3), so it is 4 + 45 = 49. This
 * is stated independently of TWX_PAL_CROP_TOP so a wrong origin makes the lane
 * fail: window row 0 must be this line, whatever crop_top is. */
#define PAL_FIRST_VISIBLE_LINE (PAL_ANCHOR_LINE + 45u)

/* The 262-line NTSC-authored schedule: 3 sync lines, 38 VBLANK lines, 192
 * visible lines and 29 overscan lines (the two lines before sync are the
 * previous frame's overscan tail). The qualified fall is still h12 of line 4,
 * so the window's first row is source line PAL_WINDOW_FIRST = 49. */
#define N262_LINES 262u
#define N262_SYNC_LINES 3u
#define N262_VBLANK_LINES 38u
#define N262_VISIBLE_LINES 192u
#define N262_OVERSCAN_LINES 29u
#define N262_ANCHOR_LINE 4u
#define N262_VISIBLE_FIRST (N262_ANCHOR_LINE + N262_VBLANK_LINES + 1u)
/* Window rows that land on the 262-line picture: the visible band is
 * [N262_VISIBLE_FIRST, N262_VISIBLE_FIRST + N262_VISIBLE_LINES) and the window
 * starts at PAL_WINDOW_FIRST inside it, so the picture occupies the first
 * N262_VISIBLE_FIRST + N262_VISIBLE_LINES - PAL_WINDOW_FIRST rows (186). */
#define PAL_262_PICTURE_ROWS (N262_VISIBLE_FIRST + N262_VISIBLE_LINES - PAL_WINDOW_FIRST)

typedef twx_av_sample (*signal_fn)(unsigned clock, unsigned base);

/* Synthetic PAL wire signal, not a second raster implementation. Only the 228
 * visible lines carry the frame-relative source line modulo 128 as the colour
 * code; every other line carries the VBLANK flag and code 0, exactly like the
 * 262-line lane. That gates the window on the picture: a crop origin that does
 * not start at PAL_FIRST_VISIBLE_LINE lands on a VBLANK line and fails. */
static twx_av_sample signal_312(unsigned clock, unsigned base)
{
    unsigned h = clock % CLOCKS_PER_LINE, line = clock / CLOCKS_PER_LINE;
    unsigned phase = line % PAL_SOURCE_LINES;
    bool sync = (phase >= 2u && phase <= 3u) || (phase == 4u && h < 12u);
    bool visible = phase >= PAL_FIRST_VISIBLE_LINE &&
                   phase < PAL_FIRST_VISIBLE_LINE + TWX_PRESENTATION_MAX_HEIGHT;
    twx_av_sample s = {
        0,
        (uint8_t)((h < HBLANK_CLOCKS ? TWX_VIDEO_HBLANK : 0u) |
                  (sync ? TWX_VIDEO_VSYNC : 0u)),
        0, 0
    };
    (void)base;
    if (h >= HBLANK_CLOCKS) {
        if (visible) s.color_code = (uint8_t)(phase % 128u);
        else s.video_flags |= TWX_VIDEO_VBLANK;
    }
    return s;
}

/* The 262-line NTSC-shaped signal. Lines outside the 192 visible lines carry
 * the VBLANK flag and code 0, so a row the kernel never drew is black in RGB
 * and 0 in the native-code plane, matching the blank fill exactly. */
static twx_av_sample signal_262(unsigned clock, unsigned base)
{
    unsigned h = clock % CLOCKS_PER_LINE, line = clock / CLOCKS_PER_LINE;
    unsigned phase = (line - base) % N262_LINES;
    bool sync = (phase >= 2u && phase <= 3u) || (phase == 4u && h < 12u);
    bool visible = phase >= N262_VISIBLE_FIRST &&
                   phase < N262_VISIBLE_FIRST + N262_VISIBLE_LINES;
    twx_av_sample s = {
        0,
        (uint8_t)((h < HBLANK_CLOCKS ? TWX_VIDEO_HBLANK : 0u) |
                  (sync ? TWX_VIDEO_VSYNC : 0u)),
        0, 0
    };
    if (h >= HBLANK_CLOCKS) {
        if (visible) s.color_code = (uint8_t)(phase % 128u);
        else s.video_flags |= TWX_VIDEO_VBLANK;
    }
    return s;
}

/* The 160x228 PAL colour card: window row 0 begins on source line
 * PAL_FIRST_VISIBLE_LINE = 49. */
static twx_av_sample card_312(unsigned clock, unsigned base)
{
    unsigned h = clock % CLOCKS_PER_LINE, line = clock / CLOCKS_PER_LINE;
    unsigned phase = line % PAL_SOURCE_LINES;
    bool sync = (phase >= 2u && phase <= 3u) || (phase == 4u && h < 12u);
    twx_av_sample s = {
        0,
        (uint8_t)((h < HBLANK_CLOCKS ? TWX_VIDEO_HBLANK : 0u) |
                  (sync ? TWX_VIDEO_VSYNC : 0u)),
        0, 0
    };
    (void)base;
    if (h >= HBLANK_CLOCKS && phase >= PAL_FIRST_VISIBLE_LINE &&
        phase < PAL_FIRST_VISIBLE_LINE + TWX_PRESENTATION_MAX_HEIGHT)
        s.color_code = twx_palette_pal_card_code(h - HBLANK_CLOCKS, phase - PAL_FIRST_VISIBLE_LINE);
    return s;
}

static bool feed(twx_presentation *p, unsigned begin, unsigned end, unsigned base,
                 signal_fn signal, unsigned chunk)
{
    twx_av_sample samples[PAL_CHUNK];
    while (begin < end) {
        size_t n = end - begin;
        if (n > chunk) n = chunk;
        for (size_t i = 0; i < n; ++i)
            samples[i] = signal(begin + (unsigned)i, base);
        if (!twx_presentation_consume(p, samples, n)) return false;
        begin += (unsigned)n;
    }
    return true;
}

/* Feeds samples without VSYNC until the presentation has counted `limit`
 * clocks, then one more, which must be refused. `clock` is the next wire clock,
 * so that HBLANK stays in phase with the line position. */
static bool accepts_exactly(twx_presentation *p, unsigned clock, uint64_t limit)
{
    for (;;) {
        const bool last = p->clocks_since_sync >= limit;
        twx_av_sample s = {
            7,
            (uint8_t)(clock % CLOCKS_PER_LINE < HBLANK_CLOCKS ? TWX_VIDEO_HBLANK : 0u),
            0, 0
        };
        const bool accepted = twx_presentation_consume(p, &s, 1);
        if (last) return !accepted;
        if (!accepted) return false;
        ++clock;
    }
}

static uint64_t fnv1a64(const void *data, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

static void build_card(uint8_t *expected)
{
    for (unsigned y = 0; y < TWX_PRESENTATION_MAX_HEIGHT; ++y)
        for (unsigned x = 0; x < TWX_HOST_WIDTH; ++x)
            expected[y * TWX_HOST_WIDTH + x] = twx_palette_pal_card_code(x, y);
}

/* The positive lane and the control share this comparison, so a comparison
 * that stopped looking at the code plane could not satisfy the control. */
static bool card_matches(const twx_presentation *p, const uint8_t *expected)
{
    for (unsigned i = 0; i < PAL_PLANE_PIXELS; ++i)
        if (p->codes[i] != expected[i]) return false;
    return true;
}

/* Control: one mutated expected code must make the published-plane comparison
 * reject. Only the expected side is mutated. */
static int control_card_plane(void)
{
    twx_presentation p;
    uint8_t expected[PAL_PLANE_PIXELS];
    memset(&p, 0, sizeof p);
    twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
    REQUIRE(feed(&p, 100u, 316u * CLOCKS_PER_LINE + 13u, 0u, card_312, PAL_CHUNK),
            "card control stream did not publish one frame");
    REQUIRE(p.frames == 1u, "card control published more than one frame");
    build_card(expected);
    REQUIRE(card_matches(&p, expected),
            "card control real published plane differs from the card");
    expected[0] ^= 1u;
    REQUIRE(!card_matches(&p, expected),
            "card control accepted the mutated expected code at (0,0)");
    puts("SDL3_PAL_PRESENTATION_CARD_PASS: mutated expected code rejected by the published plane comparison");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--control") && !strcmp(argv[2], "all")) {
        if (control_card_plane() != 0) return 1;
        puts("SDL3_PAL_PRESENTATION_CONTROLS_PASS: card-plane control rejected a mutated expectation");
        return 0;
    }
    if (argc != 1) {
        fputs("usage: twx_sdl3_pal_presentation [--control all]\n", stderr);
        return 2;
    }

    REQUIRE(N262_SYNC_LINES + N262_VBLANK_LINES + N262_VISIBLE_LINES +
            N262_OVERSCAN_LINES == N262_LINES, "262 schedule does not sum");

    /* Region identity, the single profile mapping and the region-aware copy
     * height, including a zeroed struct and an out-of-range region. */
    {
        twx_presentation zeroed, pal, ntsc;
        unsigned char copy[TWX_PRESENTATION_MAX_HEIGHT * 640u + 1u];
        memset(&zeroed, 0, sizeof zeroed);
        REQUIRE(zeroed.region == TWX_PRESENTATION_NTSC,
                "a zeroed presentation did not select NTSC");
        REQUIRE(twx_presentation_region_for_profile(TWX_PROFILE_NTSC_DIAGNOSTIC) ==
                    TWX_PRESENTATION_NTSC, "NTSC diagnostic mapped to the wrong region");
        REQUIRE(twx_presentation_region_for_profile(TWX_PROFILE_NTSC_COLOR) ==
                    TWX_PRESENTATION_NTSC, "NTSC color mapped to the wrong region");
        REQUIRE(twx_presentation_region_for_profile(TWX_PROFILE_PAL_COLOR) ==
                    TWX_PRESENTATION_PAL, "PAL color did not map to PAL");
        REQUIRE(twx_presentation_region_for_profile((twx_profile_id)99) ==
                    TWX_PRESENTATION_REGION_COUNT, "unknown profile did not map to the sentinel");
        twx_presentation_select_region(&zeroed, TWX_PRESENTATION_PAL);
        REQUIRE(zeroed.region == TWX_PRESENTATION_PAL, "PAL region was not stored");
        twx_presentation_select_region(&zeroed,
            (twx_presentation_region)TWX_PRESENTATION_REGION_COUNT);
        REQUIRE(zeroed.region == TWX_PRESENTATION_PAL,
                "out-of-range region replaced the prior region");
        twx_presentation_reset(&zeroed);
        REQUIRE(zeroed.region == TWX_PRESENTATION_PAL,
                "reset cleared the region");

        memset(&pal, 0, sizeof pal);
        twx_presentation_select_region(&pal, TWX_PRESENTATION_PAL);
        memset(copy, 0xa5, sizeof copy);
        REQUIRE(!twx_presentation_copy(&pal, copy, 228u * 640u - 1u, 640u),
                "PAL copy accepted an extent one byte short");
        REQUIRE(twx_presentation_copy(&pal, copy, 228u * 640u, 640u),
                "PAL copy refused the exact 228-row extent");
        REQUIRE(copy[228u * 640u] == 0xa5, "PAL copy wrote past 228 rows");

        memset(&ntsc, 0, sizeof ntsc);
        memset(copy, 0xa5, sizeof copy);
        REQUIRE(twx_presentation_copy(&ntsc, copy, 192u * 640u, 640u),
                "NTSC copy refused the exact 192-row extent");
        REQUIRE(copy[192u * 640u] == 0xa5, "NTSC copy wrote past 192 rows");
    }

    /* A complete 312-line PAL frame publishes once and fills all 228 window
     * rows. The window must hold the picture exactly: window row 0 is the
     * first drawn line (PAL_FIRST_VISIBLE_LINE = 49) and the last window row is
     * the last drawn line. A crop origin that does not start at the first drawn
     * line lands on a VBLANK line and fails here. */
    {
        twx_presentation p;
        memset(&p, 0, sizeof p);
        twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
        REQUIRE(feed(&p, 100u, 316u * CLOCKS_PER_LINE + 13u, 0u, signal_312, PAL_CHUNK),
                "312-line PAL stream was refused");
        REQUIRE(p.frames == 1u, "312-line PAL frame did not publish exactly once");
        REQUIRE(p.codes[0] == (uint8_t)(PAL_FIRST_VISIBLE_LINE % 128u),
                "PAL window row 0 is not the first drawn line");
        REQUIRE(p.codes[227u * TWX_HOST_WIDTH] ==
                    (uint8_t)((PAL_FIRST_VISIBLE_LINE + 227u) % 128u),
                "PAL window last row is not the last drawn line");
        for (unsigned y = 0; y < TWX_PRESENTATION_MAX_HEIGHT; ++y) {
            uint8_t expected = (uint8_t)((PAL_FIRST_VISIBLE_LINE + y) % 128u);
            for (unsigned x = 0; x < TWX_HOST_WIDTH; ++x) {
                unsigned at = y * TWX_HOST_WIDTH + x;
                REQUIRE(p.codes[at] == expected, "PAL window code differs");
                REQUIRE(p.pixels[at] == twx_palette_lookup(TWX_PALETTE_PAL, expected),
                        "PAL window RGB differs");
            }
        }
        /* IN-04: a region switch blanks the published front for the new crop,
         * so a copy issued before the next publish serves blank rows rather
         * than the previous region's. */
        twx_presentation_select_region(&p, TWX_PRESENTATION_NTSC);
        REQUIRE(p.codes[0] == 0 && p.codes[191u * TWX_HOST_WIDTH] == 0 &&
                p.pixels[0] == 0xff000000u &&
                p.pixels[191u * TWX_HOST_WIDTH] == 0xff000000u,
                "region switch left the published front unblanked");
    }

    /* A 262-line NTSC-authored frame through the PAL region publishes once:
     * only the visible lines inside the 228-row window are picture, the rest is
     * blank in both planes, and at least one visible line above the window is
     * clipped. The window starts at PAL_WINDOW_FIRST (49) and the picture's
     * first visible line is N262_VISIBLE_FIRST (43), so the split is derived
     * from those origins here, never hardcoded. */
    {
        twx_presentation p;
        unsigned picture = 0, blank = 0, clipped = 0;
        memset(&p, 0, sizeof p);
        twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
        REQUIRE(feed(&p, 100u, 266u * CLOCKS_PER_LINE + 13u, 0u, signal_262, PAL_CHUNK),
                "262-line stream through the PAL region was refused");
        REQUIRE(p.frames == 1u, "262-line PAL frame did not publish exactly once");
        for (unsigned y = 0; y < TWX_PRESENTATION_MAX_HEIGHT; ++y) {
            unsigned line = PAL_WINDOW_FIRST + y;
            bool visible = line >= N262_VISIBLE_FIRST &&
                           line < N262_VISIBLE_FIRST + N262_VISIBLE_LINES;
            if (visible) {
                uint8_t expected = (uint8_t)(line % 128u);
                ++picture;
                for (unsigned x = 0; x < TWX_HOST_WIDTH; ++x) {
                    unsigned at = y * TWX_HOST_WIDTH + x;
                    REQUIRE(p.codes[at] == expected, "262 picture code differs");
                    REQUIRE(p.pixels[at] == twx_palette_lookup(TWX_PALETTE_PAL, expected),
                            "262 picture RGB differs");
                }
            } else {
                ++blank;
                for (unsigned x = 0; x < TWX_HOST_WIDTH; ++x) {
                    unsigned at = y * TWX_HOST_WIDTH + x;
                    REQUIRE(p.codes[at] == 0, "262 blank code is not zero");
                    REQUIRE(p.pixels[at] == 0xff000000u, "262 blank pixel is not black");
                }
            }
        }
        for (unsigned line = N262_VISIBLE_FIRST; line < PAL_WINDOW_FIRST; ++line) ++clipped;
        REQUIRE(picture == PAL_262_PICTURE_ROWS, "262 picture row count is not derived");
        REQUIRE(picture + blank == TWX_PRESENTATION_MAX_HEIGHT, "262 split does not fill the window");
        REQUIRE(clipped > 0, "262 frame clipped no visible line above the window");
        printf("PAL_PRESENTATION_262: picture=%u blank=%u clipped=%u\n",
               picture, blank, clipped);
    }

    /* A full frame followed by a shorter one through the same region must leave
     * the second frame's undrawn tail blank, not the first frame's content. */
    {
        twx_presentation p;
        memset(&p, 0, sizeof p);
        twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
        REQUIRE(feed(&p, 100u, 316u * CLOCKS_PER_LINE + 13u, 0u, signal_312, PAL_CHUNK),
                "first full frame was refused");
        REQUIRE(p.frames == 1u, "first full frame did not publish");
        REQUIRE(feed(&p, 316u * CLOCKS_PER_LINE + 13u,
                     582u * CLOCKS_PER_LINE + 13u, 316u, signal_262, PAL_CHUNK),
                "second shorter frame was refused");
        REQUIRE(p.frames == 2u, "second shorter frame did not publish");
        for (unsigned y = 0; y < PAL_262_PICTURE_ROWS; ++y) {
            uint8_t expected = (uint8_t)((PAL_WINDOW_FIRST + y) % 128u);
            for (unsigned x = 0; x < TWX_HOST_WIDTH; ++x) {
                unsigned at = y * TWX_HOST_WIDTH + x;
                REQUIRE(p.codes[at] == expected, "second frame picture code differs");
                REQUIRE(p.pixels[at] == twx_palette_lookup(TWX_PALETTE_PAL, expected),
                        "second frame picture RGB differs");
            }
        }
        for (unsigned y = PAL_262_PICTURE_ROWS; y < TWX_PRESENTATION_MAX_HEIGHT; ++y) {
            for (unsigned x = 0; x < TWX_HOST_WIDTH; ++x) {
                unsigned at = y * TWX_HOST_WIDTH + x;
                REQUIRE(p.codes[at] == 0, "second frame tail code is stale");
                REQUIRE(p.pixels[at] == 0xff000000u, "second frame tail pixel is stale");
            }
        }
    }

    /* The PAL startup bound accepts exactly 144,096 clocks (632 lines) and
     * refuses 144,097. */
    {
        twx_presentation p;
        twx_av_sample samples[PAL_CHUNK];
        twx_av_sample one = {7, TWX_VIDEO_HBLANK, 0, 0};
        memset(&p, 0, sizeof p);
        twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
        for (unsigned c = 0; c < 144096u; c += PAL_CHUNK) {
            unsigned n = 144096u - c;
            if (n > PAL_CHUNK) n = PAL_CHUNK;
            for (unsigned i = 0; i < n; ++i)
                samples[i] = (twx_av_sample){
                    7,
                    (uint8_t)(((c + i) % CLOCKS_PER_LINE < HBLANK_CLOCKS) ?
                                  TWX_VIDEO_HBLANK : 0u),
                    0, 0
                };
            REQUIRE(twx_presentation_consume(&p, samples, n),
                    "exact PAL startup bound was refused");
        }
        REQUIRE(p.clocks_since_sync == 144096u, "PAL bound did not count 144,096 clocks");
        REQUIRE(!twx_presentation_consume(&p, &one, 1),
                "one clock past the PAL startup bound was accepted");
    }

    /* After a boundary the PAL bound is 352 lines, counted from the start of
     * the boundary's line, and a restore mark brings the startup bound back. */
    {
        twx_presentation p;
        const unsigned anchored = PAL_ANCHOR_LINE * CLOCKS_PER_LINE + 13u;
        memset(&p, 0, sizeof p);
        twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
        REQUIRE(feed(&p, 100u, anchored, 0u, signal_312, PAL_CHUNK) && p.boundaries == 1u,
                "PAL anchor was not reached");
        REQUIRE(accepts_exactly(&p, anchored, 80256u),
                "PAL running bound is not exactly 352 lines");
        memset(&p, 0, sizeof p);
        twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
        REQUIRE(feed(&p, 100u, anchored, 0u, signal_312, PAL_CHUNK) && p.boundaries == 1u,
                "PAL anchor was not reached before the restore mark");
        twx_presentation_mark_restored(&p);
        REQUIRE(accepts_exactly(&p, anchored, 144096u),
                "PAL restore mark did not bring back the startup bound");
    }

    /* The published native-index plane of the 160x228 card, tied to the pinned
     * hash. */
    {
        twx_presentation p;
        uint8_t expected[PAL_PLANE_PIXELS];
        uint64_t hash;
        memset(&p, 0, sizeof p);
        twx_presentation_select_region(&p, TWX_PRESENTATION_PAL);
        REQUIRE(feed(&p, 100u, 316u * CLOCKS_PER_LINE + 13u, 0u, card_312, PAL_CHUNK),
                "card stream was refused");
        REQUIRE(p.frames == 1u, "card frame did not publish exactly once");
        build_card(expected);
        REQUIRE(card_matches(&p, expected), "published card code plane differs");
        hash = fnv1a64(p.codes, sizeof expected);
        REQUIRE(hash == TWX_PALETTE_PAL_CARD_HASH, "published card hash differs");
        printf("PAL_PRESENTATION_CARD: native-hash=%016" PRIx64 "\n", hash);
    }

    puts("SDL3_PAL_PRESENTATION_PASS: window 262-split blank-fill bound region copy card");
    return 0;
}
