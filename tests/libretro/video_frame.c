/* Real-module video frame harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "frame-probe" guest and drives four retro_run calls. It asserts the
 * exact av_info contract, the real publication cadence (a NULL first call, two
 * publications, then a resubmission of the preserved front after a non-full
 * reset), the stable 160x192 XRGB8888 buffer at pitch 640, and that every
 * published row matches the independently derived frame_probe_expectations.h
 * run list resolved through twx_palette. The Phase 32 audio cadence is asserted
 * alongside it: the anchor and post-reset calls submit no audio batch, each
 * publication submits exactly one interleaved int16 stereo batch of the
 * silent guest's samples (non-zero frame count, L == R, all zero), and the
 * single-sample audio callback is never used.
 *
 * A live lockstep reference runs the same machine, fixture, all-zero input and
 * 228-by-352 chunk loop through its own twx_presentation_consume. The module
 * frame is compared with the reference by FNV-1a 64, so the picture is proven
 * against an independent computation, never a stored golden. Three named
 * controls reject a partial frame, a two-frame-per-call model and a wrong
 * parity hash. Two more lanes cover the RGB565 fallback: an RGB565-only
 * frontend receives the documented pitch-320 truncation of the same picture,
 * and a wrong truncation is rejected. */

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "frame_probe_expectations.h"
#include "presentation.h"
#include "video.h"

#include <stdio.h>
#include <string.h>

/* The chunk budget and outer cap are the adapter's, not a harness copy, so a
 * change to the adapter contract cannot leave the reference modelling a
 * different loop. */
#define TWX_CHUNK TWX_LIBRETRO_CHUNK
#define TWX_MAX_CHUNKS TWX_LIBRETRO_MAX_CHUNKS

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_reference {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
    uint64_t published_frames;
} twx_reference;

static void reference_create(twx_reference *ref, const uint8_t *image,
                             size_t size)
{
    memset(ref, 0, sizeof *ref);
    twx_harness_require(
        twx_machine_create(TWX_PROFILE_NTSC_COLOR, &ref->machine) == TWX_OK,
        "reference machine creation failed");
    twx_harness_require(
        twx_machine_load_cartridge(ref->machine, TWX_CART_UNBANKED_4K,
            image, size) == TWX_OK,
        "reference cartridge load failed");
}

static void reference_destroy(twx_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk and feed the raw span to its
 * own presentation. This mirrors the adapter loop's per-chunk work. */
static void reference_chunk(twx_reference *ref)
{
    twx_av_sample samples[TWX_CHUNK];
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input;

    memset(&input, 0, sizeof input);
    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = TWX_CHUNK;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

    twx_harness_require(
        twx_machine_advance(ref->machine, &input, TWX_CHUNK, &output,
            &result) == TWX_OK,
        "reference advance failed");
    ref->native_boundaries += result.observed_frame_boundaries;
    if (result.samples_written != 0u) {
        twx_harness_require(
            twx_presentation_consume(&ref->presentation, samples,
                result.samples_written),
            "reference presentation refused a span");
    }
}

/* One module-equivalent call: advance in bounded chunks and stop on the first
 * increase of the reference frames, presentation boundaries or native
 * boundaries. */
static void reference_run(twx_reference *ref)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        reference_chunk(ref);
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
    if (ref->presentation.frames != frames_before)
        ref->published_frames += ref->presentation.frames - frames_before;
}

/* The post-reset invariant subtracts the reference publication counter that is
 * cleared with the native-boundary counter, never the preserved frames
 * generation (subtracting the preserved generation from a cleared counter
 * would underflow unsigned). */
static void reference_check_invariant(const twx_reference *ref)
{
    twx_harness_require(ref->native_boundaries >= ref->published_frames,
        "reference native boundaries fell below published frames");
    twx_harness_require(ref->native_boundaries - ref->published_frames <= 1u,
        "reference native boundaries exceeded published frames by more than one");
}

