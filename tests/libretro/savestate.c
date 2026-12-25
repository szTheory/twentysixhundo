/* Real-module savestate harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built module through harness_common and proves the
 * three libretro savestate callbacks are a thin delegation over the native
 * format-8 snapshot: 0 bytes and false before content, exactly 692 bytes after
 * load, a byte-equal match against a direct native save of the same starting
 * state, a 16-byte canary past the prefix left untouched, and a re-save after
 * restore byte-identical to the saved payload. It links only ${CMAKE_DL_LIBS}
 * plus the static core so the reference save is the real native encoder, never
 * a second copy of the wire.
 *
 * The lane is the positive foundation; the named refusal, context and
 * preservation cases are registered as their own lanes. */

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "presentation.h"
#include "video.h"
#include "twentysixhundo/twentysixhundo.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TWX_SAVESTATE_SIZE 692u
#define TWX_SAVESTATE_CANARY 16u
/* The preservation lane compares the submitted PCM of the uninterrupted module
 * against the module restored from the same payload. The authored audio probe
 * publishes no frame on call 1 and one frame per later call, so four calls
 * yield three batches whose span covers the documented first high. */
#define TWX_SAVESTATE_PCM_CALLS 4u
#define TWX_SAVESTATE_PCM_MAX_BATCH 1024u
#define TWX_SAVESTATE_PCM_SAMPLES \
    (TWX_SAVESTATE_PCM_CALLS * TWX_SAVESTATE_PCM_MAX_BATCH)

typedef struct twx_savestate_pcm {
    unsigned batches;
    size_t frames;
    int16_t samples[2u * TWX_SAVESTATE_PCM_SAMPLES];
} twx_savestate_pcm;

static twx_machine *reference_create(const uint8_t *image, size_t size)
{
    twx_machine *machine = NULL;

    twx_harness_require(
        twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) == TWX_OK,
        "reference machine creation failed");
    twx_harness_require(
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image, size) ==
            TWX_OK,
        "reference cartridge load failed");
    return machine;
}

/* Advance the reference by the same number of adapter-sized calls, discarding
 * output: the lane only needs its machine state to move in lockstep. */
static void reference_advance(twx_machine *machine, unsigned calls)
{
    twx_av_sample samples[TWX_LIBRETRO_CHUNK];
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input;
    unsigned call;

    memset(&input, 0, sizeof input);
    for (call = 0; call < calls; ++call) {
        memset(&result, 0, sizeof result);
        output.samples = samples;
        output.capacity_color_clocks = TWX_LIBRETRO_CHUNK;
        output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
        twx_harness_require(
            twx_machine_advance(machine, &input, TWX_LIBRETRO_CHUNK, &output,
                &result) == TWX_OK,
            "reference advance failed");
    }
}

/* Open the real module, load an authored probe and leave it in the loaded
 * phase. The frame probe is video-only; the audio probe keeps the frame
 * probe's playfield bytes and adds three audio register writes. Returns 0 on
 * success; the harness prints and exits on a contract violation. */
static int open_probe(const char *path, twx_harness_lib *api, uint8_t *image,
                      size_t image_size, bool audio)
{
    struct retro_game_info game;

    if (twx_harness_open(path, api) != 0)
        return 1;
    twx_harness_install(api);
    twx_harness_phase = TWX_PHASE_INIT;
    api->init();
    twx_harness_require(
        (audio ? twx_fixture_build_audio_probe(image, image_size)
               : twx_fixture_build_frame_probe(image, image_size)) ==
            image_size,
        audio ? "audio-probe fixture build failed"
              : "frame-probe fixture build failed");
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = image_size;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api->load_game(&game),
        "probe content load was refused");
    return 0;
}

static int open_frame_probe(const char *path, twx_harness_lib *api,
                            uint8_t *image, size_t image_size)
{
    return open_probe(path, api, image, image_size, false);
}

static int open_audio_probe(const char *path, twx_harness_lib *api,
                            uint8_t *image, size_t image_size)
{
    return open_probe(path, api, image, image_size, true);
}

static int close_frame_probe(twx_harness_lib *api)
{
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api->deinit();
    return twx_harness_close(api);
}

/* A live reference machine plus its own presentation, used only to produce the
 * frame a restored payload should publish. */
