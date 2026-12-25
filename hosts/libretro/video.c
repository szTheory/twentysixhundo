/* Bounded video frame production for the twentysixhundo libretro core.
 *
 * This module owns the adapter-side video state and the single bounded advance
 * loop. Each retro_run advances the native machine in TWX_LIBRETRO_CHUNK
 * color-clock chunks, feeds the raw samples to the SDL-free presentation
 * module (compiled into this target from hosts/sdl3/presentation.c), reads the
 * core int16 audio accessor after each consume, and stops at the first new
 * complete frame or frame boundary. At most one frame is submitted per call,
 * and only the presentation's stable published front is ever submitted: the
 * in-progress assembly array is never named here.
 *
 * The loop is bounded twice: TWX_LIBRETRO_MAX_CHUNKS is the outer cap, and the
 * presentation itself refuses a span once clocks_since_sync exceeds the
 * selected region's bound: 72,960 clocks for NTSC or 80,256 for PAL. A guest that never asserts
 * VSYNC therefore stops at the presentation refusal before the cap is reached;
 * the refusal is a fatal bounded stop, never a retry. There is no sleep, host
 * clock read or self-pacing call anywhere in this file or the presentation. */

#include "instance.h"
#include "video.h"
#include "audio.h"
#include "presentation.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* One process-wide video state, owned entirely by this translation unit. The
 * lifecycle in libretro.c stays a thin delegation: it never reaches into these
 * fields. The rgb565 buffer is the converted fallback frame submitted when the
 * frontend refuses XRGB8888. */
typedef struct twx_libretro_video_state {
    twx_presentation presentation;
    /* Sized for the larger PAL crop so a 160x228 frame never overflows; the
     * submitted height is always the loaded row's crop height. */
    uint16_t rgb565[TWX_HOST_WIDTH * TWX_PRESENTATION_MAX_HEIGHT];
    enum retro_pixel_format pixel_format;
    uint64_t native_boundaries;
    /* The presentation's complete-frame generation captured at the last reset.
     * native_boundaries is cleared on every reset while the presentation
     * deliberately preserves frames, so the documented difference invariant
     * must be measured against frames published since this baseline. */
    uint64_t frames_base;
    uint64_t guest_cc;
    bool last_frame_valid;
    bool stopped;
    /* Set by a successful restore: the native machine's guest clock jumped
     * back, so the next advance re-anchors instead of comparing against the
     * continuous-session clock. */
    bool guest_clock_pending;
    int stop_reason;
    unsigned last_chunk_count;
} twx_libretro_video_state;

static twx_libretro_video_state g_video;

bool twx_libretro_video_negotiate_format(void)
{
    enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;

    /* XRGB8888 is requested first. Only when the frontend refuses it is the
     * RGB565 fallback requested. The accepted format is stored once at load
     * and never changed during a run. */
    if (g_instance.environ_cb &&
        g_instance.environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
        g_video.pixel_format = format;
        return true;
    }
    format = RETRO_PIXEL_FORMAT_RGB565;
    if (g_instance.environ_cb &&
        g_instance.environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
        g_video.pixel_format = format;
        return true;
    }
    return false;
}

void twx_libretro_rgb565_convert(const uint32_t *src, uint16_t *dst,
    unsigned height)
{
    size_t i;

    /* High-bit truncation with the high byte ignored: red from bits 23..19,
     * green from 15..10, blue from 7..3. No rounding, dithering or channel
     * reorder is applied. The height is the loaded row's crop height. */
    for (i = 0; i < (size_t)TWX_HOST_WIDTH * height; ++i) {
        uint32_t pixel = src[i];
        uint16_t red = (uint16_t)((pixel >> 19) & 0x1Fu);
        uint16_t green = (uint16_t)((pixel >> 10) & 0x3Fu);
        uint16_t blue = (uint16_t)((pixel >> 3) & 0x1Fu);

        dst[i] = (uint16_t)((red << 11) | (green << 5) | blue);
    }
}

void twx_libretro_video_stop(int reason)
{
    char text[TWX_LIBRETRO_MESSAGE_CAPACITY];

    if (g_video.stopped)
        return;
    g_video.stopped = true;
    g_video.stop_reason = reason;
    /* Fixed literal text, numeric counters only, no path or content bytes. The
     * field names are parsed by the fallback lane. `published_frames=` reports
     * complete frames published since the last reset, the reset-relative
     * counter the documented native-boundary difference invariant is stated
     * against. */
    (void)snprintf(text, sizeof text,
        "twentysixhundo: video stopped reason=%d chunks=%u "
        "native_boundaries=%llu published_frames=%llu",
        reason, g_video.last_chunk_count,
        (unsigned long long)g_video.native_boundaries,
        (unsigned long long)(g_video.presentation.frames - g_video.frames_base));
    twx_libretro_emit_message(text, RETRO_LOG_ERROR);
}

