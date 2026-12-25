/* Real-module lifecycle harness for the twentysixhundo libretro core.
 *
 * The harness dlopens the built twx_libretro.so through harness_common, drives
 * three complete init/load/run/unload/deinit/dlclose/reload cycles, proves the
 * module unloads with RTLD_NOLOAD, guards every frontend callback against being
 * invoked during or after teardown, exercises the serialize/cheat/memory stubs
 * and asserts a clean LeakSanitizer check after every cycle. It links only
 * ${CMAKE_DL_LIBS}: linking the adapter directly would hide export and
 * lifecycle defects. */

#define _GNU_SOURCE

#include "harness_common.h"
#include "libretro.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 4096u
#define CYCLES 3

/* Used only by --wrong-expectation: the control must pass only when the
 * deliberately inverted assertion is rejected with this marker. */
static void oracle_expect(bool condition, const char *message)
{
    if (!condition) {
        (void)fprintf(stderr,
            "LIBRETRO_DLOPEN_LIFECYCLE_ORACLE_MISMATCH: %s\n", message);
        exit(1);
    }
}

static int run_cycle(const char *path, bool wrong)
{
    twx_harness_lib api;
    struct retro_system_info info;
    struct retro_system_av_info av;
    struct retro_game_info game;
    uint8_t rom[ROM_SIZE];
    uint8_t buffer[692];
    unsigned polls_at_cycle_start;
    unsigned video_before_run;
    unsigned audio_before_run;
    unsigned audio_batch_before_run;
    unsigned before_video;
    unsigned before_audio;
    unsigned before_audio_batch;
    unsigned before_input_poll;
    unsigned before_input_state;
    unsigned before_environment;
    int lsan_present = 0;

    memset(rom, 0, sizeof rom);
    memset(buffer, 0, sizeof buffer);
    polls_at_cycle_start = twx_harness_rec.input_poll_calls;

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    api.init();
    api.init();
    twx_harness_require(api.api_version() == RETRO_API_VERSION,
        "retro_api_version is not 1");

    if (wrong) {
        const bool inverted = api.serialize_size() != 0;
        twx_harness_require(twx_harness_close(&api) == 0, "dlclose failed");
        oracle_expect(inverted,
            "inverted serialize_size expectation was rejected");
        return 1;
    }

    memset(&info, 0, sizeof info);
    api.get_system_info(&info);
    twx_harness_require(!info.need_fullpath && !info.block_extract,
        "content contract requires a path or blocks extraction");
    twx_harness_require(info.valid_extensions != NULL &&
                        strstr(info.valid_extensions, "a26") != NULL &&
                        strstr(info.valid_extensions, "bin") != NULL,
        "valid_extensions does not admit a26 and bin");

    memset(&av, 0, sizeof av);
    api.get_system_av_info(&av);
    twx_harness_require(av.geometry.base_width != 0 &&
                        av.geometry.base_height != 0 &&
                        av.geometry.max_width != 0 &&
                        av.geometry.max_height != 0,
        "av_info geometry is zero");
    twx_harness_require(av.timing.sample_rate == 48000.0,
        "av_info sample rate is not 48000 Hz");

    /* Before content there is no machine: the size is 0 and both callbacks
     * refuse without touching the caller buffer. */
    twx_harness_require(api.serialize_size() == 0,
        "retro_serialize_size is not 0 before load");
    twx_harness_require(!api.serialize(buffer, sizeof buffer),
        "retro_serialize did not return false before load");
    twx_harness_require(!api.unserialize(buffer, sizeof buffer),
        "retro_unserialize did not return false before load");

    /* Load a correctly sized buffer between init and run. */
    memset(&game, 0, sizeof game);
    game.data = rom;
    game.size = ROM_SIZE;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "retro_load_game refused a correctly sized buffer");
    video_before_run = twx_harness_rec.video_calls;
    audio_before_run = twx_harness_rec.audio_calls;
    audio_batch_before_run = twx_harness_rec.audio_batch_calls;
    api.run();
    twx_harness_require(
        twx_harness_rec.input_poll_calls == polls_at_cycle_start + 1u,
        "retro_run did not poll input exactly once");
    /* Each loaded run publishes exactly one video callback: a new complete
     * frame, the last stable frame, or NULL when no frame exists. A loaded run
     * submits at most one audio batch (the publishing PCM batch or the single
     * stop silence), and the single-sample callback is never used. */
    twx_harness_require(
        twx_harness_rec.video_calls == video_before_run + 1u &&
        twx_harness_rec.audio_calls == audio_before_run &&
        (twx_harness_rec.audio_batch_calls == audio_batch_before_run ||
         twx_harness_rec.audio_batch_calls == audio_batch_before_run + 1u),
        "retro_run did not publish exactly one video callback with at most one audio batch");

    /* Loaded savestate contract: the current 692-byte extent, a successful
     * save and a successful restore of the just-written bytes. */
    twx_harness_require(api.serialize_size() == 692,
        "retro_serialize_size is not 692 after load");
    twx_harness_require(api.serialize(buffer, sizeof buffer),
        "retro_serialize did not return true after load");
    twx_harness_require(api.unserialize(buffer, sizeof buffer),
        "retro_unserialize did not return true for a just-saved state");
    twx_harness_require(api.get_memory_data(0) == NULL,
        "retro_get_memory_data is not NULL");
    twx_harness_require(api.get_memory_size(0) == 0,
        "retro_get_memory_size is not 0");
    twx_harness_require(!api.load_game_special(0, NULL, 0),
        "retro_load_game_special did not return false");
    twx_harness_require(api.get_region() == RETRO_REGION_NTSC,
        "retro_get_region is not NTSC");
    api.cheat_reset();
    api.cheat_set(0, true, NULL);

    api.reset();
    api.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();
    api.deinit();
    twx_harness_phase = TWX_PHASE_DEINIT;

    /* Deinit must preserve the frontend callbacks: re-init, load and run again
     * without re-registering any callback. The callbacks were installed once
     * before the first init, so a poll here proves the adapter retained them
     * across deinit and init. */
    {
        unsigned before_reinit_poll;

        twx_harness_phase = TWX_PHASE_INIT;
        api.init();
        memset(&game, 0, sizeof game);
        game.data = rom;
        game.size = ROM_SIZE;
        twx_harness_phase = TWX_PHASE_LOADED;
        twx_harness_require(api.load_game(&game),
            "re-load after deinit was refused");
        before_reinit_poll = twx_harness_rec.input_poll_calls;
        api.run();
        twx_harness_require(
            twx_harness_rec.input_poll_calls == before_reinit_poll + 1u,
            "callbacks were not preserved across deinit and re-init");
        twx_harness_phase = TWX_PHASE_UNLOADING;
        api.unload_game();
        twx_harness_phase = TWX_PHASE_DEINITING;
        api.deinit();
        twx_harness_phase = TWX_PHASE_DEINIT;
    }

    before_video = twx_harness_rec.video_calls;
    before_audio = twx_harness_rec.audio_calls;
    before_audio_batch = twx_harness_rec.audio_batch_calls;
    before_input_poll = twx_harness_rec.input_poll_calls;
    before_input_state = twx_harness_rec.input_state_calls;
    before_environment = twx_harness_rec.environment_calls;

    if (twx_harness_close(&api) != 0)
        return 1;

    dlerror();
    {
        void *still_loaded = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
        if (still_loaded) {
            (void)dlclose(still_loaded);
            twx_harness_require(false,
                "module is still loaded after dlclose");
        }
    }

    twx_harness_require(twx_harness_rec.video_calls == before_video &&
                        twx_harness_rec.audio_calls == before_audio &&
                        twx_harness_rec.audio_batch_calls == before_audio_batch &&
                        twx_harness_rec.input_poll_calls == before_input_poll &&
                        twx_harness_rec.input_state_calls == before_input_state &&
                        twx_harness_rec.environment_calls == before_environment,
        "callback counters changed across teardown or dlclose");

    twx_harness_require(twx_harness_lsan_check(&lsan_present) == 0,
        "LeakSanitizer reported a leak after a cycle");
