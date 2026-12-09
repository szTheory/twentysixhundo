#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 4096u
#define TAP_TEST_COUNT 4u
#define SPLIT_CLOCKS 512u

static void build_loop(uint8_t image[ROM_SIZE])
{
    memset(image, 0xeau, ROM_SIZE);
    image[0] = 0x4cu;
    image[1] = 0x00u;
    image[2] = 0xf0u;
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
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

static bool advance_plain(twx_machine *machine,
                          const twx_input *input,
                          uint64_t clocks,
                          twx_advance_result *result)
{
    twx_output_buffers output = {NULL, 0u, 0u};
    return twx_machine_advance(machine, input, clocks, &output, result) ==
           TWX_OK;
}

static bool advance_video(twx_machine *machine,
                          uint64_t clocks,
                          twx_av_sample *samples,
                          size_t capacity,
                          twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, capacity, (uint32_t)TWX_CAPTURE_VIDEO
    };
    return twx_machine_advance(machine, &input, clocks, &output, result) ==
           TWX_OK;
}

static bool same_result(const twx_advance_result *left,
                        const twx_advance_result *right)
{
    return left->requested_color_clocks == right->requested_color_clocks &&
           left->consumed_color_clocks == right->consumed_color_clocks &&
           left->guest_color_clock_after == right->guest_color_clock_after &&
           left->stop_reason == right->stop_reason &&
           left->valid_channels == right->valid_channels &&
           left->samples_written == right->samples_written &&
           left->observed_frame_boundaries ==
               right->observed_frame_boundaries;
}

static bool run_budget_case(uint64_t clocks, bool capture_video,
                            uint64_t expected_clock, bool wrong_expected)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result;
    twx_profile_info profile;
    twx_output_buffers output;
    twx_av_sample *samples = NULL;
    bool ok;

    build_loop(image);
    if (!begin_machine(&machine, image)) {
        return false;
    }
    if (twx_profile_get(TWX_PROFILE_NTSC_DIAGNOSTIC, &profile) != TWX_OK ||
        profile.max_advance_color_clocks != 65536u) {
        twx_machine_destroy(machine);
        return false;
    }
    if (capture_video) {
        samples = (twx_av_sample *)malloc(
            ((size_t)clocks + 1u) * sizeof(*samples));
        if (samples == NULL) {
            twx_machine_destroy(machine);
            return false;
        }
        memset(samples, 0xa5, ((size_t)clocks + 1u) * sizeof(*samples));
        output.samples = samples;
        output.capacity_color_clocks = (size_t)clocks;
        output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
    } else {
        output.samples = NULL;
        output.capacity_color_clocks = 0u;
        output.requested_channels = 0u;
    }
    {
        const twx_input input = {0};
        const twx_status status = twx_machine_advance(
            machine, &input, clocks, &output, &result);
        const uint64_t expected = wrong_expected ? expected_clock - 1u
                                                 : expected_clock;
        ok = status == TWX_OK && result.requested_color_clocks == clocks &&
             result.consumed_color_clocks == clocks &&
             result.guest_color_clock_after == expected &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             result.valid_channels ==
                 (capture_video ? (uint32_t)TWX_CAPTURE_VIDEO : 0u) &&
             result.samples_written ==
                 (capture_video ? (size_t)clocks : 0u) &&
             result.observed_frame_boundaries == 0u;
    }
    if (capture_video && samples != NULL) {
        size_t i;
        for (i = 0u; ok && i < (size_t)clocks; ++i) {
            ok = samples[i].audio_channel_0 == 0u &&
                 samples[i].audio_channel_1 == 0u;
        }
        {
            const unsigned char *canary =
                (const unsigned char *)&samples[clocks];
            size_t byte;
            for (byte = 0u; ok && byte < sizeof(*samples); ++byte) {
                ok = canary[byte] == 0xa5u;
            }
        }
    }
    free(samples);
    twx_machine_destroy(machine);
    return ok;
}

static bool test_exact_budget_boundaries(bool wrong_expected)
{
    static const uint64_t budgets[] = {1u, 2u, 3u, 65536u};
    size_t i;

    for (i = 0u; i < sizeof(budgets) / sizeof(budgets[0]); ++i) {
        if (!run_budget_case(budgets[i], false, budgets[i], false) ||
            !run_budget_case(budgets[i], true, budgets[i],
                             wrong_expected && budgets[i] == 3u)) {
            return false;
        }
    }
    return true;
}

