/* Real-module control-12 lane for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common and drives an
 * authored guest that latches AUDC0 = $0C at volume 8 (control 12) once during
 * setup and then runs a full 262-line frame kernel. Phase 38 retired the
 * audio-domain stop, so the adapter must run the guest indefinitely: the first
 * call anchors the presentation at the first qualified VSYNC fall and publishes
 * nothing, and each of the eight counted calls publishes exactly one complete
 * frame with one nonzero audio batch and no adapter diagnostic.
 *
 * The guest is hand-authored here and built through the shared validated
 * fixture builder; no assembler or emulator output contributes to the image.
 * The lane links the real SDL-free presentation source, so the adapter shape it
 * proves is the shipped one. The kernel is the full 262-line shape (3 VSYNC +
 * 38 VBLANK + 192 visible + 29 overscan) because the presentation publishes a
 * frame only when a completed frame reaches row >= 230 with 160*192 pixels
 * written; a shorter loop would publish zero frames and make the eight-frame
 * assertion dishonest. */

#include "harness_common.h"
#include "diagnostic_recipe_internal.h"
#include "presentation.h"
#include "video.h"

#include <stdio.h>
#include <string.h>

/* The counted window: eight publishing calls after the single anchor call. */
#define TWX_CONTROL_12_CALLS 8u

/* Setup, executed once: latch control 12 and volume 8. */
static const uint8_t control_12_setup[] = {
    0xa9u, 0x0cu, 0x85u, 0x15u, /* LDA #$0C; STA AUDC0 (control 12) */
    0xa9u, 0x08u, 0x85u, 0x19u  /* LDA #$08; STA AUDV0 (volume 8) */
};

/* The 262-line frame kernel: three VSYNC lines, 38 VBLANK lines, 192 visible
 * lines and 29 overscan lines. Each DEX/BNE loop keeps its LDX initializer so
 * the count cannot underflow. */
static const uint8_t control_12_kernel[] = {
    0xa9u, 0x02u, 0x85u, 0x00u, /* LDA #$02; STA VSYNC */
    0xa2u, 0x03u,              /* LDX #$03 */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* STA WSYNC; DEX; BNE */
    0xa9u, 0x00u, 0x85u, 0x00u, /* LDA #$00; STA VSYNC */
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x26u,              /* LDX #$26 (38) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu,
    0xa9u, 0x00u, 0x85u, 0x01u, /* LDA #$00; STA VBLANK */
    0xa2u, 0xc0u,              /* LDX #$C0 (192) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu, /* bare STA WSYNC visible loop */
    0xa9u, 0x02u, 0x85u, 0x01u, /* LDA #$02; STA VBLANK */
    0xa2u, 0x1du,              /* LDX #$1D (29) */
    0x85u, 0x02u, 0xcau, 0xd0u, 0xfbu
};

static const uint8_t control_12_reset_vector[] = {0x00u, 0xf0u};

/* Build the image with the program at offset 0 and the reset vector at $FFFC.
 * The trailing JMP returns to the kernel's first VSYNC write, not to the
 * setup, so AUDC0 and AUDV0 stay latched across every frame. */
static int build_control_12_image(uint8_t *image)
{
    uint8_t program[TWX_FIXTURE_ROM_SIZE];
    twx_fixture_layout layout;
    size_t length = 0u;
    uint16_t target;

    (void)memset(program, 0xeau, sizeof program);
    (void)memcpy(program + length, control_12_setup,
                 sizeof control_12_setup);
    length += sizeof control_12_setup;
    target = (uint16_t)(0xf000u + length);
    (void)memcpy(program + length, control_12_kernel,
                 sizeof control_12_kernel);
    length += sizeof control_12_kernel;
    program[length++] = 0x4cu;
    program[length++] = (uint8_t)(target & 0xffu);
    program[length++] = (uint8_t)(target >> 8u);

    layout.program.bytes = program;
    layout.program.offset = 0u;
    layout.program.length = length;
    layout.reset_vector.bytes = control_12_reset_vector;
    layout.reset_vector.offset = 0xffcu;
    layout.reset_vector.length = 2u;
    return twx_fixture_build_image(image, TWX_FIXTURE_ROM_SIZE, &layout) ==
           TWX_FIXTURE_BUILD_OK;
}

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

/* The anchor call: the first qualified VSYNC fall anchors the presentation and
 * publishes nothing, so the adapter submits a zero-geometry NULL frame, polls
 * input once and submits no audio at all. */
