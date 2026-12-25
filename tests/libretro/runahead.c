/* Real-module run-ahead determinism harness for the twentysixhundo libretro
 * core.
 *
 * The harness dlopens the built module through harness_common, loads the
 * authored "input-probe" guest with a held D-pad Right, and drives the
 * RetroArch single-instance run-ahead model: save the 692-byte format-8/9
 * snapshot, run `depth` speculative retro_run calls whose video and audio are
 * discarded, restore the saved snapshot, then run the real frame and capture
 * its published pixels, submitted audio batch and post-call state.
 *
 * The lane proves SAVE-02's positive half at depths 1, 2 and 3: the real call's
 * frame is byte-identical to an uninterrupted reference call, the submitted
 * audio batch is sample-exact and count-equal to the reference stream, and the
 * 692-byte state after the real call equals the reference state. A second
 * rollback from the same saved snapshot must reproduce the same video, audio
 * and state, so a field outside the blob that only diverges after a rollback
 * fails the comparison.
 *
 * The live lockstep reference runs the same machine, fixture, held snapshot and
 * 228-by-352 chunk loop through its own presentation and per-call PCM
 * accumulator. No captured emulator output is stored as the expected result;
 * the reference is computed live. The held Right keeps the position counter
 * moving so the frame hash is phase-sensitive, and the comparison is by FNV-1a
 * 64 over the published pixels, never a stored golden. */

#include "harness_common.h"
#include "libretro.h"
#include "audio.h"
#include "diagnostic_recipe_internal.h"
#include "presentation.h"
#include "video.h"
#include "twentysixhundo/twentysixhundo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The chunk budget and outer cap are the adapter's, not a harness copy, so a
 * change to the adapter contract cannot leave the reference modelling a
 * different loop. */
#define TWX_CHUNK TWX_LIBRETRO_CHUNK
#define TWX_MAX_CHUNKS TWX_LIBRETRO_MAX_CHUNKS

/* The serialized payload is the frozen native format-8/9 snapshot. */
#define TWX_RUNAHEAD_STATE_SIZE 692u

/* Both the module and the reference are warmed up in lockstep before the first
 * run-ahead comparison, past the anchor call that publishes no frame. */
#define TWX_RUNAHEAD_WARMUP 4u

/* Real calls compared per depth lane. */
#define TWX_RUNAHEAD_CALLS 8u

/* The per-call mono sample bound: the adapter's 1024-frame accumulator
 * capacity, which a 262-line frame's ~801 samples stay well below. */
#define TWX_RUNAHEAD_CALL_PCM TWX_LIBRETRO_AUDIO_CAPACITY

/* The largest registered speculative depth. */
#define TWX_RUNAHEAD_MAX_DEPTH 3u

/* ------------------------------------------------------------------------- */
/* Live lockstep reference                                                   */
/* ------------------------------------------------------------------------- */

typedef struct twx_runahead_reference {
    twx_machine *machine;
    /* The presentation supplies the frame that ends a call and the published
     * pixels compared against the module. */
    twx_presentation presentation;
    uint64_t native_boundaries;
    /* The mono samples this one call produced, accumulated across its chunks
     * exactly as the adapter accumulates them. */
    size_t call_pcm_count;
    int16_t call_pcm[TWX_RUNAHEAD_CALL_PCM];
} twx_runahead_reference;

static void reference_create(twx_runahead_reference *ref, const uint8_t *image,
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

static void reference_destroy(twx_runahead_reference *ref)
{
    twx_machine_destroy(ref->machine);
    ref->machine = NULL;
}

/* Advance the reference by one 228-clock chunk with the caller's held
 * snapshot, feed the raw span to its own presentation and append exactly the
 * int16 samples the core accessor produced for that chunk. */
static void reference_chunk(twx_runahead_reference *ref, const twx_input *input)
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
        int16_t pcm[TWX_LIBRETRO_AUDIO_SCRATCH_MAX];
        size_t count = 0u;

        twx_harness_require(
            twx_presentation_consume(&ref->presentation, samples,
                result.samples_written),
            "reference presentation refused a span");
        twx_harness_require(
            twx_machine_audio_read(ref->machine, pcm,
                TWX_LIBRETRO_AUDIO_SCRATCH_MAX, &count, NULL) == TWX_OK,
            "reference accessor refused a span");
        twx_harness_require(
            count <= TWX_RUNAHEAD_CALL_PCM - ref->call_pcm_count,
            "reference per-call PCM overflow");
        if (count != 0u)
            memcpy(ref->call_pcm + ref->call_pcm_count, pcm,
                count * sizeof(int16_t));
        ref->call_pcm_count += count;
    }
}