typedef enum refusal_case {
    REFUSE_NULL_MACHINE,
    REFUSE_NULL_INPUT,
    REFUSE_NULL_OUTPUT,
    REFUSE_NULL_RESULT,
    REFUSE_ZERO_BUDGET,
    REFUSE_OVER_LIMIT,
    REFUSE_UNKNOWN_CHANNEL,
    REFUSE_AUDIO_NULL_SAMPLES,
    REFUSE_AUDIO_SMALL_CAPACITY,
    REFUSE_VIDEO_AUDIO_SMALL_CAPACITY,
    REFUSE_NULL_SAMPLES,
    REFUSE_SMALL_CAPACITY,
    REFUSE_NO_CARTRIDGE
} refusal_case;

static twx_status invoke_refusal(refusal_case which,
                                 twx_machine *machine,
                                 twx_advance_result *result,
                                 twx_output_buffers *output)
{
    const twx_input input = {0};

    switch (which) {
    case REFUSE_NULL_MACHINE:
        return twx_machine_advance(NULL, &input, 4u, output, result);
    case REFUSE_NULL_INPUT:
        return twx_machine_advance(machine, NULL, 4u, output, result);
    case REFUSE_NULL_OUTPUT:
        return twx_machine_advance(machine, &input, 4u, NULL, result);
    case REFUSE_NULL_RESULT:
        return twx_machine_advance(machine, &input, 4u, output, NULL);
    case REFUSE_ZERO_BUDGET:
        return twx_machine_advance(machine, &input, 0u, output, result);
    case REFUSE_OVER_LIMIT:
        return twx_machine_advance(machine, &input, 65537u, output, result);
    case REFUSE_UNKNOWN_CHANNEL:
        return twx_machine_advance(machine, &input, 4u, output, result);
    case REFUSE_AUDIO_NULL_SAMPLES:
    case REFUSE_AUDIO_SMALL_CAPACITY:
    case REFUSE_VIDEO_AUDIO_SMALL_CAPACITY:
        return twx_machine_advance(machine, &input, 4u, output, result);
    case REFUSE_NULL_SAMPLES:
        return twx_machine_advance(machine, &input, 4u, output, result);
    case REFUSE_SMALL_CAPACITY:
        return twx_machine_advance(machine, &input, 4u, output, result);
    case REFUSE_NO_CARTRIDGE:
        return twx_machine_advance(machine, &input, 4u, output, result);
    }
    return TWX_INVALID_ARGUMENT;
}

