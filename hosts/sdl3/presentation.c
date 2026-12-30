#include "presentation.h"
#include <string.h>

/* The exact NTSC video contract: one color clock over a 262-line x 228-clock
 * frame, and a 4:3 display aspect. These asserts pin the rationals to the
 * crop and blanking policy declared in presentation.h. */
_Static_assert(TWX_NTSC_FRAME_RATE_DEN ==
               TWX_NTSC_FRAME_LINES * TWX_NTSC_COLOR_CLOCKS_PER_LINE,
               "the frame denominator is 262 * 228");
/* The published frame rate is the color clock over the frame denominator, so
 * the two independent 3579545 literals must never drift apart. */
_Static_assert(TWX_NTSC_FRAME_RATE_NUM == TWX_NTSC_COLOR_CLOCK_HZ,
               "the frame numerator is the color clock");
_Static_assert(TWX_PRESENTATION_CROP_WIDTH + TWX_PRESENTATION_HBLANK_CLOCKS ==
               TWX_NTSC_COLOR_CLOCKS_PER_LINE,
               "the crop plus HBLANK is one line");
_Static_assert(TWX_DISPLAY_ASPECT_NUM * 480u ==
               TWX_DISPLAY_ASPECT_DEN * 640u,
               "640x480 is the 4:3 logical area");
_Static_assert(TWX_PRESENTATION_CROP_WIDTH == TWX_HOST_WIDTH,
               "the crop width is the host width");
_Static_assert(TWX_PRESENTATION_CROP_HEIGHT == TWX_HOST_HEIGHT,
               "the crop height is the host height");
/* The per-profile rows repeat the NTSC figures above and add the PAL rationals.
 * These asserts pin the PAL figures to the crop and blanking policy and pin the
 * pixel-aspect identity that replaces the logical-area-only 4:3 check. */
_Static_assert(TWX_PRESENTATION_MAX_HEIGHT == TWX_PAL_CROP_HEIGHT,
               "the planes are sized for the PAL crop");
_Static_assert(TWX_PRESENTATION_MAX_HEIGHT >= TWX_PRESENTATION_CROP_HEIGHT,
               "the planes hold the NTSC crop");
_Static_assert(TWX_PAL_FRAME_RATE_DEN == TWX_PAL_FRAME_LINES * TWX_PAL_COLOR_CLOCKS_PER_LINE,
               "the PAL frame denominator is 312 * 228");
_Static_assert(TWX_PAL_FRAME_RATE_NUM == TWX_PAL_COLOR_CLOCK_HZ,
               "the PAL frame numerator is the color clock");
_Static_assert(TWX_PRESENTATION_CROP_WIDTH + TWX_PRESENTATION_HBLANK_CLOCKS == TWX_PAL_COLOR_CLOCKS_PER_LINE,
               "the PAL crop plus HBLANK is one line");
_Static_assert(TWX_DISPLAY_ASPECT_NUM * TWX_PRESENTATION_CROP_HEIGHT * TWX_NTSC_PIXEL_ASPECT_DEN == TWX_DISPLAY_ASPECT_DEN * TWX_PRESENTATION_CROP_WIDTH * TWX_NTSC_PIXEL_ASPECT_NUM,
               "the NTSC crop at pixel aspect 8/5 is the 4:3 display aspect");
_Static_assert(TWX_DISPLAY_ASPECT_NUM * TWX_PAL_CROP_HEIGHT * TWX_PAL_PIXEL_ASPECT_DEN == TWX_DISPLAY_ASPECT_DEN * TWX_PRESENTATION_CROP_WIDTH * TWX_PAL_PIXEL_ASPECT_NUM,
               "the PAL crop at pixel aspect 19/10 is the 4:3 display aspect");
_Static_assert(TWX_NTSC_NO_SYNC_BOUND_CLOCKS == TWX_NTSC_COLOR_CLOCKS_PER_LINE * 320,
               "the NTSC bound is 320 lines");
_Static_assert(TWX_PAL_NO_SYNC_BOUND_CLOCKS == TWX_PAL_COLOR_CLOCKS_PER_LINE * 352,
               "the PAL bound is 352 lines");
_Static_assert(TWX_NTSC_STARTUP_NO_SYNC_BOUND_CLOCKS == TWX_NTSC_COLOR_CLOCKS_PER_LINE * 600,
               "the NTSC startup bound is 600 lines");
