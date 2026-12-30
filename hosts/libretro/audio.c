/* Audio batch production for the twentysixhundo libretro core.
 *
 * This module owns one process-wide audio accumulator. After every successful
 * video consume the adapter appends exactly the mono int16 samples the core
 * accessor produced for that chunk; at publication it duplicates each mono
 * value into the left and right interleaved channels and submits exactly one
 * int16 stereo batch whose `frames` argument is the mono count. A call that
 * publishes no frame submits no audio. A terminal stop that publishes no frame
 * submits one bounded zero batch (801 frames for NTSC, 808 for PAL) and then
 * nothing.
 *
 * The adapter performs no conversion, resampling or filtering: the core output
 * stage owns those, so libretro and SDL3 submit the same integers. The core's
 * output-stage state is never reimplemented or reset here; only the lifecycle
 * in libretro.c clears the adapter accumulator. */

#include "instance.h"
#include "audio.h"
#include "video.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* One process-wide audio state, owned entirely by this translation unit. The
 * lifecycle in libretro.c stays a thin delegation: it never reaches into these
 * fields. The interleaved scratch is only ever submitted to the frontend while
 * the callback runs; it is never read back. */
typedef struct twx_libretro_audio_state {
    int16_t pcm[TWX_LIBRETRO_AUDIO_CAPACITY];
    int16_t interleaved[TWX_LIBRETRO_AUDIO_CAPACITY * 2u];
    size_t count;
    bool stop_silence_submitted;
} twx_libretro_audio_state;

static twx_libretro_audio_state g_audio;

/* The per-profile stop-silence count selected at load. It defaults to the NTSC
 * 801 and becomes the PAL 808 when the loaded region is PAL. */
static unsigned stop_silence_frames = TWX_LIBRETRO_STOP_SILENCE_FRAMES;

/* Ceiling division: the per-frame sample bound used only for static asserts.
 * The emitted count is a floor, but a bound must round up so it can never be
 * exceeded. */
#define TWX_LIBRETRO_CEIL_DIV(units, step, denom)                             \
    ((((uint64_t)(units) * (uint64_t)(step)) + (uint64_t)(denom) - 1u) /       \
     (uint64_t)(denom))

/* Named no-sync ceiling oracles per domain. These mirror the core's own
 * per-domain bounds (src/audio_output.c) and pin the profile-derived pair to
 * the value this adapter's capacity was sized for. */
#define TWX_LIBRETRO_NTSC_NO_SYNC_CEILING 979u
#define TWX_LIBRETRO_PAL_NO_SYNC_CEILING 1087u

/* The presentation's running no-sync refusal bounds a span without a frame
 * boundary per domain. NTSC fires past 228 * 320 = 72,960 color clocks; at 528,000 units per
 * color clock and 39,375,000 units per output sample that is ceil() = 979.
 * PAL fires past 228 * 352 = 80,256 color clocks; at the public PAL pair
 * 528000/39015834 that is ceil() = 1,087. Both are strictly below the
 * capacity. */
_Static_assert(TWX_LIBRETRO_CEIL_DIV(TWX_NTSC_NO_SYNC_BOUND_CLOCKS,
                                     TWX_LIBRETRO_NTSC_RESAMPLE_STEP,
                                     TWX_LIBRETRO_NTSC_RESAMPLE_DENOMINATOR) ==
                       TWX_LIBRETRO_NTSC_NO_SYNC_CEILING &&
                   TWX_LIBRETRO_NTSC_NO_SYNC_CEILING <
                       TWX_LIBRETRO_AUDIO_CAPACITY,
               "the NTSC no-sync bound (979) must fit the audio accumulator");