typedef struct twx_savestate_reference {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
} twx_savestate_reference;

static void reference_init(twx_savestate_reference *ref, const uint8_t *image,
                           size_t size)
{
    memset(ref, 0, sizeof *ref);
    ref->machine = reference_create(image, size);
}

/* One module-equivalent call: advance in bounded chunks, feed the span to the
 * reference presentation and stop on the first counter increase. */
static void reference_run(twx_savestate_reference *ref)
{
    const uint64_t frames_before = ref->presentation.frames;
    const uint64_t bounds_before = ref->presentation.boundaries;
    const uint64_t native_before = ref->native_boundaries;
    unsigned chunk;

    for (chunk = 0; chunk < TWX_LIBRETRO_MAX_CHUNKS; ++chunk) {
        twx_av_sample samples[TWX_LIBRETRO_CHUNK];
        twx_output_buffers output;
        twx_advance_result result;
        twx_input input;

        memset(&input, 0, sizeof input);
        memset(&result, 0, sizeof result);
        output.samples = samples;
        output.capacity_color_clocks = TWX_LIBRETRO_CHUNK;
        output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;
        twx_harness_require(
            twx_machine_advance(ref->machine, &input, TWX_LIBRETRO_CHUNK,
                &output, &result) == TWX_OK,
            "reference advance failed");
        ref->native_boundaries += result.observed_frame_boundaries;
        if (result.samples_written != 0u) {
            twx_harness_require(
                twx_presentation_consume(&ref->presentation, samples,
                    result.samples_written),
                "reference presentation refused a span");
        }
        if (ref->presentation.frames != frames_before ||
            ref->presentation.boundaries != bounds_before ||
            ref->native_boundaries != native_before)
            break;
    }
}

static uint64_t frame_hash(const uint32_t *pixels)
{
    uint64_t hash = UINT64_C(1469598103934665603);
    size_t i;

    for (i = 0; i < TWX_HOST_WIDTH * TWX_HOST_HEIGHT; ++i) {
        const uint32_t pixel = pixels[i];
        unsigned byte;

        for (byte = 0; byte < 4u; ++byte) {
            hash ^= (uint8_t)(pixel >> (8u * byte));
            hash *= UINT64_C(1099511628211);
        }
    }
    return hash;
}

static int run_lane(const char *path)
{
    twx_harness_lib api;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t guarded[TWX_SAVESTATE_SIZE + TWX_SAVESTATE_CANARY];
    uint8_t canary_before[TWX_SAVESTATE_CANARY];
    uint8_t resaved[TWX_SAVESTATE_SIZE];
    uint8_t reference_bytes[TWX_SAVESTATE_SIZE];
    twx_machine *reference = NULL;
    size_t written = 0u;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    /* No content: there is no machine, so the size is 0 and both callbacks
     * refuse without touching the caller buffer. */
    memset(guarded, 0x6d, sizeof guarded);
    twx_harness_require(api.serialize_size() == 0u,
        "retro_serialize_size is not 0 with no content loaded");
    twx_harness_require(!api.serialize(guarded, TWX_SAVESTATE_SIZE),
        "retro_serialize did not return false with no content loaded");
    twx_harness_require(!api.unserialize(guarded, TWX_SAVESTATE_SIZE),
        "retro_unserialize did not return false with no content loaded");

    twx_harness_require(
        twx_fixture_build_frame_probe(image, sizeof image) == sizeof image,
        "frame-probe fixture build failed");
    reference = reference_create(image, sizeof image);

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "frame-probe content load was refused");

    twx_harness_require(api.serialize_size() == TWX_SAVESTATE_SIZE,
        "retro_serialize_size is not 692 after load");

    /* Save into a guarded buffer: the 692-byte prefix must equal a direct
     * native save of the same starting state, and the 16-byte 0x6d tail past
     * it must survive untouched. */
    memset(guarded, 0x6d, sizeof guarded);
    memcpy(canary_before, guarded + TWX_SAVESTATE_SIZE, sizeof canary_before);
    twx_harness_require(api.serialize(guarded, sizeof guarded),
        "retro_serialize refused a 708-byte buffer");
    twx_harness_require(
        memcmp(guarded + TWX_SAVESTATE_SIZE, canary_before,
            sizeof canary_before) == 0,
        "retro_serialize wrote past the 692-byte prefix");
    twx_harness_require(
        twx_machine_save_snapshot(reference, reference_bytes,
            sizeof reference_bytes, &written) == TWX_OK &&
            written == TWX_SAVESTATE_SIZE,
        "reference snapshot save failed");
    twx_harness_require(
        memcmp(guarded, reference_bytes, TWX_SAVESTATE_SIZE) == 0,
        "adapter serialize differs from a direct native save");

    /* Move both machines by the same two calls, then restore the saved state
     * and prove a re-save is byte-identical to the saved payload. */
    api.run();
    api.run();
    reference_advance(reference, 2u);

    twx_harness_require(
        api.unserialize(guarded, TWX_SAVESTATE_SIZE),
        "retro_unserialize refused a valid 692-byte payload");
    memset(resaved, 0, sizeof resaved);
    twx_harness_require(api.serialize(resaved, sizeof resaved),
        "re-save after restore was refused");
    twx_harness_require(
        memcmp(resaved, guarded, TWX_SAVESTATE_SIZE) == 0,
        "re-save after restore is not byte-identical to the saved payload");

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (twx_harness_close(&api) != 0) {
        twx_machine_destroy(reference);
        return 1;
    }
    twx_machine_destroy(reference);

    (void)printf("LIBRETRO_SAVESTATE_PASS size=%u canary=preserved\n",
        (unsigned)TWX_SAVESTATE_SIZE);
    return 0;
}

