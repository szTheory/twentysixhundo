/* Real-module latency harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "latency-probe" guest and drives retro_run calls with a scripted
 * RetroPad state. The guest samples the three active-low switch registers on
 * the raster line after the VSYNC fall and paints the packed sample for the
 * whole 192-line visible region.
 *
 * The lane proves the SAVE-04 latency contract positively:
 *   - the first guest sample change and the first changed output frame occur on
 *     the same retro_run call as the press;
 *   - the published frame carries the pressed code and equals a live lockstep
 *     reference;
 *   - the measured first-guest-read and first-changed-frame color clocks are
 *     printed;
 *   - a neutral control (no press) shows no sample or frame change, and a
 *     one-frame-late control moves the first change one call later, so the
 *     same-call assertion is sensitive to a one-call delay.
 *
 * The reference runs the same machine, fixture, held snapshot and 228-by-352
 * chunk loop through its own twx_presentation_consume, so the picture is
 * compared against an independent computation by FNV-1a 64, never a stored
 * golden. The reference's own RIOT RAM sampled byte is the independent
 * same-call oracle. The comparison is forward through twx_palette: the palette
 * is not injective, so no reverse decode is used. */

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "latency_probe_expectations.h"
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

typedef struct twx_latency_reference {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
    /* Accumulated consumed color clocks across every chunk since load. */
    uint64_t guest_cc;
    uint8_t last_sample;
    bool have_sample;
    /* Per-call measurement: the start clock of the chunk in which the sampled
     * byte changed, and the clock at which a complete frame was published. */
    bool sample_changed;
    uint64_t sample_change_clock;
    bool frame_changed;
    uint64_t frame_change_clock;
    /* The 0-based index of the reference call, and the index of the call that
     * first published a complete frame. Both are recorded inside
     * reference_run, so the same-call evidence is measured from the reference
     * rather than restated from the module call counter. */
    uint64_t call_index;
    uint64_t changed_call;
} twx_latency_reference;

static void reference_create(twx_latency_reference *ref, const uint8_t *image,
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

static void reference_destroy(twx_latency_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk with the caller's held
 * snapshot and feed the raw span to its own presentation. This mirrors the
 * adapter loop's per-chunk work. */
static void reference_chunk(twx_latency_reference *ref, const twx_input *input)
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
    ref->guest_cc += result.consumed_color_clocks;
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
 * presentation boundaries or native boundaries. The per-call measurement flags
 * are cleared first. */
static void reference_run(twx_latency_reference *ref, const twx_input *input)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    ref->sample_changed = false;
    ref->sample_change_clock = 0u;
    ref->frame_changed = false;
    ref->frame_change_clock = 0u;

    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        const uint64_t start_clock = ref->guest_cc;
        uint8_t sample = 0u;

        reference_chunk(ref, input);
        twx_harness_require(
            twx_machine_read_riot_ram(ref->machine,
                TWX_LATENCY_PROBE_OFF_CODE, &sample, 1u) == TWX_OK,
            "reference RIOT RAM sample read failed");
        if (ref->have_sample && sample != ref->last_sample) {
            ref->sample_changed = true;
            ref->sample_change_clock = start_clock;
        }
        ref->last_sample = sample;
        ref->have_sample = true;
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before) {
            if (ref->presentation.frames != frames_before) {
                ref->frame_changed = true;
                ref->frame_change_clock = ref->guest_cc;
                ref->changed_call = ref->call_index;
            }
            break;
        }
    }
    ++ref->call_index;
}

