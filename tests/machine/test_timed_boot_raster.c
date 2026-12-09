#include "twentysixhundo/twentysixhundo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 4096u
#define EDGE_CLOCK 68u
#define EDGE_CAPTURE_CLOCKS 100u
#define TAP_TEST_COUNT 5u

/* Source-authored 4 KiB probes boot through the reset vector. `edge-before`
 * executes five 2-cycle LDA instructions before LDA/STA, placing the COLUBK
 * write at guest color clock 66; `edge-after` uses four LDAs plus a 3-cycle
 * RIOT write, placing it at clock 69. The expected boundary is sample 68,
 * the first picture clock after 68 horizontal-blank clocks. Atari's Stella
 * Programmer's Guide §§3.1–3.3 and TIA WRITE TIMING CHARACTERISTICS p. 47
 * supply the 228/68/160 organization and bus-phase reference. The exact
 * sample-before-CPU-commit edge is the emulator's explicit policy. Probe
 * bytes are original project-authored material; local use is based on
 * authorship and redistribution remains reserved. The test recipe source
 * SHA-256 is emitted by the test run. */

static void image_begin(uint8_t image[ROM_SIZE], uint16_t entry)
{
    memset(image, 0xeau, ROM_SIZE);
    image[0xffcu] = (uint8_t)(entry & 0xffu);
    image[0xffdu] = (uint8_t)(entry >> 8);
}

static bool machine_begin(twx_machine **machine,
                          const uint8_t image[ROM_SIZE])
{
    return twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) == TWX_OK &&
           *machine != NULL &&
           twx_machine_load_cartridge(*machine,
                                      TWX_CART_UNBANKED_4K,
                                      image,
                                      ROM_SIZE) == TWX_OK;
}

static bool advance(twx_machine *machine,
                    uint64_t clocks,
                    twx_av_sample *samples,
                    size_t capacity,
                    twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {
        samples,
        capacity,
        samples == NULL ? 0u : (uint32_t)TWX_CAPTURE_VIDEO
    };
    return twx_machine_advance(machine, &input, clocks, &output, result) ==
           TWX_OK;
}

static void build_edge_probe(uint8_t image[ROM_SIZE], bool write_after_edge)
{
    size_t index = 0u;
    size_t i;

    image_begin(image, 0xf000u);
    if (write_after_edge) {
        for (i = 0u; i < 4u; i++) {
            image[index++] = 0xa9u;
            image[index++] = 0x00u;
        }
        image[index++] = 0x85u;
        image[index++] = 0x80u;
    } else {
        for (i = 0u; i < 5u; i++) {
            image[index++] = 0xa9u;
            image[index++] = 0x00u;
        }
    }
    image[index++] = 0xa9u;
    image[index++] = 0x3eu;
    image[index++] = 0x85u;
    image[index++] = 0x09u;
    {
        const uint16_t loop_address = (uint16_t)(0xf000u + index);
        image[index++] = 0x4cu;
        image[index++] = (uint8_t)(loop_address & 0xffu);
        image[index] = (uint8_t)(loop_address >> 8);
    }
}

