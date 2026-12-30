#ifndef TWX_PRESENTATION_H
#define TWX_PRESENTATION_H
#include <twentysixhundo/twentysixhundo.h>
#define TWX_HOST_WIDTH 160u
#define TWX_HOST_HEIGHT 192u
/* The NTSC video contract is exact rationals, not rounded decimals: the color
 * clock over a 262-line x 228-clock frame, and the 4:3 display aspect. The
 * published decimals (59.922743, 4:3) are documentation derived from these.
 * The host pacing and audio stage use a different declared clock
 * (39375000/11); do not derive the audio rate from this rational. */
#define TWX_NTSC_FRAME_LINES 262u
#define TWX_NTSC_COLOR_CLOCKS_PER_LINE 228u
#define TWX_NTSC_COLOR_CLOCK_HZ 3579545u
#define TWX_NTSC_FRAME_RATE_NUM 3579545u
#define TWX_NTSC_FRAME_RATE_DEN 59736u
#define TWX_DISPLAY_ASPECT_NUM 4u
#define TWX_DISPLAY_ASPECT_DEN 3u
#define TWX_PRESENTATION_CROP_WIDTH 160u
#define TWX_PRESENTATION_CROP_HEIGHT 192u
#define TWX_PRESENTATION_HBLANK_CLOCKS 68u
#define TWX_NTSC_CROP_TOP 38u
#define TWX_NTSC_NO_SYNC_BOUND_CLOCKS 72960u
/* Some software waits on a timer before its first VSYNC, so until the first
 * frame boundary the no-sync bound is 280 lines longer: 600 lines NTSC and 632
 * PAL. The same allowance applies again after a restore. */
#define TWX_NTSC_STARTUP_NO_SYNC_BOUND_CLOCKS 136800u
/* The NTSC 262-line whole-sample count (floor(59,736 * 528000 / 39,375,000) =
 * 801). 809 is the PAL 262-line ceiling, a different quantity that was copied
 * here by mistake; the presentation row stores this value but only the host
 * lane reads it, so correcting it changes no NTSC behaviour. */
#define TWX_NTSC_NOMINAL_FRAME_SAMPLES 801u
#define TWX_NTSC_PACING_NUM 39375000u
#define TWX_NTSC_PACING_DEN 11u
#define TWX_NTSC_PIXEL_ASPECT_NUM 8u
#define TWX_NTSC_PIXEL_ASPECT_DEN 5u
/* The PAL video contract is the same kind of exact rational: the vendor-nominal
 * color clock over a 312-line x 228-clock frame, the 160x228 crop and a 4:3
 * display aspect at pixel aspect 19/10. TWX_PRESENTATION_MAX_HEIGHT sizes every
 * plane for the larger crop; TWX_HOST_HEIGHT stays the NTSC crop height so the
 * existing hosts and lanes keep their 160x192 contract until Phase 60. */
#define TWX_PRESENTATION_MAX_HEIGHT 228u
#define TWX_PAL_FRAME_LINES 312u
#define TWX_PAL_COLOR_CLOCKS_PER_LINE 228u
#define TWX_PAL_COLOR_CLOCK_HZ 3546894u
#define TWX_PAL_FRAME_RATE_NUM 3546894u
#define TWX_PAL_FRAME_RATE_DEN 71136u
#define TWX_PAL_PIXEL_ASPECT_NUM 19u
#define TWX_PAL_PIXEL_ASPECT_DEN 10u
#define TWX_PAL_CROP_HEIGHT 228u
/* The crop origin is fall-relative, matching TWX_NTSC_CROP_TOP: the qualified
 * VSYNC falls on line 3 and the PAL diagnostic's first drawn line is 48, so
 * 45 + fall(3) = 48. An origin of 48 would start the window at source line 51,
 * clipping picture rows 48-50 and presenting three overscan rows. */
#define TWX_PAL_CROP_TOP 45u
#define TWX_PAL_NO_SYNC_BOUND_CLOCKS 80256u
#define TWX_PAL_STARTUP_NO_SYNC_BOUND_CLOCKS 144096u
#define TWX_PAL_NOMINAL_FRAME_SAMPLES 963u
#define TWX_PAL_PACING_NUM 3546894u
#define TWX_PAL_PACING_DEN 1u
/* Presentation-only palette selection. The native seven-bit code plane stays
 * machine-side; only the presented RGB depends on the selection. */
typedef enum twx_palette_id {
    TWX_PALETTE_NTSC = 0,
    TWX_PALETTE_TEST_ALT = 1,
    /* The PAL table is a selectable presentation palette, and it remains
     * presentation-only: selecting it changes presented RGB and still cannot
     * express a region, so it never touches the machine profile, the snapshot
     * or the frame boundaries. */
    TWX_PALETTE_PAL = 2
} twx_palette_id;
/* The host-facing region identity. Its zero value is NTSC, so a memset-zeroed
 * presentation selects NTSC; REGION_COUNT is the first invalid value and both
 * twx_presentation_select_region and twx_presentation_consume refuse it before
 * any state changes. */