#ifdef TWX_HARNESS_SANITIZED
    twx_harness_require(lsan_present == 1,
        "LeakSanitizer symbol was absent in the sanitized build");
#else
    (void)lsan_present;
#endif

    return 0;
}

/* Print the live adapter values the shipped twx_libretro.info is checked
 * against, one bounded key=value line per field. The metadata contract runs
 * this mode against the real module so a disagreement fails closed instead of
 * being restated as a second literal. No path is printed. */
static int print_abi_values(const char *path)
{
    twx_harness_lib api;
    struct retro_system_info info;
    struct retro_system_av_info av;
    struct retro_game_info game;
    uint8_t rom[4096];
    uint8_t buffer[692];
    bool serialize_ok;
    bool unserialize_ok;

    memset(&info, 0, sizeof info);
    memset(&av, 0, sizeof av);
    memset(&game, 0, sizeof game);
    memset(rom, 0, sizeof rom);
    memset(buffer, 0, sizeof buffer);

    if (twx_harness_open(path, &api) != 0)
        return 1;
    twx_harness_install(&api);

    twx_harness_phase = TWX_PHASE_INIT;
    api.init();

    api.get_system_info(&info);
    api.get_system_av_info(&av);

    /* The loaded contract is the one a frontend sees: load the default 4 KiB
     * image, then report the 692-byte extent and a successful round trip. */
    game.data = rom;
    game.size = sizeof rom;
    twx_harness_phase = TWX_PHASE_LOADED;
    twx_harness_require(api.load_game(&game),
        "abi probe could not load a 4096-byte image");

    serialize_ok = api.serialize(buffer, sizeof buffer);
    unserialize_ok = api.unserialize(buffer, sizeof buffer);

    (void)printf("library_name=%s\n",
        info.library_name ? info.library_name : "");
    (void)printf("library_version=%s\n",
        info.library_version ? info.library_version : "");
    (void)printf("valid_extensions=%s\n",
        info.valid_extensions ? info.valid_extensions : "");
    (void)printf("need_fullpath=%s\n", info.need_fullpath ? "true" : "false");
    (void)printf("block_extract=%s\n", info.block_extract ? "true" : "false");
    (void)printf("serialize_size=%zu\n", api.serialize_size());
    (void)printf("serialize_returns_false=%s\n",
        serialize_ok ? "false" : "true");
    (void)printf("unserialize_returns_false=%s\n",
        unserialize_ok ? "false" : "true");
    (void)printf("base_width=%u\n", av.geometry.base_width);
    (void)printf("base_height=%u\n", av.geometry.base_height);
    (void)printf("max_width=%u\n", av.geometry.max_width);
    (void)printf("max_height=%u\n", av.geometry.max_height);
    (void)printf("aspect=%.6f\n", (double)av.geometry.aspect_ratio);
    (void)printf("fps=%.6f\n", av.timing.fps);
    (void)printf("sample_rate=%.6f\n", av.timing.sample_rate);

    twx_harness_phase = TWX_PHASE_UNLOADING;
    api.unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api.deinit();

    if (twx_harness_close(&api) != 0)
        return 1;
    return 0;
}

int main(int argc, char **argv)
{
    const char *path;
    bool wrong = false;
    int cycle;

    if (argc == 3 && strcmp(argv[1], "--abi-values") == 0) {
        return print_abi_values(argv[2]);
    } else if (argc == 2) {
        path = argv[1];
    } else if (argc == 3 && strcmp(argv[1], "--wrong-expectation") == 0) {
        wrong = true;
        path = argv[2];
    } else {
        (void)fprintf(stderr,
            "usage: %s [--wrong-expectation] <twx_libretro.so>\n"
            "       %s --abi-values <twx_libretro.so>\n", argv[0], argv[0]);
        return 2;
    }

    for (cycle = 0; cycle < CYCLES; ++cycle) {
        if (run_cycle(path, wrong) != 0)
            return 1;
    }

    (void)printf("LIBRETRO_DLOPEN_LIFECYCLE_PASS\n");
    return 0;
}