static bool run_edge_probe(bool write_after_edge,
                           bool shift_expected_edge,
                           twx_av_sample samples[EDGE_CAPTURE_CLOCKS],
                           twx_advance_result *result,
                           uint8_t *ram_value)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    bool ok;

    build_edge_probe(image, write_after_edge);
    ok = machine_begin(&machine, image) &&
         advance(machine, EDGE_CAPTURE_CLOCKS, samples,
                 EDGE_CAPTURE_CLOCKS, result) &&
         result->stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
         result->consumed_color_clocks == EDGE_CAPTURE_CLOCKS &&
         result->samples_written == EDGE_CAPTURE_CLOCKS &&
         twx_machine_read_riot_ram(machine, 0u, ram_value, 1u) == TWX_OK;
    if (ok) {
        const uint8_t color_at_edge = write_after_edge ? 0u : 0x1fu;
        const uint8_t expected = shift_expected_edge
                                     ? (uint8_t)(color_at_edge ^ 1u)
                                     : color_at_edge;
        ok = samples[EDGE_CLOCK].color_code == expected &&
             samples[67u].video_flags == TWX_VIDEO_HBLANK &&
             (samples[68u].video_flags & TWX_VIDEO_HBLANK) == 0u &&
             (samples[68u].video_flags &
              (TWX_VIDEO_VBLANK | TWX_VIDEO_VSYNC)) == 0u &&
             samples[69u].color_code == 0x1fu;
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool test_both_sides_of_sample_edge(bool shift_expected_edge)
{
    twx_av_sample before[EDGE_CAPTURE_CLOCKS];
    twx_av_sample after[EDGE_CAPTURE_CLOCKS];
    twx_advance_result result;
    uint8_t ram_before = 0u;
    uint8_t ram_after = 0u;

    return run_edge_probe(false, shift_expected_edge, before, &result,
                          &ram_before) &&
           run_edge_probe(true, false, after, &result, &ram_after) &&
           ram_before == 0u && ram_after == 0u &&
           before[EDGE_CLOCK].color_code == 0x1fu &&
           after[EDGE_CLOCK].color_code == 0u;
}

static bool test_split_call_equivalence(void)
{
    bool write_after_edge;

    for (write_after_edge = false; ; write_after_edge = true) {
        uint8_t image[ROM_SIZE];
        uint8_t whole_ram = 0u;
        uint8_t split_ram = 0u;
        twx_av_sample whole[EDGE_CAPTURE_CLOCKS];
        twx_av_sample split[EDGE_CAPTURE_CLOCKS];
        twx_advance_result whole_result;
        twx_advance_result first_result;
        twx_advance_result second_result;
        twx_machine *whole_machine = NULL;
        twx_machine *split_machine = NULL;
        bool ok;

        build_edge_probe(image, write_after_edge);
        ok = machine_begin(&whole_machine, image) &&
             machine_begin(&split_machine, image) &&
             advance(whole_machine, EDGE_CAPTURE_CLOCKS, whole,
                     EDGE_CAPTURE_CLOCKS, &whole_result) &&
             advance(split_machine, EDGE_CLOCK, split, EDGE_CLOCK,
                     &first_result) &&
             advance(split_machine, EDGE_CAPTURE_CLOCKS - EDGE_CLOCK,
                     &split[EDGE_CLOCK], EDGE_CAPTURE_CLOCKS - EDGE_CLOCK,
                     &second_result) &&
             whole_result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             first_result.consumed_color_clocks == EDGE_CLOCK &&
             second_result.consumed_color_clocks ==
                 EDGE_CAPTURE_CLOCKS - EDGE_CLOCK &&
             memcmp(whole, split, sizeof(whole)) == 0 &&
             twx_machine_read_riot_ram(whole_machine, 0u, &whole_ram, 1u) ==
                 TWX_OK &&
             twx_machine_read_riot_ram(split_machine, 0u, &split_ram, 1u) ==
                 TWX_OK &&
             whole_ram == split_ram;
        twx_machine_destroy(whole_machine);
        twx_machine_destroy(split_machine);
        if (!ok || write_after_edge) {
            return ok;
        }
    }
}

static bool test_absent_sync_uses_exact_budget(void)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result;
    bool ok;

    image_begin(image, 0xf000u);
    image[0] = 0x4cu;
    image[1] = 0x00u;
    image[2] = 0xf0u;
    ok = machine_begin(&machine, image) &&
         advance(machine, 4096u, NULL, 0u, &result) &&
         result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
         result.requested_color_clocks == 4096u &&
         result.consumed_color_clocks == 4096u &&
         result.guest_color_clock_after == 4096u &&
         result.observed_frame_boundaries == 0u;
    twx_machine_destroy(machine);
    return ok;
}