_Static_assert(TWX_PAL_STARTUP_NO_SYNC_BOUND_CLOCKS == TWX_PAL_COLOR_CLOCKS_PER_LINE * 632,
               "the PAL startup bound is 632 lines");

/* The frozen 128-entry presentation palette. This is the project-authored
 * 16-hue x 8-luminance derivation, not a copied third-party table: for code
 * `hue * 8 + luma`, each channel is clamp(32 * luma + offset[hue][channel]).
 * The 16x3 offsets are:
 *   {0,0,0}, {48,16,-64}, {64,-8,-56}, {64,-32,-32},
 *   {64,-40,16}, {48,-48,48}, {16,-40,64}, {-16,-24,64},
 *   {-48,-8,64}, {-64,16,64}, {-64,32,32}, {-48,48,0},
 *   {-32,48,-32}, {-16,48,-48}, {0,40,-64}, {16,32,-64}
 * The table is non-injective (124 distinct values): codes 16/24, 56/64 and
 * 88/96/104 collide, so a native-index plane is required for machine evidence.
 * The documented derivation lives in docs/video-presentation.md. */
static const uint32_t twx_palette_table[128] = {
    0xff000000u, 0xff202020u, 0xff404040u, 0xff606060u, 0xff808080u, 0xffa0a0a0u, 0xffc0c0c0u, 0xffe0e0e0u,
    0xff301000u, 0xff503000u, 0xff705000u, 0xff907020u, 0xffb09040u, 0xffd0b060u, 0xfff0d080u, 0xfffff0a0u,
    0xff400000u, 0xff601800u, 0xff803808u, 0xffa05828u, 0xffc07848u, 0xffe09868u, 0xffffb888u, 0xffffd8a8u,
    0xff400000u, 0xff600000u, 0xff802020u, 0xffa04040u, 0xffc06060u, 0xffe08080u, 0xffffa0a0u, 0xffffc0c0u,
    0xff400010u, 0xff600030u, 0xff801850u, 0xffa03870u, 0xffc05890u, 0xffe078b0u, 0xffff98d0u, 0xffffb8f0u,
    0xff300030u, 0xff500050u, 0xff701070u, 0xff903090u, 0xffb050b0u, 0xffd070d0u, 0xfff090f0u, 0xffffb0ffu,
    0xff100040u, 0xff300060u, 0xff501880u, 0xff7038a0u, 0xff9058c0u, 0xffb078e0u, 0xffd098ffu, 0xfff0b8ffu,
    0xff000040u, 0xff100860u, 0xff302880u, 0xff5048a0u, 0xff7068c0u, 0xff9088e0u, 0xffb0a8ffu, 0xffd0c8ffu,
    0xff000040u, 0xff001860u, 0xff103880u, 0xff3058a0u, 0xff5078c0u, 0xff7098e0u, 0xff90b8ffu, 0xffb0d8ffu,
    0xff001040u, 0xff003060u, 0xff005080u, 0xff2070a0u, 0xff4090c0u, 0xff60b0e0u, 0xff80d0ffu, 0xffa0f0ffu,
    0xff002020u, 0xff004040u, 0xff006060u, 0xff208080u, 0xff40a0a0u, 0xff60c0c0u, 0xff80e0e0u, 0xffa0ffffu,
    0xff003000u, 0xff005020u, 0xff107040u, 0xff309060u, 0xff50b080u, 0xff70d0a0u, 0xff90f0c0u, 0xffb0ffe0u,
    0xff003000u, 0xff005000u, 0xff207020u, 0xff409040u, 0xff60b060u, 0xff80d080u, 0xffa0f0a0u, 0xffc0ffc0u,
    0xff003000u, 0xff105000u, 0xff307010u, 0xff509030u, 0xff70b050u, 0xff90d070u, 0xffb0f090u, 0xffd0ffb0u,
    0xff002800u, 0xff204800u, 0xff406800u, 0xff608820u, 0xff80a840u, 0xffa0c860u, 0xffc0e880u, 0xffe0ffa0u,
    0xff102000u, 0xff304000u, 0xff506000u, 0xff708020u, 0xff90a040u, 0xffb0c060u, 0xffd0e080u, 0xfff0ffa0u
};

