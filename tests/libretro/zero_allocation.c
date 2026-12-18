/* EFF-02: prove the allocation budget at the in-process retro_run boundary.
 *
 * The real module hides its symbols and links the production core, so the
 * private twx_test_allocation_* hooks are not reachable through dlsym. This
 * lane instead compiles the tracked adapter sources in-process against the
 * instrumented test core, installs the shared recording harness with direct
 * retro_* addresses (no module handle), and drives a fixed 60-frame replay of
 * the authored frame-probe guest. The before/after allocation delta must be
 * zero across every retro_run call.
 *
 * The --control injection mode arms the next-machine-allocation failure before
 * retro_load_game. The load must fail, consume the injection and move the
 * allocation delta, which makes the same zero-allocation predicate report
 * false. Without that control the positive lane would be vacuous.
 *
 * Missing private instrumentation is an assertion failure, not a build or
 * unresolved-symbol failure: no fake counter values are ever reported. */

#include "harness_common.h"
#include "libretro.h"
#include "internal/twx_internal.h"
#include "diagnostic_recipe_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef TWX_TEST_ALLOCATION_COUNTERS
#define TWX_ZERO_ALLOCATION_FRAMES 60u

static const char *detail;

/* The one zero-allocation predicate, shared by the positive lane (required to
 * hold after the run) and the injection control (required to be false after
 * the armed load). */
static bool allocation_delta_holds(twx_test_allocation_stats before)
{
    twx_test_allocation_stats after = twx_test_allocation_query();

    return after.attempts == before.attempts &&
           after.successes == before.successes &&
           after.requested_bytes == before.requested_bytes &&
           after.live_bytes == before.live_bytes;
}

static void install_api(twx_harness_lib *api)
{
    memset(api, 0, sizeof *api);
    api->set_environment = retro_set_environment;
    api->set_video_refresh = retro_set_video_refresh;
    api->set_audio_sample = retro_set_audio_sample;
    api->set_audio_sample_batch = retro_set_audio_sample_batch;
    api->set_input_poll = retro_set_input_poll;
    api->set_input_state = retro_set_input_state;
    api->init = retro_init;
    api->load_game = retro_load_game;
    api->run = retro_run;
    api->unload_game = retro_unload_game;
    api->deinit = retro_deinit;
    twx_harness_install(api);
}

/* The replay must exercise the adapter, not only leave the allocation delta at
 * zero: a retro_run that returns early (no advance, no video/audio callback,
 * no input poll) would still satisfy the zero-allocation predicate. Each
 * non-stopped call publishes exactly one video callback and one input poll,
 * and a published frame submits one audio batch. */
typedef struct replay_progress {
    unsigned video_calls, audio_batch_calls, input_poll_calls;
} replay_progress;

static replay_progress replay_begin(void)
{
    return (replay_progress){twx_harness_rec.video_calls,
        twx_harness_rec.audio_batch_calls, twx_harness_rec.input_poll_calls};
}

static bool replay_progressed(replay_progress before)
{
    return twx_harness_rec.video_calls - before.video_calls >=
               TWX_ZERO_ALLOCATION_FRAMES &&
           twx_harness_rec.audio_batch_calls > before.audio_batch_calls &&
           twx_harness_rec.input_poll_calls - before.input_poll_calls >=
               TWX_ZERO_ALLOCATION_FRAMES;
}

static int probe_positive(twx_harness_lib *api)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    struct retro_game_info game;
    twx_test_allocation_stats before;
    unsigned frame;

    if (twx_fixture_build_frame_probe(image, sizeof image) != sizeof image) {
        detail = "frame-probe fixture build";
        goto cleanup;
    }
    /* The adapter negotiates the pixel format before creating the machine; the
     * harness must accept XRGB8888 or the load is refused for an unrelated
     * reason. */
    twx_harness_pixel_format_accept = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!twx_test_allocation_reset()) {
        detail = "reset with no live machine";
        goto cleanup;
    }
    twx_harness_phase = TWX_PHASE_INIT;
    api->init();
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    if (!api->load_game(&game)) {
        detail = "frame-probe content load";
        goto cleanup;
    }
    before = twx_test_allocation_query();
    replay_progress progress = replay_begin();
    for (frame = 0u; frame < TWX_ZERO_ALLOCATION_FRAMES; ++frame) {
        twx_harness_begin_call();
        api->run();
    }
    if (!replay_progressed(progress)) {
        detail = "the replay exercised no video, audio or input work";
        goto cleanup;
    }
    if (!allocation_delta_holds(before)) {
        detail = "allocation inside the retro_run window";
        goto cleanup;
    }
cleanup:
    twx_harness_phase = TWX_PHASE_UNLOADING;
    api->unload_game();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api->deinit();
    if (detail != NULL) {
        printf("not ok 1 - libretro_zero_allocation\n# %s\n", detail);
        return 1;
    }
    if (twx_test_allocation_query().live_bytes != 0u) {
        puts("not ok 1 - libretro_zero_allocation\n# live machine at exit");
        return 1;
    }
    /* The pass marker is printed only after unload/deinit and the live-bytes
     * check: CTest's PASS_REGULAR_EXPRESSION ignores the exit code, so a
     * marker printed earlier would mask a machine left live at exit. */
    printf("LIBRETRO_ZERO_ALLOCATION_PASS: frames=%u\n",
           TWX_ZERO_ALLOCATION_FRAMES);
    puts("ok 1 - libretro_zero_allocation");
    return 0;
}

