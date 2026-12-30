#ifndef TWX_LIBRETRO_VIDEO_H
#define TWX_LIBRETRO_VIDEO_H

#include "libretro.h"
#include "presentation.h"
#include "twentysixhundo/twentysixhundo.h"

#include <stdint.h>

/* One bounded advance step for a single retro_run. The budget is one raster
 * line (228 color clocks), a color-clock count, not a wall-clock duration: the
 * core never reads a host clock. Because the chunk divides a line, the
 * presentation phase at every call boundary is a fixed point, so a machine-only
 * restore after a run-ahead detour is deterministic. */
#define TWX_LIBRETRO_CHUNK 228u

/* The outer safety bound on a single retro_run: a call never consumes more
 * chunks than this. Once a frame boundary has been seen the presentation's
 * no-sync refusal fires within it: NTSC past 228 * 320 = 72,960 clocks, on the
 * 321st chunk, and PAL past 228 * 352 = 80,256 clocks, on the 353rd. The cap
 * must exceed that 352-line PAL bound. The startup bounds (600 and 632 lines)
 * are longer than one call, so before the first boundary the cap ends the call
 * and the refusal comes in the next one. See video.c. */
#define TWX_LIBRETRO_MAX_CHUNKS 353u

/* The bounded-loop stop reasons carried by the `reason=` diagnostic field.
 * These are part of the adapter's observable contract, so the fallback harness
 * asserts against this enum instead of duplicating the numeric value.
 *
 * TWX_VIDEO_STOP_AUDIO_OVERFLOW is the bounded adapter stop taken when a
 * single retro_run would accumulate more than the audio capacity; the
 * accumulator rejects the write first, so the stop is a refusal, never a
 * buffer overrun. */
enum twx_libretro_video_stop_reason {
    TWX_VIDEO_STOP_ADVANCE_FAILED = 1,
    TWX_VIDEO_STOP_ORACLE_MISMATCH = 2,
    TWX_VIDEO_STOP_NO_PROGRESS = 3,
    TWX_VIDEO_STOP_PRESENTATION_REFUSED = 4,
    TWX_VIDEO_STOP_GUEST_STOPPED = 5,
    TWX_VIDEO_STOP_BOUNDARY_INVARIANT = 6,
    TWX_VIDEO_STOP_AUDIO_OVERFLOW = 7
};

/* Negotiate the frontend pixel format at load. Requests XRGB8888 first and the
 * RGB565 fallback only when that is refused; returns false when the callback is
 * absent or both formats are refused, so the load is refused before any
 * machine exists. */
bool twx_libretro_video_negotiate_format(void);

/* Convert the 160x192 XRGB8888 published front into the packed 5-6-5 RGB565
 * buffer by high-bit truncation with the high byte ignored. The height is the
 * loaded row's crop height (192 NTSC, 228 PAL). */
void twx_libretro_rgb565_convert(const uint32_t *src, uint16_t *dst,
    unsigned height);

/* Reset the adapter video state. A full reset (init/unload/deinit) also clears
 * the last published frame so a reload cannot resubmit the previous content's
 * frame; a non-full reset (machine reset) keeps it for resubmission. */
void twx_libretro_video_reset(bool full);

/* Advance the machine in bounded chunks and publish at most one frame. The one
 * input snapshot built for this call is passed unchanged to every chunk, so a
 * guest that samples switches more than once inside the call sees the same
 * seven booleans. */
void twx_libretro_video_run(const twx_input *input);

/* True once the bounded loop has entered its stopped state. A stopped
 * retro_run still polls input once but reads no state and advances nothing. */
bool twx_libretro_video_is_stopped(void);

/* Mark the adapter after a successful restore. The presentation's no-sync count
 * restarts with the startup bound, the boundary counters restart from the
 * presentation, and the next advance accepts the restored guest clock
 * instead of the continuous-session equality. The stable published front and the
 * assembly state are left untouched; if the presentation refuses that next
 * chunk, it is reset once and fed the same samples again. */
void twx_libretro_video_mark_restored(void);

/* Submit the stable published front to video_refresh when a callback exists. */
void twx_libretro_video_submit(void);

/* Select the presentation-only palette. The selection changes presented RGB
 * only; it never reaches machine state, the snapshot or frame boundaries. The
 * video state is static to video.c, so libretro.c selects through this
 * accessor instead of reaching into it. */
void twx_libretro_video_select_palette(twx_palette_id id);

/* Select the loaded region's presentation row. It resets assembly and blanks
 * the planes for the selected crop, so a PAL machine assembles 160x228. */
void twx_libretro_video_select_region(twx_presentation_region region);

/* Enter the stopped state and emit exactly one bounded path-free diagnostic. */
void twx_libretro_video_stop(int reason);

#endif