/* One uninterrupted reference call: advance in bounded chunks with the held
 * snapshot, stop on the first increase of the reference frames, presentation
 * boundaries or native boundaries, and reset the per-call PCM accumulator
 * first. */
static void reference_run(twx_runahead_reference *ref, const twx_input *input)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    ref->call_pcm_count = 0u;
    for (chunk = 0; chunk < TWX_MAX_CHUNKS; ++chunk) {
        reference_chunk(ref, input);
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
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
/* Run-ahead model                                                           */
/* ------------------------------------------------------------------------- */

/* A result holds one published call's batch. The leaked-audio control also
 * models a broken host that prepends the anchor call's batch, so the buffer
 * holds two calls' worth. */
#define TWX_RUNAHEAD_RESULT_PCM (2u * TWX_RUNAHEAD_CALL_PCM)

typedef struct twx_runahead_result {
    uint64_t video_hash;
    size_t audio_frames;
    int16_t audio[2u * TWX_RUNAHEAD_RESULT_PCM];
    uint8_t state[TWX_RUNAHEAD_STATE_SIZE];
} twx_runahead_result;

/* Run the real call and capture its published frame, submitted audio batch and
 * post-call 692-byte state. Every run-ahead model below funnels its real call
 * through this one capture so the comparison is identical across controls. */
static void capture_real_call(twx_harness_lib *api, twx_runahead_result *out)
{
    unsigned video_before;
    unsigned batch_before;
    size_t frames;
    size_t k;

    memset(out, 0, sizeof *out);

    video_before = twx_harness_rec.video_nonnull_calls;
    batch_before = twx_harness_rec.audio_batch_calls;
    twx_harness_begin_call();
    api->run();

    twx_harness_require(
        twx_harness_rec.video_nonnull_calls == video_before + 1u,
        "the real run-ahead call published no frame");
    twx_harness_require(
        twx_harness_rec.video_width == TWX_HARNESS_FRAME_WIDTH &&
        twx_harness_rec.video_height == TWX_HARNESS_FRAME_HEIGHT &&
        twx_harness_rec.video_pitch ==
            TWX_HARNESS_FRAME_WIDTH * sizeof(uint32_t),
        "the real run-ahead frame is not 160x192 pitch 640");
    twx_harness_require(
        twx_harness_rec.audio_batch_calls == batch_before + 1u,
        "the real run-ahead call submitted no audio batch");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "the real run-ahead audio batch exceeded the capture buffer");
    frames = (size_t)twx_harness_rec.audio_batch_frames;
    twx_harness_require(frames > 0u && frames <= TWX_RUNAHEAD_CALL_PCM,
        "the real run-ahead audio batch count is empty or oversized");
    for (k = 0; k < frames; ++k)
        twx_harness_require(
            twx_harness_rec.audio_batch_data[2u * k] ==
            twx_harness_rec.audio_batch_data[2u * k + 1u],
            "a real run-ahead audio frame left value differs from its right");

    out->audio_frames = frames;
    memcpy(out->audio, twx_harness_rec.audio_batch_data,
        frames * 2u * sizeof(int16_t));
    out->video_hash = fnv1a64(twx_harness_rec.video_argb,
        sizeof twx_harness_rec.video_argb);
    twx_harness_require(api->serialize(out->state, TWX_RUNAHEAD_STATE_SIZE),
        "retro_serialize refused the post-call state");
}