/* A short buffer, a short payload and a malformed payload are each refused
 * without changing the caller buffer or the live machine; a re-save after
 * every refusal is byte-identical to the original. */
static int run_control_refusal(const char *path)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t saved[TWX_SAVESTATE_SIZE];
    uint8_t resaved[TWX_SAVESTATE_SIZE];
    uint8_t short_buffer[560u];
    uint8_t short_before[560u];
    uint8_t current_short[TWX_SAVESTATE_SIZE - 1u];
    uint8_t current_short_before[TWX_SAVESTATE_SIZE - 1u];
    uint8_t corrupt[TWX_SAVESTATE_SIZE];

    if (open_frame_probe(path, &api, image, sizeof image) != 0)
        return 1;
    twx_harness_require(api.serialize(saved, sizeof saved),
        "the initial save was refused");

    /* (a) A 560-byte serialize buffer is refused and left unchanged. */
    memset(short_buffer, 0x6d, sizeof short_buffer);
    memcpy(short_before, short_buffer, sizeof short_before);
    twx_harness_require(!api.serialize(short_buffer, sizeof short_buffer),
        "retro_serialize accepted a 560-byte buffer");
    twx_harness_require(
        memcmp(short_buffer, short_before, sizeof short_before) == 0,
        "a refused serialize changed the caller buffer");
    twx_harness_require(api.serialize(resaved, sizeof resaved),
        "re-save after the short-buffer refusal was refused");
    twx_harness_require(memcmp(resaved, saved, sizeof saved) == 0,
        "a short-buffer refusal changed the live machine");

    memset(current_short, 0x6d, sizeof current_short);
    memcpy(current_short_before, current_short, sizeof current_short);
    twx_harness_require(!api.serialize(current_short, sizeof current_short),
        "retro_serialize accepted a 691-byte buffer");
    twx_harness_require(memcmp(current_short, current_short_before,
                               sizeof current_short) == 0,
        "a current short-buffer refusal changed the caller buffer");
    twx_harness_require(api.serialize(resaved, sizeof resaved) &&
                        memcmp(resaved, saved, sizeof saved) == 0,
        "a current short-buffer refusal changed the live machine");

    /* (b) A 560-byte payload is refused. */
    twx_harness_require(!api.unserialize(saved, 560u),
        "retro_unserialize accepted a 560-byte payload");
    twx_harness_require(api.serialize(resaved, sizeof resaved),
        "re-save after the short-payload refusal was refused");
    twx_harness_require(memcmp(resaved, saved, sizeof saved) == 0,
        "a short-payload refusal changed the live machine");

    /* (c) A malformed payload (flipped format version) is refused. */
    memcpy(corrupt, saved, sizeof corrupt);
    corrupt[8] ^= 0xffu;
    twx_harness_require(!api.unserialize(corrupt, sizeof corrupt),
        "retro_unserialize accepted a malformed payload");
    twx_harness_require(api.serialize(resaved, sizeof resaved),
        "re-save after the malformed-payload refusal was refused");
    twx_harness_require(memcmp(resaved, saved, sizeof saved) == 0,
        "a malformed-payload refusal changed the live machine");

    /* The live machine still runs after every refusal. */
    api.run();
    api.run();

    if (close_frame_probe(&api) != 0)
        return 1;
    (void)printf("LIBRETRO_SAVESTATE_REFUSAL_PASS\n");
    return 0;
}

