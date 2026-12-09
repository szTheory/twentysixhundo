#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif

#include "diagnostic_expectations.h"
#include "twentysixhundo/twentysixhundo.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach_time.h>
#include <sys/resource.h>
#elif defined(__linux__)
#include <sys/resource.h>
#include <time.h>
#else
#error "diagnostic_perf needs a monotonic timer and process peak-memory API"
#endif

#define FIXTURE_COUNT 6u
#define WARMUP_ITERATIONS 3u
#define MEASURED_ITERATIONS 20u
#define MAX_BUDGET TWX_DIAG_AUDIO_CAPTURE_CLOCKS
#define CAPTURE_MASK ((uint32_t)TWX_CAPTURE_VIDEO | (uint32_t)TWX_CAPTURE_AUDIO)

typedef struct fixture_case {
    const char *name;
    const char *filename;
    uint64_t budget;
} fixture_case;

static const fixture_case cases[FIXTURE_COUNT] = {
    {"boot", "boot.bin", TWX_DIAG_CAPTURE_CLOCKS},
    {"boot-variant", "boot-variant.bin", TWX_DIAG_CAPTURE_CLOCKS},
    {"input", "input.bin", TWX_DIAG_INPUT_CAPTURE_CLOCKS},
    {"input-variant", "input-variant.bin", TWX_DIAG_INPUT_CAPTURE_CLOCKS},
    {"audio", "audio.bin", TWX_DIAG_AUDIO_CAPTURE_CLOCKS},
    {"audio-variant", "audio-variant.bin", TWX_DIAG_AUDIO_CAPTURE_CLOCKS}
};

typedef struct loaded_fixture {
    const fixture_case *definition;
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
} loaded_fixture;

typedef struct measurement {
    uint64_t elapsed_ns;
    uint64_t median_ns;
    uint64_t p95_ns;
    uint64_t min_ns;
    uint64_t max_ns;
    uint64_t guest_clocks;
} measurement;

static uint64_t semantic_snapshot;
static bool semantic_snapshot_started;

static int fail_harness(const char *reason)
{
    (void)fprintf(stderr, "HARNESS_FAILURE: %s\n", reason);
    return 2;
}

static int oracle_mismatch(const char *reason,
                           unsigned int actual,
                           unsigned int expected)
{
    (void)fprintf(stderr,
                  "ORACLE_MISMATCH: %s actual=0x%02X expected=0x%02X\n",
                  reason, actual, expected);
    return 3;
}

static int read_fixture(const char *directory,
                        const fixture_case *definition,
                        uint8_t *image)
{
    char path[4096];
    FILE *file;
    size_t count;
    int path_length;
    int trailing;
    int read_error;
    int close_status;

    path_length = snprintf(path, sizeof(path), "%s/%s", directory,
                           definition->filename);
    if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
        return fail_harness("fixture path is too long");
    }
    file = fopen(path, "rb");
    if (file == NULL) {
        (void)fprintf(stderr, "HARNESS_FAILURE: cannot open fixture %s\n",
                      definition->name);
        return 2;
    }
    count = fread(image, 1u, TWX_DIAG_FIXTURE_SIZE, file);
    trailing = fgetc(file);
    read_error = ferror(file);
    close_status = fclose(file);
    if (read_error || close_status != 0 ||
        count != TWX_DIAG_FIXTURE_SIZE || trailing != EOF) {
        (void)fprintf(stderr,
                      "HARNESS_FAILURE: fixture %s must be exactly %u bytes\n",
                      definition->name, (unsigned int)TWX_DIAG_FIXTURE_SIZE);
        return 2;
    }
    return 0;
}

static int load_all_fixtures(const char *directory,
                             loaded_fixture fixtures[FIXTURE_COUNT])
{
    size_t index;

    for (index = 0u; index < FIXTURE_COUNT; index++) {
        fixtures[index].definition = &cases[index];
        if (read_fixture(directory, &cases[index], fixtures[index].image) != 0) {
            return 2;
        }
    }
    return 0;
}

static twx_machine *create_loaded_machine(const uint8_t *image)
{
    twx_machine *machine = NULL;

    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL ||
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   TWX_DIAG_FIXTURE_SIZE) != TWX_OK) {
        twx_machine_destroy(machine);
        return NULL;
    }
    return machine;
}