/* One run-ahead pass from the saved pre-call snapshot: establish the saved
 * state, run `depth` speculative frames whose output is discarded, roll back to
 * the saved state and run the real frame. Only the real call's frame, audio
 * batch and post-call state are captured. */
static void module_run_ahead(twx_harness_lib *api, const uint8_t *saved,
                             unsigned depth, twx_runahead_result *out)
{
    unsigned i;

    /* The second rollback begins one real call after the first, so start every
     * pass from the saved pre-call state. */
    twx_harness_require(api->unserialize(saved, TWX_RUNAHEAD_STATE_SIZE),
        "retro_unserialize refused the saved state before run-ahead");

    /* Speculative frames: their published frames and submitted audio batches
     * are overwritten by the real call below and never enter the comparison. */
    for (i = 0; i < depth; ++i) {
        twx_harness_begin_call();
        api->run();
    }

    /* Roll back to the saved state and run the real frame. */
    twx_harness_require(api->unserialize(saved, TWX_RUNAHEAD_STATE_SIZE),
        "retro_unserialize refused the saved state after run-ahead");

    capture_real_call(api, out);
}

/* The plausible broken host omits the restore after the speculative frames, so
 * the real call runs from the post-speculative state. */
static void module_run_ahead_omitted_load(twx_harness_lib *api,
                                          const uint8_t *saved, unsigned depth,
                                          twx_runahead_result *out)
{
    unsigned i;

    twx_harness_require(api->unserialize(saved, TWX_RUNAHEAD_STATE_SIZE),
        "retro_unserialize refused the saved state before run-ahead");
    for (i = 0; i < depth; ++i) {
        twx_harness_begin_call();
        api->run();
    }
    /* No restore here: the real call runs from the post-speculative state. */
    capture_real_call(api, out);
}

/* The plausible broken host restores a stale pre-call snapshot for the real
 * call instead of the current one. */
static void module_run_ahead_stale_load(twx_harness_lib *api,
                                        const uint8_t *current,
                                        const uint8_t *stale, unsigned depth,
                                        twx_runahead_result *out)
{
    unsigned i;

    twx_harness_require(api->unserialize(current, TWX_RUNAHEAD_STATE_SIZE),
        "retro_unserialize refused the current state before run-ahead");
    for (i = 0; i < depth; ++i) {
        twx_harness_begin_call();
        api->run();
    }
    twx_harness_require(api->unserialize(stale, TWX_RUNAHEAD_STATE_SIZE),
        "retro_unserialize refused the stale state after run-ahead");
    capture_real_call(api, out);
}

/* The plausible broken host applies the previous call's input snapshot to the
 * real call, one call late. */
static void module_run_ahead_late_input(twx_harness_lib *api,
                                        const uint8_t *saved, unsigned depth,
                                        const int16_t *late_script,
                                        twx_runahead_result *out)
{
    int16_t current[16];
    unsigned i;

    twx_harness_require(api->unserialize(saved, TWX_RUNAHEAD_STATE_SIZE),
        "retro_unserialize refused the saved state before run-ahead");
    for (i = 0; i < depth; ++i) {
        twx_harness_begin_call();
        api->run();
    }
    twx_harness_require(api->unserialize(saved, TWX_RUNAHEAD_STATE_SIZE),
        "retro_unserialize refused the saved state after run-ahead");
    memcpy(current, twx_harness_rec.input_script, sizeof current);
    memcpy(twx_harness_rec.input_script, late_script, sizeof current);
    capture_real_call(api, out);
    memcpy(twx_harness_rec.input_script, current, sizeof current);
}

/* The result's audio batch is count-equal and sample-exact to the reference's
 * per-call mono stream. An empty reference or a batch with a different count
 * never matches. This is the lane's real audio comparison: the positive model
 * must match it, and the leaked-audio control must be rejected by it. */
static bool audio_batch_matches(const twx_runahead_result *result,
                                const twx_runahead_reference *ref)
{
    size_t k;

    if (ref->call_pcm_count == 0u ||
        result->audio_frames != ref->call_pcm_count)
        return false;
    for (k = 0; k < result->audio_frames; ++k) {
        if (result->audio[2u * k] != ref->call_pcm[k])
            return false;
    }
    return true;
}

