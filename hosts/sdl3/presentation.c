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

uint32_t twx_palette(uint8_t code)
{
    if (code >= 128) return 0;
    return twx_palette_table[code];
}

void twx_presentation_select_palette(twx_presentation *p, twx_palette_id id)
{
    /* Presentation-only: reject ids outside the fixed allowlist, keep the
     * prior selection, and rebuild palette[] on the next consume. */
    if (!p || (unsigned)id > TWX_PALETTE_TEST_ALT) return;
    p->palette_id = (uint8_t)id;
    p->palette_ready = false;
}
void twx_presentation_reset(twx_presentation *p)
{
    /* A native lifecycle operation invalidates assembly, never the complete
     * front image or its monotonic publication generation. */
    memset((unsigned char *)p + offsetof(twx_presentation, working), 0,
        sizeof(*p) - offsetof(twx_presentation, working));
}
bool twx_presentation_copy(const twx_presentation *p, void *pixels, size_t extent, size_t pitch)
{
    const size_t row = TWX_HOST_WIDTH * sizeof(uint32_t);
    if (!p || !pixels || pitch < row ||
        pitch > (SIZE_MAX - row) / (TWX_HOST_HEIGHT - 1) ||
        extent < (TWX_HOST_HEIGHT - 1) * pitch + row) return false;
    for (unsigned y = 0; y < TWX_HOST_HEIGHT; ++y)
        memcpy((unsigned char *)pixels + y * pitch, p->pixels + y * TWX_HOST_WIDTH, row);
    return true;
}
bool twx_presentation_consume(twx_presentation *p, const twx_av_sample *s, size_t count)
{
    /* Video assembly only. Validate every field of the bounded producer span
     * before mutating any state; audio is the core accessor's int16 stream. */
    if (!p || !s || !count || count > 4096) return false;
    for (size_t i = 0; i < count; ++i)
        if (s[i].color_code >= 128 || s[i].audio_channel_0 > 15 ||
            s[i].audio_channel_1 > 15 || (s[i].video_flags & ~7u)) return false;
    if (!p->palette_ready) {
        for (unsigned c = 0; c < 128; ++c) {
            uint32_t v = twx_palette((uint8_t)c);
            /* TWX_PALETTE_TEST_ALT swaps red and blue per entry; alpha and
             * green are unchanged, so only the presented RGB can differ. */
            if (p->palette_id == TWX_PALETTE_TEST_ALT)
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
        if (++p->clocks_since_sync > 228 * 320) return false;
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
                    if (p->anchored && p->row >= 230 && p->row <= 320 && p->written == 160 * 192) {
                        memcpy(p->pixels, p->working, sizeof(p->pixels));
                        memcpy(p->codes, p->working_codes, sizeof(p->codes));
                        ++p->frames;
                    }
                    ++p->boundaries; p->anchored = true; p->row = 0;
                    p->written = 0; p->clocks_since_sync = p->h;
                }
                p->high_lines = 0;
            }
            if (p->anchored && p->row >= 38 && p->row < 230 && p->h >= 68) {
                const unsigned at = (p->row - 38) * 160 + p->h - 68;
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
