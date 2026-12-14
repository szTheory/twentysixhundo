/* Audio batch production for the twentysixhundo libretro core.
 *
 * This module owns one process-wide audio accumulator. After every successful
 * presentation consume the adapter appends exactly the mono floats the
 * presentation wrote for that chunk; at publication it converts the
 * accumulated samples once, duplicates each mono value into the left and right
 * interleaved channels, and submits exactly one int16 stereo batch whose
 * `frames` argument is the mono count. A call that publishes no frame submits
 * no audio. A terminal stop that publishes no frame submits one bounded
 * 801-frame zero batch and then nothing.
 *
 * The conversion is deliberately libm-free: the adapter's own translation units
 * use no C math header, and the release artifact contract requires libc.so.6 as
 * its only NEEDED entry. The presentation's resampler and DC blocker are never
 * reimplemented or reset here; only the lifecycle in libretro.c clears that
 * state. */

#include "instance.h"
#include "audio.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* One process-wide audio state, owned entirely by this translation unit. The
 * lifecycle in libretro.c stays a thin delegation: it never reaches into these
 * fields. The interleaved scratch is only ever submitted to the frontend while
 * the callback runs; it is never read back. */
typedef struct twx_libretro_audio_state {
    float pcm[TWX_LIBRETRO_AUDIO_CAPACITY];
    int16_t interleaved[TWX_LIBRETRO_AUDIO_CAPACITY * 2u];
    size_t count;
    bool stop_silence_submitted;
} twx_libretro_audio_state;

static twx_libretro_audio_state g_audio;

/* The presentation's own no-sync refusal fires at 228 * 320 = 72,960 color
 * clocks. Converted at 528,000 units per color clock and 39,375,000 units per
 * output sample that is 978 samples, strictly below the accumulator capacity,
 * so the worst bounded no-publish span always fits. */
_Static_assert((228u * 320u) * UINT64_C(528000) / UINT64_C(39375000) <
                   TWX_LIBRETRO_AUDIO_CAPACITY,
               "the no-sync bound must fit the audio accumulator");

/* The stop silence is memset into the interleaved scratch, which holds
 * TWX_LIBRETRO_AUDIO_CAPACITY stereo frames. Pin the bound so a future change
 * to the silence length cannot silently overflow the static buffer. */
_Static_assert(TWX_LIBRETRO_STOP_SILENCE_FRAMES <= TWX_LIBRETRO_AUDIO_CAPACITY,
               "the stop silence must fit the interleaved buffer");

int16_t twx_libretro_audio_int16(float value)
{
    int32_t rounded;

    /* The presentation emits 0.5*z with z clamped to [-1,1], so value is in
     * [-0.5, 0.5]. The negated comparisons also catch a non-finite value (NaN
     * compares false to both), replacing it before the integer cast, which
     * would otherwise be undefined behavior. */
    if (!(value > -0.5f))
        value = -0.5f;
    if (!(value < 0.5f))
        value = 0.5f;

    /* Round to nearest without libm. 32767 preserves the SDL3 float amplitude
     * (a native peak of +/-0.5 becomes +/-16384); 65535 would double it. */
    rounded = (int32_t)(value * 32767.0f + (value >= 0.0f ? 0.5f : -0.5f));
    if (rounded < -32768)
        rounded = -32768;
    if (rounded > 32767)
        rounded = 32767;
    return (int16_t)rounded;
}

bool twx_libretro_audio_accumulate(const float *pcm, size_t count)
{
    size_t i;

    if (!pcm && count)
        return false;
    if (count > TWX_LIBRETRO_AUDIO_SCRATCH_MAX)
        return false;
    if (count > TWX_LIBRETRO_AUDIO_CAPACITY - g_audio.count)
        return false;
    for (i = 0; i < count; ++i)
        g_audio.pcm[g_audio.count + i] = pcm[i];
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
        const int16_t sample = twx_libretro_audio_int16(g_audio.pcm[i]);

        g_audio.interleaved[2u * i] = sample;
        g_audio.interleaved[2u * i + 1u] = sample;
    }
    /* A short return is a frontend drop, not a core failure: ignore it. */
    (void)g_instance.audio_batch_cb(g_audio.interleaved, g_audio.count);
    g_audio.count = 0;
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
        TWX_LIBRETRO_STOP_SILENCE_FRAMES * 2u * sizeof(int16_t));
    (void)g_instance.audio_batch_cb(g_audio.interleaved,
        TWX_LIBRETRO_STOP_SILENCE_FRAMES);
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