void twx_libretro_video_submit(void)
{
    const twx_presentation_row *row;

    if (!g_instance.video_cb)
        return;
    /* Resolve the loaded region's row and submit its crop. The row is the one
     * declaration of the per-profile geometry and pitch, so a PAL frame is
     * submitted at 160x228 rather than truncated to the NTSC 192 rows. A NULL
     * row is a fail-closed refusal, never a submit of unvalidated geometry. */
    row = twx_presentation_row_for_region(
        (twx_presentation_region)g_video.presentation.region);
    if (!row) {
        twx_libretro_video_stop(TWX_VIDEO_STOP_PRESENTATION_REFUSED);
        return;
    }
    if (g_video.pixel_format == RETRO_PIXEL_FORMAT_RGB565) {
        /* Convert the stable published front into the file-scope RGB565 buffer
         * and submit it packed at the crop width. */
        twx_libretro_rgb565_convert(g_video.presentation.pixels, g_video.rgb565,
            row->crop_height);
        g_instance.video_cb(g_video.rgb565, row->crop_width, row->crop_height,
            row->crop_width * sizeof(uint16_t));
        return;
    }
    /* The stable published front only, packed at the crop width. */
    g_instance.video_cb(g_video.presentation.pixels, row->crop_width,
        row->crop_height, row->crop_width * sizeof(uint32_t));
}

void twx_libretro_video_select_palette(twx_palette_id id)
{
    /* The presentation state is static to this translation unit. The selection
     * rebuilds palette[] only; it does not touch the machine, the published
     * front or the frame counters. */
    twx_presentation_select_palette(&g_video.presentation, id);
}

void twx_libretro_video_select_region(twx_presentation_region region)
{
    /* Selecting the region resets assembly and blanks the working and published
     * planes for the selected crop, so a PAL machine assembles 160x228. */
    twx_presentation_select_region(&g_video.presentation, region);
}

void twx_libretro_video_reset(bool full)
{
    /* A native lifecycle operation invalidates assembly but preserves the
     * complete front image and its publication generation. Capture that
     * preserved generation so the difference invariant below stays
     * reset-relative: native_boundaries is cleared here while frames is not. */
    twx_presentation_reset(&g_video.presentation);
    /* The audio accumulator and stop flag live in the same lifecycle funnel as
     * the video state, so init, machine reset, unload and deinit all clear
     * them; only a full reset also zeroes the interleaved scratch. */
    twx_libretro_audio_reset(full);
    g_video.native_boundaries = 0;
    g_video.frames_base = g_video.presentation.frames;
    g_video.guest_cc = 0;
    g_video.stopped = false;
    g_video.guest_clock_pending = false;
    g_video.stop_reason = 0;
    g_video.last_chunk_count = 0;
    if (full) {
        /* A content reload must never resubmit the previous content's frame. */
        memset(g_video.rgb565, 0, sizeof g_video.rgb565);
        g_video.pixel_format = RETRO_PIXEL_FORMAT_0RGB1555;
        g_video.last_frame_valid = false;
    }
}

bool twx_libretro_video_is_stopped(void)
{
    return g_video.stopped;
}

void twx_libretro_video_mark_restored(void)
{
    /* The restore already applied the machine state; only the cached clock and
     * the stopped latch are adapter bookkeeping. A restore is not a lifecycle
     * reset, so the presentation and the published front are preserved. */
    g_video.guest_clock_pending = true;
    g_video.stopped = false;
    g_video.stop_reason = 0;
}