static bool test_refusals_preserve_result_buffers_and_continuation(void)
{
    static const struct {
        refusal_case which;
        twx_status status;
    } cases[] = {
        {REFUSE_NULL_MACHINE, TWX_INVALID_ARGUMENT},
        {REFUSE_NULL_INPUT, TWX_INVALID_ARGUMENT},
        {REFUSE_NULL_OUTPUT, TWX_INVALID_ARGUMENT},
        {REFUSE_NULL_RESULT, TWX_INVALID_ARGUMENT},
        {REFUSE_ZERO_BUDGET, TWX_INVALID_ARGUMENT},
        {REFUSE_OVER_LIMIT, TWX_ADVANCE_LIMIT},
        {REFUSE_UNKNOWN_CHANNEL, TWX_INVALID_ARGUMENT},
        {REFUSE_AUDIO_NULL_SAMPLES, TWX_INVALID_ARGUMENT},
        {REFUSE_AUDIO_SMALL_CAPACITY, TWX_OUTPUT_TOO_SMALL},
        {REFUSE_VIDEO_AUDIO_SMALL_CAPACITY, TWX_OUTPUT_TOO_SMALL},
        {REFUSE_NULL_SAMPLES, TWX_INVALID_ARGUMENT},
        {REFUSE_SMALL_CAPACITY, TWX_OUTPUT_TOO_SMALL},
        {REFUSE_NO_CARTRIDGE, TWX_NO_CARTRIDGE}
    };
    uint8_t image[ROM_SIZE];
    size_t case_index;

    build_loop(image);
    for (case_index = 0u; case_index < sizeof(cases) / sizeof(cases[0]);
         ++case_index) {
        twx_machine *subject = NULL;
        twx_machine *control = NULL;
        twx_av_sample sentinels[8];
        twx_av_sample before_samples[8];
        twx_av_sample subject_samples[96];
        twx_av_sample control_samples[96];
        twx_advance_result result;
        twx_advance_result result_before;
        twx_advance_result subject_result;
        twx_advance_result control_result;
        twx_output_buffers output;
        twx_output_buffers output_before;
        const twx_input input = {0};
        uint8_t subject_ram[16];
        uint8_t control_ram[16];
        bool no_cartridge = cases[case_index].which == REFUSE_NO_CARTRIDGE;
        bool output_is_null = cases[case_index].which == REFUSE_NULL_OUTPUT;
        bool result_is_null = cases[case_index].which == REFUSE_NULL_RESULT;
        twx_status status;
        bool ok;

        if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &subject) !=
                TWX_OK ||
            twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &control) !=
                TWX_OK) {
            twx_machine_destroy(subject);
            twx_machine_destroy(control);
            return false;
        }
        if (!no_cartridge &&
            (twx_machine_load_cartridge(subject, TWX_CART_UNBANKED_4K, image,
                                        ROM_SIZE) != TWX_OK ||
             twx_machine_load_cartridge(control, TWX_CART_UNBANKED_4K, image,
                                        ROM_SIZE) != TWX_OK ||
             !advance_plain(subject, &input, 31u, &subject_result) ||
             !advance_plain(control, &input, 31u, &control_result))) {
            twx_machine_destroy(subject);
            twx_machine_destroy(control);
            return false;
        }
        memset(sentinels, 0xa5, sizeof(sentinels));
        memcpy(before_samples, sentinels, sizeof(sentinels));
        memset(&result, 0x5a, sizeof(result));
        memcpy(&result_before, &result, sizeof(result));
        output.samples = sentinels;
        output.capacity_color_clocks = 8u;
        output.requested_channels = 0u;
        switch (cases[case_index].which) {
        case REFUSE_UNKNOWN_CHANNEL:
            output.requested_channels = 1u << 9;
            break;
        case REFUSE_AUDIO_NULL_SAMPLES:
            output.requested_channels = (uint32_t)TWX_CAPTURE_AUDIO;
            output.samples = NULL;
            break;
        case REFUSE_AUDIO_SMALL_CAPACITY:
            output.requested_channels = (uint32_t)TWX_CAPTURE_AUDIO;
            output.capacity_color_clocks = 3u;
            break;
        case REFUSE_VIDEO_AUDIO_SMALL_CAPACITY:
            output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO |
                                        (uint32_t)TWX_CAPTURE_AUDIO;
            output.capacity_color_clocks = 3u;
            break;
        case REFUSE_NULL_SAMPLES:
            output.samples = NULL;
            output.capacity_color_clocks = 4u;
            output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
            break;
        case REFUSE_SMALL_CAPACITY:
            output.capacity_color_clocks = 3u;
            output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
            break;
        default:
            break;
        }
        memcpy(&output_before, &output, sizeof(output));
        status = invoke_refusal(cases[case_index].which, subject, &result,
                                &output);
        ok = status == cases[case_index].status &&
             memcmp(sentinels, before_samples, sizeof(sentinels)) == 0 &&
             (output_is_null || memcmp(&output, &output_before,
                                       sizeof(output)) == 0) &&
             (result_is_null ||
              memcmp(&result, &result_before, sizeof(result)) == 0);
        if (no_cartridge) {
            ok = ok &&
                 twx_machine_load_cartridge(subject, TWX_CART_UNBANKED_4K,
                                            image, ROM_SIZE) == TWX_OK &&
                 twx_machine_load_cartridge(control, TWX_CART_UNBANKED_4K,
                                            image, ROM_SIZE) == TWX_OK;
        }
        ok = ok && advance_video(subject, 96u, subject_samples, 96u,
                                 &subject_result) &&
             advance_video(control, 96u, control_samples, 96u,
                           &control_result) &&
             same_result(&subject_result, &control_result) &&
             memcmp(subject_samples, control_samples,
                    sizeof(subject_samples)) == 0 &&
             twx_machine_read_riot_ram(subject, 0u, subject_ram,
                                       sizeof(subject_ram)) == TWX_OK &&
             twx_machine_read_riot_ram(control, 0u, control_ram,
                                       sizeof(control_ram)) == TWX_OK &&
             memcmp(subject_ram, control_ram, sizeof(subject_ram)) == 0;
        twx_machine_destroy(subject);
        twx_machine_destroy(control);
        if (!ok) {
            (void)printf("# refusal case %u returned %d, expected %d\n",
                         (unsigned int)case_index, (int)status,
                         (int)cases[case_index].status);
            return false;
        }
    }
    return true;
}