/* Every legacy extent the native decoder accepts must still restore through the
 * adapter, and the next save must be a 692-byte format-8 record. The adapter
 * delegates the extent decision to the core decoder rather than restating the
 * ladder, so a historical savestate is not silently refused. */
static int run_control_legacy_extents(const char *path)
{
    static const uint8_t versions[] = {1u, 2u, 3u, 4u, 5u, 6u};
    static const size_t extents[] = {372u, 374u, 386u, 393u, 561u, 562u};
    static const uint32_t payloads[] = {308u, 310u, 322u, 329u, 497u, 498u};
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t saved[TWX_SAVESTATE_SIZE];
    uint8_t legacy[TWX_SAVESTATE_SIZE];
    uint8_t resaved[TWX_SAVESTATE_SIZE];
    size_t index;

    if (open_frame_probe(path, &api, image, sizeof image) != 0)
        return 1;
    twx_harness_require(api.serialize(saved, sizeof saved),
        "the initial save was refused");
    twx_harness_require(saved[8] == 8u && saved[9] == 0u &&
                        saved[28] == 0x74u && saved[29] == 0x02u &&
                        saved[30] == 0u && saved[31] == 0u,
        "the initial save is not a format-8 record");

    for (index = 0; index < sizeof versions / sizeof versions[0]; ++index) {
        memcpy(legacy, saved, sizeof legacy);
        legacy[8] = versions[index];
        legacy[9] = 0u;
        legacy[28] = (uint8_t)payloads[index];
        legacy[29] = (uint8_t)(payloads[index] >> 8);
        legacy[30] = 0u;
        legacy[31] = 0u;
        twx_harness_require(api.unserialize(legacy, extents[index]),
            "retro_unserialize refused a legacy extent the decoder accepts");
        memset(resaved, 0, sizeof resaved);
        twx_harness_require(api.serialize(resaved, sizeof resaved),
            "re-save after a legacy restore was refused");
        twx_harness_require(resaved[8] == 8u && resaved[9] == 0u,
            "a legacy restore did not re-save as format 8");
        twx_harness_require(api.serialize_size() == TWX_SAVESTATE_SIZE,
            "the post-restore serialize size is not 692");
    }

    if (close_frame_probe(&api) != 0)
        return 1;
    (void)printf("LIBRETRO_SAVESTATE_LEGACY_EXTENTS_PASS\n");
    return 0;
}

/* Historical boundary negatives and current short/long records must all be
 * refused without changing the machine or caller buffer. */
static int run_control_legacy_refusal(const char *path)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t saved[TWX_SAVESTATE_SIZE];
    uint8_t before[TWX_SAVESTATE_SIZE];
    uint8_t extended[TWX_SAVESTATE_SIZE + 1u];
    uint8_t resaved[TWX_SAVESTATE_SIZE];

    if (open_frame_probe(path, &api, image, sizeof image) != 0)
        return 1;
    twx_harness_require(api.serialize(saved, sizeof saved),
        "the initial save was refused");
    memcpy(before, saved, sizeof before);

    twx_harness_require(!api.unserialize(saved, 560u),
        "retro_unserialize accepted a 560-byte payload");
    memcpy(extended, saved, sizeof saved);
    extended[TWX_SAVESTATE_SIZE] = 0xa5u;
    twx_harness_require(!api.unserialize(extended, 563u),
        "retro_unserialize accepted a 563-byte payload");
    twx_harness_require(!api.unserialize(saved, 691u),
        "retro_unserialize accepted a 691-byte payload");
    twx_harness_require(!api.unserialize(extended, sizeof extended),
        "retro_unserialize accepted a 693-byte payload");

    twx_harness_require(memcmp(saved, before, sizeof saved) == 0,
        "a refused legacy payload changed the caller buffer");
    twx_harness_require(api.serialize(resaved, sizeof resaved),
        "re-save after the legacy refusals was refused");
    twx_harness_require(memcmp(resaved, saved, sizeof saved) == 0,
        "a refused legacy payload changed the live machine");

    if (close_frame_probe(&api) != 0)
        return 1;
    (void)printf("LIBRETRO_SAVESTATE_LEGACY_REFUSAL_PASS\n");
    return 0;
}

