#include "twentysixhundo/twentysixhundo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 4096u
#define CAPTURE_CHANNELS ((uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO))

static void image_begin(uint8_t image[ROM_SIZE], uint16_t entry)
{
    memset(image, 0xeau, ROM_SIZE);
    image[0xffcu] = (uint8_t)(entry & 0xffu);
    image[0xffdu] = (uint8_t)(entry >> 8);
}

static void build_no_sync(uint8_t image[ROM_SIZE])
{
    image_begin(image, 0xf000u);
    image[0] = 0x4cu; /* JMP $F000: progress without guest VSYNC. */
    image[1] = 0x00u;
    image[2] = 0xf0u;
}

static bool begin_machine(twx_machine **machine,
                          const uint8_t image[ROM_SIZE])
{
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) != TWX_OK ||
        *machine == NULL) {
        return false;
    }
    if (twx_machine_load_cartridge(*machine, TWX_CART_UNBANKED_4K, image,
                                   ROM_SIZE) != TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
        return false;
    }
    return true;
}

static bool advance_capture(twx_machine *machine,
                            uint64_t clocks,
                            twx_av_sample *samples,
                            size_t capacity,
                            twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {samples, capacity, CAPTURE_CHANNELS};

    return twx_machine_advance(machine, &input, clocks, &output, result) ==
           TWX_OK;
}

static bool test_no_sync_exact_budget_matrix(void)
{
    static const uint64_t budgets[] = {
        1u, 2u, 3u, 113u, 114u, 227u, 228u, 229u, 65536u
    };
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    uint64_t guest_clock = 0u;
    size_t budget_index;
    bool ok = true;

    build_no_sync(image);
    if (!begin_machine(&machine, image)) {
        return false;
    }

    for (budget_index = 0u;
         budget_index < sizeof(budgets) / sizeof(budgets[0]);
         budget_index++) {
        const uint64_t budget = budgets[budget_index];
        twx_av_sample *samples = (twx_av_sample *)malloc(
            ((size_t)budget + 1u) * sizeof(*samples));
        twx_advance_result result;
        const twx_av_sample sentinel = {0xa5u, 0xa5u, 0xa5u, 0xa5u};
        size_t sample_index;

        if (samples == NULL) {
            ok = false;
            break;
        }
        for (sample_index = 0u; sample_index <= (size_t)budget;
             sample_index++) {
            samples[sample_index] = sentinel;
        }
        ok = advance_capture(machine, budget, samples, (size_t)budget,
                             &result) &&
             result.requested_color_clocks == budget &&
             result.consumed_color_clocks == budget &&
             result.guest_color_clock_after == guest_clock + budget &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             result.valid_channels == CAPTURE_CHANNELS &&
             result.samples_written == (size_t)budget &&
             result.observed_frame_boundaries == 0u &&
             memcmp(&samples[budget], &sentinel, sizeof(sentinel)) == 0;
        if (ok) {
            for (sample_index = 0u; sample_index < (size_t)budget;
                 sample_index++) {
                const uint8_t expected_flags =
                    ((guest_clock + sample_index) % 228u) < 68u
                        ? (uint8_t)TWX_VIDEO_HBLANK
                        : 0u;
                if (samples[sample_index].video_flags != expected_flags ||
                    samples[sample_index].audio_channel_0 != 0u ||
                    samples[sample_index].audio_channel_1 != 0u) {
                    ok = false;
                    break;
                }
            }
        }
        free(samples);
        if (!ok) {
            break;
        }
        guest_clock += budget;
    }

    twx_machine_destroy(machine);
    return ok;
}

static bool test_split_budget_matches_contiguous_output(void)
{
    enum { CLOCKS = 460u, SPLIT_AT = 227u };
    const twx_av_sample sentinel = {0xa5u, 0xa5u, 0xa5u, 0xa5u};
    uint8_t image[ROM_SIZE];
    twx_av_sample whole[CLOCKS + 1u];
    twx_av_sample split[CLOCKS + 1u];
    twx_machine *whole_machine = NULL;
    twx_machine *split_machine = NULL;
    twx_advance_result whole_result;
    twx_advance_result first_result;
    twx_advance_result second_result;
    bool ok;

    build_no_sync(image);
    memset(whole, 0xa5, sizeof(whole));
    memset(split, 0xa5, sizeof(split));
    ok = begin_machine(&whole_machine, image) &&
         begin_machine(&split_machine, image) &&
         advance_capture(whole_machine, CLOCKS, whole, CLOCKS, &whole_result) &&
         advance_capture(split_machine, SPLIT_AT, split, SPLIT_AT,
                         &first_result) &&
         advance_capture(split_machine, CLOCKS - SPLIT_AT,
                         &split[SPLIT_AT], CLOCKS - SPLIT_AT,
                         &second_result) &&
         whole_result.consumed_color_clocks == CLOCKS &&
         whole_result.guest_color_clock_after == CLOCKS &&
         whole_result.observed_frame_boundaries == 0u &&
         first_result.consumed_color_clocks == SPLIT_AT &&
         first_result.guest_color_clock_after == SPLIT_AT &&
         second_result.consumed_color_clocks == CLOCKS - SPLIT_AT &&
         second_result.guest_color_clock_after == CLOCKS &&
         first_result.observed_frame_boundaries == 0u &&
         second_result.observed_frame_boundaries == 0u &&
         memcmp(whole, split, CLOCKS * sizeof(*whole)) == 0 &&
         memcmp(&whole[CLOCKS], &sentinel, sizeof(sentinel)) == 0 &&
         memcmp(&split[CLOCKS], &sentinel, sizeof(sentinel)) == 0;

    twx_machine_destroy(whole_machine);
    twx_machine_destroy(split_machine);
    return ok;
}