/* The real call's audio batch must be count-equal and sample-exact to the
 * reference's per-call mono stream. An empty batch is never accepted. */
static void compare_audio(const twx_runahead_result *result,
                          const twx_runahead_reference *ref)
{
    twx_harness_require(ref->call_pcm_count > 0u,
        "the reference call produced no PCM samples");
    twx_harness_require(result->audio_frames == ref->call_pcm_count,
        "the real run-ahead audio count differs from the reference");
    twx_harness_require(audio_batch_matches(result, ref),
        "a real run-ahead audio sample differs from the reference");
}

/* ------------------------------------------------------------------------- */
/* Shared lane setup and comparison helpers                                  */
/* ------------------------------------------------------------------------- */

typedef struct twx_runahead_lane {
    twx_harness_lib api;
    twx_runahead_reference ref;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    struct retro_game_info game;
} twx_runahead_lane;

/* Open the real module, install the recorder, create the live reference and
 * load the authored input-probe. `hold_right` selects the held D-pad snapshot
 * that keeps the position counter moving; a control that needs a later press
 * starts released and sets the script itself. */
static int lane_open(const char *path, twx_runahead_lane *lane, bool hold_right)
{
    memset(lane, 0, sizeof *lane);
    if (twx_harness_open(path, &lane->api) != 0)
        return 1;
    twx_harness_install(&lane->api);

    twx_harness_phase = TWX_PHASE_INIT;
    lane->api.init();

    twx_harness_require(
        twx_fixture_build_input_probe(lane->image, sizeof lane->image) ==
            sizeof lane->image,
        "input-probe fixture build failed");
    reference_create(&lane->ref, lane->image, sizeof lane->image);

    memset(twx_harness_rec.input_script, 0, sizeof twx_harness_rec.input_script);
    if (hold_right)
        twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_RIGHT] = 1;

    memset(&lane->game, 0, sizeof lane->game);
    lane->game.data = lane->image;
    lane->game.size = sizeof lane->image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(lane->api.load_game(&lane->game),
        "input-probe content load was refused");
    return 0;
}

static int lane_close(twx_runahead_lane *lane)
{
    twx_harness_phase = TWX_PHASE_UNLOADING;
    lane->api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    lane->api.deinit();
    reference_destroy(&lane->ref);
    return twx_harness_close(&lane->api);
}

static uint64_t reference_video_hash(const twx_runahead_reference *ref)
{
    return fnv1a64(ref->presentation.pixels,
        sizeof twx_harness_rec.video_argb);
}

/* The wrong state model must change the published frame and the post-call
 * 692-byte state versus the reference. The silent fixture's audio stream is not
 * a discriminator for these controls. */
static void require_state_model_rejected(const twx_runahead_result *wrong,
                                         const twx_runahead_reference *ref,
                                         const uint8_t *ref_state,
                                         const char *video_message,
                                         const char *state_message)
{
    twx_harness_require(wrong->video_hash != reference_video_hash(ref),
        video_message);
    twx_harness_require(
        memcmp(wrong->state, ref_state, TWX_RUNAHEAD_STATE_SIZE) != 0,
        state_message);
}

/* The correct model at the same depth must match the reference on video,
 * audio and state; this is the positive sibling every control carries. */
static void require_state_model_matches(const twx_runahead_result *right,
                                        const twx_runahead_reference *ref,
                                        const uint8_t *ref_state,
                                        const char *video_message,
                                        const char *state_message)
{
    twx_harness_require(right->video_hash == reference_video_hash(ref),
        video_message);
    twx_harness_require(
        memcmp(right->state, ref_state, TWX_RUNAHEAD_STATE_SIZE) == 0,
        state_message);
    compare_audio(right, ref);
}

/* ------------------------------------------------------------------------- */
/* Lane                                                                      */
/* ------------------------------------------------------------------------- */

