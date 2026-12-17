/* One combined SDL3/libretro int16 parity lane.
 *
 * The lane drives the real SDL3 host adapter and the real dlopened libretro
 * module from the same authored "audio-probe" frames and compares the resulting
 * int16 PCM sample-exact. The SDL3 side constructs a twx_host directly (no ROM
 * file I/O), points its advance seam at twx_machine_advance, loads the same
 * image and accumulates each 228-clock call's accessor copy. The libretro side
 * dlopens the built module through harness_common, loads the same image and
 * calls retro_run under the same cadence, appending each submitted stereo
 * batch. The module's dropped anchor prefix is skipped on the SDL3 side.
 *
 * A mismatch reports the first differing sample index and both values. The
 * `wrong-sample` control perturbs one expected sample and must be rejected with
 * that same report.
 *
 * Build substitution: the Linux libretro lane image has no SDL3 development
 * package, and installing one would change the pinned qualification image. The
 * lane therefore compiles the real host sources (host.c, rom.c, state_file.c,
 * presentation.c) against the minimal test-only SDL3 shim in sdl3_shim/. That
 * shim supplies only the three file-lifecycle declarations and the scancode
 * names host.c compiles; none is on the audio path. The compared adapter code
 * is the real SDL3 host source, not a reimplementation, and no second audio
 * path is introduced. This substitution is recorded here and in the
 * qualification record.
 */

#include "harness_common.h"
#include "libretro.h"
#include "diagnostic_recipe_internal.h"
#include "host.h"
#include "presentation.h"
#include "video.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TWX_PARITY_PUBLICATIONS 64u
#define TWX_PARITY_MAX_CALLS 384u
#define TWX_PARITY_CAPTURE_FRAMES 65536u
/* One call advances at most 384 chunks of 228 clocks; the per-call PCM stays
 * near 801 samples, so 2,048 remains a generous per-call bound. */
#define TWX_PARITY_CALL_PCM 2048u