static int advance_exact(twx_machine *machine,
                         const twx_input *input,
                         uint64_t budget,
                         twx_av_sample *samples,
                         uint32_t channels,
                         uint64_t expected_clock,
                         twx_advance_result *result)
{
    twx_output_buffers output = {samples,
                                 channels == 0u ? 0u : (size_t)budget,
                                 channels};
    twx_status status = twx_machine_advance(machine, input, budget, &output,
                                            result);

    if (status != TWX_OK || result->requested_color_clocks != budget ||
        result->consumed_color_clocks != budget ||
        result->guest_color_clock_after != expected_clock ||
        result->stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result->valid_channels != channels ||
        result->samples_written != (channels == 0u ? 0u : (size_t)budget)) {
        return fail_harness("advance did not consume its exact bounded interval");
    }
    return 0;
}

static void snapshot_bytes(const void *data, size_t count)
{
    const unsigned char *bytes = (const unsigned char *)data;
    size_t index;

    if (!semantic_snapshot_started) {
        semantic_snapshot = UINT64_C(1469598103934665603);
        semantic_snapshot_started = true;
    }
    for (index = 0u; index < count; index++) {
        semantic_snapshot ^= bytes[index];
        semantic_snapshot *= UINT64_C(1099511628211);
    }
}

static int check_ram_byte(twx_machine *machine,
                          size_t offset,
                          uint8_t expected,
                          const char *label)
{
    uint8_t actual = 0u;

    if (twx_machine_read_riot_ram(machine, offset, &actual, 1u) != TWX_OK) {
        return fail_harness("public RIOT RAM read failed");
    }
    if (actual != expected) {
        return oracle_mismatch(label, actual, expected);
    }
    snapshot_bytes(&actual, sizeof(actual));
    return 0;
}

static uint8_t expected_audio_level(size_t sample_index,
                                    size_t oscillator_start,
                                    size_t first_visible)
{
    if (sample_index < first_visible) {
        return 0u;
    }
    return ((sample_index - oscillator_start) /
            TWX_DIAG_AUDIO_TRANSITION_SPACING) % 2u == 0u
               ? 15u
               : 0u;
}

static int check_boot(const loaded_fixture *fixture, int wrong_expectation)
{
    twx_av_sample samples[TWX_DIAG_CAPTURE_CLOCKS];
    twx_input input = {0};
    twx_advance_result result;
    const bool variant = strcmp(fixture->definition->name, "boot-variant") == 0;
    const size_t marker_offset = variant ? TWX_DIAG_VARIANT_RAM_OFFSET
                                         : TWX_DIAG_BOOT_RAM_OFFSET;
    const uint8_t marker = variant ? TWX_DIAG_VARIANT_MARKER
                                   : TWX_DIAG_BOOT_MARKER;
    const uint8_t color = variant ? TWX_DIAG_VARIANT_RAW_COLOR
                                  : TWX_DIAG_BOOT_RAW_COLOR;
    twx_machine *machine = create_loaded_machine(fixture->image);
    size_t index;
    int status;

    if (machine == NULL) {
        return fail_harness("could not create and load boot fixture");
    }
    if (advance_exact(machine, &input, TWX_DIAG_CAPTURE_CLOCKS, samples,
                      CAPTURE_MASK, TWX_DIAG_CAPTURE_CLOCKS, &result) != 0) {
        twx_machine_destroy(machine);
        return 2;
    }
    if (wrong_expectation && !variant) {
        status = check_ram_byte(machine, marker_offset,
                                (uint8_t)(marker ^ 1u),
                                "deliberately wrong boot marker");
        twx_machine_destroy(machine);
        return status == 3 ? 3 : fail_harness(
            "wrong-expectation control did not reject its oracle");
    }
    status = check_ram_byte(machine, marker_offset, marker,
                            "boot guest marker");
    if (status != 0) {
        twx_machine_destroy(machine);
        return status;
    }
    if (samples[TWX_DIAG_RAW_COLOR_SAMPLE].color_code != color) {
        const unsigned int actual = samples[TWX_DIAG_RAW_COLOR_SAMPLE].color_code;
        twx_machine_destroy(machine);
        return oracle_mismatch("boot raw background color", actual, color);
    }
    for (index = 0u; index < TWX_DIAG_CAPTURE_CLOCKS; index++) {
        const uint8_t flags = index < TWX_DIAG_TIMER_HBLANK_CLOCKS
                                  ? (uint8_t)TWX_VIDEO_HBLANK
                                  : 0u;
        if (samples[index].video_flags != flags) {
            twx_machine_destroy(machine);
            return oracle_mismatch("boot horizontal blank flags",
                                   samples[index].video_flags, flags);
        }
    }
    snapshot_bytes(samples, sizeof(samples));
    twx_machine_destroy(machine);
    return 0;
}