static uint64_t fnv1a64(const void *data, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    size_t i;

    for (i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

/* ------------------------------------------------------------------------- */
/* Assertions                                                                */
/* ------------------------------------------------------------------------- */

static void assert_one_video(unsigned before_video, unsigned before_audio,
                             unsigned before_batch, unsigned audio_delta)
{
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "retro_run did not emit exactly one video callback");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "retro_run submitted an audio sample");
    twx_harness_require(twx_harness_rec.audio_batch_calls ==
                        before_batch + audio_delta,
        "retro_run audio batch delta differs from the expected cadence");
}

/* A publishing call submits exactly one batch of the silent guest's samples:
 * a non-zero frame count, no capture overflow, every left value equal to its
 * right, and every value zero because frame-probe writes no audio registers. */
static void assert_published_audio(void)
{
    size_t i;

    twx_harness_require(twx_harness_rec.audio_batch_frames > 0u,
        "a publishing call submitted an empty audio batch");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "the audio batch exceeded the capture buffer");
    for (i = 0; i < twx_harness_rec.audio_batch_frames; ++i) {
        twx_harness_require(twx_harness_rec.audio_batch_data[2u * i] ==
                            twx_harness_rec.audio_batch_data[2u * i + 1u],
            "an audio frame left value differs from its right value");
        twx_harness_require(twx_harness_rec.audio_batch_data[2u * i] == 0,
            "the silent frame-probe guest produced a non-zero audio sample");
    }
}

static void assert_frame_geometry(void)
{
    twx_harness_require(twx_harness_rec.video_has_frame,
        "expected a non-NULL frame");
    twx_harness_require(
        twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
        twx_harness_rec.video_height == TWX_HARNESS_FRAME_HEIGHT,
        "frame is not 160x192");
    twx_harness_require(twx_harness_rec.video_pitch ==
                        TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t),
        "frame pitch is not 640");
}

/* Every published row must equal the independently derived run list. The run
 * list is contiguous and covers the crop width exactly once, so a partial or
 * HBLANK-inclusive frame cannot satisfy this check. */
static void assert_expected_rows(const uint32_t *frame)
{
    const size_t run_count =
        sizeof twx_frame_probe_video_row / sizeof twx_frame_probe_video_row[0];
    unsigned cursor = 0u;
    size_t r;

    for (r = 0; r < run_count; ++r) {
        const twx_frame_probe_video_run *run = &twx_frame_probe_video_row[r];
        unsigned y;
        unsigned x;

        twx_harness_require(run->first_x == cursor,
            "expected run list has a gap or overlap");
        twx_harness_require(run->last_x >= run->first_x,
            "expected run is inverted");
        for (y = 0; y < TWX_FRAME_PROBE_ROWS; ++y) {
            for (x = run->first_x; x <= run->last_x; ++x) {
                twx_harness_require(
                    frame[y * TWX_FRAME_PROBE_CROP_WIDTH + x] ==
                        twx_palette(run->color_code),
                    "published row does not match the derived run list");
            }
        }
        cursor = (unsigned)run->last_x + 1u;
    }
    twx_harness_require(cursor == TWX_FRAME_PROBE_CROP_WIDTH,
        "expected run list does not cover the crop width");
}

