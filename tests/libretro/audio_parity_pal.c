/* PAL direct-adapter SDL3/libretro int16 parity lane.
 *
 * PAL-AUD-03: prove SDL3 and libretro submit the same PAL int16 samples
 * sample-exact. The libretro side compiles the real hosts/libretro/audio.c (and
 * the adapter sources that define g_instance and the retro_* callbacks)
 * in-process against the instrumented test core, then drives
 * twx_libretro_audio_accumulate / twx_libretro_audio_submit_frame directly. It
 * does NOT dlopen the module: libretro.c still hardcodes the NTSC profile at
 * load, and region selection is Phase 60. The direct-adapter path is the proof
 * that the audio conversion is shared.
 *
 * The SDL3 side constructs a twx_host directly (the audio_parity pattern) with
 * a TWX_PROFILE_PAL_COLOR machine and the twx_machine_advance seam. Both sides
 * advance the same authored "audio-probe" image under the same 228-clock
 * cadence, skip the dropped anchor prefix, and compare the SDL3 mono capture to
 * the libretro submitted frames (duplicated stereo) sample-exact.
 *
 * A `--control wrong-sample` sibling perturbs one expected sample and must be
 * rejected with LIBRETRO_AUDIO_PARITY_PAL_MISMATCH, proving the comparison is
 * not vacuous.
 *
 * Build substitution: the Linux libretro lane image has no SDL3 development
 * package. The SDL3 host sources compile against the minimal test-only shim in
 * sdl3_shim/ (file lifecycle and scancode declarations only); none is on the
 * audio path. The compared adapter code is the real SDL3 host source.
 */

#include "harness_common.h"
#include "libretro.h"
#include "audio.h"
#include "diagnostic_recipe_internal.h"
#include "host.h"
#include "presentation.h"
#include "video.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TWX_PARITY_PAL_PUBLICATIONS 64u
#define TWX_PARITY_PAL_MAX_CALLS 384u
#define TWX_PARITY_PAL_CAPTURE_FRAMES 65536u
/* One call advances at most 352 chunks of 228 clocks; the per-call PCM stays
 * near 808 samples for a PAL 262-line kernel, so 2,048 is a generous bound. */
#define TWX_PARITY_PAL_CALL_PCM 2048u

/* The real adapter audio functions driven directly, and the real SDL3 host.
 * Both sides own an independent PAL machine; determinism makes their int16
 * streams identical. */
typedef struct twx_parity_pal_libretro {
    twx_machine *machine;
    twx_presentation presentation;
    uint64_t native_boundaries;
} twx_parity_pal_libretro;

static int16_t g_sdl3[TWX_PARITY_PAL_CAPTURE_FRAMES];
static size_t g_sdl3_count;
static int16_t g_module[2u * TWX_PARITY_PAL_CAPTURE_FRAMES];
static size_t g_module_frames;
static size_t g_dropped;
static int16_t g_wrong[TWX_PARITY_PAL_CAPTURE_FRAMES];

static void require(bool condition, const char *message)
{
    twx_harness_require(condition, message);
}

/* One SDL3 host call: advance in 228-clock chunks until the same counter
 * condition the adapter uses (frame, presentation boundary or native
 * boundary). `published` is true only when a complete frame was produced. */