/* Contexts 0, 1, 2 and 4 are accepted; context 3 and an unknown value are
 * refused with the exact fixed literal and leave the machine unchanged. */
static int run_control_context(const char *path)
{
    static const unsigned accepted[] = { 0u, 1u, 2u, 4u };
    static const unsigned refused[] = { 3u, 0x7fffffffu };
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t saved[TWX_SAVESTATE_SIZE];
    uint8_t resaved[TWX_SAVESTATE_SIZE];
    size_t i;

    if (open_frame_probe(path, &api, image, sizeof image) != 0)
        return 1;
    twx_harness_savestate_context_present = true;

    for (i = 0; i < sizeof accepted / sizeof accepted[0]; ++i) {
        twx_harness_savestate_context = accepted[i];
        twx_harness_require(api.serialize(saved, sizeof saved),
            "an accepted savestate context was refused by serialize");
        twx_harness_require(api.unserialize(saved, sizeof saved),
            "an accepted savestate context was refused by unserialize");
    }

    twx_harness_savestate_context = 0u;
    twx_harness_require(api.serialize(saved, sizeof saved),
        "the baseline save was refused");

    for (i = 0; i < sizeof refused / sizeof refused[0]; ++i) {
        twx_harness_rec.last_message[0] = '\0';
        twx_harness_savestate_context = refused[i];
        twx_harness_require(!api.serialize(resaved, sizeof resaved),
            "an unsupported savestate context was accepted by serialize");
        twx_harness_require(
            strcmp(twx_harness_rec.last_message,
                "twentysixhundo: this savestate context is unsupported.") == 0,
            "the unsupported-context diagnostic is not the fixed literal");

        twx_harness_rec.last_message[0] = '\0';
        twx_harness_require(!api.unserialize(saved, sizeof saved),
            "an unsupported savestate context was accepted by unserialize");
        twx_harness_require(
            strcmp(twx_harness_rec.last_message,
                "twentysixhundo: this savestate context is unsupported.") == 0,
            "the unsupported-context diagnostic is not the fixed literal");

        twx_harness_savestate_context = 0u;
        twx_harness_require(api.serialize(resaved, sizeof resaved),
            "re-save after a context refusal was refused");
        twx_harness_require(memcmp(resaved, saved, sizeof saved) == 0,
            "a context refusal changed the live machine");
    }

    if (close_frame_probe(&api) != 0)
        return 1;
    (void)printf("LIBRETRO_SAVESTATE_CONTEXT_PASS\n");
    return 0;
}

/* Capture the audio batch one module call submits, if any. The harness keeps
 * only the most recent batch, so every call is drained here before the next
 * overwrites it. A non-publishing call submits nothing and contributes
 * nothing. */
static void capture_pcm_call(twx_harness_lib *api, twx_savestate_pcm *pcm)
{
    const unsigned before = twx_harness_rec.audio_batch_calls;

    twx_harness_begin_call();
    api->run();
    if (twx_harness_rec.audio_batch_calls == before)
        return;
    twx_harness_require(
        twx_harness_rec.audio_batch_calls == before + 1u,
        "a module call submitted more than one audio batch");
    twx_harness_require(!twx_harness_rec.audio_batch_overflow,
        "a module audio batch exceeded the harness capture");
    twx_harness_require(twx_harness_rec.audio_batch_frames > 0u,
        "a module audio batch submitted zero frames");
    twx_harness_require(
        pcm->frames + (size_t)twx_harness_rec.audio_batch_frames <=
            TWX_SAVESTATE_PCM_SAMPLES,
        "the savestate PCM capture overflowed");
    memcpy(pcm->samples + 2u * pcm->frames,
        twx_harness_rec.audio_batch_data,
        (size_t)twx_harness_rec.audio_batch_frames * 2u * sizeof(int16_t));
    pcm->frames += (size_t)twx_harness_rec.audio_batch_frames;
    ++pcm->batches;
}