static void assert_anchor_call(const twx_harness_lib *api,
                               unsigned messages_after_load,
                               unsigned published_before)
{
    const unsigned before_video = twx_harness_rec.video_calls;
    const unsigned before_audio = twx_harness_rec.audio_calls;
    const unsigned before_batch = twx_harness_rec.audio_batch_calls;
    const unsigned before_poll = twx_harness_rec.input_poll_calls;

    twx_harness_begin_call();
    api->run();
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "the anchor call did not emit exactly one video callback");
    twx_harness_require(!twx_harness_rec.video_has_frame &&
                        twx_harness_rec.video_width == 0u &&
                        twx_harness_rec.video_height == 0u &&
                        twx_harness_rec.video_pitch == 0u,
        "the anchor call did not submit a zero-geometry NULL frame");
    twx_harness_require(twx_harness_rec.video_nonnull_calls == published_before,
        "the anchor call published a frame");
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "the anchor call did not poll input once");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "the anchor call used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch,
        "the anchor call submitted an audio batch");
    twx_harness_require(twx_harness_rec.message_count == messages_after_load,
        "the anchor call emitted an adapter diagnostic");
}

/* True when the last recorded batch carries at least one nonzero sample.
 * harness_common copies the batch, so "one nonzero audio batch" is a property
 * of the samples themselves, not of the frame count. */
static bool batch_has_nonzero_sample(void)
{
    unsigned i;

    for (i = 0u; i < 2u * twx_harness_rec.audio_batch_frames; ++i) {
        if (twx_harness_rec.audio_batch_data[i] != 0) {
            return true;
        }
    }
    return false;
}

/* Each counted call is the adapter's bounded 228-clock chunk loop, which breaks
 * at the first new frame boundary; the 262-line kernel publishes exactly one
 * frame per call, and that publication carries one nonzero audio batch. */
static void assert_publishing_call(const twx_harness_lib *api,
                                   unsigned messages_after_load)
{
    const unsigned before_video = twx_harness_rec.video_calls;
    const unsigned before_nonnull = twx_harness_rec.video_nonnull_calls;
    const unsigned before_audio = twx_harness_rec.audio_calls;
    const unsigned before_batch = twx_harness_rec.audio_batch_calls;
    const unsigned before_poll = twx_harness_rec.input_poll_calls;

    twx_harness_begin_call();
    api->run();
    twx_harness_require(twx_harness_rec.video_calls == before_video + 1u,
        "a counted call did not emit exactly one video callback");
    twx_harness_require(
        twx_harness_rec.video_nonnull_calls == before_nonnull + 1u,
        "a counted call did not publish exactly one new frame");
    twx_harness_require(twx_harness_rec.input_poll_calls == before_poll + 1u,
        "a counted call did not poll input once");
    twx_harness_require(twx_harness_rec.audio_calls == before_audio,
        "a counted call used the single-sample audio callback");
    twx_harness_require(twx_harness_rec.audio_batch_calls == before_batch + 1u,
        "a counted call did not submit exactly one audio batch");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow &&
                        twx_harness_rec.audio_batch_frames > 0u &&
                        batch_has_nonzero_sample(),
        "a counted call submitted no nonzero audio sample");
    twx_harness_require(twx_harness_rec.message_count == messages_after_load,
        "a counted call emitted an adapter diagnostic");
}

static int run_lane(const char *path)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    unsigned messages_after_load;
    unsigned published_before;
    unsigned batches_before;
    unsigned call;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    /* Answer the mapper option with the 4 KiB unbanked board before load. */
    twx_harness_option_mapper = "unbanked-4k";

    twx_harness_require(build_control_12_image(image),
        "control-12 fixture build failed");

    (void)memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "control-12 content load was refused");

    /* Baseline after load: the load-time mapper diagnostic is excluded so only
     * the run's own diagnostics are counted. */
    messages_after_load = twx_harness_rec.message_count;
    published_before = twx_harness_rec.video_nonnull_calls;

    assert_anchor_call(&api, messages_after_load, published_before);

    batches_before = twx_harness_rec.audio_batch_calls;
    for (call = 1u; call <= TWX_CONTROL_12_CALLS; ++call)
        assert_publishing_call(&api, messages_after_load);

    twx_harness_require(
        twx_harness_rec.video_nonnull_calls == published_before +
            TWX_CONTROL_12_CALLS,
        "the counted window did not publish eight frames");
    twx_harness_require(
        twx_harness_rec.audio_batch_calls == batches_before +
            TWX_CONTROL_12_CALLS,
        "the counted window did not submit eight audio batches");

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    (void)printf("LIBRETRO_TITLE_CONTROL_12_PASS: anchor=1 calls=%u frames=%u "
                 "audio_batches=%u\n",
                 (unsigned)TWX_CONTROL_12_CALLS,
                 (unsigned)TWX_CONTROL_12_CALLS,
                 (unsigned)TWX_CONTROL_12_CALLS);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        (void)fprintf(stderr, "usage: %s <twx_libretro.so>\n", argv[0]);
        return 2;
    }
    return run_lane(argv[1]);
}