static bool sdl3_call(twx_host *host)
{
    const uint64_t frames_before = host->presentation.frames;
    const uint64_t boundaries_before = host->presentation.boundaries;
    const uint64_t native_before = host->native_boundaries;
    int16_t call_pcm[TWX_PARITY_PAL_CALL_PCM];
    size_t call_count = 0u;
    unsigned chunk;

    for (chunk = 0u; chunk < TWX_PARITY_PAL_MAX_CALLS; ++chunk) {
        size_t i;

        require(twx_host_advance(host, TWX_LIBRETRO_CHUNK),
            "the SDL3 host advance refused");
        require(call_count + host->audio_pcm_count <= sizeof call_pcm /
                sizeof call_pcm[0], "the SDL3 per-call PCM bound overflowed");
        for (i = 0u; i < host->audio_pcm_count; ++i)
            call_pcm[call_count++] = host->audio_pcm[i];
        if (host->presentation.frames != frames_before ||
            host->presentation.boundaries != boundaries_before ||
            host->native_boundaries != native_before)
            break;
    }
    require(chunk < TWX_PARITY_PAL_MAX_CALLS,
        "the SDL3 host call did not reach a frame or boundary");

    if (host->presentation.frames == frames_before) {
        /* A non-publishing call's samples are the dropped anchor prefix. */
        g_dropped += call_count;
        return false;
    }
    require(host->presentation.frames == frames_before + 1u,
        "an SDL3 host call published more than one frame");
    require(g_sdl3_count + call_count <= TWX_PARITY_PAL_CAPTURE_FRAMES,
        "the SDL3 capture buffer overflowed");
    memcpy(g_sdl3 + g_sdl3_count, call_pcm,
        call_count * sizeof(int16_t));
    g_sdl3_count += call_count;
    return true;
}

static void append_module_batch(void)
{
    const size_t frames = (size_t)twx_harness_rec.audio_batch_frames;

    require(!twx_harness_rec.audio_batch_overflow,
        "the module audio batch exceeded the harness capture");
    require(g_module_frames + frames <= TWX_PARITY_PAL_CAPTURE_FRAMES,
        "the module capture buffer overflowed");
    memcpy(g_module + 2u * g_module_frames,
        twx_harness_rec.audio_batch_data, frames * 2u * sizeof(int16_t));
    g_module_frames += frames;
}

/* One libretro-side call, mirroring hosts/libretro/video.c exactly: discard any
 * previous non-publishing accumulator, advance in 228-clock chunks, consume the
 * raw span through a presentation for the publication counter, append the core
 * accessor's mono samples through the real twx_libretro_audio_accumulate, and
 * submit one batch through the real twx_libretro_audio_submit_frame when a
 * frame published. Returns true when a batch was submitted and appended. */
static bool libretro_call(twx_parity_pal_libretro *state)
{
    const uint64_t frames_before = state->presentation.frames;
    const uint64_t boundaries_before = state->presentation.boundaries;
    const uint64_t native_before = state->native_boundaries;
    const unsigned before_batch = twx_harness_rec.audio_batch_calls;
    unsigned chunk;

    twx_libretro_audio_discard();
    for (chunk = 0u; chunk < TWX_LIBRETRO_MAX_CHUNKS; ++chunk) {
        twx_av_sample samples[TWX_LIBRETRO_CHUNK];
        twx_output_buffers output;
        twx_advance_result result;
        twx_input input;

        memset(&input, 0, sizeof input);
        memset(&result, 0, sizeof result);
        output.samples = samples;
        output.capacity_color_clocks = TWX_LIBRETRO_CHUNK;
        output.requested_channels = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

        require(twx_machine_advance(state->machine, &input,
                TWX_LIBRETRO_CHUNK, &output, &result) == TWX_OK,
            "the libretro machine advance refused");
        require(result.requested_color_clocks == TWX_LIBRETRO_CHUNK &&
                result.consumed_color_clocks == TWX_LIBRETRO_CHUNK &&
                result.samples_written == result.consumed_color_clocks,
            "the libretro advance oracle diverged");
        state->native_boundaries += result.observed_frame_boundaries;

        if (result.samples_written != 0u) {
            int16_t pcm[TWX_LIBRETRO_AUDIO_SCRATCH_MAX];
            size_t pcm_count = 0u;

            require(twx_presentation_consume(&state->presentation, samples,
                    result.samples_written),
                "the libretro presentation refused a span");
            require(twx_machine_audio_read(state->machine, pcm,
                    TWX_LIBRETRO_AUDIO_SCRATCH_MAX, &pcm_count, NULL) ==
                    TWX_OK, "the libretro accessor refused a span");
            require(twx_libretro_audio_accumulate(pcm, pcm_count),
                "the libretro accumulator refused a span");
        }

        if (state->presentation.frames != frames_before ||
            state->presentation.boundaries != boundaries_before ||
            state->native_boundaries != native_before)
            break;
    }
    require(chunk < TWX_LIBRETRO_MAX_CHUNKS,
        "the libretro call did not reach a frame or boundary");

    if (state->presentation.frames == frames_before)
        return false;

    require(state->presentation.frames == frames_before + 1u,
        "a libretro call published more than one frame");
    twx_libretro_audio_submit_frame();
    require(twx_harness_rec.audio_batch_calls == before_batch + 1u,
        "a publishing libretro call did not submit exactly one audio batch");
    append_module_batch();
    return true;
}