static void capture_pcm_run(twx_harness_lib *api, unsigned calls,
                            twx_savestate_pcm *pcm)
{
    unsigned call;

    memset(pcm, 0, sizeof *pcm);
    for (call = 0; call < calls; ++call)
        capture_pcm_call(api, pcm);
}

/* The positive comparison and its vacuity control share this predicate: both
 * the submitted batch count and every interleaved int16 sample must match. */
static int pcm_batches_match(const twx_savestate_pcm *expected,
                             const twx_savestate_pcm *actual)
{
    if (expected->batches != actual->batches ||
        expected->frames != actual->frames)
        return 0;
    return memcmp(expected->samples, actual->samples,
               actual->frames * 2u * sizeof(int16_t)) == 0;
}

static int pcm_has_signal(const twx_savestate_pcm *pcm)
{
    size_t index;

    for (index = 0u; index < pcm->frames * 2u; ++index) {
        if (pcm->samples[index] != 0)
            return 1;
    }
    return 0;
}

/* A corrupted payload is refused, the live machine re-saves byte-identically,
 * and the restored payload's machine-equivalent publishes the same frame as
 * the live module advanced from the same state. The same restore must also
 * reproduce the uninterrupted module's submitted audio batches exactly. */
static int run_control_preservation(const char *path)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t saved[TWX_SAVESTATE_SIZE];
    uint8_t resaved[TWX_SAVESTATE_SIZE];
    uint8_t corrupt[TWX_SAVESTATE_SIZE];
    twx_savestate_reference reference;
    twx_savestate_pcm reference_pcm;
    twx_savestate_pcm restored_pcm;
    uint64_t module_hash;
    uint64_t restored_hash;
    uint64_t reference_hash;
    unsigned call;

    /* The audio probe keeps the frame probe's playfield bytes, so the existing
     * video-hash assertion still applies while the PCM stream is non-silent. */
    if (open_audio_probe(path, &api, image, sizeof image) != 0)
        return 1;
    twx_harness_require(api.serialize(saved, sizeof saved),
        "the initial save was refused");

    memcpy(corrupt, saved, sizeof corrupt);
    corrupt[8] ^= 0xffu;
    twx_harness_require(!api.unserialize(corrupt, sizeof corrupt),
        "retro_unserialize accepted a malformed payload");
    twx_harness_require(api.serialize(resaved, sizeof resaved),
        "re-save after the malformed-payload refusal was refused");
    twx_harness_require(memcmp(resaved, saved, sizeof saved) == 0,
        "a malformed-payload refusal changed the live machine");

    /* The saved payload is the load state, so the live module advanced from
     * that state is the uninterrupted reference. Capture every submitted batch
     * and the last published frame. */
    twx_harness_rec.video_nonnull_calls = 0u;
    capture_pcm_run(&api, TWX_SAVESTATE_PCM_CALLS, &reference_pcm);
    twx_harness_require(twx_harness_rec.video_nonnull_calls > 0u,
        "the live module published no frame");
    module_hash = frame_hash(twx_harness_rec.video_argb);

    /* The native reference proves the restored payload's video. */
    reference_init(&reference, image, sizeof image);
    twx_harness_require(
        twx_machine_restore_snapshot(reference.machine, saved, sizeof saved) ==
            TWX_OK,
        "the reference refused the saved payload");
    for (call = 0; call < TWX_SAVESTATE_PCM_CALLS; ++call)
        reference_run(&reference);
    reference_hash = frame_hash(reference.presentation.pixels);
    twx_harness_require(module_hash == reference_hash,
        "the restored payload's frame differs from the live module's frame");
    twx_machine_destroy(reference.machine);

    /* Reset the module so the presentation assembly and adapter audio state
     * start from the same fresh baseline as the uninterrupted reference, then
     * restore the saved payload and run the same number of calls. */
    api.reset();
    twx_harness_require(api.unserialize(saved, sizeof saved),
        "retro_unserialize refused the saved payload");
    twx_harness_require(api.serialize(resaved, sizeof resaved),
        "re-save after restore was refused");
    twx_harness_require(memcmp(resaved, saved, sizeof saved) == 0,
        "re-save after restore is not byte-identical to the saved payload");

    capture_pcm_run(&api, TWX_SAVESTATE_PCM_CALLS, &restored_pcm);
    restored_hash = frame_hash(twx_harness_rec.video_argb);

    /* A zero reference stream would make the sample comparison vacuous, so
     * require an observed batch and an observed nonzero sample first. */
    twx_harness_require(reference_pcm.batches > 0u &&
                        reference_pcm.frames > 0u &&
                        pcm_has_signal(&reference_pcm),
        "the PCM comparison would be vacuous: no nonzero reference batch");
    twx_harness_require(pcm_batches_match(&reference_pcm, &restored_pcm),
        "the restored module's audio batches differ from the uninterrupted reference");
    twx_harness_require(restored_hash == module_hash,
        "the restored module's frame differs from the uninterrupted reference");

    if (close_frame_probe(&api) != 0)
        return 1;
    (void)printf("LIBRETRO_SAVESTATE_PCM_PASS batches=%u samples=%zu\n",
        reference_pcm.batches, reference_pcm.frames);
    (void)printf("LIBRETRO_SAVESTATE_PRESERVATION_PASS\n");
    return 0;
}