static void build_sync_probe(uint8_t image[ROM_SIZE], size_t hold_jumps)
{
    size_t index = 0u;
    size_t jump_index;
    uint16_t next_address;

    image_begin(image, 0xf000u);
    image[index++] = 0xa9u; /* LDA #$02 */
    image[index++] = 0x02u;
    image[index++] = 0x85u; /* STA $00: VSYNC high */
    image[index++] = 0x00u;
    for (jump_index = 0u; jump_index < hold_jumps; jump_index++) {
        next_address = (uint16_t)(0xf000u + index + 3u);
        image[index++] = 0x4cu; /* JMP next instruction */
        image[index++] = (uint8_t)(next_address & 0xffu);
        image[index++] = (uint8_t)(next_address >> 8);
    }
    image[index++] = 0xa9u; /* LDA #$00 */
    image[index++] = 0x00u;
    image[index++] = 0x85u; /* STA $00: VSYNC low */
    image[index++] = 0x00u;
    next_address = (uint16_t)(0xf000u + index);
    image[index++] = 0x4cu;
    image[index++] = (uint8_t)(next_address & 0xffu);
    image[index] = (uint8_t)(next_address >> 8);
}

static bool run_sync_probe(size_t hold_jumps,
                           uint64_t budget,
                           uint64_t expected_boundaries,
                           size_t clear_clock,
                           bool split_at_clear)
{
    const twx_av_sample sentinel = {0xa5u, 0xa5u, 0xa5u, 0xa5u};
    uint8_t image[ROM_SIZE];
    twx_av_sample *whole = (twx_av_sample *)malloc(
        ((size_t)budget + 1u) * sizeof(*whole));
    twx_av_sample *split = (twx_av_sample *)malloc(
        ((size_t)budget + 1u) * sizeof(*split));
    twx_machine *whole_machine = NULL;
    twx_machine *split_machine = NULL;
    twx_advance_result whole_result;
    twx_advance_result first_result;
    twx_advance_result second_result;
    bool ok;

    if (whole == NULL || split == NULL) {
        free(whole);
        free(split);
        return false;
    }
    memset(whole, 0xa5, ((size_t)budget + 1u) * sizeof(*whole));
    memset(split, 0xa5, ((size_t)budget + 1u) * sizeof(*split));
    build_sync_probe(image, hold_jumps);
    ok = begin_machine(&whole_machine, image) &&
         begin_machine(&split_machine, image) &&
         advance_capture(whole_machine, budget, whole, (size_t)budget,
                         &whole_result) &&
         whole_result.requested_color_clocks == budget &&
         whole_result.consumed_color_clocks == budget &&
         whole_result.guest_color_clock_after == budget &&
         whole_result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
         whole_result.valid_channels == CAPTURE_CHANNELS &&
         whole_result.samples_written == (size_t)budget &&
         whole_result.observed_frame_boundaries == expected_boundaries &&
         clear_clock > 0u && clear_clock < (size_t)budget &&
         (whole[36u].video_flags & TWX_VIDEO_VSYNC) != 0u &&
         (whole[clear_clock - 1u].video_flags & TWX_VIDEO_VSYNC) != 0u &&
         (whole[clear_clock].video_flags & TWX_VIDEO_VSYNC) == 0u &&
         memcmp(&whole[budget], &sentinel, sizeof(sentinel)) == 0;
    if (ok && split_at_clear) {
        const size_t split_clock = clear_clock - 1u;
        ok = advance_capture(split_machine, split_clock, split, split_clock,
                             &first_result) &&
             advance_capture(split_machine, budget - split_clock,
                             &split[split_clock],
                             (size_t)(budget - split_clock), &second_result) &&
             first_result.observed_frame_boundaries == 0u &&
             second_result.observed_frame_boundaries == expected_boundaries &&
             first_result.consumed_color_clocks == split_clock &&
             second_result.consumed_color_clocks == budget - split_clock &&
             first_result.guest_color_clock_after == split_clock &&
             second_result.guest_color_clock_after == budget &&
             memcmp(whole, split, (size_t)budget * sizeof(*whole)) == 0 &&
             memcmp(&split[budget], &sentinel, sizeof(sentinel)) == 0;
    }
    twx_machine_destroy(whole_machine);
    twx_machine_destroy(split_machine);
    free(whole);
    free(split);
    return ok;
}

static bool test_sync_threshold_and_split_falling_edge(void)
{
    return run_sync_probe(0u, 100u, 0u, 51u, false) &&
           run_sync_probe(76u, 800u, 0u, 735u, false) &&
           run_sync_probe(96u, 1000u, 1u, 915u, true);
}

static void tap_result(unsigned int number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
    if (!passed) {
        (void)printf("# ORACLE_MISMATCH: %s\n", name);
    }
}

int main(void)
{
    const bool bounded = test_no_sync_exact_budget_matrix();
    const bool split = test_split_budget_matches_contiguous_output();
    const bool sync = test_sync_threshold_and_split_falling_edge();
    const unsigned int failures = (!bounded ? 1u : 0u) +
                                  (!split ? 1u : 0u) +
                                  (!sync ? 1u : 0u);

    (void)puts("1..3");
    tap_result(1u, "no_sync_exact_clock_budgets_and_audio_video_prefix",
               bounded);
    tap_result(2u, "split_no_sync_calls_match_contiguous_output", split);
    tap_result(3u, "short_irregular_and_split_vsync_observer", sync);
    return failures == 0u ? 0 : 1;
}