static int check_input(const loaded_fixture *fixture)
{
    twx_av_sample samples[TWX_DIAG_INPUT_CAPTURE_CLOCKS];
    const bool variant = strcmp(fixture->definition->name, "input-variant") == 0;
    twx_input input = {0};
    twx_advance_result result;
    twx_machine *machine;
    uint8_t observed[6] = {0u};
    uint8_t expected_direction = TWX_DIAG_INPUT_RELEASED_MASK;
    uint8_t expected_direction_marker = TWX_DIAG_INPUT_RELEASED_MARKER;
    uint8_t expected_fire = TWX_DIAG_INPUT_FIRE_RELEASED_BIT;
    uint8_t expected_fire_marker = TWX_DIAG_INPUT_FIRE_RELEASED_MARKER;
    uint8_t expected_color = TWX_DIAG_INPUT_FIRE_RELEASED_RAW_COLOR;
    size_t index;

    if (variant) {
        input.joystick_fire = true;
        expected_fire = TWX_DIAG_INPUT_FIRE_PRESSED_BIT;
        expected_fire_marker = TWX_DIAG_INPUT_FIRE_PRESSED_MARKER;
        expected_color = TWX_DIAG_INPUT_FIRE_PRESSED_RAW_COLOR;
    } else {
        input.joystick_up = true;
        input.joystick_left = true;
        expected_direction = TWX_DIAG_INPUT_UP_LEFT_MASK;
        expected_direction_marker = TWX_DIAG_INPUT_UP_LEFT_MARKER;
        expected_color = TWX_DIAG_INPUT_UP_LEFT_RAW_COLOR;
    }
    machine = create_loaded_machine(fixture->image);
    if (machine == NULL) {
        return fail_harness("could not create and load input fixture");
    }
    if (advance_exact(machine, &input, TWX_DIAG_INPUT_CAPTURE_CLOCKS, samples,
                      CAPTURE_MASK, TWX_DIAG_INPUT_CAPTURE_CLOCKS,
                      &result) != 0 ||
        twx_machine_read_riot_ram(machine, TWX_DIAG_INPUT_RAM_OFFSET,
                                  observed, sizeof(observed)) != TWX_OK) {
        twx_machine_destroy(machine);
        return fail_harness("input fixture advance or RAM observation failed");
    }
    if ((observed[0] & 0xf0u) != expected_direction ||
        observed[1] != expected_direction_marker ||
        (observed[2] & 0x80u) != expected_fire ||
        observed[3] != expected_fire_marker ||
        (observed[4] & 0x0fu) != TWX_DIAG_INPUT_P1_DIRECTIONS_RELEASED ||
        (observed[5] & 0x80u) != TWX_DIAG_INPUT_P1_FIRE_RELEASED_BIT) {
        const unsigned int actual = observed[variant ? 3u : 1u];
        const unsigned int expected = variant ? expected_fire_marker
                                               : expected_direction_marker;
        twx_machine_destroy(machine);
        return oracle_mismatch("input guest RAM schedule", actual, expected);
    }
    for (index = 0u; index < TWX_DIAG_INPUT_CAPTURE_CLOCKS; index++) {
        if (samples[index].color_code == expected_color) {
            break;
        }
    }
    if (index == TWX_DIAG_INPUT_CAPTURE_CLOCKS) {
        twx_machine_destroy(machine);
        return oracle_mismatch("input guest raw color observation", 0u,
                               expected_color);
    }
    snapshot_bytes(observed, sizeof(observed));
    snapshot_bytes(samples, sizeof(samples));
    twx_machine_destroy(machine);
    return 0;
}