/* The frozen 128-entry PAL presentation palette. This is a project-authored
 * model fit, not a copied third-party table: it is derived from the documented
 * integer-only Q16 formula (Ball's phase formula shifted by the declared -15
 * degree hue-pot offset, 30-degree steps, and the BT.470 Y'UV inverse), never
 * tuned by hand. The table is non-injective (104 distinct values): the only
 * collisions are the four grey hues {0, 1, 14, 15} at each luma (8 groups x 4
 * codes), so a native-index plane is required for machine evidence. The
 * documented derivation lives in docs/video-presentation.md; tools/palette_gen.c
 * regenerates this table and asserts the structure. */
static const uint32_t twx_palette_pal_table[128] = {
    0xff000000u, 0xff202020u, 0xff404040u, 0xff606060u, 0xff808080u, 0xffa0a0a0u, 0xffc0c0c0u, 0xffe0e0e0u,
    0xff000000u, 0xff202020u, 0xff404040u, 0xff606060u, 0xff808080u, 0xffa0a0a0u, 0xffc0c0c0u, 0xffe0e0e0u,
    0xff090700u, 0xff292700u, 0xff494701u, 0xff696721u, 0xff898741u, 0xffa9a761u, 0xffc9c781u, 0xffe9e7a1u,
    0xff001100u, 0xff173100u, 0xff375101u, 0xff577121u, 0xff779141u, 0xff97b161u, 0xffb7d181u, 0xffd7f1a1u,
    0xff1a0000u, 0xff3a1c00u, 0xff5a3c11u, 0xff7a5c31u, 0xff9a7c51u, 0xffba9c71u, 0xffdabc91u, 0xfffadcb1u,
    0xff001600u, 0xff063600u, 0xff265611u, 0xff467631u, 0xff669651u, 0xff86b671u, 0xffa6d691u, 0xffc6f6b1u,
    0xff230000u, 0xff431110u, 0xff633130u, 0xff835150u, 0xffa37170u, 0xffc39190u, 0xffe3b1b0u, 0xffffd1d0u,
    0xff001500u, 0xff003510u, 0xff1d5530u, 0xff3d7550u, 0xff5d9570u, 0xff7db590u, 0xff9dd5b0u, 0xffbdf5d0u,
    0xff230010u, 0xff430b30u, 0xff632b50u, 0xff834b70u, 0xffa36b90u, 0xffc38bb0u, 0xffe3abd0u, 0xffffcbf0u,
    0xff000f10u, 0xff002f30u, 0xff1d4f50u, 0xff3d6f70u, 0xff5d8f90u, 0xff7dafb0u, 0xff9dcfd0u, 0xffbdeff0u,
    0xff1a002fu, 0xff3a0a4fu, 0xff5a2a6fu, 0xff7a4a8fu, 0xff9a6aafu, 0xffba8acfu, 0xffdaaaefu, 0xfffacaffu,
    0xff00042fu, 0xff06244fu, 0xff26446fu, 0xff46648fu, 0xff6684afu, 0xff86a4cfu, 0xffa6c4efu, 0xffc6e4ffu,
    0xff09003fu, 0xff290f5fu, 0xff492f7fu, 0xff694f9fu, 0xff896fbfu, 0xffa98fdfu, 0xffc9afffu, 0xffe9cfffu,
    0xff00003fu, 0xff17195fu, 0xff37397fu, 0xff57599fu, 0xff7779bfu, 0xff9799dfu, 0xffb7b9ffu, 0xffd7d9ffu,
    0xff000000u, 0xff202020u, 0xff404040u, 0xff606060u, 0xff808080u, 0xffa0a0a0u, 0xffc0c0c0u, 0xffe0e0e0u,
    0xff000000u, 0xff202020u, 0xff404040u, 0xff606060u, 0xff808080u, 0xffa0a0a0u, 0xffc0c0c0u, 0xffe0e0e0u
};

/* The two presentation rows, indexed by twx_presentation_region. The NTSC row
 * repeats every macro above verbatim so the existing asserts pin it; the PAL
 * row carries the Phase 56 figures. Neither row is ever copied or zeroed, so
 * the palette pointers keep static lifetime. */
