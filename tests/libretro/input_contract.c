/* Real-module input contract harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "input-probe" guest and drives retro_run calls with a scripted
 * RetroPad state. The guest samples the three active-low switch registers
 * twice per frame and paints four 48-line regions: the first packed sample,
 * the mid-visible sample, the position counter and the frame counter.
 *
 * The lane proves the whole INPUT-01/INPUT-02 contract:
 *   - exactly seven descriptors (port 0 / JOYPAD / index 0) and one port-0
 *     joypad controller-info entry, with explicit terminators;
 *   - port 0 accepts JOYPAD/NONE only: an unsupported subclass on port 0 and a
 *     write to port 1 are ignored;
 *   - each of the seven controls paints its derived code in the first and
 *     mid-visible regions, and the whole frame equals a live lockstep reference;
 *   - one poll and exactly seven state reads after the poll per call, in the
 *     fixed declared order, with no read before the poll;
 *   - a held D-pad Right advances the guest position by one per call, while
 *     release and D-pad Left leave it exactly constant.
 *
 * The reference runs the same machine, fixture, held snapshot and 228-by-352
 * chunk loop through its own twx_presentation_consume, so the picture is
 * compared against an independent computation by FNV-1a 64, never a stored
 * golden. The reference's own RIOT RAM is the independent counter oracle.
 *
 * The comparison is forward through twx_palette: the palette is not injective,
 * so no reverse decode is used without a fail-closed ambiguity check. */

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

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_input_reference {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
    uint64_t published_frames;
} twx_input_reference;