static int check_audio(const loaded_fixture *fixture)
{
    twx_av_sample samples[TWX_DIAG_AUDIO_CAPTURE_CLOCKS];
    twx_input input = {0};
    twx_advance_result result;
    const bool variant = strcmp(fixture->definition->name, "audio-variant") == 0;
    const size_t marker_offset = variant ? TWX_DIAG_AUDIO_VARIANT_MARKER_OFFSET
                                         : TWX_DIAG_AUDIO_MARKER_OFFSET;
    const uint8_t marker = variant ? TWX_DIAG_AUDIO_VARIANT_MARKER
                                   : TWX_DIAG_AUDIO_MARKER;
    const uint8_t color = variant ? TWX_DIAG_AUDIO_VARIANT_RAW_COLOR
                                  : TWX_DIAG_AUDIO_RAW_COLOR;
    const size_t first_channel_0 = variant
                                       ? TWX_DIAG_AUDIO_VARIANT_CHANNEL_0_FIRST_HIGH
                                       : TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH;
    const size_t first_channel_1 = variant
                                       ? TWX_DIAG_AUDIO_VARIANT_CHANNEL_1_FIRST_HIGH
                                       : TWX_DIAG_AUDIO_BASE_CHANNEL_1_FIRST_HIGH;
    const size_t oscillator_start_0 = TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH;
    const size_t oscillator_start_1 = first_channel_1;
    const size_t input_offset = variant ? TWX_DIAG_AUDIO_VARIANT_INPUT_OFFSET
                                        : TWX_DIAG_AUDIO_INPUT_OFFSET;
    const size_t fire_offset = variant ? TWX_DIAG_AUDIO_VARIANT_FIRE_OFFSET
                                       : TWX_DIAG_AUDIO_FIRE_OFFSET;
    const uint8_t expected_input = variant
                                       ? TWX_DIAG_AUDIO_VARIANT_INPUT_VALUE
                                       : TWX_DIAG_AUDIO_INPUT_VALUE;
    const uint8_t expected_color = color;
    twx_machine *machine;
    uint8_t input_value = 0u;
    uint8_t fire_value = 0u;
    size_t index;
    int status;

    input.joystick_up = true;
    input.joystick_left = true;
    input.joystick_fire = true;
    machine = create_loaded_machine(fixture->image);
    if (machine == NULL) {
        return fail_harness("could not create and load audio fixture");
    }
    if (advance_exact(machine, &input, TWX_DIAG_AUDIO_CAPTURE_CLOCKS, samples,
                      CAPTURE_MASK, TWX_DIAG_AUDIO_CAPTURE_CLOCKS,
                      &result) != 0) {
        twx_machine_destroy(machine);
        return 2;
    }
    status = check_ram_byte(machine, marker_offset, marker,
                            "audio guest marker");
    if (status != 0) {
        twx_machine_destroy(machine);
        return status;
    }
    if (twx_machine_read_riot_ram(machine, input_offset, &input_value, 1u) !=
            TWX_OK ||
        twx_machine_read_riot_ram(machine, fire_offset, &fire_value, 1u) !=
            TWX_OK) {
        twx_machine_destroy(machine);
        return fail_harness("audio guest RAM observation failed");
    }
    if (input_value != expected_input ||
        (fire_value & 0x80u) != TWX_DIAG_AUDIO_FIRE_PRESSED_VALUE) {
        twx_machine_destroy(machine);
        return oracle_mismatch("audio guest input observation", input_value,
                               expected_input);
    }
    snapshot_bytes(&input_value, sizeof(input_value));
    snapshot_bytes(&fire_value, sizeof(fire_value));
    for (index = 0u; index < TWX_DIAG_AUDIO_CAPTURE_CLOCKS; index++) {
        const uint8_t channel_0 = expected_audio_level(
            index, oscillator_start_0, first_channel_0);
        const uint8_t channel_1 = expected_audio_level(
            index, oscillator_start_1, first_channel_1);
        const uint8_t flags = index % TWX_DIAG_TIMER_COLOR_CLOCKS_PER_LINE <
                                      TWX_DIAG_TIMER_HBLANK_CLOCKS
                                  ? (uint8_t)TWX_VIDEO_HBLANK
                                  : 0u;
        const uint8_t sample_color = index < 51u ? 0u : color;

        if (samples[index].audio_channel_0 != channel_0 ||
            samples[index].audio_channel_1 != channel_1 ||
            samples[index].video_flags != flags ||
            samples[index].color_code != sample_color) {
            twx_machine_destroy(machine);
            return oracle_mismatch("audio/raster sample schedule",
                                   samples[index].audio_channel_0, channel_0);
        }
    }
    snapshot_bytes(samples, sizeof(samples));
    twx_machine_destroy(machine);
    return 0;
}

