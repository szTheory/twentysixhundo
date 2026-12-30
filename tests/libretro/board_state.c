/* Changed board state through the built libretro module.
 *
 * Two cases for each of SuperChip and E0, driving the real module with the
 * authored frame-producing guests:
 *
 * Round trip. A session runs until the guest has changed its board state, saves
 * with retro_serialize and runs on, recording each call's picture, audio and
 * state. The content is unloaded and loaded again, the state is loaded with
 * retro_unserialize, and the same calls must repeat. A fresh session only
 * anchors on its first call, so pictures and audio are compared from the
 * second.
 *
 * Native snapshot. A native machine runs to the middle of a frame and saves the
 * snapshot the SDL3 host writes. The module loads it and must keep publishing,
 * in step with a native mirror restored from the same bytes.
 *
 * --control skip-restore omits only retro_unserialize and passes only when both
 * cases report mismatches. */

#include "harness_common.h"
#include "libretro.h"
#include "board_state_guest.h"
#include "presentation.h"
#include "video.h"
#include "twentysixhundo/twentysixhundo.h"

#include <stdio.h>
#include <string.h>

#define STATE_SIZE TWX_BOARD_STATE_SNAPSHOT_SIZE
#define IMAGE_SIZE TWX_BOARD_STATE_SC_SIZE
#define LEAD_CALLS 10u
#define COMPARED_CALLS 6u
/* The native snapshot is taken after this many frames, part way down the next
 * one. */
#define MID_RUN_BOUNDARIES 5u
#define MID_RUN_LINES 100u
#define MID_RUN_CLOCKS 117u

typedef struct board_case {
    const char *mapper;
    twx_cartridge_id board;
    int e0;
} board_case;

static const board_case cases[] = {
    {"f8sc-8k", TWX_CART_BANKED_F8SC_8K, 0},
    {"e0-8k", TWX_CART_BANKED_E0_8K, 1}
};

typedef struct call_record {
    bool published;
    uint32_t pixels[TWX_HARNESS_FRAME_WIDTH * TWX_HARNESS_FRAME_HEIGHT];
    unsigned audio_frames;
    int16_t audio[2u * TWX_LIBRETRO_AUDIO_CAPACITY];
    uint8_t state[STATE_SIZE];
} call_record;

static call_record reference_calls[COMPARED_CALLS];
static call_record restored_call;

/* ------------------------------------------------------------------------- */
/* Module session                                                            */
/* ------------------------------------------------------------------------- */

static void session_open(twx_harness_lib *api, const board_case *which,
    const uint8_t *image)
{
    struct retro_game_info game;

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = IMAGE_SIZE;
    twx_harness_option_mapper = which->mapper;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game), "content load was refused");
    twx_harness_require(api->serialize_size() == STATE_SIZE,
        "the loaded board does not report the current state size");
}

static void session_close(twx_harness_lib *api)
{
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
}

static void module_save(twx_harness_lib *api, uint8_t *state)
{
    twx_harness_require(api->serialize(state, STATE_SIZE),
        "retro_serialize refused");
}

/* One retro_run. A diagnostic is a failure. Only a publishing call submits an
 * audio batch. */
static void module_call(twx_harness_lib *api, call_record *record)
{
    const unsigned messages = twx_harness_rec.message_count;
    const unsigned batches = twx_harness_rec.audio_batch_calls;

    twx_harness_begin_call();
    api->run();
    twx_harness_require(twx_harness_rec.message_count == messages,
        "a session that must keep running emitted a diagnostic");
    twx_harness_require(twx_harness_rec.audio_batch_calls - batches <= 1u &&
        !twx_harness_rec.audio_batch_overflow, "unexpected audio batches");
    memset(record, 0, sizeof *record);
    record->published = twx_harness_rec.audio_batch_calls != batches;
    if (record->published) {
        memcpy(record->pixels, twx_harness_rec.video_argb,
            sizeof record->pixels);
        record->audio_frames = twx_harness_rec.audio_batch_frames;
        memcpy(record->audio, twx_harness_rec.audio_batch_data,
            2u * record->audio_frames * sizeof record->audio[0]);
    }
    module_save(api, record->state);
}

static bool same_picture(const call_record *a, const call_record *b)
{
    return memcmp(a->pixels, b->pixels, sizeof a->pixels) == 0;
}

static bool same_audio(const call_record *a, const call_record *b)
{
    return a->audio_frames == b->audio_frames &&
        memcmp(a->audio, b->audio, sizeof a->audio) == 0;
}

/* ------------------------------------------------------------------------- */
/* Round trip                                                                */
/* ------------------------------------------------------------------------- */