static int run_depth(const char *path, unsigned depth, bool announce)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t saved[TWX_RUNAHEAD_STATE_SIZE];
    uint8_t ref_state[TWX_RUNAHEAD_STATE_SIZE];
    twx_runahead_reference ref;
    twx_runahead_result pass1;
    twx_runahead_result pass2;
    twx_input held;
    size_t written = 0u;
    unsigned call;

    memset(&held, 0, sizeof held);
    held.joystick_right = true;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    twx_harness_require(
        twx_fixture_build_input_probe(image, sizeof image) == sizeof image,
        "input-probe fixture build failed");
    reference_create(&ref, image, sizeof image);

    /* Hold D-pad Right for the whole lane: the guest position counter advances
     * every call, so the published frame hash is phase-sensitive. */
    memset(twx_harness_rec.input_script, 0,
        sizeof twx_harness_rec.input_script);
    twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_RIGHT] = 1;

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "input-probe content load was refused");

    /* Warm up the module and the reference in lockstep past the anchor call
     * that publishes no frame. */
    for (call = 0; call < TWX_RUNAHEAD_WARMUP; ++call) {
        twx_harness_begin_call();
        api.run();
        reference_run(&ref, &held);
    }

    for (call = 0; call < TWX_RUNAHEAD_CALLS; ++call) {
        /* The pre-call state every run-ahead pass rolls back to. */
        twx_harness_require(api.serialize(saved, sizeof saved),
            "retro_serialize refused the pre-call state");

        /* The uninterrupted reference call from the same logical state. */
        reference_run(&ref, &held);
        twx_harness_require(
            twx_machine_save_snapshot(ref.machine, ref_state,
                sizeof ref_state, &written) == TWX_OK &&
            written == TWX_RUNAHEAD_STATE_SIZE,
            "reference snapshot save failed");

        /* Pass 1: save/run-ahead/restore/real, compared to the reference. */
        module_run_ahead(&api, saved, depth, &pass1);
        twx_harness_require(
            pass1.video_hash ==
                fnv1a64(ref.presentation.pixels,
                    sizeof twx_harness_rec.video_argb),
            "the run-ahead frame differs from the uninterrupted reference");
        compare_audio(&pass1, &ref);
        twx_harness_require(
            memcmp(pass1.state, ref_state, TWX_RUNAHEAD_STATE_SIZE) == 0,
            "the run-ahead state after the real call differs from the reference");

        /* Pass 2: a second rollback from the same saved state must reproduce
         * the same video, audio and state. */
        module_run_ahead(&api, saved, depth, &pass2);
        twx_harness_require(pass2.video_hash == pass1.video_hash,
            "a second rollback produced a different frame");
        twx_harness_require(pass2.audio_frames == pass1.audio_frames,
            "a second rollback produced a different audio count");
        twx_harness_require(
            memcmp(pass2.audio, pass1.audio,
                pass1.audio_frames * 2u * sizeof(int16_t)) == 0,
            "a second rollback produced different audio samples");
        twx_harness_require(
            memcmp(pass2.state, pass1.state, TWX_RUNAHEAD_STATE_SIZE) == 0,
            "a second rollback produced a different state");

        if (announce && call + 1u == TWX_RUNAHEAD_CALLS) {
            (void)printf(
                "LIBRETRO_RUNAHEAD_DEPTH%u_PASS calls=%u video=%016llx "
                "audio_frames=%zu state=%016llx\n",
                depth, TWX_RUNAHEAD_CALLS,
                (unsigned long long)pass1.video_hash,
                pass1.audio_frames,
                (unsigned long long)fnv1a64(pass1.state,
                    TWX_RUNAHEAD_STATE_SIZE));
        }
    }

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    reference_destroy(&ref);

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Named broken-host controls                                                */
/* ------------------------------------------------------------------------- */

/* The omitted-load control skips the restore after the speculative frame, so
 * the real call runs from the post-speculative state. The wrong frame and
 * 692-byte state must differ from the reference; the correct depth-1 model at
 * the same call must match, so the control is not vacuous. The input-probe's
 * audio is silent, so the correct and wrong models submit an equal count of
 * all-zero samples; the batch count is the discriminator only for leaked
 * audio. */
