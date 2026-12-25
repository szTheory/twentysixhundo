#ifndef TWX_LIBRETRO_AUDIO_H
#define TWX_LIBRETRO_AUDIO_H

#include "instance.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One bounded retro_run accumulates at most this many mono 48 kHz samples
 * before it must publish or discard them. The presentation's own no-sync
 * refusal bounds a non-publishing span per domain: NTSC at 228 * 320 = 72,960
 * color clocks (979 samples at 528000/39375000), PAL at 228 * 352 = 80,256
 * color clocks (1,087 samples at 528000/39015834). Both fit within 1,152,
 * the hard ceiling that turns an unexpected
 * span into a bounded adapter stop rather than a buffer write. */
#define TWX_LIBRETRO_AUDIO_CAPACITY 1152u

/* The core accessor produces at most 4 samples for one 228-clock chunk
 * (ceil(228 * 528,000 / 39,375,000) is 4). An accumulate call never accepts
 * more than one chunk's worth, so a caller cannot append a stale or oversized
 * span. */
#define TWX_LIBRETRO_AUDIO_SCRATCH_MAX 64u

/* The single bounded silent batch submitted when the adapter stops without
 * publishing a frame: the nominal 262-line per-frame sample count. The NTSC
 * count is 801; PAL's floor at 228 * 262 color clocks is 808 samples. The
 * profile is selected at load, so the batch length follows the loaded region.
 * Later stopped calls submit nothing. */
#define TWX_LIBRETRO_NTSC_RESAMPLE_STEP 528000u
#define TWX_LIBRETRO_NTSC_RESAMPLE_DENOMINATOR 39375000u
#define TWX_LIBRETRO_STOP_SILENCE_FRAMES \
    ((uint64_t)TWX_NTSC_FRAME_RATE_DEN * TWX_LIBRETRO_NTSC_RESAMPLE_STEP / \
     TWX_LIBRETRO_NTSC_RESAMPLE_DENOMINATOR)
#define TWX_LIBRETRO_STOP_SILENCE_FRAMES_PAL \
    ((uint64_t)TWX_NTSC_FRAME_RATE_DEN * TWX_AUDIO_RESAMPLE_STEP_PAL / \
     TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL)

/* Select the per-profile stop-silence count. The profile is known at load, so
 * the count is chosen before any stop transition; both values are below the
 * 1,152 accumulator. */
void twx_libretro_audio_select_region(twx_presentation_region region);

/* Clear the accumulator and the one-shot stop flag. A full reset (init,
 * unload, deinit, reload) also zeroes the interleaved scratch so a reload can
 * never resubmit the previous content's samples. It never touches the core
 * output stage's persistent state. */
void twx_libretro_audio_reset(bool full);

/* Clear only the accumulated sample count, keeping the stop flag. Used when a
 * call produces samples but publishes no new frame. */
void twx_libretro_audio_discard(void);

/* Append exactly pcm[0..count) to the per-call accumulator. Rejects a null
 * pointer with a non-zero count, a count above one chunk's accessor bound, and
 * a count that would exceed the capacity, before writing anything. Never reads
 * past count and never advances the core output stage. */
bool twx_libretro_audio_accumulate(const int16_t *pcm, size_t count);

/* Duplicate each accumulated mono sample into both interleaved stereo channels
 * and submit exactly one int16 batch with frames equal to the mono count.
 * Clears the accumulator. When no batch callback is registered it clears the
 * accumulator and submits nothing. */
void twx_libretro_audio_submit_frame(void);

/* Submit exactly one all-zero batch (801 NTSC or 808 PAL frames) on the stop
 * transition, then never again for this content session. Clears the accumulator. When no batch
 * callback is registered it records the one-shot state and submits nothing. */
void twx_libretro_audio_submit_stop_silence(void);

#endif