_Static_assert(TWX_LIBRETRO_CEIL_DIV(TWX_PAL_NO_SYNC_BOUND_CLOCKS, TWX_AUDIO_RESAMPLE_STEP_PAL,
                                     TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                       TWX_LIBRETRO_PAL_NO_SYNC_CEILING &&
                   TWX_LIBRETRO_PAL_NO_SYNC_CEILING <
                       TWX_LIBRETRO_AUDIO_CAPACITY,
               "the PAL no-sync bound (1087) must fit the audio accumulator");

/* The startup bound is longer than one call, so there the chunk cap is what
 * ends a call that publishes nothing, and the cap's span must fit too. */
#define TWX_LIBRETRO_CALL_CLOCKS (TWX_LIBRETRO_MAX_CHUNKS * TWX_LIBRETRO_CHUNK)
_Static_assert(TWX_LIBRETRO_CEIL_DIV(TWX_LIBRETRO_CALL_CLOCKS,
                                     TWX_LIBRETRO_NTSC_RESAMPLE_STEP,
                                     TWX_LIBRETRO_NTSC_RESAMPLE_DENOMINATOR) ==
                       1080u &&
                   1080u < TWX_LIBRETRO_AUDIO_CAPACITY,
               "the NTSC per-call chunk cap (1080) must fit the audio accumulator");
_Static_assert(TWX_LIBRETRO_CEIL_DIV(TWX_LIBRETRO_CALL_CLOCKS,
                                     TWX_AUDIO_RESAMPLE_STEP_PAL,
                                     TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL) ==
                       1090u &&
                   1090u < TWX_LIBRETRO_AUDIO_CAPACITY,
               "the PAL per-call chunk cap (1090) must fit the audio accumulator");

/* The stop silence is memset into the interleaved scratch, which holds
 * TWX_LIBRETRO_AUDIO_CAPACITY stereo frames. Pin the bound so a future change
 * to the silence length cannot silently overflow the static buffer. */
_Static_assert(TWX_LIBRETRO_AUDIO_CAPACITY == 1152u &&
                   TWX_LIBRETRO_AUDIO_SCRATCH_MAX == 64u,
               "the accumulator and chunk scratch limits must remain pinned");
_Static_assert(TWX_LIBRETRO_STOP_SILENCE_FRAMES == 801u &&
                   TWX_LIBRETRO_STOP_SILENCE_FRAMES <= TWX_LIBRETRO_AUDIO_CAPACITY,
               "the stop silence must fit the interleaved buffer");
_Static_assert(TWX_LIBRETRO_STOP_SILENCE_FRAMES_PAL <= TWX_LIBRETRO_AUDIO_CAPACITY,
               "the PAL stop silence must fit the interleaved buffer");

/* Phase 60 selects the stop silence from the loaded region. PAL's floor at
 * 228 * 262 = 59,736 color clocks is 808 samples (distinct from the 809
 * ceiling bound owned by the core). Both profile counts fit the same scratch. */
_Static_assert(TWX_LIBRETRO_STOP_SILENCE_FRAMES_PAL == 808u &&
                   TWX_LIBRETRO_STOP_SILENCE_FRAMES_PAL <=
                       TWX_LIBRETRO_AUDIO_CAPACITY,
               "the PAL stop-silence count (808) must fit the accumulator");

bool twx_libretro_audio_accumulate(const int16_t *pcm, size_t count)
{
    if (!pcm && count)
        return false;
    if (count > TWX_LIBRETRO_AUDIO_SCRATCH_MAX)
        return false;
    if (count > TWX_LIBRETRO_AUDIO_CAPACITY - g_audio.count)
        return false;
    if (count != 0u)
        memcpy(g_audio.pcm + g_audio.count, pcm, count * sizeof(int16_t));
    g_audio.count += count;
    return true;
}

void twx_libretro_audio_submit_frame(void)
{
    size_t i;

    if (!g_instance.audio_batch_cb) {
        g_audio.count = 0;
        return;
    }
    for (i = 0; i < g_audio.count; ++i) {
        const int16_t sample = g_audio.pcm[i];

        g_audio.interleaved[2u * i] = sample;
        g_audio.interleaved[2u * i + 1u] = sample;
    }
    /* A short return is a frontend drop, not a core failure: ignore it. */
    (void)g_instance.audio_batch_cb(g_audio.interleaved, g_audio.count);
    g_audio.count = 0;
}

void twx_libretro_audio_select_region(twx_presentation_region region)
{
    stop_silence_frames = (region == TWX_PRESENTATION_PAL)
        ? TWX_LIBRETRO_STOP_SILENCE_FRAMES_PAL
        : TWX_LIBRETRO_STOP_SILENCE_FRAMES;
}

void twx_libretro_audio_submit_stop_silence(void)
{
    if (g_audio.stop_silence_submitted)
        return;
    g_audio.stop_silence_submitted = true;
    g_audio.count = 0;
    if (!g_instance.audio_batch_cb)
        return;
    memset(g_audio.interleaved, 0,
        stop_silence_frames * 2u * sizeof(int16_t));
    (void)g_instance.audio_batch_cb(g_audio.interleaved,
        stop_silence_frames);
}

void twx_libretro_audio_reset(bool full)
{
    g_audio.count = 0;
    g_audio.stop_silence_submitted = false;
    if (full) {
        /* A content reload must never resubmit the previous content's audio. */
        memset(g_audio.interleaved, 0, sizeof g_audio.interleaved);
    }
}

void twx_libretro_audio_discard(void)
{
    g_audio.count = 0;
}