/* ------------------------------------------------------------------------- */
/* Session                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_lane_capture {
    uint32_t frame[3][TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint64_t reference_hash[3];
    bool has_frame[3];
    unsigned call2_video_delta;
} twx_lane_capture;

static int run_lane(const char *path, twx_lane_capture *cap, bool announce)
{
    twx_harness_lib api;
    struct retro_system_av_info av;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_reference ref;
    const void *first_ptr;
    const void *second_ptr;
    unsigned before_video;
    unsigned before_audio;
    unsigned before_batch;
    unsigned nonnull;

    memset(cap, 0, sizeof *cap);

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    memset(&av, 0, sizeof av);
    api.get_system_av_info(&av);
    twx_harness_require(
        av.geometry.base_width == 160u && av.geometry.base_height == 192u &&
        av.geometry.max_width == 160u && av.geometry.max_height == 192u,
        "av_info geometry is not 160x192 base and max");
    twx_harness_require(av.geometry.aspect_ratio ==
            (float)TWX_DISPLAY_ASPECT_NUM / (float)TWX_DISPLAY_ASPECT_DEN,
        "av_info aspect ratio is not 4:3");
    twx_harness_require(av.timing.fps ==
            (double)TWX_NTSC_FRAME_RATE_NUM / (double)TWX_NTSC_FRAME_RATE_DEN,
        "av_info fps is not 59.922743");
    twx_harness_require(av.timing.sample_rate == 48000.0,
        "av_info sample rate is not 48000 Hz");

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");
    reference_create(&ref, image, sizeof image);

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "frame-probe content load was refused");

    twx_harness_require(
        twx_harness_rec.pixel_format_request_count >= 1u &&
        twx_harness_rec.pixel_format_requests[0] ==
            (unsigned)RETRO_PIXEL_FORMAT_XRGB8888,
        "the first pixel-format request was not XRGB8888");

    /* Call 1: the first qualified fall anchors the frame but does not publish,
     * so the adapter submits a zero-geometry NULL and no audio. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 0u);
    twx_harness_require(!twx_harness_rec.video_has_frame &&
                        twx_harness_rec.video_width == 0u &&
                        twx_harness_rec.video_height == 0u &&
                        twx_harness_rec.video_pitch == 0u,
        "call 1 did not submit a zero-geometry NULL frame");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull,
        "call 1 submitted a non-NULL frame before the first publication");
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 0u,
        "the reference published on call 1");
    reference_check_invariant(&ref);

    /* Call 2: the first publication. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 1u);
    assert_published_audio();
    assert_frame_geometry();
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull + 1u,
        "call 2 did not submit a non-NULL frame");
    memcpy(cap->frame[0], twx_harness_rec.video_argb, sizeof cap->frame[0]);
    cap->has_frame[0] = true;
    first_ptr = twx_harness_rec.video_data;
    assert_expected_rows(cap->frame[0]);
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 1u,
        "the reference did not reach one publication after call 2");
    cap->reference_hash[0] =
        fnv1a64(ref.presentation.pixels, sizeof twx_harness_rec.video_argb);
    twx_harness_require(cap->reference_hash[0] ==
                        fnv1a64(cap->frame[0], sizeof cap->frame[0]),
        "the call-2 frame differs from the live reference");
    cap->call2_video_delta = twx_harness_rec.video_calls - before_video;
    reference_check_invariant(&ref);

    /* Call 3: the second publication from the same stable front. The uniform
     * guest makes the bytes identical; the pointer identity is the stability
     * proof and the reference publication count proves the frame is new. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 1u);
    assert_published_audio();
    assert_frame_geometry();
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull + 1u,
        "call 3 did not submit a non-NULL frame");
    memcpy(cap->frame[1], twx_harness_rec.video_argb, sizeof cap->frame[1]);
    cap->has_frame[1] = true;
    second_ptr = twx_harness_rec.video_data;
    twx_harness_require(second_ptr == first_ptr,
        "call 3 changed the stable frame pointer");
    twx_harness_require(memcmp(cap->frame[1], cap->frame[0],
                               sizeof cap->frame[0]) == 0,
        "call 3 changed the published bytes");
    assert_expected_rows(cap->frame[1]);
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 2u,
        "the reference did not reach two publications after call 3");
    cap->reference_hash[1] =
        fnv1a64(ref.presentation.pixels, sizeof twx_harness_rec.video_argb);
    twx_harness_require(cap->reference_hash[1] ==
                        fnv1a64(cap->frame[1], sizeof cap->frame[1]),
        "the call-3 frame differs from the live reference");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == 2u,
        "calls 1-3 did not submit exactly two non-NULL frames");
    reference_check_invariant(&ref);

    /* A non-full machine reset preserves the stable published front on both
     * sides; the reference clears its native-boundary and publication counters
     * together while keeping its frames generation. */
    api.reset();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(twx_machine_reset(ref.machine) == TWX_OK,
        "reference machine reset failed");
    twx_presentation_reset(&ref.presentation);
    ref.native_boundaries = 0u;
    ref.published_frames = 0u;

    /* Call 4: the preserved front is resubmitted with no new publication. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 0u);
    assert_frame_geometry();
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull + 1u,
        "call 4 did not resubmit the preserved front");
    twx_harness_require(twx_harness_rec.video_data == second_ptr,
        "call 4 changed the preserved frame pointer");
    twx_harness_require(memcmp(twx_harness_rec.video_argb, cap->frame[1],
                               sizeof cap->frame[1]) == 0,
        "call 4 resubmitted different bytes");
    memcpy(cap->frame[2], twx_harness_rec.video_argb, sizeof cap->frame[2]);
    cap->has_frame[2] = true;
    assert_expected_rows(cap->frame[2]);
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 2u,
        "the reference publication generation changed on the resubmission call");
    cap->reference_hash[2] =
        fnv1a64(ref.presentation.pixels, sizeof twx_harness_rec.video_argb);
    twx_harness_require(cap->reference_hash[2] ==
                        fnv1a64(cap->frame[2], sizeof cap->frame[2]),
        "the resubmitted frame differs from the live reference");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == 3u,
        "the four calls did not submit exactly three non-NULL frames");
    reference_check_invariant(&ref);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (announce) {
        (void)printf(
            "LIBRETRO_VIDEO_FRAME_PASS hash=%016llx reference_frames=%llu "
            "native_boundaries=%llu published_frames=%llu\n",
            (unsigned long long)cap->reference_hash[1],
            (unsigned long long)ref.presentation.frames,
            (unsigned long long)ref.native_boundaries,
            (unsigned long long)ref.published_frames);
    }
    reference_destroy(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* RGB565 fallback lane                                                      */