/* Compare the SDL3 mono stream duplicated into both channels against the
 * module's submitted stereo stream. On mismatch, report the first differing
 * sample index and both values. */
static bool compare_streams(const int16_t *expected, size_t expected_count,
                            size_t *first_index, int16_t *expected_value,
                            int16_t *submitted_value)
{
    const size_t limit = expected_count < g_module_frames
        ? expected_count : g_module_frames;
    size_t i;

    for (i = 0u; i < limit; ++i) {
        if (expected[i] != g_module[2u * i] ||
            expected[i] != g_module[2u * i + 1u]) {
            *first_index = i;
            *expected_value = expected[i];
            *submitted_value = g_module[2u * i] != expected[i]
                ? g_module[2u * i] : g_module[2u * i + 1u];
            return false;
        }
    }
    if (expected_count != g_module_frames) {
        *first_index = limit;
        *expected_value = limit < expected_count ? expected[limit] : 0;
        *submitted_value = limit < g_module_frames
            ? g_module[2u * limit] : 0;
        return false;
    }
    return true;
}

/* Install the shared recording harness with direct retro_* addresses so the
 * in-process adapter sees the batch callback (no module handle). */
static void install_api(twx_harness_lib *api)
{
    memset(api, 0, sizeof *api);
    api->set_environment = retro_set_environment;
    api->set_video_refresh = retro_set_video_refresh;
    api->set_audio_sample = retro_set_audio_sample;
    api->set_audio_sample_batch = retro_set_audio_sample_batch;
    api->set_input_poll = retro_set_input_poll;
    api->set_input_state = retro_set_input_state;
    twx_harness_install(api);
}