static void reference_create(twx_input_reference *ref, const uint8_t *image,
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

static void reference_destroy(twx_input_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk with the caller's held
 * snapshot and feed the raw span to its own presentation. This mirrors the
 * adapter loop's per-chunk work. */
static void reference_chunk(twx_input_reference *ref, const twx_input *input)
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
static void reference_run(twx_input_reference *ref, const twx_input *input)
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

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

typedef struct twx_input_capture {
    uint32_t frame[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    uint64_t reference_hash;
    bool has_frame;
} twx_input_capture;

static uint32_t region_pixel(const uint32_t *frame, unsigned row)
{
    return frame[row * TWX_HARNESS_FRAME_WIDTH + TWX_INPUT_PROBE_SAMPLE_X];
}

/* The seven declared descriptors and the one port-0 controller-info entry are
 * exactly the locked contract: all descriptors port 0 / JOYPAD / index 0 with
 * ids {B, SELECT, START, UP, DOWN, LEFT, RIGHT} and a NULL-description
 * terminator; one controller-info port listing the joypad with a zeroed
 * terminator. */
static void assert_declaration_contract(void)
{
    static const unsigned expected_ids[] = {
        RETRO_DEVICE_ID_JOYPAD_B,
        RETRO_DEVICE_ID_JOYPAD_SELECT,
        RETRO_DEVICE_ID_JOYPAD_START,
        RETRO_DEVICE_ID_JOYPAD_UP,
        RETRO_DEVICE_ID_JOYPAD_DOWN,
        RETRO_DEVICE_ID_JOYPAD_LEFT,
        RETRO_DEVICE_ID_JOYPAD_RIGHT
    };
    const unsigned expected_count =
        (unsigned)(sizeof expected_ids / sizeof expected_ids[0]);
    unsigned i;
    unsigned j;

    twx_harness_require(
        twx_harness_rec.input_descriptor_count == expected_count,
        "the core did not register exactly seven input descriptors");
    twx_harness_require(twx_harness_rec.input_descriptor_terminated,
        "the input descriptor table has no NULL-description terminator");
    for (i = 0; i < expected_count; ++i) {
        const struct retro_input_descriptor *descriptor =
            &twx_harness_rec.input_descriptors[i];
        bool found = false;

        twx_harness_require(
            descriptor->port == 0u &&
            descriptor->device == RETRO_DEVICE_JOYPAD &&
            descriptor->index == 0u && descriptor->description != NULL,
            "an input descriptor is not port 0 / JOYPAD / index 0 with a name");
        for (j = 0; j < expected_count; ++j)
            if (descriptor->id == expected_ids[j])
                found = true;
        twx_harness_require(found,
            "an input descriptor id is not one of the seven declared controls");
        for (j = i + 1u; j < expected_count; ++j)
            twx_harness_require(
                descriptor->id != twx_harness_rec.input_descriptors[j].id,
                "the input descriptor id set contains a duplicate");
    }

    twx_harness_require(twx_harness_rec.controller_info_count == 1u,
        "the core did not register exactly one controller-info port");
    twx_harness_require(twx_harness_rec.controller_info_terminated,
        "the controller-info table has no zeroed terminator");
    twx_harness_require(
        twx_harness_rec.controller_info[0].types != NULL &&
        twx_harness_rec.controller_info[0].num_types == 1u &&
        twx_harness_rec.controller_info[0].types[0].id == RETRO_DEVICE_JOYPAD,
        "the port-0 controller info is not a single joypad type");
    twx_harness_require(
        twx_harness_rec.controller_info[1].types == NULL &&
        twx_harness_rec.controller_info[1].num_types == 0u,
        "the controller-info terminator is not zeroed");
}

/* Drive one non-stopped call: exactly one poll, exactly seven state reads after
 * the poll in the fixed declared order, then the same held snapshot through the
 * live reference. */
static void run_checked_call(twx_harness_lib *api, twx_input_reference *ref,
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

/* The reference's own RIOT RAM is the independent oracle for the counters. */
static unsigned reference_position(twx_input_reference *ref)
{
    uint8_t position = 0u;

    twx_harness_require(
        twx_machine_read_riot_ram(ref->machine, TWX_INPUT_PROBE_OFF_POSITION,
            &position, 1u) == TWX_OK,
        "reference RIOT RAM position read failed");
    return position;
}

/* Script exactly one control, or none, and build the matching held snapshot. */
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

static void set_snapshot(twx_input *out, unsigned index)
{
    memset(out, 0, sizeof *out);
    switch (index) {
    case 0u:
        out->joystick_up = true;
        break;
    case 1u:
        out->joystick_down = true;
        break;
    case 2u:
        out->joystick_left = true;
        break;
    case 3u:
        out->joystick_right = true;
        break;
    case 4u:
        out->joystick_fire = true;
        break;
    case 5u:
        out->console_reset = true;
        break;
    case 6u:
        out->console_select = true;
        break;
    default:
        break;
    }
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
static void capture_frame(twx_input_capture *cap, twx_input_reference *ref)
{
    assert_frame_geometry();
    twx_harness_require(
        fnv1a64(twx_harness_rec.video_argb,
            sizeof twx_harness_rec.video_argb) ==
        fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb),
        "the input-probe frame differs from the live reference");
    memcpy(cap->frame, twx_harness_rec.video_argb, sizeof cap->frame);
    cap->has_frame = true;
    cap->reference_hash =
        fnv1a64(ref->presentation.pixels, sizeof twx_harness_rec.video_argb);
}

static int run_lane(const char *path, twx_input_capture *cap, bool announce)
{
    static const struct {
        unsigned id;
        uint8_t code;
    } controls[] = {
        { RETRO_DEVICE_ID_JOYPAD_UP, TWX_INPUT_PROBE_CODE_UP },
        { RETRO_DEVICE_ID_JOYPAD_DOWN, TWX_INPUT_PROBE_CODE_DOWN },
        { RETRO_DEVICE_ID_JOYPAD_LEFT, TWX_INPUT_PROBE_CODE_LEFT },
        { RETRO_DEVICE_ID_JOYPAD_RIGHT, TWX_INPUT_PROBE_CODE_RIGHT },
        { RETRO_DEVICE_ID_JOYPAD_B, TWX_INPUT_PROBE_CODE_FIRE },
        { RETRO_DEVICE_ID_JOYPAD_START, TWX_INPUT_PROBE_CODE_START },
        { RETRO_DEVICE_ID_JOYPAD_SELECT, TWX_INPUT_PROBE_CODE_SELECT }
    };
    const unsigned control_count =
        (unsigned)(sizeof controls / sizeof controls[0]);
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_input_reference ref;
    twx_input snapshot;
    twx_input released;
    unsigned position;
    unsigned position_after;
    unsigned i;
    unsigned call;

    memset(cap, 0, sizeof *cap);
    memset(&released, 0, sizeof released);

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_input_probe(image, sizeof image) == sizeof image,
        "input-probe fixture build failed");
    reference_create(&ref, image, sizeof image);

    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "input-probe content load was refused");

    assert_declaration_contract();

    /* The locked device rule: an unsupported subclass on port 0 and any write
     * to another port are ignored, leaving port 0 on the accepted JOYPAD. */
    api.set_controller_port_device(0u,
        RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 0));
    api.set_controller_port_device(1u, RETRO_DEVICE_JOYPAD);

    /* An adapter that reads past the first seven IDs of a call gets a
     * deliberately different value, so a mid-frame re-read diverges. */
    twx_harness_rec.input_state_diverges_after_seven = true;

    /* Anchor call with released input: it qualifies the first frame but does
     * not publish it. */
    run_checked_call(&api, &ref, &released);

    /* Seven-control observation: each control paints its derived code in the
     * first and mid-visible regions, and the frame matches the reference. */
    for (i = 0; i < control_count; ++i) {
        script_only(controls[i].id);
        set_snapshot(&snapshot, i);
        run_checked_call(&api, &ref, &snapshot);
        run_checked_call(&api, &ref, &snapshot);
        capture_frame(cap, &ref);
        twx_harness_require(
            region_pixel(cap->frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
                twx_palette(controls[i].code),
            "a control did not paint its expected first-region code");
        twx_harness_require(
            region_pixel(cap->frame, TWX_INPUT_PROBE_CENTER_REGION2) ==
                twx_palette(controls[i].code),
            "the mid-visible sample did not equal the first sample");
    }

    /* Released baseline: the position counter stays constant. */
    script_none();
    position = reference_position(&ref);
    for (call = 0; call < 2u; ++call) {
        run_checked_call(&api, &ref, &released);
        position_after = reference_position(&ref);
        twx_harness_require(position_after == position,
            "the position counter moved while released");
        capture_frame(cap, &ref);
        twx_harness_require(
            region_pixel(cap->frame, TWX_INPUT_PROBE_CENTER_REGION3) ==
                twx_palette((uint8_t)(position & 0x7fu)),
            "the position region did not paint the released counter");
        position = position_after;
    }

    /* Hold D-pad Right: the position advances by exactly one per call. */
    script_only(RETRO_DEVICE_ID_JOYPAD_RIGHT);
    set_snapshot(&snapshot, 3u);
    for (call = 0; call < 5u; ++call) {
        position = reference_position(&ref);
        run_checked_call(&api, &ref, &snapshot);
        position_after = reference_position(&ref);
        twx_harness_require(
            position_after == (unsigned)(uint8_t)(position + 1u),
            "holding Right did not advance the position by one");
        capture_frame(cap, &ref);
        twx_harness_require(
            region_pixel(cap->frame, TWX_INPUT_PROBE_CENTER_REGION3) ==
                twx_palette((uint8_t)(position & 0x7fu)),
            "the position region did not paint the held Right counter");
    }

    /* Release: the position is exactly constant for three calls. */
    script_none();
    for (call = 0; call < 3u; ++call) {
        position = reference_position(&ref);
        run_checked_call(&api, &ref, &released);
        position_after = reference_position(&ref);
        twx_harness_require(position_after == position,
            "the position counter moved after releasing Right");
        capture_frame(cap, &ref);
        twx_harness_require(
            region_pixel(cap->frame, TWX_INPUT_PROBE_CENTER_REGION3) ==
                twx_palette((uint8_t)(position & 0x7fu)),
            "the position region did not paint the released counter");
    }

    /* Hold D-pad Left: the guest increments only on Right, so it stays
     * constant. */
    script_only(RETRO_DEVICE_ID_JOYPAD_LEFT);
    set_snapshot(&snapshot, 2u);
    for (call = 0; call < 3u; ++call) {
        position = reference_position(&ref);
        run_checked_call(&api, &ref, &snapshot);
        position_after = reference_position(&ref);
        twx_harness_require(position_after == position,
            "holding Left changed the position counter");
        capture_frame(cap, &ref);
        twx_harness_require(
            region_pixel(cap->frame, TWX_INPUT_PROBE_CENTER_REGION3) ==
                twx_palette((uint8_t)(position & 0x7fu)),
            "the position region did not paint the held Left counter");
    }

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (announce) {
        (void)printf(
            "LIBRETRO_INPUT_CONTRACT_PASS released=0x%02x up=0x%02x "
            "down=0x%02x left=0x%02x right=0x%02x fire=0x%02x "
            "start=0x%02x select=0x%02x right_calls=%u\n",
            (unsigned)TWX_INPUT_PROBE_CODE_RELEASED,
            (unsigned)TWX_INPUT_PROBE_CODE_UP,
            (unsigned)TWX_INPUT_PROBE_CODE_DOWN,
            (unsigned)TWX_INPUT_PROBE_CODE_LEFT,
            (unsigned)TWX_INPUT_PROBE_CODE_RIGHT,
            (unsigned)TWX_INPUT_PROBE_CODE_FIRE,
            (unsigned)TWX_INPUT_PROBE_CODE_START,
            (unsigned)TWX_INPUT_PROBE_CODE_SELECT,
            5u);
    }
    reference_destroy(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named negative controls                                                   */
/* ------------------------------------------------------------------------- */

/* A focused probe session for the named controls: the same open/install/init/
 * load sequence and live reference as the lane, but without the lane's
 * seven-control assertions. The controls use it to drive one plausible wrong
 * frontend state and fail closed only when the module matches that model. */
typedef struct twx_input_probe_session {
    twx_harness_lib api;
    twx_input_reference ref;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    struct retro_game_info game;
} twx_input_probe_session;

static int probe_session_start(twx_input_probe_session *session,
                               const char *path)
{
    memset(session, 0, sizeof *session);
    if (twx_harness_open(path, &session->api) != 0)
        return 1;
    twx_harness_install(&session->api);

    twx_harness_phase = TWX_PHASE_INIT;
    session->api.init();

    twx_harness_require(
        twx_fixture_build_input_probe(session->image,
            sizeof session->image) == sizeof session->image,
        "input-probe fixture build failed");
    reference_create(&session->ref, session->image, sizeof session->image);

    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);

    session->game.data = session->image;
    session->game.size = sizeof session->image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(session->api.load_game(&session->game),
        "input-probe content load was refused");
    return 0;
}

static int probe_session_finish(twx_input_probe_session *session)
{
    twx_harness_phase = TWX_PHASE_UNLOADING;
    session->api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    session->api.deinit();
    reference_destroy(&session->ref);
    return twx_harness_close(&session->api);
}

/* Advance one call and assert its poll and state-read deltas. The caller picks
 * the deltas a missing callback or a NONE device must produce. */
static void call_expect_deltas(twx_input_probe_session *session,
                               const twx_input *snapshot,
                               unsigned expected_polls,
                               unsigned expected_reads)
{
    const unsigned polls_before = twx_harness_rec.input_poll_calls;
    const unsigned reads_before = twx_harness_rec.input_state_calls;

    twx_harness_begin_call();
    session->api.run();
    twx_harness_require(
        twx_harness_rec.input_poll_calls == polls_before + expected_polls,
        "a call did not poll the expected number of times");
    twx_harness_require(
        twx_harness_rec.input_state_calls == reads_before + expected_reads,
        "a call did not read the expected number of input IDs");
    reference_run(&session->ref, snapshot);
}

/* Scripted START must paint the START code, never SELECT's 0x7B. The wrong
 * model is the observed frame with its first sample region repainted to
 * SELECT's code; the control passes only when the module does not match it. */
static int run_control_swapped_reset_select(const char *path)
{
    twx_input_probe_session session;
    twx_input_capture cap;
    twx_input released;
    twx_input start_snapshot;
    uint32_t wrong[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    unsigned row;
    unsigned x;

    if (probe_session_start(&session, path) != 0)
        return 1;

    memset(&released, 0, sizeof released);
    /* The anchor call qualifies the first frame; the next two publish START. */
    run_checked_call(&session.api, &session.ref, &released);
    script_only(RETRO_DEVICE_ID_JOYPAD_START);
    set_snapshot(&start_snapshot, 5u);
    run_checked_call(&session.api, &session.ref, &start_snapshot);
    run_checked_call(&session.api, &session.ref, &start_snapshot);
    capture_frame(&cap, &session.ref);

    twx_harness_require(
        region_pixel(cap.frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_START),
        "the START probe did not paint the START code");

    memcpy(wrong, cap.frame, sizeof wrong);
    for (row = 0; row < TWX_INPUT_PROBE_REGION_HEIGHT; ++row)
        for (x = 0; x < TWX_HARNESS_FRAME_WIDTH; ++x)
            wrong[row * TWX_HARNESS_FRAME_WIDTH + x] =
                twx_palette(TWX_INPUT_PROBE_CODE_SELECT);
    if (memcmp(wrong, cap.frame, sizeof wrong) == 0) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a swapped START/SELECT mapping was accepted\n");
        return 1;
    }

    (void)printf("LIBRETRO_INPUT_CONTRACT_SWAPPED_RESET_SELECT_PASS\n");
    return probe_session_finish(&session);
}

/* The descriptor set is captured during retro_set_environment, so a wrong
 * six- or eight-entry model is rejected without loading content. The observed
 * count must still be exactly seven, so a control cannot pass vacuously. */
static int run_control_descriptor_count(const char *path,
                                        unsigned wrong_count,
                                        const char *marker)
{
    twx_harness_lib api;
    unsigned observed;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    observed = twx_harness_rec.input_descriptor_count;
    if (observed == wrong_count) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a %u-entry descriptor model was accepted\n",
            wrong_count);
        (void)twx_harness_close(&api);
        return 1;
    }
    twx_harness_require(observed == 7u,
        "the captured descriptor count is not exactly seven");

    (void)printf("%s\n", marker);
    return twx_harness_close(&api);
}

static int run_control_extra_descriptor(const char *path)
{
    return run_control_descriptor_count(path, 8u,
        "LIBRETRO_INPUT_CONTRACT_EXTRA_DESCRIPTOR_PASS");
}

static int run_control_missing_descriptor(const char *path)
{
    return run_control_descriptor_count(path, 6u,
        "LIBRETRO_INPUT_CONTRACT_MISSING_DESCRIPTOR_PASS");
}

/* A two-poll-per-call model is the plausible wrong adapter. The measured
 * per-call poll delta must be one on every non-stopped call. */
static int run_control_polled_twice(const char *path)
{
    twx_input_probe_session session;
    twx_input released;
    unsigned call;

    if (probe_session_start(&session, path) != 0)
        return 1;
    memset(&released, 0, sizeof released);

    for (call = 0; call < 2u; ++call) {
        const unsigned polls_before = twx_harness_rec.input_poll_calls;
        unsigned delta;

        twx_harness_begin_call();
        session.api.run();
        delta = twx_harness_rec.input_poll_calls - polls_before;
        if (delta == 2u) {
            (void)fprintf(stderr,
                "LIBRETRO_HARNESS_MISMATCH: a two-poll-per-call model was accepted\n");
            return 1;
        }
        twx_harness_require(delta == 1u,
            "a non-stopped call did not poll exactly once");
        reference_run(&session.ref, &released);
    }

    (void)printf("LIBRETRO_INPUT_CONTRACT_POLLED_TWICE_PASS\n");
    return probe_session_finish(&session);
}

/* The lane enables input_state_diverges_after_seven before its first call, so a
 * mid-frame re-read would paint a different mid-visible code. Drive the SELECT
 * observation directly and require region 1 and region 2 to agree. */
static int run_control_mid_frame_change(const char *path)
{
    twx_input_probe_session session;
    twx_input_capture cap;
    twx_input released;
    twx_input select_snapshot;

    if (probe_session_start(&session, path) != 0)
        return 1;

    /* Any read beyond the first seven of a call returns a deliberately
     * different value, so an adapter that re-reads state mid-frame diverges. */
    twx_harness_rec.input_state_diverges_after_seven = true;

    memset(&released, 0, sizeof released);
    run_checked_call(&session.api, &session.ref, &released);
    script_only(RETRO_DEVICE_ID_JOYPAD_SELECT);
    set_snapshot(&select_snapshot, 6u);
    run_checked_call(&session.api, &session.ref, &select_snapshot);
    run_checked_call(&session.api, &session.ref, &select_snapshot);
    capture_frame(&cap, &session.ref);

    twx_harness_require(
        region_pixel(cap.frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_SELECT),
        "the mid-frame-change probe did not paint the SELECT code");
    if (region_pixel(cap.frame, TWX_INPUT_PROBE_CENTER_REGION1) !=
        region_pixel(cap.frame, TWX_INPUT_PROBE_CENTER_REGION2)) {
        (void)fprintf(stderr,
            "LIBRETRO_HARNESS_MISMATCH: a mid-frame input change was accepted\n");
        return 1;
    }

    (void)printf("LIBRETRO_INPUT_CONTRACT_MID_FRAME_CHANGE_PASS\n");
    return probe_session_finish(&session);
}

/* A frontend may install no input callbacks at all. The core must still run,
 * read no state and paint the all-zero released code. */
static int run_control_missing_callbacks(const char *path)
{
    twx_input_probe_session session;
    twx_input_capture cap;
    twx_input released;
    unsigned call;

    if (probe_session_start(&session, path) != 0)
        return 1;
    session.api.set_input_poll(NULL);
    session.api.set_input_state(NULL);

    memset(&released, 0, sizeof released);
    for (call = 0; call < 3u; ++call)
        call_expect_deltas(&session, &released, 0u, 0u);
    capture_frame(&cap, &session.ref);
    twx_harness_require(
        region_pixel(cap.frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_RELEASED),
        "a missing input callback did not paint the released code");

    (void)printf("LIBRETRO_INPUT_CONTRACT_MISSING_CALLBACKS_PASS\n");
    return probe_session_finish(&session);
}

/* A NONE port-0 device still polls once, reads no state and paints the
 * all-zero released code. */
static int run_control_none_device(const char *path)
{
    twx_input_probe_session session;
    twx_input_capture cap;
    twx_input released;
    unsigned call;

    if (probe_session_start(&session, path) != 0)
        return 1;
    session.api.set_controller_port_device(0u, RETRO_DEVICE_NONE);

    memset(&released, 0, sizeof released);
    for (call = 0; call < 3u; ++call)
        call_expect_deltas(&session, &released, 1u, 0u);
    capture_frame(&cap, &session.ref);
    twx_harness_require(
        region_pixel(cap.frame, TWX_INPUT_PROBE_CENTER_REGION1) ==
            twx_palette(TWX_INPUT_PROBE_CODE_RELEASED),
        "a NONE port-0 device did not paint the released code");

    (void)printf("LIBRETRO_INPUT_CONTRACT_NONE_DEVICE_PASS\n");
    return probe_session_finish(&session);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *control = NULL;
    twx_input_capture cap;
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
        if (strcmp(control, "swapped-reset-select") == 0)
            return run_control_swapped_reset_select(path);
        if (strcmp(control, "extra-descriptor") == 0)
            return run_control_extra_descriptor(path);
        if (strcmp(control, "missing-descriptor") == 0)
            return run_control_missing_descriptor(path);
        if (strcmp(control, "polled-twice") == 0)
            return run_control_polled_twice(path);
        if (strcmp(control, "mid-frame-change") == 0)
            return run_control_mid_frame_change(path);
        if (strcmp(control, "missing-callbacks") == 0)
            return run_control_missing_callbacks(path);
        if (strcmp(control, "none-device") == 0)
            return run_control_none_device(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    return run_lane(path, &cap, true);
}