static int16_t g_sdl3[TWX_PARITY_CAPTURE_FRAMES];
static size_t g_sdl3_count;
static int16_t g_module[2u * TWX_PARITY_CAPTURE_FRAMES];
static size_t g_module_frames;
static size_t g_dropped;
static int16_t g_wrong[TWX_PARITY_CAPTURE_FRAMES];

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
    int16_t call_pcm[TWX_PARITY_CALL_PCM];
    size_t call_count = 0u;
    unsigned chunk;

    for (chunk = 0u; chunk < TWX_PARITY_MAX_CALLS; ++chunk) {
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
    require(chunk < TWX_PARITY_MAX_CALLS,
        "the SDL3 host call did not reach a frame or boundary");

    if (host->presentation.frames == frames_before) {
        /* A non-publishing call's samples are the dropped anchor prefix. */
        g_dropped += call_count;
        return false;
    }
    require(host->presentation.frames == frames_before + 1u,
        "an SDL3 host call published more than one frame");
    require(g_sdl3_count + call_count <= TWX_PARITY_CAPTURE_FRAMES,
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
    require(g_module_frames + frames <= TWX_PARITY_CAPTURE_FRAMES,
        "the module capture buffer overflowed");
    memcpy(g_module + 2u * g_module_frames,
        twx_harness_rec.audio_batch_data, frames * 2u * sizeof(int16_t));
    g_module_frames += frames;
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

static int run_lane(const char *path, bool announce)
{
    twx_harness_lib api;
    struct retro_system_av_info av;
    struct retro_game_info game;
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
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

    /* The real SDL3 host adapter, constructed directly: the lane owns the
     * machine and the advance seam, so no ROM path or SDL file service is
     * touched. A zeroed presentation is a valid fresh assembly state. */
    memset(&host, 0, sizeof host);
    host.advance = twx_machine_advance;
    require(twx_machine_create(TWX_PROFILE_NTSC_COLOR, &host.machine) ==
        TWX_OK, "SDL3 host machine creation failed");
    require(twx_machine_load_cartridge(host.machine, TWX_CART_UNBANKED_4K,
        image, sizeof image) == TWX_OK, "SDL3 host cartridge load failed");

    if (twx_harness_open(path, &api) != 0) {
        twx_host_close(&host);
        return 1;
    }
    twx_harness_install(&api);
    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    memset(&av, 0, sizeof av);
    api.get_system_av_info(&av);
    require(av.timing.sample_rate == 48000.0,
        "the module did not declare 48000 Hz");

    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    require(api.load_game(&game), "audio-probe content load was refused");

    /* Call 1 is the anchor: neither path publishes a frame, so the module
     * submits no batch and the SDL3 samples join the dropped prefix. */
    {
        const unsigned before_audio = twx_harness_rec.audio_calls;
        const unsigned before_batch = twx_harness_rec.audio_batch_calls;

        require(!sdl3_call(&host), "the SDL3 anchor call published a frame");
        twx_harness_begin_call();
        api.run();
        require(twx_harness_rec.audio_calls == before_audio,
            "the anchor call used the single-sample audio callback");
        require(twx_harness_rec.audio_batch_calls == before_batch,
            "the anchor call submitted an audio batch");
        ++calls;
    }

    while (publications < TWX_PARITY_PUBLICATIONS) {
        const unsigned before_audio = twx_harness_rec.audio_calls;
        const unsigned before_batch = twx_harness_rec.audio_batch_calls;
        bool sdl3_published;
        bool module_published;

        require(calls < TWX_PARITY_MAX_CALLS,
            "the parity lane exceeded its call bound");
        sdl3_published = sdl3_call(&host);
        twx_harness_begin_call();
        api.run();
        ++calls;
        require(twx_harness_rec.audio_calls == before_audio,
            "the module used the single-sample audio callback");
        module_published =
            twx_harness_rec.audio_batch_calls == before_batch + 1u;
        require(twx_harness_rec.audio_batch_calls ==
                before_batch + (module_published ? 1u : 0u),
            "the module submitted more than one audio batch per call");
        require(sdl3_published == module_published,
            "the SDL3 and module call boundaries disagreed");

        if (!module_published) {
            require(publications == 0u,
                "a non-publishing call followed the first publication");
            continue;
        }
        append_module_batch();
        ++publications;
    }

    require(g_dropped > 0u, "the dropped anchor prefix was empty");
    require(g_sdl3_count == g_module_frames,
        "the SDL3 and module sample totals disagreed");
    {
        const bool matched = compare_streams(g_sdl3, g_sdl3_count,
            &first_index, &expected_value, &submitted_value);

        twx_harness_phase = TWX_PHASE_UNLOADING;
        api.unload_game();
        twx_harness_phase = TWX_PHASE_DEINITING;
        api.deinit();
        twx_host_close(&host);

        if (!matched) {
            (void)printf("LIBRETRO_AUDIO_PARITY_MISMATCH: first differing "
                         "sample index=%zu sdl3=%d libretro=%d\n",
                         first_index, expected_value, submitted_value);
            return 1;
        }
        if (announce) {
            (void)printf("LIBRETRO_AUDIO_PARITY_PASS: publications=%u "
                         "dropped=%zu samples=%zu\n",
                         publications, g_dropped, g_sdl3_count);
        }
    }

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

/* The wrong-sample control perturbs one expected sample and requires the
 * lane's exact comparison to reject it with the first-differing report. */
static int run_wrong_sample(const char *path)
{
    size_t first_index = 0u;
    int16_t expected_value = 0;
    int16_t submitted_value = 0;
    size_t perturb;

    if (run_lane(path, false) != 0)
        return 1;
    require(g_sdl3_count > 0u, "the lane captured no samples to perturb");
    memcpy(g_wrong, g_sdl3, g_sdl3_count * sizeof(int16_t));
    perturb = g_sdl3_count / 2u;
    g_wrong[perturb] = g_wrong[perturb] == INT16_MAX
        ? (int16_t)(g_wrong[perturb] - 1) : (int16_t)(g_wrong[perturb] + 1);

    if (compare_streams(g_wrong, g_sdl3_count, &first_index,
            &expected_value, &submitted_value)) {
        (void)fprintf(stderr,
            "LIBRETRO_AUDIO_PARITY_MISMATCH: a perturbed expected sample was "
            "accepted\n");
        return 1;
    }
    if (first_index != perturb) {
        (void)fprintf(stderr,
            "LIBRETRO_AUDIO_PARITY_MISMATCH: the first difference index=%zu "
            "expected=%zu\n", first_index, perturb);
        return 1;
    }
    (void)printf("LIBRETRO_AUDIO_PARITY_WRONG_SAMPLE_PASS: first differing "
                 "sample index=%zu sdl3=%d libretro=%d\n",
                 first_index, expected_value, submitted_value);
    return 0;
}

static void usage(const char *program)
{
    (void)fprintf(stderr, "usage: %s [--control wrong-sample] <module>\n",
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
        if (strcmp(control, "wrong-sample") == 0)
            return run_wrong_sample(path);
        (void)fprintf(stderr, "unknown control: %s\n", control);
        return 2;
    }
    return run_lane(path, true);
}
