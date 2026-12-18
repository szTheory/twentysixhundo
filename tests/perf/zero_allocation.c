/* EFF-02: prove the allocation budget at the twx_machine_advance boundary.
 *
 * The probe resets the existing twx_test_allocation_* counters before any
 * machine exists, creates and loads the authored frame-probe guest, then runs
 * two fixed windows: 60 frames with no capture and 600 frames with video and
 * audio capture. Each window advances one 228-clock raster line per call for
 * 262 lines per frame, and the whole window must leave attempts, successes,
 * requested bytes and live bytes exactly where the load left them.
 *
 * The --control injection mode arms the existing next-allocation failure hook
 * before the first create. The failed create must consume the hook, preserve
 * the caller's output sentinel and move the allocation delta, which makes the
 * same zero-allocation predicate report false. A positive lane without that
 * control would be vacuous.
 *
 * Missing private instrumentation is an assertion failure, not a build or
 * unresolved-symbol failure: no fake counter values are ever reported. */

#include "internal/twx_internal.h"
#include "diagnostic_recipe_internal.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef TWX_TEST_ALLOCATION_COUNTERS
#define TWX_WINDOW_LINES 262u
#define TWX_WINDOW_LINE_CLOCKS 228u
#define TWX_NO_CAPTURE_FRAMES 60u
#define TWX_CAPTURE_FRAMES 600u

static const char *detail;

/* The one zero-allocation predicate. The positive lane snapshots the counters
 * after load and requires this to hold after the advance windows; the injection
 * control snapshots the zeroed counters before the armed create and requires
 * this to be false. */
static bool allocation_delta_holds(twx_test_allocation_stats before)
{
    twx_test_allocation_stats after = twx_test_allocation_query();

    return after.attempts == before.attempts &&
           after.successes == before.successes &&
           after.requested_bytes == before.requested_bytes &&
           after.live_bytes == before.live_bytes;
}

/* One fixed window: 262 lines of 228 color clocks per frame. Returns false on
 * any refused advance or on a stop reason other than budget exhaustion, so a
 * guest fault cannot be mistaken for a completed window. */
static bool run_window(twx_machine *machine, unsigned frames, bool capture,
                       uint64_t *consumed)
{
    twx_input input;
    twx_av_sample samples[TWX_WINDOW_LINE_CLOCKS];
    unsigned frame;
    unsigned line;

    memset(&input, 0, sizeof input);
    for (frame = 0u; frame < frames; ++frame) {
        for (line = 0u; line < TWX_WINDOW_LINES; ++line) {
            twx_output_buffers output;
            twx_advance_result result;

            output.samples = capture ? samples : NULL;
            output.capacity_color_clocks =
                capture ? (size_t)TWX_WINDOW_LINE_CLOCKS : 0u;
            output.requested_channels = capture
                ? (uint32_t)TWX_CAPTURE_VIDEO | (uint32_t)TWX_CAPTURE_AUDIO
                : 0u;
            if (twx_machine_advance(machine, &input,
                    (uint64_t)TWX_WINDOW_LINE_CLOCKS, &output,
                    &result) != TWX_OK) {
                return false;
            }
            if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
                return false;
            }
            *consumed += result.consumed_color_clocks;
        }
    }
    return true;
}

static int probe_advance(void)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_machine *machine = NULL;
    twx_test_allocation_stats before;
    uint64_t consumed = 0u;

    if (twx_fixture_build_frame_probe(image, sizeof image) != sizeof image) {
        detail = "frame-probe fixture build";
        goto cleanup;
    }
    /* Reset is only legal before the first live machine; the window itself is
     * a before/after delta because reset refuses while live_bytes is nonzero. */
    if (!twx_test_allocation_reset()) {
        detail = "reset with no live machine";
        goto cleanup;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        detail = "machine create";
        goto cleanup;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
            sizeof image) != TWX_OK) {
        detail = "cartridge load";
        goto cleanup;
    }
    before = twx_test_allocation_query();
    if (!run_window(machine, TWX_NO_CAPTURE_FRAMES, false, &consumed)) {
        detail = "no-capture advance window";
        goto cleanup;
    }
    if (!run_window(machine, TWX_CAPTURE_FRAMES, true, &consumed)) {
        detail = "video+audio capture advance window";
        goto cleanup;
    }
    if (!allocation_delta_holds(before)) {
        detail = "allocation inside the advance window";
        goto cleanup;
    }