static void build_timing_probe(uint8_t image[ROM_SIZE])
{
    static const uint8_t code[] = {
        0xa9u, 0x10u,       /* LDA #$10 */
        0x18u,               /* CLC */
        0x90u, 0x02u,         /* BCC across $F100 */
        0xa9u, 0xeeu,         /* skipped marker */
        0x85u, 0x80u,         /* STA RIOT RAM[0] */
        0xa9u, 0x3eu,         /* LDA #$3E */
        0x85u, 0x09u,         /* STA COLUBK */
        0x06u, 0x80u,         /* ASL RIOT RAM[0], read/modify/write */
        0x4cu, 0x09u, 0xf1u  /* JMP $F109 */
    };

    memset(image, 0xeau, ROM_SIZE);
    memcpy(&image[0x0fau], code, sizeof(code));
    image[0xffcu] = 0xfau;
    image[0xffdu] = 0xf0u;
}

static bool test_one_clock_splits_preserve_cpu_and_video(void)
{
    uint8_t image[ROM_SIZE];
    uint8_t whole_ram[32];
    uint8_t split_ram[32];
    twx_av_sample *whole = (twx_av_sample *)malloc(
        SPLIT_CLOCKS * sizeof(*whole));
    twx_av_sample *split = (twx_av_sample *)malloc(
        SPLIT_CLOCKS * sizeof(*split));
    twx_machine *whole_machine = NULL;
    twx_machine *split_machine = NULL;
    twx_advance_result whole_result;
    twx_advance_result split_result;
    bool ok;
    size_t clock;

    if (whole == NULL || split == NULL) {
        free(whole);
        free(split);
        return false;
    }
    build_timing_probe(image);
    ok = begin_machine(&whole_machine, image) &&
         begin_machine(&split_machine, image) &&
         advance_video(whole_machine, SPLIT_CLOCKS, whole, SPLIT_CLOCKS,
                       &whole_result);
    for (clock = 0u; ok && clock < SPLIT_CLOCKS; ++clock) {
        ok = advance_video(split_machine, 1u, &split[clock], 1u,
                           &split_result);
    }
    ok = ok && whole_result.consumed_color_clocks == SPLIT_CLOCKS &&
         split_result.guest_color_clock_after == SPLIT_CLOCKS &&
         memcmp(whole, split, SPLIT_CLOCKS * sizeof(*whole)) == 0 &&
         twx_machine_read_riot_ram(whole_machine, 0u, whole_ram,
                                   sizeof(whole_ram)) == TWX_OK &&
         twx_machine_read_riot_ram(split_machine, 0u, split_ram,
                                   sizeof(split_ram)) == TWX_OK &&
         memcmp(whole_ram, split_ram, sizeof(whole_ram)) == 0 &&
         whole_ram[0] == 0x20u;
    twx_machine_destroy(whole_machine);
    twx_machine_destroy(split_machine);
    free(whole);
    free(split);
    return ok;
}