void twx_libretro_video_run(const twx_input *input)
{
    const uint64_t frames_before = g_video.presentation.frames;
    const uint64_t pres_bounds_before = g_video.presentation.boundaries;
    const uint64_t native_before = g_video.native_boundaries;
    unsigned chunk;

    g_video.last_chunk_count = 0;
    if (g_video.stopped)
        return;
    /* A stopped call above submitted no audio and accumulated none; clear any
     * stale count so this call starts from zero, exactly like the reference. */
    twx_libretro_audio_discard();

    for (chunk = 0; chunk < TWX_LIBRETRO_MAX_CHUNKS; ++chunk) {
        twx_av_sample samples[TWX_LIBRETRO_CHUNK];
        twx_output_buffers output;
        twx_advance_result result;

        output.samples = samples;
        output.capacity_color_clocks = TWX_LIBRETRO_CHUNK;
        output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
        memset(&result, 0, sizeof result);

        /* The caller's snapshot is held for the whole call: the machine copies
         * the seven booleans on every advance and retains no pointer. */
        if (twx_machine_advance(g_instance.machine, input,
                TWX_LIBRETRO_CHUNK, &output, &result) != TWX_OK) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_ADVANCE_FAILED);
            break;
        }
        ++g_video.last_chunk_count;

        /* Fail-closed oracle checks mirroring the SDL3 host. After a restore the
         * machine's clock jumped back, so the first advance accepts any clock
         * at or past the consumed span and re-anchors instead of comparing
         * against the continuous-session clock. */
        if (result.requested_color_clocks != TWX_LIBRETRO_CHUNK ||
            result.consumed_color_clocks > TWX_LIBRETRO_CHUNK ||
            (!g_video.guest_clock_pending &&
             g_video.guest_cc > UINT64_MAX - result.consumed_color_clocks) ||
            (g_video.guest_clock_pending
                 ? result.guest_color_clock_after < result.consumed_color_clocks
                 : result.guest_color_clock_after !=
                       g_video.guest_cc + result.consumed_color_clocks) ||
            result.samples_written != result.consumed_color_clocks ||
            result.valid_channels !=
                (TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_ORACLE_MISMATCH);
            break;
        }
        g_video.guest_cc = result.guest_color_clock_after;
        g_video.guest_clock_pending = false;

        if (g_video.native_boundaries >
            UINT64_MAX - result.observed_frame_boundaries) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_ORACLE_MISMATCH);
            break;
        }
        g_video.native_boundaries += result.observed_frame_boundaries;

        /* Any refusal, including the selected region's no-sync bound, is fatal: the
         * presentation may already have advanced partial state. */
        if (result.samples_written) {
            int16_t pcm[TWX_LIBRETRO_AUDIO_SCRATCH_MAX];
            size_t pcm_count = 0u;

            if (!twx_presentation_consume(&g_video.presentation, samples,
                    result.samples_written)) {
                twx_libretro_video_stop(TWX_VIDEO_STOP_PRESENTATION_REFUSED);
                break;
            }
            /* Read the core accessor after the video consume. It returns only
             * this chunk's mono samples; a refusal (a count above the local
             * scratch) is a bounded adapter stop, not a buffer write. */
            if (twx_machine_audio_read(g_instance.machine, pcm,
                    TWX_LIBRETRO_AUDIO_SCRATCH_MAX, &pcm_count, NULL) !=
                TWX_OK) {
                twx_libretro_video_stop(TWX_VIDEO_STOP_AUDIO_OVERFLOW);
                break;
            }
            if (!twx_libretro_audio_accumulate(pcm, pcm_count)) {
                twx_libretro_video_stop(TWX_VIDEO_STOP_AUDIO_OVERFLOW);
                break;
            }
        }

        if (g_video.native_boundaries < g_video.presentation.boundaries ||
            g_video.native_boundaries - g_video.presentation.boundaries > 1) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_BOUNDARY_INVARIANT);
            break;
        }

        /* The documented invariant compares native boundaries against complete
         * assembled frames published since the last reset, not only the
         * presentation's boundary counter. A guest can qualify VSYNC falls
         * without ever completing the selected region's cropped frame; then presentation.boundaries
         * rises with native_boundaries, so the check above stays at zero while
         * native_boundaries grows once per call. Compare against the
         * reset-relative publication count (frames_base was captured in the
         * reset) and fail closed when the documented difference is exceeded. */
        if (g_video.native_boundaries >
            (g_video.presentation.frames - g_video.frames_base) + 1u) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_BOUNDARY_INVARIANT);
            break;
        }

        if (result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION ||
            result.stop_reason == TWX_STOP_GUEST_FAULT) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_GUEST_STOPPED);
            break;
        }
        if (result.consumed_color_clocks == 0) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_NO_PROGRESS);
            break;
        }
        if (result.consumed_color_clocks != TWX_LIBRETRO_CHUNK) {
            twx_libretro_video_stop(TWX_VIDEO_STOP_ORACLE_MISMATCH);
            break;
        }

        /* Stop on the first increase of any counter: this early break, not the
         * chunk size, keeps publication to at most one frame per call. */
        if (g_video.presentation.frames != frames_before ||
            g_video.presentation.boundaries != pres_bounds_before ||
            g_video.native_boundaries != native_before)
            break;
    }

    /* Exactly one video callback per non-stopped call. A new complete frame is
     * submitted and counted; otherwise the last stable frame is resubmitted;
     * otherwise NULL with zero geometry tells the frontend no frame exists.
     * Audio follows the same four ordered cases: a publishing call submits one
     * PCM batch and no silence; a stopped call publishes video exactly as
     * before and then submits the one-shot stop silence; a non-stopped call
     * that publishes no frame discards its accumulator and submits no audio. */
    if (g_video.presentation.frames != frames_before) {
        g_video.last_frame_valid = true;
        twx_libretro_video_submit();
        twx_libretro_audio_submit_frame();
    } else if (g_video.stopped) {
        if (g_video.last_frame_valid) {
            twx_libretro_video_submit();
        } else if (g_instance.video_cb) {
            g_instance.video_cb(NULL, 0, 0, 0);
        }
        twx_libretro_audio_submit_stop_silence();
    } else if (g_video.last_frame_valid) {
        twx_libretro_video_submit();
        twx_libretro_audio_discard();
    } else {
        if (g_instance.video_cb)
            g_instance.video_cb(NULL, 0, 0, 0);
        twx_libretro_audio_discard();
    }
}