static uint8_t reference_sample(twx_latency_reference *ref)
{
    uint8_t sample = 0u;

    twx_harness_require(
        twx_machine_read_riot_ram(ref->machine, TWX_LATENCY_PROBE_OFF_CODE,
            &sample, 1u) == TWX_OK,
        "reference RIOT RAM sample read failed");
    return sample;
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
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

typedef struct twx_latency_capture {
    uint32_t frame[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint64_t reference_hash;
    bool has_frame;
} twx_latency_capture;

static uint32_t region_pixel(const uint32_t *frame)
{
    return frame[TWX_LATENCY_PROBE_SAMPLE_ROW * TWX_HARNESS_FRAME_WIDTH +
                 TWX_LATENCY_PROBE_SAMPLE_X];
}

static void assert_frame_geometry(void)
{
    twx_harness_require(twx_harness_rec.video_has_frame,
        "expected a non-NULL latency-probe frame");
    twx_harness_require(
        twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
        twx_harness_rec.video_height == TWX_HARNESS_FRAME_HEIGHT,
        "latency-probe frame is not 160x192");
    twx_harness_require(twx_harness_rec.video_pitch ==
                        TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t),
        "latency-probe frame pitch is not 640");
}

/* Copy the module's last published frame and prove whole-frame parity against
 * the live reference. */
static void capture_frame(twx_latency_capture *cap, twx_latency_reference *ref)
{
    assert_frame_geometry();
    twx_harness_require(
        fnv1a64(twx_harness_rec.video_argb,
            sizeof twx_harness_rec.video_argb) ==
        fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb),
        "the latency-probe frame differs from the live reference");
    memcpy(cap->frame, twx_harness_rec.video_argb, sizeof cap->frame);
    cap->has_frame = true;
    cap->reference_hash =
        fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb);
}

static void script_none(void)
{
    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);
}

static void script_fire(void)
{
    script_none();
    twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_B] = 1;
}

/* Drive one call: one poll, the fixed seven state reads, then the same held
 * snapshot through the live reference. */
static void run_checked_call(twx_harness_lib *api, twx_latency_reference *ref,
                             const twx_input *snapshot)
{
    unsigned poll_before = twx_harness_rec.input_poll_calls;
    unsigned state_before = twx_harness_rec.input_state_calls;

    twx_harness_begin_call();
    api->run();
    twx_harness_require(twx_harness_rec.input_poll_calls == poll_before + 1u,
        "a non-stopped retro_run did not poll input exactly once");
    twx_harness_require(twx_harness_rec.input_state_calls == state_before + 7u,
        "a non-stopped retro_run did not read exactly seven input IDs");
    twx_harness_require(!twx_harness_rec.input_state_without_poll,
        "an input state read preceded the poll");
    reference_run(ref, snapshot);
}

/* Open, init and load the latency probe and a matching live reference. */
static int session_start(twx_harness_lib *api, twx_latency_reference *ref,
                         const char *path, uint8_t *image)
{
    struct retro_game_info game;

    if (twx_harness_open(path, api) != 0)
        return 1;
    twx_harness_install(api);

    twx_harness_phase = TWX_PHASE_INIT;
    api->init();

    twx_harness_require(
        twx_fixture_build_latency_probe(image, TWX_FIXTURE_ROM_SIZE) ==
            TWX_FIXTURE_ROM_SIZE,
        "latency-probe fixture build failed");
    reference_create(ref, image, TWX_FIXTURE_ROM_SIZE);

    script_none();

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = TWX_FIXTURE_ROM_SIZE;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "latency-probe content load was refused");
    return 0;
}

static int session_finish(twx_harness_lib *api, twx_latency_reference *ref)
{
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api->deinit();
    reference_destroy(ref);
    return twx_harness_close(api);
}

/* Warm up released until a complete frame is published; record its released
 * code. The anchor call qualifies the first frame without publishing it, so a
 * released warm-up normally takes two calls. Returns the number of calls
 * driven. */
static unsigned warm_up_released(twx_harness_lib *api,
                                 twx_latency_reference *ref,
                                 twx_latency_capture *cap)
{
    twx_input released;
    unsigned call;

    memset(&released, 0, sizeof released);
    script_none();
    for (call = 0; call < 8u; ++call) {
        run_checked_call(api, ref, &released);
        if (ref->presentation.frames != 0u)
            break;
    }
    twx_harness_require(ref->presentation.frames != 0u,
        "the latency probe never published a released frame");
    capture_frame(cap, ref);
    twx_harness_require(region_pixel(cap->frame) ==
                            twx_palette(TWX_LATENCY_PROBE_CODE_RELEASED),
        "the released frame does not carry the released code");
    twx_harness_require(reference_sample(ref) ==
                            TWX_LATENCY_PROBE_CODE_RELEASED,
        "the released warm-up did not sample the released code");
    return call + 1u;
}