typedef enum twx_presentation_region {
    TWX_PRESENTATION_NTSC = 0,
    TWX_PRESENTATION_PAL = 1,
    TWX_PRESENTATION_REGION_COUNT = 2
} twx_presentation_region;
/* One row per region. Every assembly constant comes from this row; the NTSC
 * row repeats the macros above verbatim, so the existing static asserts still
 * pin it. publish_max_row 0 means "no upper bound" and publish_exact 0 means
 * "partial write allowed"; the NTSC row uses neither zero form. The palette
 * pointer names a frozen 128-entry table with static lifetime, so a row is
 * never copied or zeroed. */
typedef struct twx_presentation_row {
    unsigned frame_lines, clocks_per_line, color_clock_hz;
    unsigned frame_rate_num, frame_rate_den;
    unsigned aspect_num, aspect_den;
    unsigned pixel_aspect_num, pixel_aspect_den;
    unsigned crop_width, crop_height, crop_top, hblank_clocks;
    unsigned publish_min_row, publish_max_row, publish_exact;
    /* The refusal bounds: clocks without a frame boundary once one has been
     * seen, and the longer allowance until then. */
    uint64_t no_sync_bound_clocks, startup_no_sync_bound_clocks;
    unsigned pacing_num, pacing_den, frame_color_clocks;
    unsigned nominal_frame_samples;
    twx_palette_id default_palette;
    const uint32_t *palette;
} twx_presentation_row;
/* Video assembly only. Audio is the core accessor's int16 stream
 * (twx_machine_audio_read); no host-side conversion or filter state lives
 * here. twx_presentation_reset clears from `working` onward, so the published
 * front (pixels, codes, frames), the palette id, the explicit-selection flag
 * and the region are preserved while assembly state (working, working_codes,
 * palette, palette_ready) is cleared. The region byte therefore precedes
 * `working`. */
typedef struct twx_presentation {
    uint32_t pixels[TWX_HOST_WIDTH * TWX_PRESENTATION_MAX_HEIGHT];
    uint8_t codes[TWX_HOST_WIDTH * TWX_PRESENTATION_MAX_HEIGHT];
    uint64_t frames;
    uint8_t palette_id;
    /* True when the host made an explicit palette selection; false means the
     * presentation follows the region's default palette. A region selection
     * clears it, so the default is never a stale cross-region choice. */
    bool palette_selected;
    uint8_t region;
    uint32_t working[TWX_HOST_WIDTH * TWX_PRESENTATION_MAX_HEIGHT];
    uint8_t working_codes[TWX_HOST_WIDTH * TWX_PRESENTATION_MAX_HEIGHT];
    uint32_t palette[128];
    uint64_t boundaries, clocks_since_sync;
    unsigned h, row, high_lines, written;
    bool initialized, previous_blank, previous_sync, anchored, palette_ready, line_combed;
    /* A frame boundary has been seen since the last reset or restore. */
    bool sync_seen;
} twx_presentation;
uint32_t twx_palette(uint8_t code);
/* Region-aware lookup. TWX_PALETTE_NTSC reads the frozen NTSC table and
 * TWX_PALETTE_PAL reads the frozen PAL table; any other id or a code at or
 * above 128 returns 0. twx_palette stays NTSC-only for existing callers. */
uint32_t twx_palette_lookup(twx_palette_id id, uint8_t code);
/* The range-checked row lookup. It returns NULL for any region at or above
 * TWX_PRESENTATION_REGION_COUNT, so callers never index the row table
 * directly. twx_presentation_region_for_profile is the single profile-to-region
 * conversion and returns TWX_PRESENTATION_REGION_COUNT for an unknown profile.
 * twx_presentation_profile_for_region is its inverse and returns the sentinel
 * (twx_profile_id)-1 for any invalid region, so the pair stays in one file. */
const twx_presentation_row *twx_presentation_row_for_region(twx_presentation_region region);
twx_presentation_region twx_presentation_region_for_profile(twx_profile_id profile);
twx_profile_id twx_presentation_profile_for_region(twx_presentation_region region);
/* Selects the region, resets assembly state and blanks the working planes and
 * the published front for the selected crop, so a copy issued before the next
 * publish serves blank rows rather than the previous region's. An invalid
 * region is refused and the prior selection kept. */
void twx_presentation_select_region(twx_presentation *p, twx_presentation_region region);
void twx_presentation_select_palette(twx_presentation *p, twx_palette_id id);
void twx_presentation_reset(twx_presentation *p);
/* Tells a kept presentation that the machine was restored: the no-sync count
 * restarts and the startup bound applies until the next frame boundary.
 * Assembly state and the published front are kept. */
void twx_presentation_mark_restored(twx_presentation *p);
bool twx_presentation_consume(twx_presentation *p, const twx_av_sample *s, size_t count);
bool twx_presentation_copy(const twx_presentation *p, void *pixels, size_t extent, size_t pitch);
#endif