static void require_round_trip(twx_harness_lib *api, const board_case *which,
    const uint8_t *image, bool skip_restore)
{
    uint8_t boot[STATE_SIZE];
    uint8_t saved[STATE_SIZE];
    unsigned pictures_equal = 0u, pictures_different = 0u;
    unsigned audio_different = 0u, states_different = 0u;
    unsigned call;

    (void)fprintf(stderr, "case: %s round trip\n", which->mapper);
    session_open(api, which, image);
    module_save(api, boot);
    for (call = 0; call < LEAD_CALLS; ++call) {
        module_call(api, &restored_call);
        twx_harness_require(restored_call.published == (call != 0u),
            "the guest did not publish a frame on every call");
    }
    module_save(api, saved);
    twx_harness_require(board_state_changed(saved, boot, which->e0) != 0,
        "saved board state does not differ from power-on");
    for (call = 0; call < COMPARED_CALLS; ++call) {
        module_call(api, &reference_calls[call]);
        twx_harness_require(reference_calls[call].published &&
                reference_calls[call].audio_frames != 0u,
            "the uninterrupted session stopped publishing");
        if (call != 0u)
            twx_harness_require(
                !same_picture(&reference_calls[call - 1u],
                    &reference_calls[call]) &&
                !same_audio(&reference_calls[call - 1u],
                    &reference_calls[call]),
                "successive calls do not differ in picture and audio");
    }
    session_close(api);

    session_open(api, which, image);
    if (!skip_restore)
        twx_harness_require(api->unserialize(saved, sizeof saved),
            "retro_unserialize refused the saved state");
    for (call = 0; call < COMPARED_CALLS; ++call) {
        module_call(api, &restored_call);
        /* A fresh presentation only anchors on its first boundary. */
        twx_harness_require(restored_call.published == (call != 0u),
            "the reloaded session did not publish from its second call");
        if (memcmp(restored_call.state, reference_calls[call].state,
                STATE_SIZE) != 0)
            ++states_different;
        if (call == 0u)
            continue;
        if (same_picture(&restored_call, &reference_calls[call]))
            ++pictures_equal;
        else
            ++pictures_different;
        if (!same_audio(&restored_call, &reference_calls[call]))
            ++audio_different;
    }
    if (skip_restore) {
        twx_harness_require(pictures_different != 0u && pictures_equal == 0u,
            "skipped restore was not detected in the picture");
        twx_harness_require(audio_different != 0u,
            "skipped restore was not detected in the audio");
        twx_harness_require(states_different == COMPARED_CALLS &&
                board_state_changed(restored_call.state,
                    reference_calls[COMPARED_CALLS - 1u].state, which->e0) != 0,
            "skipped restore was not detected in the board state");
    } else {
        twx_harness_require(states_different == 0u,
            "restored states differ from the uninterrupted session");
        twx_harness_require(pictures_different == 0u,
            "restored pictures differ from the uninterrupted session");
        twx_harness_require(audio_different == 0u,
            "restored audio differs from the uninterrupted session");
    }
    session_close(api);
}

/* ------------------------------------------------------------------------- */
/* Native snapshot                                                           */
/* ------------------------------------------------------------------------- */

typedef struct native_run {
    twx_machine *machine;
    twx_presentation presentation;
    twx_input input;
    uint64_t boundaries;
} native_run;

static void native_open(native_run *run, const board_case *which,
    const uint8_t *image)
{
    memset(run, 0, sizeof *run);
    twx_presentation_select_region(&run->presentation, TWX_PRESENTATION_NTSC);
    twx_harness_require(
        twx_machine_create(
            twx_presentation_profile_for_region(TWX_PRESENTATION_NTSC),
            &run->machine) == TWX_OK &&
        twx_machine_load_cartridge(run->machine, which->board, image,
            IMAGE_SIZE) == TWX_OK,
        "native machine setup failed");
}

static void native_save(const native_run *run, uint8_t *state)
{
    size_t written = 0u;

    twx_harness_require(
        twx_machine_save_snapshot(run->machine, state, STATE_SIZE,
            &written) == TWX_OK && written == STATE_SIZE,
        "native snapshot failed");
}

static void native_span(native_run *run, unsigned clocks,
    twx_av_sample *samples)
{
    twx_output_buffers output;
    twx_advance_result result;

    memset(&result, 0, sizeof result);
    output.samples = samples;
    output.capacity_color_clocks = clocks;
    output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
    twx_harness_require(
        twx_machine_advance(run->machine, &run->input, clocks, &output,
            &result) == TWX_OK && result.consumed_color_clocks == clocks,
        "native advance failed");
    run->boundaries += result.observed_frame_boundaries;
}