/* ------------------------------------------------------------------------- */

typedef struct twx_rgb565_capture {
    uint16_t frame[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint32_t reference_argb[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    bool has_frame;
} twx_rgb565_capture;

/* The documented high-bit truncation: red from bits 23..19, green from 15..10,
 * blue from 7..3, high byte ignored. Shared by the module and this lane so the
 * comparison is the contract, not a captured golden. */
static uint16_t rgb565_from_argb(uint32_t pixel)
{
    uint16_t red = (uint16_t)((pixel >> 19) & 0x1Fu);
    uint16_t green = (uint16_t)((pixel >> 10) & 0x3Fu);
    uint16_t blue = (uint16_t)((pixel >> 3) & 0x1Fu);

    return (uint16_t)((red << 11) | (green << 5) | blue);
}

/* A deliberately wrong conversion with red and blue swapped. The control
 * requires this to disagree with the module frame. */
static uint16_t rgb565_wrong_truncation(uint32_t pixel)
{
    uint16_t red = (uint16_t)((pixel >> 19) & 0x1Fu);
    uint16_t green = (uint16_t)((pixel >> 10) & 0x3Fu);
    uint16_t blue = (uint16_t)((pixel >> 3) & 0x1Fu);

    return (uint16_t)((blue << 11) | (green << 5) | red);
}

/* The documented literal cross-check. This catches a channel-order mistake
 * even if the module and the lane shared a conversion bug. */
static void assert_rgb565_literals(void)
{
    twx_harness_require(rgb565_from_argb(0xff000000u) == 0x0000u,
        "RGB565 literal cross-check failed for 0xff000000");
    twx_harness_require(rgb565_from_argb(0xffe0e0e0u) == 0xE71Cu,
        "RGB565 literal cross-check failed for 0xffe0e0e0");
    twx_harness_require(rgb565_from_argb(0xffb09040u) == 0xB488u,
        "RGB565 literal cross-check failed for 0xffb09040");
    twx_harness_require(rgb565_from_argb(0xffc07848u) == 0xC3C9u,
        "RGB565 literal cross-check failed for 0xffc07848");
    twx_harness_require(rgb565_from_argb(0xfff0ffa0u) == 0xF7F4u,
        "RGB565 literal cross-check failed for 0xfff0ffa0");
}

static void assert_rgb565_frame(const twx_reference *ref,
                                twx_rgb565_capture *cap)
{
    uint16_t expected[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    size_t i;

    twx_harness_require(twx_harness_rec.video_has_frame,
        "expected a non-NULL RGB565 frame");
    twx_harness_require(
        twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
        twx_harness_rec.video_height == TWX_HARNESS_FRAME_HEIGHT,
        "RGB565 frame is not 160x192");
    twx_harness_require(twx_harness_rec.video_pitch ==
                        TWX_HARNESS_FRAME_WIDTH * sizeof(uint16_t),
        "RGB565 frame pitch is not 320");
    for (i = 0; i < TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT; ++i)
        expected[i] = rgb565_from_argb(ref->presentation.pixels[i]);
    twx_harness_require(
        memcmp(expected, twx_harness_rec.video_rgb565, sizeof expected) == 0,
        "RGB565 frame differs from the documented truncation");
    memcpy(cap->frame, twx_harness_rec.video_rgb565, sizeof cap->frame);
    memcpy(cap->reference_argb, ref->presentation.pixels,
        sizeof cap->reference_argb);
    cap->has_frame = true;
}

static int run_rgb565_lane(const char *path, twx_rgb565_capture *cap,
                           bool announce)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_reference ref;
    unsigned before_video;
    unsigned before_audio;
    unsigned before_batch;
    unsigned nonnull;

    memset(cap, 0, sizeof *cap);
    assert_rgb565_literals();

    /* This frontend refuses XRGB8888 and accepts only RGB565. */
    twx_harness_pixel_format_accept = RETRO_PIXEL_FORMAT_RGB565;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");
    reference_create(&ref, image, sizeof image);

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "RGB565 frontend content load was refused");

    twx_harness_require(
        twx_harness_rec.pixel_format_request_count == 2u &&
        twx_harness_rec.pixel_format_requests[0] ==
            (unsigned)RETRO_PIXEL_FORMAT_XRGB8888 &&
        twx_harness_rec.pixel_format_requests[1] ==
            (unsigned)RETRO_PIXEL_FORMAT_RGB565,
        "the RGB565 lane did not request XRGB8888 then RGB565");

    /* Call 1: the first qualified fall anchors but does not publish. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 0u);
    twx_harness_require(!twx_harness_rec.video_has_frame &&
                        twx_harness_rec.video_width == 0u &&
                        twx_harness_rec.video_height == 0u &&
                        twx_harness_rec.video_pitch == 0u,
        "call 1 did not submit a zero-geometry NULL frame");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull,
        "call 1 submitted a non-NULL frame before the first publication");
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 0u,
        "the reference published on call 1");

    /* Call 2: the first publication, converted to RGB565. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 1u);
    assert_published_audio();
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull + 1u,
        "call 2 did not submit a non-NULL RGB565 frame");
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 1u,
        "the reference did not reach one publication after call 2");
    assert_rgb565_frame(&ref, cap);

    /* Call 3: the second publication from the same stable front. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 1u);
    assert_published_audio();
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull + 1u,
        "call 3 did not submit a non-NULL RGB565 frame");
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 2u,
        "the reference did not reach two publications after call 3");
    assert_rgb565_frame(&ref, cap);

    /* A non-full reset preserves the stable front on both sides. */
    api.reset();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(twx_machine_reset(ref.machine) == TWX_OK,
        "reference machine reset failed");
    twx_presentation_reset(&ref.presentation);
    ref.native_boundaries = 0u;
    ref.published_frames = 0u;

    /* Call 4: the preserved front is resubmitted as RGB565. */
    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_batch = twx_harness_rec.audio_batch_calls;
    nonnull = twx_harness_rec.video_nonnull_calls;
    api.run();
    assert_one_video(before_video, before_audio, before_batch, 0u);
    twx_harness_require(twx_harness_rec.video_nonnull_calls == nonnull + 1u,
        "call 4 did not resubmit the preserved front as RGB565");
    reference_run(&ref);
    twx_harness_require(ref.presentation.frames == 2u,
        "the reference publication generation changed on the resubmission call");
    assert_rgb565_frame(&ref, cap);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (announce)
        (void)printf("LIBRETRO_VIDEO_RGB565_PASS requests=2 pitch=320\n");

    reference_destroy(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named negative controls                                                   */
/* ------------------------------------------------------------------------- */

static int run_control_rgb565_wrong_truncation(const char *path)
{
    twx_rgb565_capture cap;
    uint16_t wrong[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    size_t i;

    if (run_rgb565_lane(path, &cap, false) != 0)
        return 1;
    twx_harness_require(cap.has_frame, "the RGB565 lane produced no frame");
    for (i = 0; i < TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT; ++i)
        wrong[i] = rgb565_wrong_truncation(cap.reference_argb[i]);
    if (memcmp(wrong, cap.frame, sizeof wrong) == 0) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a wrong RGB565 truncation was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_VIDEO_RGB565_WRONG_TRUNCATION_PASS\n");
    return 0;
}

static int run_control_partial(const char *path)
{
    twx_lane_capture cap;
    uint32_t corrupt[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint64_t hash;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    memcpy(corrupt, cap.frame[0], sizeof corrupt);
    /* Truncate the frame by clearing the final row. A partial or
     * HBLANK-inclusive row must not pass as the complete picture. */
    memset(corrupt +
               (TWX_HARNESS_FRAME_HEIGHT - 1u) * TWX_HARNESS_FRAME_WIDTH,
           0, TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t));
    hash = fnv1a64(corrupt, sizeof corrupt);
    if (hash == cap.reference_hash[0]) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a partial frame was accepted as parity\n");
        return 1;
    }
    (void)printf("LIBRETRO_VIDEO_FRAME_PARTIAL_PASS\n");
    return 0;
}

/* After the first publication, a reference loop that ignores the early stop
 * publishes at least two frames within two 320-line frame budgets. The real
 * adapter's corresponding call must still have emitted exactly one video
 * callback, so the early stop (not the cap) is what bounds publication. */
static int run_control_two_frames(const char *path)
{
    twx_lane_capture cap;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_reference ref;
    uint64_t before;
    uint64_t after;
    unsigned calls = 0u;
    unsigned chunk;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    twx_harness_require(cap.call2_video_delta == 1u,
        "the module call 2 emitted more than one video callback");

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");
    reference_create(&ref, image, sizeof image);
    while (ref.presentation.frames == 0u) {
        reference_run(&ref);
        if (++calls > 8u)
            twx_harness_require(false,
                "the reference never published a first frame");
    }
    before = ref.presentation.frames;
    for (chunk = 0; chunk < 2u * 320u; ++chunk)
        reference_chunk(&ref);
    after = ref.presentation.frames;
    reference_destroy(&ref);

    if (after - before < 2u) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: the reference published fewer than two frames in two 320-line frame budgets\n");
        return 1;
    }
    (void)printf("LIBRETRO_VIDEO_FRAME_TWO_FRAMES_PASS\n");
    return 0;
}

static int run_control_wrong_hash(const char *path)
{
    twx_lane_capture cap;
    uint32_t corrupt[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint64_t hash;

    if (run_lane(path, &cap, false) != 0)
        return 1;
    memcpy(corrupt, cap.frame[0], sizeof corrupt);
    /* Flip one expected pixel before hashing; the comparison must reject it. */
    corrupt[0] ^= 1u;
    hash = fnv1a64(corrupt, sizeof corrupt);
    if (hash == cap.reference_hash[0]) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a wrong parity hash was accepted\n");
        return 1;
    }
    (void)printf("LIBRETRO_VIDEO_FRAME_WRONG_HASH_PASS\n");
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *control = NULL;
    twx_lane_capture cap;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--control") == 0 && i + 1 < argc) {
            control = argv[++i];
        } else if (!path) {
            path = argv[i];
        } else {
            (void)fprintf(stderr,
                "usage: %s [--control <case>] <twx_libretro.so>\n", argv[0]);
            return 2;
        }
    }
    if (!path) {
        (void)fprintf(stderr,
            "usage: %s [--control <case>] <twx_libretro.so>\n", argv[0]);
        return 2;
    }

    if (control) {
        if (strcmp(control, "partial") == 0)
            return run_control_partial(path);
        if (strcmp(control, "two-frames") == 0)
            return run_control_two_frames(path);
        if (strcmp(control, "wrong-hash") == 0)
            return run_control_wrong_hash(path);
        if (strcmp(control, "rgb565") == 0) {
            twx_rgb565_capture cap;
            return run_rgb565_lane(path, &cap, true);
        }
        if (strcmp(control, "rgb565-wrong-truncation") == 0)
            return run_control_rgb565_wrong_truncation(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    return run_lane(path, &cap, true);
}