static int validate_semantics(const loaded_fixture fixtures[FIXTURE_COUNT],
                              int wrong_expectation)
{
    size_t index;
    int status;

    semantic_snapshot = 0u;
    semantic_snapshot_started = false;
    for (index = 0u; index < FIXTURE_COUNT; index++) {
        const char *name = fixtures[index].definition->name;

        if (strncmp(name, "boot", 4u) == 0) {
            status = check_boot(&fixtures[index], wrong_expectation);
        } else if (strncmp(name, "input", 5u) == 0) {
            status = check_input(&fixtures[index]);
        } else {
            status = check_audio(&fixtures[index]);
        }
        if (status != 0) {
            return status;
        }
    }
    if (!wrong_expectation) {
        twx_av_sample first_samples[1500u];
        twx_av_sample second_samples[1500u];
        twx_input first_input = {0};
        twx_input second_input = {0};
        twx_machine *first = create_loaded_machine(fixtures[4].image);
        twx_machine *second = create_loaded_machine(fixtures[5].image);
        uint64_t first_clock = 0u;
        uint64_t second_clock = 0u;
        size_t chunk;

        if (first == NULL || second == NULL) {
            twx_machine_destroy(first);
            twx_machine_destroy(second);
            return fail_harness("could not create interleaved audio instances");
        }
        first_input.joystick_up = true;
        first_input.joystick_left = true;
        first_input.joystick_fire = true;
        second_input = first_input;
        for (chunk = 0u; chunk < TWX_DIAG_AUDIO_CAPTURE_CLOCKS / 1500u;
             chunk++) {
            const size_t absolute_start = chunk * 1500u;
            twx_advance_result first_result;
            twx_advance_result second_result;

            first_clock += 1500u;
            second_clock += 1500u;
            if (advance_exact(first, &first_input, 1500u, first_samples,
                              CAPTURE_MASK, first_clock, &first_result) != 0 ||
                advance_exact(second, &second_input, 1500u, second_samples,
                              CAPTURE_MASK, second_clock, &second_result) != 0) {
                twx_machine_destroy(first);
                twx_machine_destroy(second);
                return 2;
            }
            for (size_t sample = 0u; sample < 1500u; sample++) {
                const size_t absolute_sample = absolute_start + sample;
                const uint8_t first_0 = expected_audio_level(
                    absolute_sample, TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH,
                    TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH);
                const uint8_t first_1 = expected_audio_level(
                    absolute_sample, TWX_DIAG_AUDIO_BASE_CHANNEL_1_FIRST_HIGH,
                    TWX_DIAG_AUDIO_BASE_CHANNEL_1_FIRST_HIGH);
                const uint8_t second_0 = expected_audio_level(
                    absolute_sample, TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH,
                    TWX_DIAG_AUDIO_VARIANT_CHANNEL_0_FIRST_HIGH);
                const uint8_t second_1 = expected_audio_level(
                    absolute_sample, TWX_DIAG_AUDIO_VARIANT_CHANNEL_1_FIRST_HIGH,
                    TWX_DIAG_AUDIO_VARIANT_CHANNEL_1_FIRST_HIGH);
                const uint8_t flags = absolute_sample %
                                              TWX_DIAG_TIMER_COLOR_CLOCKS_PER_LINE <
                                          TWX_DIAG_TIMER_HBLANK_CLOCKS
                                          ? (uint8_t)TWX_VIDEO_HBLANK
                                          : 0u;
                const uint8_t first_color = absolute_sample < 51u
                                                ? 0u
                                                : TWX_DIAG_AUDIO_RAW_COLOR;
                const uint8_t second_color = absolute_sample < 51u
                                                 ? 0u
                                                 : TWX_DIAG_AUDIO_VARIANT_RAW_COLOR;

                if (first_samples[sample].audio_channel_0 != first_0 ||
                    first_samples[sample].audio_channel_1 != first_1 ||
                    first_samples[sample].video_flags != flags ||
                    first_samples[sample].color_code != first_color ||
                    second_samples[sample].audio_channel_0 != second_0 ||
                    second_samples[sample].audio_channel_1 != second_1 ||
                    second_samples[sample].video_flags != flags ||
                    second_samples[sample].color_code != second_color) {
                    twx_machine_destroy(first);
                    twx_machine_destroy(second);
                    return oracle_mismatch(
                        "interleaved independent audio/raster schedule",
                        first_samples[sample].audio_channel_0, first_0);
                }
            }
            snapshot_bytes(first_samples, sizeof(first_samples));
            snapshot_bytes(second_samples, sizeof(second_samples));
        }
        if (check_ram_byte(first, TWX_DIAG_AUDIO_MARKER_OFFSET,
                           TWX_DIAG_AUDIO_MARKER,
                           "interleaved base audio marker") != 0 ||
            check_ram_byte(second, TWX_DIAG_AUDIO_VARIANT_MARKER_OFFSET,
                           TWX_DIAG_AUDIO_VARIANT_MARKER,
                           "interleaved variant audio marker") != 0) {
            twx_machine_destroy(first);
            twx_machine_destroy(second);
            return 3;
        }
        twx_machine_destroy(first);
        twx_machine_destroy(second);
    }
    return 0;
}