static int run_control_omitted_load(const char *path)
{
    twx_runahead_lane lane;
    uint8_t saved[TWX_RUNAHEAD_STATE_SIZE];
    uint8_t ref_state[TWX_RUNAHEAD_STATE_SIZE];
    twx_runahead_result wrong;
    twx_runahead_result right;
    twx_input held;
    size_t written = 0u;
    unsigned call;

    memset(&held, 0, sizeof held);
    held.joystick_right = true;

    if (lane_open(path, &lane, true) != 0)
        return 1;

    for (call = 0; call < TWX_RUNAHEAD_WARMUP; ++call) {
        twx_harness_begin_call();
        lane.api.run();
        reference_run(&lane.ref, &held);
    }

    for (call = 0; call < TWX_RUNAHEAD_CALLS; ++call) {
        twx_harness_require(lane.api.serialize(saved, sizeof saved),
            "retro_serialize refused the pre-call state");
        reference_run(&lane.ref, &held);
        twx_harness_require(
            twx_machine_save_snapshot(lane.ref.machine, ref_state,
                sizeof ref_state, &written) == TWX_OK &&
            written == TWX_RUNAHEAD_STATE_SIZE,
            "reference snapshot save failed");

        module_run_ahead_omitted_load(&lane.api, saved, 1u, &wrong);
        require_state_model_rejected(&wrong, &lane.ref, ref_state,
            "an omitted restore produced the reference frame",
            "an omitted restore produced the reference state");

        module_run_ahead(&lane.api, saved, 1u, &right);
        require_state_model_matches(&right, &lane.ref, ref_state,
            "the correct depth-1 model differs from the reference frame",
            "the correct depth-1 model differs from the reference state");
    }

    (void)printf("LIBRETRO_RUNAHEAD_OMITTED_LOAD_PASS\n");
    return lane_close(&lane);
}

/* The stale-load control restores the previous call's pre-call snapshot for
 * the current real call. Replaying the earlier call must change the frame and
 * the 692-byte state versus the reference; the correct model restoring the
 * current snapshot at the same call must match. */
static int run_control_stale_load(const char *path)
{
    twx_runahead_lane lane;
    uint8_t stale[TWX_RUNAHEAD_STATE_SIZE];
    uint8_t current[TWX_RUNAHEAD_STATE_SIZE];
    uint8_t ref_state[TWX_RUNAHEAD_STATE_SIZE];
    twx_runahead_result wrong;
    twx_runahead_result right;
    twx_input held;
    size_t written = 0u;
    bool have_stale = false;
    unsigned call;

    memset(&held, 0, sizeof held);
    held.joystick_right = true;

    if (lane_open(path, &lane, true) != 0)
        return 1;

    for (call = 0; call < TWX_RUNAHEAD_WARMUP; ++call) {
        twx_harness_begin_call();
        lane.api.run();
        reference_run(&lane.ref, &held);
    }

    for (call = 0; call < TWX_RUNAHEAD_CALLS; ++call) {
        twx_harness_require(lane.api.serialize(current, sizeof current),
            "retro_serialize refused the pre-call state");
        reference_run(&lane.ref, &held);
        twx_harness_require(
            twx_machine_save_snapshot(lane.ref.machine, ref_state,
                sizeof ref_state, &written) == TWX_OK &&
            written == TWX_RUNAHEAD_STATE_SIZE,
            "reference snapshot save failed");

        if (have_stale) {
            module_run_ahead_stale_load(&lane.api, current, stale, 1u, &wrong);
            require_state_model_rejected(&wrong, &lane.ref, ref_state,
                "a stale restore produced the reference frame",
                "a stale restore produced the reference state");
        }

        module_run_ahead(&lane.api, current, 1u, &right);
        require_state_model_matches(&right, &lane.ref, ref_state,
            "the correct depth-1 model differs from the reference frame",
            "the correct depth-1 model differs from the reference state");

        memcpy(stale, current, sizeof stale);
        have_stale = true;
    }

    (void)printf("LIBRETRO_RUNAHEAD_STALE_LOAD_PASS\n");
    return lane_close(&lane);
}