static int run_lane(const char *path, bool announce)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_latency_reference ref;
    twx_latency_capture cap;
    twx_input fire;
    uint64_t frames_before;
    uint64_t press_call;
    uint64_t first_changed_call;
    uint64_t first_changed_frame;
    uint64_t first_guest_clock;
    uint64_t first_changed_clock;

    memset(&cap, 0, sizeof cap);
    memset(&fire, 0, sizeof fire);
    fire.joystick_fire = true;

    if (session_start(&api, &ref, path, image) != 0)
        return 1;

    press_call = (uint64_t)warm_up_released(&api, &ref, &cap);

    /* Call C: the press is scripted for the whole call, so the guest sample on
     * the first chunk and the frame it paints are both in this call. */
    frames_before = ref.presentation.frames;
    script_fire();
    run_checked_call(&api, &ref, &fire);

    twx_harness_require(ref.sample_changed,
        "the reference sampled byte did not change on the press call");
    twx_harness_require(reference_sample(&ref) ==
                            TWX_LATENCY_PROBE_CODE_FIRE,
        "the press call did not sample the pressed code");
    twx_harness_require(ref.frame_changed,
        "the press call did not publish a frame");
    twx_harness_require(ref.presentation.frames == frames_before + 1u,
        "the press call published more than one frame");

    capture_frame(&cap, &ref);
    twx_harness_require(region_pixel(cap.frame) ==
                            twx_palette(TWX_LATENCY_PROBE_CODE_FIRE),
        "the published frame does not carry the pressed code");

    /* Same-call evidence: both measured events are inside the press call, and
     * the first guest read precedes the first changed publication. The changed
     * call is the reference's own per-call observation, not a copy of the
     * module call counter. */
    first_changed_call = ref.changed_call;
    first_changed_frame = ref.presentation.frames;
    first_guest_clock = ref.sample_change_clock;
    first_changed_clock = ref.frame_change_clock;
    twx_harness_require(first_changed_call == press_call,
        "the reference first changed its frame on a later call than the press");
    twx_harness_require(first_guest_clock < first_changed_clock,
        "the first guest read did not precede the first changed frame");
    twx_harness_require(
        first_changed_clock - first_guest_clock <=
            (uint64_t)TWX_CHUNK * TWX_MAX_CHUNKS,
        "the first changed frame is not inside the press call");

    if (announce) {
        (void)printf(
            "LIBRETRO_LATENCY_PASS press_call=%llu first_changed_call=%llu "
            "first_changed_frame=%llu first_guest_clock=%llu "
            "first_changed_clock=%llu released=0x%02x pressed=0x%02x\n",
            (unsigned long long)press_call,
            (unsigned long long)first_changed_call,
            (unsigned long long)first_changed_frame,
            (unsigned long long)first_guest_clock,
            (unsigned long long)first_changed_clock,
            (unsigned)TWX_LATENCY_PROBE_CODE_RELEASED,
            (unsigned)TWX_LATENCY_PROBE_CODE_FIRE);
    }
    return session_finish(&api, &ref);
}

/* ------------------------------------------------------------------------- */
/* Named controls                                                            */
/* ------------------------------------------------------------------------- */

/* No press: the released warm-up is followed by the same calls with no
 * scripted control. The region code must stay released on every call and the
 * sampled byte must never change, so the main lane's same-call change cannot
 * be an artifact of running calls. */