/* Named control: drive retro_run before any content is loaded, where the
 * adapter returns immediately without advancing, polling input or publishing
 * video/audio. The positive lane's progress assertion must reject this no-op
 * replay; otherwise a regression that makes retro_run return early would still
 * pass on the allocation delta alone. */
static int probe_no_progress(twx_harness_lib *api)
{
    unsigned frame;
    replay_progress progress;

    twx_harness_pixel_format_accept = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!twx_test_allocation_reset()) {
        puts("not ok 1 - libretro_zero_allocation_no_progress\n"
             "# reset with no live machine");
        return 1;
    }
    twx_harness_phase = TWX_PHASE_INIT;
    api->init();
    progress = replay_begin();
    for (frame = 0u; frame < TWX_ZERO_ALLOCATION_FRAMES; ++frame) {
        twx_harness_begin_call();
        api->run();
    }
    const bool progressed = replay_progressed(progress);
    twx_harness_phase = TWX_PHASE_DEINITING;
    api->deinit();
    if (progressed) {
        puts("not ok 1 - libretro_zero_allocation_no_progress\n"
             "# the no-op replay passed the progress assertion");
        return 1;
    }
    if (twx_test_allocation_query().live_bytes != 0u) {
        puts("not ok 1 - libretro_zero_allocation_no_progress\n"
             "# live machine at exit");
        return 1;
    }
    puts("LIBRETRO_ZERO_ALLOCATION_NO_PROGRESS_PASS");
    puts("ok 1 - libretro_zero_allocation_no_progress");
    return 0;
}

static int probe_injection(twx_harness_lib *api)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    struct retro_game_info game;
    twx_test_allocation_stats before;
    twx_test_allocation_stats after;

    if (twx_fixture_build_frame_probe(image, sizeof image) != sizeof image) {
        puts("not ok 1 - libretro_zero_allocation_injection\n"
             "# frame-probe fixture build");
        return 1;
    }
    twx_harness_pixel_format_accept = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!twx_test_allocation_reset()) {
        puts("not ok 1 - libretro_zero_allocation_injection\n"
             "# reset with no live machine");
        return 1;
    }
    twx_harness_phase = TWX_PHASE_INIT;
    api->init();
    before = twx_test_allocation_query();
    twx_test_fail_next_machine_allocation();
    memset(&game, 0, sizeof game);
    game.data = image;
    game.size = sizeof image;
    twx_harness_phase = TWX_PHASE_LOADED;
    if (api->load_game(&game)) {
        twx_harness_phase = TWX_PHASE_UNLOADING;
        api->unload_game();
        twx_harness_phase = TWX_PHASE_DEINITING;
        api->deinit();
        puts("not ok 1 - libretro_zero_allocation_injection\n"
             "# the armed content load succeeded");
        return 1;
    }
    after = twx_test_allocation_query();
    twx_harness_phase = TWX_PHASE_DEINITING;
    api->deinit();
    if (twx_test_machine_allocation_failure_pending()) {
        puts("not ok 1 - libretro_zero_allocation_injection\n"
             "# the allocation injection was not consumed");
        return 1;
    }
    if (after.attempts != 1u || after.successes != 0u) {
        puts("not ok 1 - libretro_zero_allocation_injection\n"
             "# the injection did not count exactly one failed attempt");
        return 1;
    }
    /* The same predicate the positive lane requires to hold must now be false:
     * the injected attempt moved the counter delta. */
    if (allocation_delta_holds(before)) {
        puts("not ok 1 - libretro_zero_allocation_injection\n"
             "# the injected attempt did not move the zero-allocation delta");
        return 1;
    }
    if (after.live_bytes != 0u) {
        puts("not ok 1 - libretro_zero_allocation_injection\n"
             "# a machine remained live after the injected failure");
        return 1;
    }
    puts("LIBRETRO_ZERO_ALLOCATION_INJECTION_PASS");
    puts("ok 1 - libretro_zero_allocation_injection");
    return 0;
}
#endif

int main(int argc, char **argv)
{
    twx_harness_lib api;

    puts("TAP version 13\n1..1");
#ifdef TWX_TEST_ALLOCATION_COUNTERS
    if (argc == 1) {
        install_api(&api);
        return probe_positive(&api);
    }
    if (argc == 3 && strcmp(argv[1], "--control") == 0 &&
        strcmp(argv[2], "no-progress") == 0) {
        install_api(&api);
        return probe_no_progress(&api);
    }
    if (argc == 3 && strcmp(argv[1], "--control") == 0 &&
        strcmp(argv[2], "injection") == 0) {
        install_api(&api);
        return probe_injection(&api);
    }
    puts("not ok 1 - libretro_zero_allocation\n"
         "# usage: libretro_zero_allocation [--control injection|no-progress]");
    return 2;
#else
    (void)argc;
    (void)argv;
    puts("not ok 1 - libretro_zero_allocation\n"
         "# missing actual create/destroy allocation counters");
    return 1;
#endif
}