/* One call with the adapter's stop rule. True when it published a frame. */
static bool native_call(native_run *run)
{
    const uint64_t frames = run->presentation.frames;
    const uint64_t seen = run->presentation.boundaries;
    const uint64_t boundaries = run->boundaries;
    unsigned chunk;

    for (chunk = 0; chunk < TWX_LIBRETRO_MAX_CHUNKS; ++chunk) {
        twx_av_sample samples[TWX_LIBRETRO_CHUNK];

        native_span(run, TWX_LIBRETRO_CHUNK, samples);
        twx_harness_require(
            twx_presentation_consume(&run->presentation, samples,
                TWX_LIBRETRO_CHUNK),
            "native presentation refused a span");
        if (run->presentation.frames != frames ||
            run->presentation.boundaries != seen ||
            run->boundaries != boundaries)
            break;
    }
    return run->presentation.frames != frames;
}

static void require_native_snapshot(twx_harness_lib *api,
    const board_case *which, const uint8_t *image, bool skip_restore)
{
    native_run source, mirror;
    twx_av_sample samples[TWX_LIBRETRO_CHUNK];
    uint8_t boot[STATE_SIZE], saved[STATE_SIZE], expected[STATE_SIZE];
    unsigned published = 0u, matching = 0u;
    unsigned call, line;

    (void)fprintf(stderr, "case: %s native snapshot\n", which->mapper);
    native_open(&source, which, image);
    native_save(&source, boot);
    while (source.boundaries < MID_RUN_BOUNDARIES)
        native_span(&source, TWX_LIBRETRO_CHUNK, samples);
    for (line = 0; line < MID_RUN_LINES; ++line)
        native_span(&source, TWX_LIBRETRO_CHUNK, samples);
    native_span(&source, MID_RUN_CLOCKS, samples);
    native_save(&source, saved);
    twx_harness_require(board_state_changed(saved, boot, which->e0) != 0,
        "native snapshot board state does not differ from power-on");
    twx_machine_destroy(source.machine);

    native_open(&mirror, which, image);
    twx_harness_require(
        twx_machine_restore_snapshot(mirror.machine, saved, sizeof saved) ==
            TWX_OK,
        "native mirror restore failed");
    session_open(api, which, image);
    if (!skip_restore)
        twx_harness_require(api->unserialize(saved, sizeof saved),
            "retro_unserialize refused the native snapshot");
    for (call = 0; call < COMPARED_CALLS; ++call) {
        const bool expected_frame = native_call(&mirror);

        module_call(api, &restored_call);
        twx_harness_require(expected_frame == (call != 0u),
            "the native mirror did not publish from its second call");
        twx_harness_require(restored_call.published == (call != 0u),
            "publication did not continue after the native snapshot");
        if (!restored_call.published)
            continue;
        ++published;
        if (memcmp(restored_call.pixels, mirror.presentation.pixels,
                sizeof restored_call.pixels) == 0)
            ++matching;
    }
    native_save(&mirror, expected);
    if (skip_restore) {
        twx_harness_require(matching == 0u,
            "skipped restore was not detected against the native mirror");
        twx_harness_require(board_state_changed(restored_call.state, expected,
                which->e0) != 0,
            "skipped restore was not detected in the native board state");
    } else {
        twx_harness_require(matching == published,
            "a picture differs from the native mirror");
        twx_harness_require(memcmp(restored_call.state, expected,
                STATE_SIZE) == 0,
            "the module state differs from the native mirror");
    }
    session_close(api);
    twx_machine_destroy(mirror.machine);
}

int main(int argc, char **argv)
{
    static uint8_t image[IMAGE_SIZE];
    twx_harness_lib api;
    bool skip_restore = false;
    size_t i;

    if (argc == 4 && strcmp(argv[2], "--control") == 0 &&
        strcmp(argv[3], "skip-restore") == 0)
        skip_restore = true;
    else if (argc != 2) {
        (void)fprintf(stderr,
            "usage: %s <twx_libretro.so> [--control skip-restore]\n", argv[0]);
        return 2;
    }
    if (twx_harness_open(argv[1], &api) != 0)
        return 1;
    twx_harness_install(&api);
    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const board_case *which = &cases[i];
        const size_t size = which->e0
            ? board_state_build_e0_guest(image, sizeof image)
            : board_state_build_sc_guest(image, sizeof image);

        twx_harness_require(size == IMAGE_SIZE, "guest build failed");
        require_round_trip(&api, which, image, skip_restore);
        require_native_snapshot(&api, which, image, skip_restore);
    }

    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();
    if (twx_harness_close(&api) != 0)
        return 1;
    if (skip_restore)
        (void)printf("LIBRETRO_BOARD_STATE_SKIPPED_RESTORE_PASS: boards=2 "
            "round-trip and native-snapshot mismatches detected\n");
    else
        (void)printf("LIBRETRO_BOARD_STATE_PASS: boards=2 calls=%u state=%u\n",
            COMPARED_CALLS, STATE_SIZE);
    return 0;
}