static bool test_unsupported_prefix_and_clock_overflow(void)
{
    uint8_t image[ROM_SIZE];
    twx_machine *unsupported_machine = NULL;
    twx_machine *overflow_machine = NULL;
    twx_av_sample prefix[64];
    twx_av_sample overflow_samples[2];
    twx_av_sample overflow_before[2];
    twx_advance_result result;
    twx_advance_result before;
    twx_output_buffers output;
    twx_output_buffers output_before;
    const twx_input input = {0};
    uint64_t stopped_guest_clock = 0u;
    uint64_t stopped_cpu_cycles = 0u;
    uint16_t stopped_horizontal_clock = 0u;
    uint8_t stopped_divider_phase = 0u;
    bool ok;
    size_t byte;

    memset(image, 0xeau, ROM_SIZE);
    image[0] = 0x02u; /* Unsupported opcode in the cartridge reset path. */
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
    ok = begin_machine(&unsupported_machine, image);
    memset(prefix, 0xa5, sizeof(prefix));
    output.samples = prefix;
    output.capacity_color_clocks = 64u;
    output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
    if (ok) {
        ok = twx_machine_advance(unsupported_machine, &input, 64u, &output,
                                 &result) == TWX_OK &&
             result.requested_color_clocks == 64u &&
             result.consumed_color_clocks > 0u &&
             result.consumed_color_clocks < 64u &&
             result.guest_color_clock_after == result.consumed_color_clocks &&
             result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION &&
             result.valid_channels == (uint32_t)TWX_CAPTURE_VIDEO &&
             result.samples_written ==
                 (size_t)result.consumed_color_clocks;
    }
    if (ok) {
        const unsigned char *tail =
            (const unsigned char *)&prefix[result.samples_written];
        for (byte = 0u; ok && byte <
                               (64u - result.samples_written) * sizeof(*prefix);
             ++byte) {
            ok = tail[byte] == 0xa5u;
        }
    }
    if (ok) {
        stopped_guest_clock = unsupported_machine->guest_color_clock;
        stopped_cpu_cycles = unsupported_machine->cpu_cycle_count;
        stopped_horizontal_clock = unsupported_machine->horizontal_clock;
        stopped_divider_phase = unsupported_machine->cpu_divider_phase;
        memset(prefix, 0x5a, sizeof(prefix));
        ok = twx_machine_advance(unsupported_machine, &input, 64u, &output,
                                 &result) == TWX_OK &&
             result.requested_color_clocks == 64u &&
             result.consumed_color_clocks == 0u &&
             result.guest_color_clock_after == stopped_guest_clock &&
             result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION &&
             result.valid_channels == (uint32_t)TWX_CAPTURE_VIDEO &&
             result.samples_written == 0u &&
             result.observed_frame_boundaries == 0u &&
             unsupported_machine->guest_color_clock == stopped_guest_clock &&
             unsupported_machine->cpu_cycle_count == stopped_cpu_cycles &&
             unsupported_machine->horizontal_clock ==
                 stopped_horizontal_clock &&
             unsupported_machine->cpu_divider_phase == stopped_divider_phase;
        for (byte = 0u; ok && byte < sizeof(prefix); ++byte) {
            ok = ((const unsigned char *)prefix)[byte] == 0x5au;
        }
    }
    twx_machine_destroy(unsupported_machine);

    build_loop(image);
    ok = ok && begin_machine(&overflow_machine, image);
    if (ok) {
        overflow_machine->guest_color_clock = UINT64_MAX - 1u;
        memset(overflow_samples, 0xa5, sizeof(overflow_samples));
        memcpy(overflow_before, overflow_samples, sizeof(overflow_before));
        output.samples = overflow_samples;
        output.capacity_color_clocks = 2u;
        output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
        output_before = output;
        memset(&result, 0x5a, sizeof(result));
        memcpy(&before, &result, sizeof(before));
        ok = twx_machine_advance(overflow_machine, &input, 2u, &output,
                                 &result) == TWX_ADVANCE_LIMIT &&
             overflow_machine->guest_color_clock == UINT64_MAX - 1u &&
             memcmp(&result, &before, sizeof(result)) == 0 &&
             memcmp(overflow_samples, overflow_before,
                    sizeof(overflow_samples)) == 0 &&
             memcmp(&output, &output_before, sizeof(output)) == 0;
    }
    twx_machine_destroy(overflow_machine);
    return ok;
}

static void tap_result(unsigned int number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
}

int main(int argc, char **argv)
{
    const bool wrong = argc == 2 && strcmp(argv[1], "--wrong-result") == 0;
    const bool budgets = test_exact_budget_boundaries(wrong);
    const bool refusal =
        test_refusals_preserve_result_buffers_and_continuation();
    const bool splits = test_one_clock_splits_preserve_cpu_and_video();
    const bool prefixes = test_unsupported_prefix_and_clock_overflow();
    const unsigned int failed = (!budgets ? 1u : 0u) + (!refusal ? 1u : 0u) +
                                (!splits ? 1u : 0u) + (!prefixes ? 1u : 0u);

    if (wrong && !budgets) {
        (void)puts("# ORACLE_MISMATCH: wrong budget expectation was rejected");
    }
    (void)printf("1..%u\n", TAP_TEST_COUNT);
    tap_result(1u, "budgets_1_2_3_and_65536_are_exact", budgets);
    tap_result(2u, "invalid_requests_preserve_buffers_results_and_machine",
               refusal);
    tap_result(3u, "single_color_clock_calls_preserve_rmw_branch_and_tia_state",
               splits);
    tap_result(4u, "unsupported_prefix_and_overflow_refusal_are_exact", prefixes);
    return failed == 0u ? 0 : 1;
}