static int monotonic_now_ns(uint64_t *out)
{
#if defined(_WIN32)
    LARGE_INTEGER counter;
    LARGE_INTEGER frequency;
    uint64_t ticks;

    if (!QueryPerformanceCounter(&counter) || !QueryPerformanceFrequency(&frequency) ||
        frequency.QuadPart <= 0) {
        return 0;
    }
    ticks = (uint64_t)counter.QuadPart;
    *out = (ticks / (uint64_t)frequency.QuadPart) * UINT64_C(1000000000) +
           ((ticks % (uint64_t)frequency.QuadPart) * UINT64_C(1000000000)) /
               (uint64_t)frequency.QuadPart;
    return 1;
#elif defined(__APPLE__)
    mach_timebase_info_data_t timebase;
    uint64_t ticks;

    if (mach_timebase_info(&timebase) != KERN_SUCCESS ||
        timebase.denom == 0u) {
        return 0;
    }
    ticks = mach_absolute_time();
    *out = (ticks / (uint64_t)timebase.denom) *
               (uint64_t)timebase.numer +
           ((ticks % (uint64_t)timebase.denom) *
            (uint64_t)timebase.numer) /
               (uint64_t)timebase.denom;
    return 1;
#else
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0 || now.tv_sec < 0 ||
        now.tv_nsec < 0) {
        return 0;
    }
    *out = (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
    return 1;
#endif
}

static int peak_memory_bytes(uint64_t *out)
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters;

    memset(&counters, 0, sizeof(counters));
    counters.cb = (DWORD)sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters,
                              (DWORD)sizeof(counters))) {
        return 0;
    }
    *out = (uint64_t)counters.PeakWorkingSetSize;
    return 1;
#else
    struct rusage usage;

    if (getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss < 0) {
        return 0;
    }
#if defined(__APPLE__)
    *out = (uint64_t)usage.ru_maxrss;
#else
    *out = (uint64_t)usage.ru_maxrss * UINT64_C(1024);
#endif
    return 1;
#endif
}

static int compare_u64(const void *left, const void *right)
{
    const uint64_t a = *(const uint64_t *)left;
    const uint64_t b = *(const uint64_t *)right;
    return (a > b) - (a < b);
}