/* The vacuity control runs the same capture and predicate as the preservation
 * lane. It proves the predicate accepts the unperturbed pair and rejects a
 * one-sample perturbation of the expected batch; an always-true or
 * always-false predicate fails here. */
static int run_control_pcm_vacuous(const char *path)
{
    twx_harness_lib api;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t saved[TWX_SAVESTATE_SIZE];
    twx_savestate_pcm reference_pcm;
    twx_savestate_pcm restored_pcm;
    twx_savestate_pcm perturbed;
    size_t index;
    int found = 0;

    if (open_audio_probe(path, &api, image, sizeof image) != 0)
        return 1;
    twx_harness_require(api.serialize(saved, sizeof saved),
        "the initial save was refused");

    capture_pcm_run(&api, TWX_SAVESTATE_PCM_CALLS, &reference_pcm);
    twx_harness_require(
        reference_pcm.batches > 0u && reference_pcm.frames > 0u &&
            pcm_has_signal(&reference_pcm),
        "the PCM vacuity control has no nonzero reference batch");

    api.reset();
    twx_harness_require(api.unserialize(saved, sizeof saved),
        "retro_unserialize refused the saved payload");
    capture_pcm_run(&api, TWX_SAVESTATE_PCM_CALLS, &restored_pcm);

    twx_harness_require(pcm_batches_match(&reference_pcm, &restored_pcm),
        "the PCM predicate rejected the unperturbed restored pair");

    perturbed = reference_pcm;
    for (index = 0u; index < perturbed.frames * 2u; ++index) {
        if (perturbed.samples[index] != 0) {
            perturbed.samples[index] = (int16_t)(perturbed.samples[index] ^ 1);
            found = 1;
            break;
        }
    }
    twx_harness_require(found,
        "the PCM vacuity control found no nonzero sample to perturb");
    twx_harness_require(!pcm_batches_match(&perturbed, &restored_pcm),
        "the PCM predicate accepted a one-sample perturbation");

    if (close_frame_probe(&api) != 0)
        return 1;
    (void)printf("LIBRETRO_SAVESTATE_PCM_CONTROL_PASS samples=%zu\n",
        reference_pcm.frames);
    return 0;
}

static void usage(const char *program)
{
    (void)fprintf(stderr, "usage: %s [--control <case>] <twx_libretro.so>\n",
        program);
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
            usage(argv[0]);
            return 2;
        }
    }
    if (!path) {
        usage(argv[0]);
        return 2;
    }
    if (control) {
        if (strcmp(control, "refusal") == 0)
            return run_control_refusal(path);
        if (strcmp(control, "legacy-extents") == 0)
            return run_control_legacy_extents(path);
        if (strcmp(control, "legacy-refusal") == 0)
            return run_control_legacy_refusal(path);
        if (strcmp(control, "context") == 0)
            return run_control_context(path);
        if (strcmp(control, "preservation") == 0)
            return run_control_preservation(path);
        if (strcmp(control, "pcm-vacuous") == 0)
            return run_control_pcm_vacuous(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }
    return run_lane(path);
}