static int run_control_neutral(const char *path)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_latency_reference ref;
    twx_latency_capture cap;
    twx_input released;
    unsigned call;

    memset(&cap, 0, sizeof cap);
    memset(&released, 0, sizeof released);

    if (session_start(&api, &ref, path, image) != 0)
        return 1;

    warm_up_released(&api, &ref, &cap);
    for (call = 0; call < 3u; ++call) {
        run_checked_call(&api, &ref, &released);
        twx_harness_require(!ref.sample_changed,
            "the neutral control sampled a change with no press");
        twx_harness_require(reference_sample(&ref) ==
                                TWX_LATENCY_PROBE_CODE_RELEASED,
            "the neutral control did not sample the released code");
        capture_frame(&cap, &ref);
        twx_harness_require(region_pixel(cap.frame) ==
                                twx_palette(TWX_LATENCY_PROBE_CODE_RELEASED),
            "the neutral control published a non-released frame");
    }

    (void)printf("LIBRETRO_LATENCY_NEUTRAL_PASS released=0x%02x\n",
                 (unsigned)TWX_LATENCY_PROBE_CODE_RELEASED);
    return session_finish(&api, &ref);
}

/* The press is applied one call later than in the main lane: call C has no
 * scripted control and call C+1 carries the press. The first changed frame
 * must be C+1 and not C, so the same-call assertion is sensitive to a
 * one-call delay. A module that changed the frame on C under this delayed
 * snapshot fails closed with LIBRETRO_HARNESS_MISMATCH. */
static int run_control_one_frame_late(const char *path)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_latency_reference ref;
    twx_latency_capture cap;
    twx_input released;
    twx_input fire;
    uint64_t late_call;
    uint64_t frames_before;

    memset(&cap, 0, sizeof cap);
    memset(&released, 0, sizeof released);
    memset(&fire, 0, sizeof fire);
    fire.joystick_fire = true;

    if (session_start(&api, &ref, path, image) != 0)
        return 1;

    /* Call C: released. Nothing changes yet. */
    late_call = (uint64_t)warm_up_released(&api, &ref, &cap);
    frames_before = ref.presentation.frames;
    run_checked_call(&api, &ref, &released);
    twx_harness_require(!ref.sample_changed,
        "the one-frame-late control sampled a change on the released call");
    twx_harness_require(ref.frame_changed,
        "the released call of the one-frame-late control published no frame");
    twx_harness_require(ref.presentation.frames == frames_before + 1u,
        "the released call of the one-frame-late control published more than one frame");
    capture_frame(&cap, &ref);
    twx_harness_require(region_pixel(cap.frame) ==
                            twx_palette(TWX_LATENCY_PROBE_CODE_RELEASED),
        "the one-frame-late control changed the frame on the released call");

    /* Call C+1: the first snapshot that carries the press changes the sample
     * and the frame on this call. */
    late_call += 1u;
    frames_before = ref.presentation.frames;
    script_fire();
    run_checked_call(&api, &ref, &fire);
    twx_harness_require(ref.sample_changed,
        "the delayed press did not change the sampled byte on C+1");
    twx_harness_require(reference_sample(&ref) ==
                            TWX_LATENCY_PROBE_CODE_FIRE,
        "the delayed press did not sample the pressed code on C+1");
    twx_harness_require(ref.frame_changed,
        "the delayed press did not publish a frame on C+1");
    twx_harness_require(ref.presentation.frames == frames_before + 1u,
        "the delayed press published more than one frame");
    capture_frame(&cap, &ref);
    twx_harness_require(region_pixel(cap.frame) ==
                            twx_palette(TWX_LATENCY_PROBE_CODE_FIRE),
        "the first changed frame is not C+1");
    twx_harness_require(ref.changed_call == late_call,
        "the reference first changed its frame on a different call than C+1");

    (void)printf("LIBRETRO_LATENCY_ONE_FRAME_LATE_PASS first_changed_call=%llu\n",
                 (unsigned long long)ref.changed_call);
    return session_finish(&api, &ref);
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
        if (strcmp(control, "neutral") == 0)
            return run_control_neutral(path);
        if (strcmp(control, "one-frame-late") == 0)
            return run_control_one_frame_late(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }
    return run_lane(path, true);
}
