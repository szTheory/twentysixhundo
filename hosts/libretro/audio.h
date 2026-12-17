#ifndef TWX_LIBRETRO_AUDIO_H
#define TWX_LIBRETRO_AUDIO_H

#include "instance.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One bounded retro_run accumulates at most this many mono 48 kHz samples
 * before it must publish or discard them. The presentation's own no-sync
 * refusal bounds a non-publishing span at 72,960 color clocks (978 samples),
 * and the 352-chunk outer cap would otherwise reach about 1,076, so the
 * capacity is the hard ceiling that turns an unexpected span into a bounded
 * adapter stop rather than a buffer write. */
#define TWX_LIBRETRO_AUDIO_CAPACITY 1024u

/* The core accessor produces at most 4 samples for one 228-clock chunk
 * (ceil(228 * 528,000 / 39,375,000) is 4). An accumulate call never accepts
 * more than one chunk's worth, so a caller cannot append a stale or oversized
 * span. */
#define TWX_LIBRETRO_AUDIO_SCRATCH_MAX 64u

/* The single bounded silent batch submitted when the adapter stops without
 * publishing a frame: the nominal 262-line per-frame sample count. Later
 * stopped calls submit nothing. */
#define TWX_LIBRETRO_STOP_SILENCE_FRAMES 801u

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

/* Submit exactly one 801-frame all-zero batch on the stop transition, then
 * never again for this content session. Clears the accumulator. When no batch
 * callback is registered it records the one-shot state and submits nothing. */
void twx_libretro_audio_submit_stop_silence(void);

#endif