/* The late-input control presses Right inside the compared window and applies
 * the previous call's released snapshot to the press call. The silent fixture
 * changes its guest state, so the frame and 692-byte state must differ from the
 * on-time reference; the on-time model must match. */
static int run_control_late_input(const char *path)
{
    twx_runahead_lane lane;
    uint8_t saved[TWX_RUNAHEAD_STATE_SIZE];
    uint8_t ref_state[TWX_RUNAHEAD_STATE_SIZE];
    int16_t late_script[16];
    twx_runahead_result wrong;
    twx_runahead_result right;
    twx_input released;
    twx_input held;
    size_t written = 0u;
    unsigned call;

    memset(&released, 0, sizeof released);
    memset(&held, 0, sizeof held);
    held.joystick_right = true;

    if (lane_open(path, &lane, false) != 0)
        return 1;

    /* Released through the warm-up and call 0, then Right held from call 1. */
    for (call = 0; call < TWX_RUNAHEAD_WARMUP; ++call) {
        twx_harness_begin_call();
        lane.api.run();
        reference_run(&lane.ref, &released);
    }

    for (call = 0; call < TWX_RUNAHEAD_CALLS; ++call) {
        const twx_input *current = call == 0u ? &released : &held;

        if (call == 1u)
            twx_harness_rec.input_script[RETRO_DEVICE_ID_JOYPAD_RIGHT] = 1;
        twx_harness_require(lane.api.serialize(saved, sizeof saved),
            "retro_serialize refused the pre-call state");
        reference_run(&lane.ref, current);
        twx_harness_require(
            twx_machine_save_snapshot(lane.ref.machine, ref_state,
                sizeof ref_state, &written) == TWX_OK &&
            written == TWX_RUNAHEAD_STATE_SIZE,
            "reference snapshot save failed");

        if (call == 1u) {
            /* The late model applies call 0's released snapshot to call 1. */
            memcpy(late_script, twx_harness_rec.input_script,
                sizeof late_script);
            late_script[RETRO_DEVICE_ID_JOYPAD_RIGHT] = 0;
            module_run_ahead_late_input(&lane.api, saved, 1u, late_script,
                &wrong);
            require_state_model_rejected(&wrong, &lane.ref, ref_state,
                "a one-call-late input produced the reference frame",
                "a one-call-late input produced the reference state");
        }

        module_run_ahead(&lane.api, saved, 1u, &right);
        require_state_model_matches(&right, &lane.ref, ref_state,
            "the on-time depth-1 model differs from the reference frame",
            "the on-time depth-1 model differs from the reference state");
    }

    (void)printf("LIBRETRO_RUNAHEAD_LATE_INPUT_PASS\n");
    return lane_close(&lane);
}

/* The leaked-audio control carries the anchor call's accumulated PCM into the
 * next publishing call's batch. It builds that batch explicitly (the anchor
 * frames prepended to the real batch) and requires the lane's audio
 * comparison to reject it while accepting the correct model's batch. The
 * input-probe's audio is silent, so the samples are all zero for both models
 * and the batch count is the discriminator. The discarded model must match the
 * reference frame and state. */
