/* Real-module reset contract harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "input-probe" guest and drives retro_run calls with a scripted
 * RetroPad state. It proves the INPUT-02 boundary between the guest console
 * Reset switch and the host hard reset:
 *
 *   - pressing START sets only the guest SWCHB D0 switch: the published frame
 *     paints START's derived code and the frame counter at $8B keeps rising
 *     (it never restarts), so the region-4 counter and whole-frame parity
 *     against the never-reset reference witness a reboot;
 *   - retro_reset performs the native hard reset: every one of the reference's
 *     128 RIOT RAM bytes is zero immediately after the call, the reset vector
 *     re-runs (the sentinel is rewritten at boot), and $8B restarts below its
 *     pre-reset value;
 *   - the module's post-START and post-reset frames both match a live lockstep
 *     reference that is reset only when the module is, so neither path can
 *     silently become the other.
 *
 * The live reference runs the same machine, fixture, held snapshot and
 * 228-by-352 chunk loop through its own twx_presentation_consume. The module
 * frame is compared with the reference by FNV-1a 64, so the picture is proven
 * against an independent computation, never a stored golden. The reference's
 * own RIOT RAM is the independent counter and sentinel oracle; the module's
 * RAM is never read (there is no memory API and the lifecycle lane asserts the
 * stubs stay NULL/0).
 *
 * The named start-reboots control builds the plausible wrong adapter that
 * resets the reference whenever START is scripted and fails closed only if the
 * module's post-START frame matches that reboot model. */

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "input_probe_expectations.h"
#include "presentation.h"
#include "video.h"

#include <stdio.h>
#include <string.h>

/* The chunk budget and outer cap are the adapter's, not a harness copy, so a
 * change to the adapter contract cannot leave the reference modelling a
 * different loop. */
#define TWX_CHUNK TWX_LIBRETRO_CHUNK
#define TWX_MAX_CHUNKS TWX_LIBRETRO_MAX_CHUNKS

/* Each phase drives eight calls. The first call anchors the presentation and
 * each later call publishes exactly one frame, so eight calls grow the guest
 * frame counter well clear of zero. */
#define TWX_RESET_PHASE_CALLS 8u

/* A hard reset clears the full RIOT RAM through the public API. */
#define TWX_RESET_RIOT_RAM_SIZE 128u

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_reset_reference {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
    uint64_t published_frames;
} twx_reset_reference;