static void build_sync_probe(uint8_t image[ROM_SIZE], size_t hold_jumps)
{
    size_t index = 0u;
    size_t i;
    uint16_t next_address;

    image_begin(image, 0xf000u);
    image[index++] = 0xa9u;
    image[index++] = 0x02u;
    image[index++] = 0x85u;
    image[index++] = 0x00u;
    for (i = 0u; i < hold_jumps; i++) {
        next_address = (uint16_t)(0xf000u + index + 3u);
        image[index++] = 0x4cu;
        image[index++] = (uint8_t)(next_address & 0xffu);
        image[index++] = (uint8_t)(next_address >> 8);
    }
    image[index++] = 0xa9u;
    image[index++] = 0x00u;
    image[index++] = 0x85u;
    image[index++] = 0x00u;
    next_address = (uint16_t)(0xf000u + index);
    image[index++] = 0x4cu;
    image[index++] = (uint8_t)(next_address & 0xffu);
    image[index] = (uint8_t)(next_address >> 8);
}

static bool run_sync_case(size_t hold_jumps,
                          uint64_t budget,
                          uint64_t expected_boundaries,
                          size_t clear_clock)
{
    uint8_t image[ROM_SIZE];
    twx_av_sample *samples;
    twx_machine *machine = NULL;
    twx_advance_result result;
    bool ok;

    samples = (twx_av_sample *)calloc((size_t)budget, sizeof(*samples));
    if (samples == NULL) {
        return false;
    }
    build_sync_probe(image, hold_jumps);
    ok = machine_begin(&machine, image) &&
         advance(machine, budget, samples, (size_t)budget, &result) &&
         result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
         result.consumed_color_clocks == budget &&
         result.samples_written == (size_t)budget &&
         result.observed_frame_boundaries == expected_boundaries &&
         (samples[36u].video_flags & TWX_VIDEO_VSYNC) != 0u;
    if (ok) {
        ok = clear_clock > 0u && clear_clock < (size_t)budget &&
             (samples[clear_clock - 1u].video_flags & TWX_VIDEO_VSYNC) != 0u &&
             (samples[clear_clock].video_flags & TWX_VIDEO_VSYNC) == 0u;
    }
    twx_machine_destroy(machine);
    free(samples);
    return ok;
}

static bool test_short_and_two_full_line_sync(void)
{
    return run_sync_case(0u, 100u, 0u, 51u) &&
           run_sync_case(76u, 800u, 0u, 735u);
}

static bool test_three_full_line_sync(void)
{
    return run_sync_case(96u, 1000u, 1u, 915u);
}

static void tap_result(unsigned int number, const char *name, bool passed)
{
    if (passed) {
        (void)printf("ok %u - %s\n", number, name);
    } else {
        (void)printf("not ok %u - %s\n# ORACLE_MISMATCH: %s\n",
                     number, name, name);
    }
}

int main(int argc, char **argv)
{
    const bool shift_edge = argc == 2 && strcmp(argv[1], "--shifted-edge") == 0;
    const bool edge = test_both_sides_of_sample_edge(shift_edge);
    const bool split = test_split_call_equivalence();
    const bool absent_sync = test_absent_sync_uses_exact_budget();
    const bool partial_sync = test_short_and_two_full_line_sync();
    const bool qualifying_sync = test_three_full_line_sync();
    const unsigned int failed = (!edge ? 1u : 0u) + (!split ? 1u : 0u) +
                                (!absent_sync ? 1u : 0u) +
                                (!partial_sync ? 1u : 0u) +
                                (!qualifying_sync ? 1u : 0u);

    (void)printf("1..%u\n", TAP_TEST_COUNT);
    (void)printf("# recipe-source-sha256: %s\n",
                 TWX_TIMED_ORACLE_SOURCE_SHA256);
    tap_result(1u, "tia_write_edges_before_and_after_sample_68", edge);
    tap_result(2u, "one_clock_split_preserves_samples_and_ram", split);
    tap_result(3u, "absent_sync_consumes_exact_finite_budget", absent_sync);
    tap_result(4u, "short_and_two_full_line_vsync_do_not_qualify",
               partial_sync);
    tap_result(5u, "three_full_high_vsync_lines_qualify", qualifying_sync);
    return failed == 0u ? 0 : 1;
}