static int run_lane(bool announce)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_parity_pal_libretro libretro;
    twx_host host;
    unsigned publications = 0u;
    unsigned calls = 0u;
    size_t first_index = 0u;
    int16_t expected_value = 0;
    int16_t submitted_value = 0;

    memset(&twx_harness_rec, 0, sizeof twx_harness_rec);
    g_sdl3_count = 0u;
    g_module_frames = 0u;
    g_dropped = 0u;

    require(twx_fixture_build_audio_probe(image, sizeof image) ==
        sizeof image, "audio-probe fixture build failed");

    /* The real SDL3 host adapter, constructed directly with a PAL machine and
     * the advance seam. A zeroed presentation is a valid fresh assembly state;
     * both sides use the same NTSC-region assembly so their publication
     * boundaries agree (region selection is Phase 60). */
    memset(&host, 0, sizeof host);
    host.advance = twx_machine_advance;
    require(twx_machine_create(TWX_PROFILE_PAL_COLOR, &host.machine) ==
        TWX_OK, "SDL3 host machine creation failed");
    require(twx_machine_load_cartridge(host.machine, TWX_CART_UNBANKED_4K,
        image, sizeof image) == TWX_OK, "SDL3 host cartridge load failed");

    /* The in-process libretro adapter, with an independent PAL machine. */
    memset(&libretro, 0, sizeof libretro);
    require(twx_machine_create(TWX_PROFILE_PAL_COLOR, &libretro.machine) ==
        TWX_OK, "libretro machine creation failed");
    require(twx_machine_load_cartridge(libretro.machine, TWX_CART_UNBANKED_4K,
        image, sizeof image) == TWX_OK, "libretro cartridge load failed");
    twx_libretro_audio_reset(true);
    twx_harness_phase = TWX_PHASE_LOADED;

    /* Call 1 is the anchor: neither path publishes a frame, so the libretro
     * side submits no batch and the SDL3 samples join the dropped prefix. */
    {
        const bool sdl3_published = sdl3_call(&host);
        const bool module_published = libretro_call(&libretro);

        require(!sdl3_published, "the SDL3 anchor call published a frame");
        require(!module_published, "the libretro anchor call published a frame");
        require(g_dropped > 0u, "the dropped anchor prefix was empty");
        ++calls;
    }

    while (publications < TWX_PARITY_PAL_PUBLICATIONS) {
        bool sdl3_published;
        bool module_published;

        require(calls < TWX_PARITY_PAL_MAX_CALLS,
            "the PAL parity lane exceeded its call bound");
        sdl3_published = sdl3_call(&host);
        module_published = libretro_call(&libretro);
        ++calls;
        require(sdl3_published == module_published,
            "the SDL3 and libretro call boundaries disagreed");

        if (!module_published) {
            require(publications == 0u,
                "a non-publishing call followed the first publication");
            continue;
        }
        ++publications;
    }

    require(g_dropped > 0u, "the dropped anchor prefix was empty");
    require(g_sdl3_count == g_module_frames,
        "the SDL3 and libretro sample totals disagreed");
    {
        const bool matched = compare_streams(g_sdl3, g_sdl3_count,
            &first_index, &expected_value, &submitted_value);

        twx_machine_destroy(libretro.machine);
        twx_host_close(&host);

        if (!matched) {
            (void)printf("LIBRETRO_AUDIO_PARITY_PAL_MISMATCH: first differing "
                         "sample index=%zu sdl3=%d libretro=%d\n",
                         first_index, expected_value, submitted_value);
            return 1;
        }
        if (announce) {
            (void)printf("LIBRETRO_AUDIO_PARITY_PAL_PASS: publications=%u "
                         "dropped=%zu samples=%zu\n",
                         publications, g_dropped, g_sdl3_count);
        }
    }
    return 0;
}

/* The wrong-sample control perturbs one expected sample and requires the
 * lane's exact comparison to reject it with the first-differing report. */
static int run_wrong_sample(void)
{
    size_t first_index = 0u;
    int16_t expected_value = 0;
    int16_t submitted_value = 0;
    size_t perturb;

    if (run_lane(false) != 0)
        return 1;
    require(g_sdl3_count > 0u, "the lane captured no samples to perturb");
    memcpy(g_wrong, g_sdl3, g_sdl3_count * sizeof(int16_t));
    perturb = g_sdl3_count / 2u;
    g_wrong[perturb] = g_wrong[perturb] == INT16_MAX
        ? (int16_t)(g_wrong[perturb] - 1) : (int16_t)(g_wrong[perturb] + 1);

    if (compare_streams(g_wrong, g_sdl3_count, &first_index,
            &expected_value, &submitted_value)) {
        (void)fprintf(stderr,
            "LIBRETRO_AUDIO_PARITY_PAL_MISMATCH: a perturbed expected sample "
            "was accepted\n");
        return 1;
    }
    if (first_index != perturb) {
        (void)fprintf(stderr,
            "LIBRETRO_AUDIO_PARITY_PAL_MISMATCH: the first difference index=%zu "
            "expected=%zu\n", first_index, perturb);
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_PARITY_PAL_WRONG_SAMPLE_PASS: first differing "
                 "sample index=%zu sdl3=%d libretro=%d\n",
                 first_index, expected_value, submitted_value);
    return 0;
}

static void usage(const char *program)
{
    (void)fprintf(stderr, "usage: %s [--control wrong-sample]\n", program);
}

int main(int argc, char **argv)
{
    const char *control = NULL;
    twx_harness_lib api;
    int i;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--control") == 0 && i + 1 < argc) {
            control = argv[++i];
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    install_api(&api);
    if (control) {
        if (strcmp(control, "wrong-sample") == 0)
            return run_wrong_sample();
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }
    return run_lane(true);
}