static void reference_create(twx_reset_reference *ref, const uint8_t *image,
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

static void reference_destroy(twx_reset_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk with the caller's held
 * snapshot and feed the raw span to its own presentation. This mirrors the
 * adapter loop's per-chunk work. */
static void reference_chunk(twx_reset_reference *ref, const twx_input *input)
{
    twx_av_sample samples[TWX_CHUNK];
    twx_output_buffers output;
    twx_advance_result result;

    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = TWX_CHUNK;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

    twx_harness_require(
        twx_machine_advance(ref->machine, input, TWX_CHUNK, &output,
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

/* One module-equivalent call: advance in bounded chunks with the same held
 * snapshot and stop on the first increase of the reference frames,
 * presentation boundaries or native boundaries. */
static void reference_run(twx_reset_reference *ref, const twx_input *input)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        reference_chunk(ref, input);
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
    if (ref->presentation.frames != frames_before)
        ref->published_frames += ref->presentation.frames - frames_before;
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

/* The reference's own RIOT RAM is the independent oracle for the sentinel and
 * the counters. Offset 0 is CPU $80. */
static unsigned reference_byte(twx_reset_reference *ref, size_t offset)
{
    uint8_t value = 0u;

    twx_harness_require(
        twx_machine_read_riot_ram(ref->machine, offset, &value, 1u) == TWX_OK,
        "reference RIOT RAM byte read failed");
    return (unsigned)value;
}

/* ------------------------------------------------------------------------- */
/* Assertions                                                                */
/* ------------------------------------------------------------------------- */

static uint32_t region_pixel(const uint32_t *frame, unsigned row)
{
    return frame[row * TWX_HARNESS_FRAME_WIDTH + TWX_INPUT_PROBE_SAMPLE_X];
}

static void assert_frame_geometry(void)
{
    twx_harness_require(twx_harness_rec.video_has_frame,
        "expected a non-NULL input-probe frame");
    twx_harness_require(
        twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
        twx_harness_rec.video_height == TWX_HARNESS_FRAME_HEIGHT,
        "input-probe frame is not 160x192");
    twx_harness_require(twx_harness_rec.video_pitch ==
                        TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t),
        "input-probe frame pitch is not 640");
}

/* Copy the module's last published frame and prove whole-frame parity against
 * the live reference. */
static void capture_frame(twx_reset_reference *ref, uint32_t *out)
{
    assert_frame_geometry();
    twx_harness_require(
        fnv1a64(twx_harness_rec.video_argb,
            sizeof twx_harness_rec.video_argb) ==
        fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb),
        "the input-probe frame differs from the live reference");
    memcpy(out, twx_harness_rec.video_argb, sizeof twx_harness_rec.video_argb);
}

/* Drive one non-stopped call: exactly one poll, exactly seven state reads after
 * the poll in the fixed declared order, then the same held snapshot through the
 * live reference. */
static void run_call(twx_harness_lib *api, twx_reset_reference *ref,
                     const twx_input *snapshot)
{
    static const unsigned expected_order[7] = {
        RETRO_DEVICE_ID_JOYPAD_UP,
        RETRO_DEVICE_ID_JOYPAD_DOWN,
        RETRO_DEVICE_ID_JOYPAD_LEFT,
        RETRO_DEVICE_ID_JOYPAD_RIGHT,
        RETRO_DEVICE_ID_JOYPAD_B,
        RETRO_DEVICE_ID_JOYPAD_SELECT,
        RETRO_DEVICE_ID_JOYPAD_START
    };
    unsigned poll_before = twx_harness_rec.input_poll_calls;
    unsigned state_before = twx_harness_rec.input_state_calls;
    unsigned i;

    twx_harness_begin_call();
    api->run();
    twx_harness_require(twx_harness_rec.input_poll_calls == poll_before + 1u,
        "a non-stopped retro_run did not poll input exactly once");
    twx_harness_require(twx_harness_rec.input_state_calls == state_before + 7u,
        "a non-stopped retro_run did not read exactly seven input IDs");
    twx_harness_require(!twx_harness_rec.input_state_without_poll,
        "an input state read preceded the poll");
    twx_harness_require(twx_harness_rec.last_state_id_count == 7u,
        "the input ID read sequence does not have seven entries");
    for (i = 0; i < 7u; ++i)
        twx_harness_require(
            twx_harness_rec.last_state_ids[i] == expected_order[i],
            "the input ID read sequence is not the fixed declared order");
    reference_run(ref, snapshot);
}

/* Script exactly one control, or none. The scripted state is what the module
 * samples; the caller passes the matching held snapshot to the reference. */
static void script_only(unsigned id)
{
    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);
    twx_harness_rec.input_script[id] = 1;
}

static void script_none(void)
{
    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);
}

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

static int run_lane(const char *path)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_reset_reference ref;
    twx_input released;
    twx_input start;
    uint32_t frame[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint8_t ram[TWX_RESET_RIOT_RAM_SIZE];
    uint8_t ram_before[TWX_RESET_RIOT_RAM_SIZE];
    twx_machine *machine;
    unsigned counter_before_last;
    unsigned pre_start_counter;
    unsigned pre_reset_counter;
    unsigned post_reset_counter;
    uint64_t frames_before_reset;
    bool pre_reset_nonzero;
    unsigned i;

    memset(&released, 0, sizeof released);
    memset(&start, 0, sizeof start);
    start.console_reset = true;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_input_probe(image, sizeof image) == sizeof image,
        "input-probe fixture build failed");
    reference_create(&ref, image, sizeof image);
    machine = ref.machine;

    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "input-probe content load was refused");

    /* Phase 1: grow the guest counters with released input. The published
     * frame's region 4 paints the frame counter sampled before the call that
     * published it, so capture the counter just before the last call. */
    counter_before_last = 0u;
    for (i = 0; i < TWX_RESET_PHASE_CALLS; ++i) {
        if (i + 1u == TWX_RESET_PHASE_CALLS)
            counter_before_last = reference_byte(&ref, TWX_INPUT_PROBE_OFF_FRAME);
        run_call(&api, &ref, &released);
    }
    pre_start_counter = reference_byte(&ref, TWX_INPUT_PROBE_OFF_FRAME);
    twx_harness_require(pre_start_counter == counter_before_last + 1u,
        "released calls did not advance the frame counter by one each");
    twx_harness_require(
        reference_byte(&ref, TWX_INPUT_PROBE_OFF_SENTINEL) == 0xA5u,
        "the boot sentinel was not present before START");
    capture_frame(&ref, frame);
    twx_harness_require(
        region_pixel(frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_RELEASED),
        "released input did not paint the released code");
    twx_harness_require(
        region_pixel(frame, TWX_INPUT_PROBE_CENTER_REGION4) ==
            twx_palette((uint8_t)(counter_before_last & 0x7fu)),
        "the frame-counter region did not paint the reference counter");

    /* Phase 2: START is a guest console switch. It paints START's code and
     * keeps the frame counter rising; the module frame matches the never-reset
     * reference exactly. A START-triggered reboot would restart the frame
     * counter and so change region 4, which capture_frame's whole-frame parity
     * check catches. The $8A boot sentinel cannot witness a reboot because the
     * guest setup rewrites $A5 on every boot. */
    script_only(RETRO_DEVICE_ID_JOYPAD_START);
    for (i = 0; i < TWX_RESET_PHASE_CALLS; ++i)
        run_call(&api, &ref, &start);
    capture_frame(&ref, frame);
    twx_harness_require(
        region_pixel(frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_START),
        "START did not paint the guest console Reset code");
    pre_reset_counter = reference_byte(&ref, TWX_INPUT_PROBE_OFF_FRAME);
    twx_harness_require(pre_reset_counter > pre_start_counter,
        "START restarted the frame counter instead of holding the switch");

    /* Snapshot the full pre-reset RIOT RAM so the post-reset zero scan is
     * provably non-vacuous (the $8A sentinel makes at least one byte nonzero). */
    twx_harness_require(
        twx_machine_read_riot_ram(machine, 0u, ram_before,
            TWX_RESET_RIOT_RAM_SIZE) == TWX_OK,
        "reference RIOT RAM could not be read before retro_reset");
    pre_reset_nonzero = false;
    for (i = 0; i < TWX_RESET_RIOT_RAM_SIZE; ++i)
        if (ram_before[i] != 0u)
            pre_reset_nonzero = true;
    twx_harness_require(pre_reset_nonzero,
        "the pre-reset RIOT RAM snapshot was already all zero");

    /* Phase 3: retro_reset performs the native hard reset. Mirror it on the
     * live reference, then read the full RIOT RAM before advancing. */
    frames_before_reset = ref.presentation.frames;
    api.reset();
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(twx_machine_reset(ref.machine) == TWX_OK,
        "reference machine reset failed");
    twx_presentation_reset(&ref.presentation);
    ref.native_boundaries = 0u;
    ref.published_frames = 0u;

    twx_harness_require(
        twx_machine_read_riot_ram(machine, 0u, ram, 128u) == TWX_OK,
        "reference RIOT RAM could not be read after retro_reset");
    for (i = 0; i < TWX_RESET_RIOT_RAM_SIZE; ++i)
        twx_harness_require(ram[i] == 0u,
            "a reference RIOT RAM byte was nonzero immediately after retro_reset");

    /* The first post-reset call resubmits the preserved front and publishes
     * nothing; the second publishes the first new frame. */
    script_none();
    {
        const uint64_t before = ref.presentation.frames;

        run_call(&api, &ref, &released);
        twx_harness_require(ref.presentation.frames == before,
            "the first post-reset call published a new frame");
        twx_harness_require(twx_harness_rec.video_has_frame,
            "the first post-reset call submitted no frame");
        twx_harness_require(
            memcmp(twx_harness_rec.video_argb, frame, sizeof frame) == 0,
            "the first post-reset call did not resubmit the preserved front");
    }
    {
        const uint64_t before = ref.presentation.frames;

        run_call(&api, &ref, &released);
        twx_harness_require(ref.presentation.frames == before + 1u,
            "the second post-reset call did not publish exactly one frame");
    }
    twx_harness_require(ref.presentation.frames == frames_before_reset + 1u,
        "the reset reference did not publish exactly one new frame");
    capture_frame(&ref, frame);
    twx_harness_require(
        region_pixel(frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_RELEASED),
        "the post-reset frame did not paint the released code");
    post_reset_counter = reference_byte(&ref, TWX_INPUT_PROBE_OFF_FRAME);
    twx_harness_require(post_reset_counter < pre_reset_counter,
        "retro_reset did not restart the frame counter below its pre-reset value");
    twx_harness_require(
        reference_byte(&ref, TWX_INPUT_PROBE_OFF_SENTINEL) == 0xA5u,
        "the reset vector did not re-run after retro_reset");

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    (void)printf("LIBRETRO_INPUT_RESET_PASS pre_reset=%u post_reset=%u\n",
        pre_reset_counter, post_reset_counter);
    reference_destroy(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named negative control                                                    */
/* ------------------------------------------------------------------------- */

/* The plausible wrong adapter maps START to retro_reset, so pressing START
 * reboots the guest. Build that model concretely: mirror the module's anchor
 * on a second reference, reset it when START is scripted, then advance it with
 * the same START snapshot. The control passes only when the module's post-START
 * frame differs from the reboot model; if the module rebooted too, the frames
 * would agree and the control fails closed. */
static int run_control_start_reboots(const char *path)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_reset_reference live;
    twx_reset_reference reboot;
    twx_input released;
    twx_input start;
    uint32_t module_frame[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    unsigned i;

    memset(&released, 0, sizeof released);
    memset(&start, 0, sizeof start);
    start.console_reset = true;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_input_probe(image, sizeof image) == sizeof image,
        "input-probe fixture build failed");
    reference_create(&live, image, sizeof image);
    reference_create(&reboot, image, sizeof image);

    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "input-probe content load was refused");

    /* Anchor both references with released input. */
    run_call(&api, &live, &released);
    reference_run(&reboot, &released);

    /* START is scripted. The wrong model resets the guest here; the module must
     * not. */
    script_only(RETRO_DEVICE_ID_JOYPAD_START);
    twx_harness_require(twx_machine_reset(reboot.machine) == TWX_OK,
        "start-reboots model reset failed");
    twx_presentation_reset(&reboot.presentation);
    reboot.native_boundaries = 0u;
    reboot.published_frames = 0u;

    for (i = 0; i < 2u; ++i) {
        run_call(&api, &live, &start);
        reference_run(&reboot, &start);
    }

    /* The wrong model must actually have published a new frame after its
     * reset; otherwise its preserved front would still be the zeroed initial
     * buffer and the memcmp below would differ without ever exercising a
     * reboot. published_frames is reset above and advanced by reference_run. */
    twx_harness_require(reboot.published_frames >= 1u,
        "the start-reboots model did not publish a post-reset frame");

    capture_frame(&live, module_frame);
    twx_harness_require(
        region_pixel(module_frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_START),
        "the post-START frame did not paint the START code");
    if (memcmp(module_frame, reboot.presentation.pixels,
            sizeof module_frame) == 0) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a START-reboots model was accepted\n");
        return 1;
    }

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    (void)printf("LIBRETRO_INPUT_RESET_START_REBOOTS_PASS\n");
    reference_destroy(&live);
    reference_destroy(&reboot);

    return twx_harness_close(&api);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *control = NULL;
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
        if (strcmp(control, "start-reboots") == 0)
            return run_control_start_reboots(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    return run_lane(path);
}