cleanup:
    twx_machine_destroy(machine);
    if (detail != NULL) {
        printf("not ok 1 - zero_allocation_advance\n# %s\n", detail);
        return 1;
    }
    if (twx_test_allocation_query().live_bytes != 0u) {
        puts("not ok 1 - zero_allocation_advance\n# live machine at exit");
        return 1;
    }
    /* The pass marker is printed only after cleanup and the live-bytes check:
     * CTest's PASS_REGULAR_EXPRESSION ignores the exit code, so a marker
     * printed earlier would mask a machine left live at exit. */
    printf("ZERO_ALLOCATION_ADVANCE_PASS: no_capture_frames=%u "
           "capture_frames=%u color_clocks=%llu\n",
           TWX_NO_CAPTURE_FRAMES, TWX_CAPTURE_FRAMES,
           (unsigned long long)consumed);
    puts("ok 1 - zero_allocation_advance");
    return 0;
}

static int probe_injection(void)
{
    twx_machine *machine = NULL;
    twx_machine *sentinel = (twx_machine *)(uintptr_t)1;
    twx_test_allocation_stats before;
    twx_test_allocation_stats after;
    twx_status status;

    if (!twx_test_allocation_reset()) {
        detail = "reset with no live machine";
        goto cleanup;
    }
    before = twx_test_allocation_query();
    twx_test_fail_next_machine_allocation();
    status = twx_machine_create(TWX_PROFILE_NTSC_COLOR, &sentinel);
    if (status == TWX_OK) {
        /* Defensive: an unexpected success must not leak a live machine. */
        machine = sentinel;
        detail = "the armed create unexpectedly succeeded";
        goto cleanup;
    }
    if (status != TWX_OUT_OF_MEMORY ||
        sentinel != (twx_machine *)(uintptr_t)1) {
        detail = "failed create did not preserve the output sentinel";
        goto cleanup;
    }
    after = twx_test_allocation_query();
    if (twx_test_machine_allocation_failure_pending()) {
        detail = "the allocation injection was not consumed";
        goto cleanup;
    }
    if (after.attempts != 1u || after.successes != 0u) {
        detail = "the injection did not count exactly one failed attempt";
        goto cleanup;
    }
    /* The same predicate the positive lane requires to hold must now be false:
     * the injected attempt moved the counter delta. */
    if (allocation_delta_holds(before)) {
        detail = "the injected attempt did not move the zero-allocation delta";
        goto cleanup;
    }
    if (after.live_bytes != 0u) {
        detail = "a machine remained live after the injected failure";
        goto cleanup;
    }
cleanup:
    /* NULL-safe on the injected path; a defensive success path still frees. */
    twx_machine_destroy(machine);
    if (detail != NULL) {
        printf("not ok 1 - zero_allocation_injection\n# %s\n", detail);
        return 1;
    }
    if (twx_test_allocation_query().live_bytes != 0u) {
        puts("not ok 1 - zero_allocation_injection\n# live machine at exit");
        return 1;
    }
    puts("ZERO_ALLOCATION_INJECTION_PASS");
    puts("ok 1 - zero_allocation_injection");
    return 0;
}
#endif

int main(int argc, char **argv)
{
    puts("TAP version 13\n1..1");
#ifdef TWX_TEST_ALLOCATION_COUNTERS
    if (argc == 1) {
        return probe_advance();
    }
    if (argc == 3 && strcmp(argv[1], "--control") == 0 &&
        strcmp(argv[2], "injection") == 0) {
        return probe_injection();
    }
    puts("not ok 1 - zero_allocation\n"
         "# usage: zero_allocation [--control injection]");
    return 2;
#else
    (void)argc;
    (void)argv;
    puts("not ok 1 - zero_allocation\n"
         "# missing actual create/destroy allocation counters");
    return 1;
#endif
}
