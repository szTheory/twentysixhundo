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
/* Presentation-only palette selection. The native seven-bit code plane stays
 * machine-side; only the presented RGB depends on the selection. */
typedef enum twx_palette_id {
    TWX_PALETTE_NTSC = 0,
    TWX_PALETTE_TEST_ALT = 1
} twx_palette_id;
/* Video assembly only. Audio is the core accessor's int16 stream
 * (twx_machine_audio_read); no host-side conversion or filter state lives
 * here. twx_presentation_reset clears from `working` onward, so the published
 * front (pixels, codes, frames) and the palette id are preserved while
 * assembly state (working, working_codes, palette, palette_ready) is cleared. */
typedef struct twx_presentation {
    uint32_t pixels[160 * 192];
    uint8_t codes[160 * 192];
    uint64_t frames;
    uint8_t palette_id;
    uint32_t working[160 * 192];
    uint8_t working_codes[160 * 192];
    uint32_t palette[128];
    uint64_t boundaries, clocks_since_sync;
    unsigned h, row, high_lines, written;
    bool initialized, previous_blank, previous_sync, anchored, palette_ready, line_combed;
} twx_presentation;
uint32_t twx_palette(uint8_t code);
void twx_presentation_select_palette(twx_presentation *p, twx_palette_id id);
void twx_presentation_reset(twx_presentation *p);
bool twx_presentation_consume(twx_presentation *p, const twx_av_sample *s, size_t count);
bool twx_presentation_copy(const twx_presentation *p, void *pixels, size_t extent, size_t pitch);
#endif