static int run_control_leaked_audio(const char *path)
{
    twx_runahead_lane lane;
    uint8_t saved[TWX_RUNAHEAD_STATE_SIZE];
    uint8_t ref_state[TWX_RUNAHEAD_STATE_SIZE];
    twx_runahead_result right;
    twx_runahead_result leaked;
    int16_t anchor_pcm[TWX_RUNAHEAD_CALL_PCM];
    twx_input held;
    size_t written = 0u;
    size_t anchor_frames;
    size_t k;

    memset(&held, 0, sizeof held);
    held.joystick_right = true;

    if (lane_open(path, &lane, true) != 0)
        return 1;

    /* Call 0 is the anchor: it publishes no frame, so the correct adapter
     * discards its PCM and submits no batch. The reference keeps its count. */
    {
        const unsigned video_before = twx_harness_rec.video_nonnull_calls;
        const unsigned batch_before = twx_harness_rec.audio_batch_calls;

        twx_harness_begin_call();
        lane.api.run();
        twx_harness_require(
            twx_harness_rec.video_nonnull_calls == video_before,
            "the anchor call published a frame");
        twx_harness_require(
            twx_harness_rec.audio_batch_calls == batch_before,
            "the anchor call submitted an audio batch");
    }
    reference_run(&lane.ref, &held);
    anchor_frames = lane.ref.call_pcm_count;
    twx_harness_require(anchor_frames > 0u,
        "the anchor call produced no PCM samples");
    memcpy(anchor_pcm, lane.ref.call_pcm, anchor_frames * sizeof(int16_t));

    twx_harness_require(lane.api.serialize(saved, sizeof saved),
        "retro_serialize refused the publishing pre-call state");
    reference_run(&lane.ref, &held);
    twx_harness_require(
        twx_machine_save_snapshot(lane.ref.machine, ref_state,
            sizeof ref_state, &written) == TWX_OK &&
        written == TWX_RUNAHEAD_STATE_SIZE,
        "reference snapshot save failed");

    module_run_ahead(&lane.api, saved, 1u, &right);
    require_state_model_matches(&right, &lane.ref, ref_state,
        "the discarded-audio model differs from the reference frame",
        "the discarded-audio model differs from the reference state");

    /* The broken host carries the anchor call's PCM into this publishing
     * batch: the anchor frames are prepended to the real batch. Build that
     * result and require the lane's real audio comparison to reject it while
     * it accepts the correct model's batch. */
    twx_harness_require(
        right.audio_frames + anchor_frames <= TWX_RUNAHEAD_RESULT_PCM,
        "the leaked-audio model does not fit the result buffer");
    leaked = right;
    memmove(leaked.audio + 2u * anchor_frames, leaked.audio,
        right.audio_frames * 2u * sizeof(int16_t));
    for (k = 0u; k < anchor_frames; ++k) {
        leaked.audio[2u * k] = anchor_pcm[k];
        leaked.audio[2u * k + 1u] = anchor_pcm[k];
    }
    leaked.audio_frames = right.audio_frames + anchor_frames;

    twx_harness_require(audio_batch_matches(&right, &lane.ref),
        "the discarded-audio model was rejected by the audio comparison");
    twx_harness_require(!audio_batch_matches(&leaked, &lane.ref),
        "a leaked anchor audio batch was accepted");

    (void)printf("LIBRETRO_RUNAHEAD_LEAKED_AUDIO_PASS\n");
    return lane_close(&lane);
}

static void usage(const char *program)
{
    (void)fprintf(stderr,
        "usage: %s [--depth 1|2|3] [--control <case>] <twx_libretro.so>\n",
        program);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *control = NULL;
    unsigned depth = 1u;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--depth") == 0 && i + 1 < argc) {
            char *end = NULL;
            const unsigned long parsed = strtoul(argv[++i], &end, 10);

            if (end == argv[i] || *end != '\0' ||
                parsed < 1ul || parsed > TWX_RUNAHEAD_MAX_DEPTH) {
                usage(argv[0]);
                return 2;
            }
            depth = (unsigned)parsed;
        } else if (strcmp(argv[i], "--control") == 0 && i + 1 < argc) {
            control = argv[++i];
        } else if (!path) {
            path = argv[i];
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    if (!path) {
        usage(argv[0]);
        return 2;
    }

    if (control) {
        if (strcmp(control, "omitted-load") == 0)
            return run_control_omitted_load(path);
        if (strcmp(control, "stale-load") == 0)
            return run_control_stale_load(path);
        if (strcmp(control, "late-input") == 0)
            return run_control_late_input(path);
        if (strcmp(control, "leaked-audio") == 0)
            return run_control_leaked_audio(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }

    return run_depth(path, depth, true);
}