static int run_measurement(const loaded_fixture *fixture,
                           uint32_t channels,
                           measurement *out)
{
    twx_av_sample samples[MAX_BUDGET];
    uint64_t durations[MEASURED_ITERATIONS];
    twx_input input = {0};
    twx_advance_result result;
    twx_machine *machine;
    uint64_t start;
    uint64_t end;
    size_t iteration;

    if (strncmp(fixture->definition->name, "input", 5u) == 0) {
        input.joystick_up = true;
        input.joystick_left = true;
        input.joystick_fire = strcmp(fixture->definition->name,
                                     "input-variant") == 0;
    } else if (strncmp(fixture->definition->name, "audio", 5u) == 0) {
        input.joystick_up = true;
        input.joystick_left = true;
        input.joystick_fire = true;
    }
    machine = create_loaded_machine(fixture->image);
    if (machine == NULL) {
        return fail_harness("could not create measurement machine");
    }
    for (iteration = 0u; iteration < WARMUP_ITERATIONS; iteration++) {
        twx_output_buffers output = {
            channels == 0u ? NULL : samples,
            channels == 0u ? 0u : MAX_BUDGET,
            channels
        };
        if (twx_machine_advance(machine, &input, fixture->definition->budget,
                                &output,
                                &result) != TWX_OK) {
            twx_machine_destroy(machine);
            return fail_harness("warm-up advance failed");
        }
        if (result.consumed_color_clocks != fixture->definition->budget ||
            result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            result.valid_channels != channels ||
            result.samples_written !=
                (channels == 0u ? 0u : (size_t)fixture->definition->budget)) {
            twx_machine_destroy(machine);
            return fail_harness("warm-up advance violated its bounded contract");
        }
    }
    if (!monotonic_now_ns(&start)) {
        twx_machine_destroy(machine);
        return fail_harness("monotonic host timer is unavailable");
    }
    for (iteration = 0u; iteration < MEASURED_ITERATIONS; iteration++) {
        twx_output_buffers output = {
            channels == 0u ? NULL : samples,
            channels == 0u ? 0u : MAX_BUDGET,
            channels
        };
        uint64_t after;

        if (!monotonic_now_ns(&durations[iteration])) {
            twx_machine_destroy(machine);
            return fail_harness("monotonic host timer is unavailable");
        }
        if (twx_machine_advance(machine, &input,
                                fixture->definition->budget,
                                &output, &result) != TWX_OK ||
            result.consumed_color_clocks != fixture->definition->budget ||
            result.guest_color_clock_after !=
                fixture->definition->budget *
                    (WARMUP_ITERATIONS + iteration + 1u) ||
            result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            result.valid_channels != channels ||
            result.samples_written !=
                (channels == 0u ? 0u : (size_t)fixture->definition->budget)) {
            twx_machine_destroy(machine);
            return fail_harness("measured advance failed its bounded contract");
        }
        if (!monotonic_now_ns(&after) || after < durations[iteration]) {
            twx_machine_destroy(machine);
            return fail_harness("monotonic host timer moved backwards");
        }
        durations[iteration] = after - durations[iteration];
    }
    if (!monotonic_now_ns(&end) || end < start) {
        twx_machine_destroy(machine);
        return fail_harness("monotonic host timer moved backwards");
    }
    twx_machine_destroy(machine);
    qsort(durations, MEASURED_ITERATIONS, sizeof(durations[0]), compare_u64);
    out->elapsed_ns = end - start;
    out->median_ns = durations[MEASURED_ITERATIONS / 2u];
    out->p95_ns = durations[(95u * MEASURED_ITERATIONS + 99u) / 100u - 1u];
    out->min_ns = durations[0];
    out->max_ns = durations[MEASURED_ITERATIONS - 1u];
    out->guest_clocks = fixture->definition->budget * MEASURED_ITERATIONS;
    return 0;
}

static const char *host_label(void)
{
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "linux";
#else
    return "unsupported";
#endif
}

static const char *host_architecture(void)
{
#if defined(_M_ARM64) || defined(__aarch64__) || defined(__arm64__)
    return "arm64";
#elif defined(_M_X64) || defined(__x86_64__)
    return "x86_64";
#elif defined(_M_IX86) || defined(__i386__)
    return "x86";
#else
    return "unknown-architecture";
#endif
}