static const twx_presentation_row twx_presentation_rows[TWX_PRESENTATION_REGION_COUNT] = {
    { /* TWX_PRESENTATION_NTSC */
        TWX_NTSC_FRAME_LINES, TWX_NTSC_COLOR_CLOCKS_PER_LINE, TWX_NTSC_COLOR_CLOCK_HZ,
        TWX_NTSC_FRAME_RATE_NUM, TWX_NTSC_FRAME_RATE_DEN,
        TWX_DISPLAY_ASPECT_NUM, TWX_DISPLAY_ASPECT_DEN,
        TWX_NTSC_PIXEL_ASPECT_NUM, TWX_NTSC_PIXEL_ASPECT_DEN,
        TWX_PRESENTATION_CROP_WIDTH, TWX_PRESENTATION_CROP_HEIGHT, TWX_NTSC_CROP_TOP,
        TWX_PRESENTATION_HBLANK_CLOCKS,
        230u, 320u, TWX_PRESENTATION_CROP_WIDTH * TWX_PRESENTATION_CROP_HEIGHT,
        TWX_NTSC_NO_SYNC_BOUND_CLOCKS, TWX_NTSC_STARTUP_NO_SYNC_BOUND_CLOCKS,
        TWX_NTSC_PACING_NUM, TWX_NTSC_PACING_DEN, TWX_NTSC_FRAME_RATE_DEN,
        TWX_NTSC_NOMINAL_FRAME_SAMPLES,
        TWX_PALETTE_NTSC, twx_palette_table
    },
    { /* TWX_PRESENTATION_PAL */
        TWX_PAL_FRAME_LINES, TWX_PAL_COLOR_CLOCKS_PER_LINE, TWX_PAL_COLOR_CLOCK_HZ,
        TWX_PAL_FRAME_RATE_NUM, TWX_PAL_FRAME_RATE_DEN,
        TWX_DISPLAY_ASPECT_NUM, TWX_DISPLAY_ASPECT_DEN,
        TWX_PAL_PIXEL_ASPECT_NUM, TWX_PAL_PIXEL_ASPECT_DEN,
        TWX_PRESENTATION_CROP_WIDTH, TWX_PAL_CROP_HEIGHT, TWX_PAL_CROP_TOP,
        TWX_PRESENTATION_HBLANK_CLOCKS,
        TWX_PAL_CROP_TOP + 1u, 0u, 0u,
        TWX_PAL_NO_SYNC_BOUND_CLOCKS, TWX_PAL_STARTUP_NO_SYNC_BOUND_CLOCKS,
        TWX_PAL_PACING_NUM, TWX_PAL_PACING_DEN, TWX_PAL_FRAME_RATE_DEN,
        TWX_PAL_NOMINAL_FRAME_SAMPLES,
        TWX_PALETTE_PAL, twx_palette_pal_table
    }
};

const twx_presentation_row *twx_presentation_row_for_region(twx_presentation_region region)
{
    if ((unsigned)region >= TWX_PRESENTATION_REGION_COUNT) return NULL;
    return &twx_presentation_rows[(unsigned)region];
}

twx_presentation_region twx_presentation_region_for_profile(twx_profile_id profile)
{
    /* The single profile-to-region conversion. Both hosts consume this; no
     * other code maps a core profile onto a presentation region. */
    switch (profile) {
    case TWX_PROFILE_PAL_COLOR: return TWX_PRESENTATION_PAL;
    case TWX_PROFILE_NTSC_COLOR:
    case TWX_PROFILE_NTSC_DIAGNOSTIC: return TWX_PRESENTATION_NTSC;
    default: return TWX_PRESENTATION_REGION_COUNT;
    }
}

twx_profile_id twx_presentation_profile_for_region(twx_presentation_region region)
{
    /* The single region-to-profile conversion, the inverse of the function
     * above. A host selects the machine profile only through this pair so the
     * machine and the presentation row cannot disagree. The Diagnostic profile
     * is deliberately not reachable from a region: a host always runs the
     * Color-class profile for the selected television standard. */
    switch (region) {
    case TWX_PRESENTATION_PAL: return TWX_PROFILE_PAL_COLOR;
    case TWX_PRESENTATION_NTSC: return TWX_PROFILE_NTSC_COLOR;
    default: return (twx_profile_id)-1;
    }
}

void twx_presentation_select_region(twx_presentation *p, twx_presentation_region region)
{
    /* Refuse an invalid region before any state changes. The region byte sits
     * before `working`, so the reset that follows preserves it while clearing
     * every assembly field; the working planes then start blank. Selecting a
     * region also clears any explicit palette selection, so the palette always
     * returns to the region's default; an explicit selection made afterwards
     * wins and survives a plain presentation reset. */
    const twx_presentation_row *row;
    size_t pixels;
    if (!p || (unsigned)region >= TWX_PRESENTATION_REGION_COUNT) return;
    p->region = (uint8_t)region;
    p->palette_selected = false;
    twx_presentation_reset(p);
    row = twx_presentation_row_for_region(region);
    if (!row) return;
    pixels = (size_t)row->crop_width * row->crop_height;
    for (size_t i = 0; i < pixels; ++i) p->working[i] = 0xff000000u;
    memset(p->working_codes, 0, pixels);
    /* Blank the published front for the selected crop too. The front is not
     * otherwise invalidated by a region switch, so without this a copy issued
     * before the next publish would serve the previous region's rows (or, for
     * NTSC->PAL, whatever the rows above the NTSC crop last held). */
    for (size_t i = 0; i < pixels; ++i) p->pixels[i] = 0xff000000u;
    memset(p->codes, 0, pixels);
}