static int run_all(const char *directory)
{
    loaded_fixture fixtures[FIXTURE_COUNT];
    uint64_t peak_rss;
    uint64_t before_rss;
    uint64_t after_rss;
    size_t index;
    int status;

    if (load_all_fixtures(directory, fixtures) != 0) {
        return 2;
    }
    status = validate_semantics(fixtures, 0);
    if (status != 0) {
        return status;
    }
    const uint64_t before_snapshot = semantic_snapshot;
    if (!peak_memory_bytes(&before_rss)) {
        return fail_harness("host peak-memory API is unavailable");
    }
    (void)before_rss;

    for (index = 0u; index < FIXTURE_COUNT; index++) {
        const uint32_t modes[] = {CAPTURE_MASK, 0u};
        size_t mode_index;

        for (mode_index = 0u; mode_index < 2u; mode_index++) {
            measurement measured;
            const uint32_t channels = modes[mode_index];
            const uint64_t output_bytes = channels == 0u
                                              ? 0u
                                              : MAX_BUDGET * sizeof(twx_av_sample);
            double clocks_per_second;

            if (run_measurement(&fixtures[index], channels, &measured) != 0) {
                return 2;
            }
            clocks_per_second = measured.elapsed_ns == 0u
                                    ? 0.0
                                    : (double)measured.guest_clocks * 1.0e9 /
                                          (double)measured.elapsed_ns;
            (void)printf("MEASUREMENT workload=%s profile=NTSC_DIAGNOSTIC "
                         "capture=%s warmup=%u iterations=%u budget_clocks=%" PRIu64 " "
                         "guest_clocks_per_second=%.2f aggregate_api_elapsed_ns=%" PRIu64 " "
                         "latency_ns_min=%" PRIu64 " latency_ns_median=%" PRIu64 " "
                         "latency_ns_p95_nearest_rank=%" PRIu64 " latency_ns_max=%" PRIu64 " "
                         "caller_output_bytes=%" PRIu64 "\n",
                         fixtures[index].definition->name,
                         channels == 0u ? "none" : "video+audio",
                         (unsigned int)WARMUP_ITERATIONS,
                         (unsigned int)MEASURED_ITERATIONS,
                         fixtures[index].definition->budget,
                         clocks_per_second, measured.elapsed_ns,
                         measured.min_ns, measured.median_ns, measured.p95_ns,
                         measured.max_ns, output_bytes);
        }
    }
    status = validate_semantics(fixtures, 0);
    if (status != 0) {
        return status;
    }
    if (semantic_snapshot != before_snapshot) {
        return fail_harness("independent guest semantics changed during measurement");
    }
    if (!peak_memory_bytes(&after_rss)) {
        return fail_harness("host peak-memory API is unavailable");
    }
    peak_rss = after_rss > before_rss ? after_rss : before_rss;
    (void)printf("PERF_REPORT status=PASS semantic_before=PASS semantic_after=PASS "
                 "semantic_same=%s fixtures=%u interleaved_instances=2 "
                 "interleaved_steps=10 chunk_clocks=1500 timer=%s "
                 "peak_process_rss_bytes=%" PRIu64 " peak_memory_method=%s\n",
                 semantic_snapshot == before_snapshot ? "yes" : "no",
                 (unsigned int)FIXTURE_COUNT,
#if defined(__APPLE__)
                 "mach_absolute_time-converted-to-nanoseconds",
#elif defined(_WIN32)
                 "QueryPerformanceCounter-converted-to-nanoseconds",
#else
                 "clock_gettime-CLOCK_MONOTONIC-nanoseconds",
#endif
                 peak_rss,
#if defined(_WIN32)
                 "GetProcessMemoryInfo-PeakWorkingSetSize"
#elif defined(__APPLE__)
                 "getrusage-RUSAGE_SELF-bytes"
#else
                 "getrusage-RUSAGE_SELF-KiB-converted-to-bytes"
#endif
    );
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--wrong-expectation") == 0) {
        loaded_fixture fixture;
        fixture.definition = &cases[0];
        if (read_fixture(argv[2], fixture.definition, fixture.image) != 0) {
            return 2;
        }
        return check_boot(&fixture, 1);
    }
    if (argc != 3 || strcmp(argv[1], "--run") != 0) {
        (void)fputs("HARNESS_FAILURE: usage: diagnostic_perf --run <fixture-dir>\n",
                    stderr);
        return 2;
    }
    (void)printf("PERF_RUN host=%s-%s compiler=%s profile=NTSC_DIAGNOSTIC "
                 "warmup=%u iterations=%u max_budget_clocks=%u\n",
                 host_label(),
                 host_architecture(),
#if defined(_MSC_VER)
                 "MSVC"
#elif defined(__clang__)
                 "Clang " __clang_version__
#elif defined(__GNUC__)
                 "GCC " __VERSION__
#else
                 "unknown-C17-compiler"
#endif
                 ,
                 (unsigned int)WARMUP_ITERATIONS,
                 (unsigned int)MEASURED_ITERATIONS,
                 (unsigned int)MAX_BUDGET);
    return run_all(argv[2]);
}