uint32_t twx_palette(uint8_t code)
{
    if (code >= 128) return 0;
    return twx_palette_table[code];
}

uint32_t twx_palette_lookup(twx_palette_id id, uint8_t code)
{
    if (code >= 128) return 0;
    if (id == TWX_PALETTE_NTSC) return twx_palette_table[code];
    if (id == TWX_PALETTE_PAL) return twx_palette_pal_table[code];
    return 0;
}

void twx_presentation_select_palette(twx_presentation *p, twx_palette_id id)
{
    /* Presentation-only: reject ids outside the fixed allowlist, keep the
     * prior selection, mark the selection explicit, and rebuild palette[] on
     * the next consume. An explicit selection overrides the region default but
     * never changes the machine, the snapshot or the frame boundaries. */
    if (!p || (unsigned)id > TWX_PALETTE_PAL) return;
    p->palette_id = (uint8_t)id;
    p->palette_selected = true;
    p->palette_ready = false;
}
void twx_presentation_reset(twx_presentation *p)
{
    /* A native lifecycle operation invalidates assembly, never the complete
     * front image or its monotonic publication generation. */
    memset((unsigned char *)p + offsetof(twx_presentation, working), 0,
        sizeof(*p) - offsetof(twx_presentation, working));
}
void twx_presentation_mark_restored(twx_presentation *p)
{
    /* The restored machine may be anywhere, including before its first VSYNC. */
    if (!p) return;
    p->clocks_since_sync = 0;
    p->sync_seen = false;
}
bool twx_presentation_copy(const twx_presentation *p, void *pixels, size_t extent, size_t pitch)
{
    const twx_presentation_row *row;
    size_t height, row_bytes;
    if (!p || !pixels) return false;
    /* Resolve the row through the range-checked accessor, never by indexing the
     * table with an unvalidated byte. */
    row = twx_presentation_row_for_region((twx_presentation_region)p->region);
    if (!row) return false;
    height = row->crop_height;
    /* One stride authority: the assembly path indexes the working planes by
     * row->crop_width, so the copy uses the same width. TWX_PRESENTATION_CROP_WIDTH
     * is static-asserted equal to TWX_HOST_WIDTH and every row carries it, so
     * the two cannot silently diverge. */
    row_bytes = row->crop_width * sizeof(uint32_t);
    if (height == 0 || pitch < row_bytes) return false;
    /* A one-row crop has no inter-row pitch, so the (height - 1) divisor is
     * only meaningful for height >= 2; guard it rather than divide by zero. */
    if (height > 1 && pitch > (SIZE_MAX - row_bytes) / (height - 1)) return false;
    if (extent < (height - 1) * pitch + row_bytes) return false;
    for (unsigned y = 0; y < height; ++y)
        memcpy((unsigned char *)pixels + y * pitch, p->pixels + y * row->crop_width, row_bytes);
    return true;
}
bool twx_presentation_consume(twx_presentation *p, const twx_av_sample *s, size_t count)
{
    const twx_presentation_row *row;
    /* Video assembly only. Validate every field of the bounded producer span,
     * including the region byte, before mutating any state; audio is the core
     * accessor's int16 stream. */
    if (!p || !s || !count || count > 4096) return false;
    if (p->region >= TWX_PRESENTATION_REGION_COUNT) return false;
    row = twx_presentation_row_for_region((twx_presentation_region)p->region);
    if (!row) return false;
    for (size_t i = 0; i < count; ++i)
        if (s[i].color_code >= 128 || s[i].audio_channel_0 > 15 ||
            s[i].audio_channel_1 > 15 || (s[i].video_flags & ~7u)) return false;
    if (!p->palette_ready) {
        /* Follow the region unless the host made an explicit selection of a
         * lookup table (NTSC or PAL). TWX_PALETTE_TEST_ALT is a transform of
         * the row default, not a lookup id, so its base stays the row default
         * and the red/blue swap below applies on top. Gating the swap on the
         * flag means a stale palette_id left behind by a region selection
         * (which clears the flag) cannot re-apply it. */
        twx_palette_id base = row->default_palette;
        if (p->palette_selected &&
            (p->palette_id == TWX_PALETTE_NTSC || p->palette_id == TWX_PALETTE_PAL))
            base = (twx_palette_id)p->palette_id;
        for (unsigned c = 0; c < 128; ++c) {
            uint32_t v = twx_palette_lookup(base, (uint8_t)c);
            /* TWX_PALETTE_TEST_ALT swaps red and blue per entry; alpha and
             * green are unchanged, so only the presented RGB can differ. */
            if (p->palette_selected && p->palette_id == TWX_PALETTE_TEST_ALT)
                v = (v & 0xff00ff00u) | ((v & 0x00ff0000u) >> 16) |
                    ((v & 0x000000ffu) << 16);
            p->palette[c] = v;
        }
        p->palette_ready = true;
    }
    for (size_t i = 0; i < count; ++i) {
        bool blank = (s[i].video_flags & TWX_VIDEO_HBLANK) != 0;
        bool sync = (s[i].video_flags & TWX_VIDEO_VSYNC) != 0;
        if (!p->initialized) {
            /* Acquire a real horizontal entry, ignoring startup fragments. */
            if (blank && !p->previous_blank && p->clocks_since_sync) {
                p->initialized = true; p->h = 0; p->line_combed = false;
            }
        }
        if (++p->clocks_since_sync > (p->sync_seen ? row->no_sync_bound_clocks
                                                   : row->startup_no_sync_bound_clocks))
            return false;
        if (p->initialized) {
            /* Documented Phase 21 comb: an early HMOVE extends HBLANK from 68
             * to 76 clocks. Infer the line-level comb from the clock-68 blank,
             * then require a contiguous blank of exactly 68 or 76 clocks and a
             * non-blank h 76. line_combed lives in the presentation state so
             * it survives the 42*228+68/+69 split across consume calls. */
            if (p->h == 68u) p->line_combed = blank;
            const unsigned blank_end = p->line_combed ? 76u : 68u;
            if (blank != (p->h < blank_end)) return false;
            if (p->h == 0 && sync) ++p->high_lines;
            if (p->previous_sync && !sync) {
                if (p->high_lines >= 3) {
                    /* One uniform predicate: the NTSC row requires its exact
                     * row window and exact write; the PAL row accepts any row
                     * past crop_top and any partial write. */
                    if (p->anchored && p->row >= row->publish_min_row &&
                        (row->publish_max_row == 0 || p->row <= row->publish_max_row) &&
                        (row->publish_exact == 0 || p->written == row->publish_exact)) {
                        const size_t pixels = (size_t)row->crop_width * row->crop_height;
                        memcpy(p->pixels, p->working, pixels * sizeof(uint32_t));
                        memcpy(p->codes, p->working_codes, pixels);
                        ++p->frames;
                    }
                    /* Clear-at-boundary blank fill: only the partial-write row
                     * needs it, so a shorter following frame's undrawn rows are
                     * blank rather than the previous frame's content. The NTSC
                     * row never pays this cost. */
                    if (row->publish_exact == 0) {
                        const size_t pixels = (size_t)row->crop_width * row->crop_height;
                        for (size_t k = 0; k < pixels; ++k) p->working[k] = 0xff000000u;
                        memset(p->working_codes, 0, pixels);
                    }
                    ++p->boundaries; p->anchored = true; p->sync_seen = true;
                    p->row = 0;
                    p->written = 0; p->clocks_since_sync = p->h;
                }
                p->high_lines = 0;
            }
            if (p->anchored && p->row >= row->crop_top &&
                p->row < row->crop_top + row->crop_height &&
                p->h >= row->hblank_clocks) {
                const unsigned at = (p->row - row->crop_top) * row->crop_width +
                    p->h - row->hblank_clocks;
                p->working[at] =
                    s[i].video_flags ? 0xff000000u : p->palette[s[i].color_code];
                p->working_codes[at] = s[i].color_code;
                ++p->written;
            }
            if (++p->h == 228) { p->h = 0; p->line_combed = false; if (p->anchored) ++p->row; }
        }
        if (!sync) p->high_lines = 0;
        p->previous_blank = blank; p->previous_sync = sync;
    }
    return true;
}
