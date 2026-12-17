#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/diagnostic_expectations.h"
#include "tia_audio_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO_TEST_CLOCKS 20000u
#define AUDIO_PATH_CAPACITY 4096u
#define AUDIO_COLOR_CLOCKS_PER_LINE 228u
#define AUDIO_DOCUMENTED_STEPS 40u
#define AUDIO_DOCUMENTED_CAPTURE 4700u

typedef struct fixture_pair {
    uint8_t base[TWX_DIAG_FIXTURE_SIZE];
    uint8_t variant[TWX_DIAG_FIXTURE_SIZE];
} fixture_pair;

typedef struct audio_write {
    size_t clock;
    uint8_t address;
    uint8_t value;
} audio_write;

/* A from-scratch reference model of the documented generator, kept independent
 * of src/tia.c. It models the same published recurrence so each lane can derive
 * its expected level from the authored bus-write clocks. */
typedef struct oracle_channel {
    uint8_t pending_control;
    uint8_t pending_frequency;
    uint8_t pending_volume;
    uint8_t effective_control;
    uint8_t effective_frequency;
    uint8_t effective_volume;
    uint8_t divider_count;
    uint8_t noise_register;
    uint8_t pulse_register;
    uint8_t divider_preres;
    uint8_t divider_res;
    uint8_t audc_latch;
} oracle_channel;

typedef struct oracle {
    oracle_channel channel[2];
} oracle;

static uint8_t oracle_gate(uint8_t control, uint8_t noise)
{
    const unsigned int l = (unsigned int)(control & 3u);

    if (l <= 1u) {
        return 1u;
    }
    if (l == 2u) {
        return (noise == 8u || noise == 24u) ? 1u : 0u;
    }
    return (uint8_t)((noise >> 4u) & 1u);
}

static uint8_t oracle_noise_input(uint8_t control, uint8_t noise,
                                  uint8_t pulse)
{
    const unsigned int l = (unsigned int)(control & 3u);
    const unsigned int n4 = (unsigned int)((noise >> 4u) & 1u);
    const unsigned int n2 = (unsigned int)((noise >> 2u) & 1u);
    const unsigned int p3 = (unsigned int)((pulse >> 3u) & 1u);
    unsigned int value;

    if (control == 0u) {
        return 1u;
    }
    value = n4 ^ (l != 0u ? n2 : p3);
    if (noise == 0u && (l != 0u || pulse == 0u)) {
        value |= 1u;
    }
    return (uint8_t)(value & 1u);
}

static uint8_t oracle_pulse_input(uint8_t control, uint8_t noise,
                                  uint8_t pulse)
{
    const unsigned int h = (unsigned int)(control >> 2u);

    if (control == 0u) {
        return 1u;
    }
    if (h == 0u) {
        return (uint8_t)((((pulse >> 2u) ^ (pulse >> 3u)) & 1u) |
                         (pulse == 0u ? 1u : 0u));
    }
    if (h == 1u) {
        return (uint8_t)(((unsigned int)(pulse & 1u) ^ 1u) & 1u);
    }
    if (h == 2u) {
        return (uint8_t)((noise >> 4u) & 1u);
    }
    return (uint8_t)(((pulse & 7u) <= 3u || (pulse & 7u) == 5u) ? 1u : 0u);
}

static void oracle_phase_a(oracle_channel *channel)
{
    bool match;

    channel->effective_control = channel->pending_control;
    channel->effective_frequency = channel->pending_frequency;
    channel->effective_volume = channel->pending_volume;
    match = channel->divider_count == channel->effective_frequency;
    channel->divider_preres = channel->divider_res;
    if (match) {
        channel->divider_count = 0u;
        channel->divider_res = 1u;
    } else {
        channel->divider_count = (uint8_t)((channel->divider_count + 1u) & 31u);
        channel->divider_res = 0u;
    }
    channel->audc_latch =
        oracle_gate(channel->effective_control, channel->noise_register);
}

static void oracle_phase_b(oracle_channel *channel)
{
    uint8_t noise_input;
    uint8_t pulse_input;

    if (channel->divider_res == 0u) {
        return;
    }
    noise_input = oracle_noise_input(channel->effective_control,
                                     channel->noise_register,
                                     channel->pulse_register);
    pulse_input = oracle_pulse_input(channel->effective_control,
                                     channel->noise_register,
                                     channel->pulse_register);
    channel->noise_register =
        (uint8_t)(((channel->noise_register << 1u) | noise_input) & 31u);
    if (channel->audc_latch != 0u) {
        channel->pulse_register =
            (uint8_t)(((channel->pulse_register << 1u) | pulse_input) & 15u);
    }
}

static uint8_t oracle_level(const oracle_channel *channel)
{
    if (channel->effective_control == 0u || channel->pending_volume == 0u) {
        return 0u;
    }
    return (uint8_t)(channel->pending_volume *
                     ((channel->pulse_register >> 3u) & 1u));
}

static void oracle_write(oracle *state, uint8_t address, uint8_t value)
{
    const uint8_t index = (uint8_t)(address & 0x3fu);
    oracle_channel *channel = NULL;

    switch (index) {
    case 0x15u:
    case 0x17u:
    case 0x19u:
        channel = &state->channel[0];
        break;
    case 0x16u:
    case 0x18u:
    case 0x1au:
        channel = &state->channel[1];
        break;
    default:
        return;
    }
    if (index == 0x15u || index == 0x16u) {
        channel->pending_control = (uint8_t)(value & 0x0fu);
    } else if (index == 0x17u || index == 0x18u) {
        channel->pending_frequency = (uint8_t)(value & 0x1fu);
    } else {
        channel->pending_volume = (uint8_t)(value & 0x0fu);
    }
}

/* Sample-before-tick: a bus write completing at guest clock i runs in the CPU
 * tick after sample i-1, so it is first visible in sample i. Apply the write
 * before capturing the sample at its completion clock. */
static void build_oracle_levels(uint8_t *levels, size_t count,
                                const audio_write *writes, size_t write_count)
{
    oracle state;
    size_t write_index = 0u;
    size_t clock;

    memset(&state, 0, sizeof(state));
    for (clock = 0u; clock < count; clock++) {
        const unsigned int next =
            (unsigned int)((clock + 1u) % AUDIO_COLOR_CLOCKS_PER_LINE);

        while (write_index < write_count &&
               writes[write_index].clock == clock) {
            oracle_write(&state, writes[write_index].address,
                         writes[write_index].value);
            write_index++;
        }
        levels[clock * 2u] = oracle_level(&state.channel[0]);
        levels[clock * 2u + 1u] = oracle_level(&state.channel[1]);
        if (next == 0u || next == 72u) {
            oracle_phase_a(&state.channel[0]);
            oracle_phase_a(&state.channel[1]);
        } else if (next == 32u || next == 144u) {
            oracle_phase_b(&state.channel[0]);
            oracle_phase_b(&state.channel[1]);
        }
    }
}

static int read_image(const char *directory,
                      const char *name,
                      uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    char filename[AUDIO_PATH_CAPACITY];
    FILE *file;
    size_t count;
    int trailing;
    int length = snprintf(filename, sizeof(filename), "%s/%s", directory,
                          name);

    if (length < 0 || (size_t)length >= sizeof(filename)) {
        return 0;
    }
    file = fopen(filename, "rb");
    if (file == NULL) {
        return 0;
    }
    count = fread(image, 1u, TWX_DIAG_FIXTURE_SIZE, file);
    trailing = fgetc(file);
    (void)fclose(file);
    return count == TWX_DIAG_FIXTURE_SIZE && trailing == EOF;
}

static twx_machine *create_loaded(const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_machine *machine = NULL;

    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL) {
        twx_machine_destroy(machine);
        return NULL;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   TWX_DIAG_FIXTURE_SIZE) != TWX_OK ||
        twx_machine_reset(machine) != TWX_OK) {
        twx_machine_destroy(machine);
        return NULL;
    }
    return machine;
}

static twx_machine *create_loaded_profile(
    twx_profile_id profile,
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_machine *machine = NULL;

    if (twx_machine_create(profile, &machine) != TWX_OK || machine == NULL) {
        twx_machine_destroy(machine);
        return NULL;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   TWX_DIAG_FIXTURE_SIZE) != TWX_OK ||
        twx_machine_reset(machine) != TWX_OK) {
        twx_machine_destroy(machine);
        return NULL;
    }
    return machine;
}

static void emit_audio_write(uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                             size_t *offset,
                             uint8_t address,
                             uint8_t value)
{
    image[(*offset)++] = 0xa9u; /* LDA #value */
    image[(*offset)++] = value;
    image[(*offset)++] = 0x85u; /* STA TIA register */
    image[(*offset)++] = address;
}

static void emit_loop(uint8_t image[TWX_DIAG_FIXTURE_SIZE], size_t offset)
{
    const uint16_t loop_address = (uint16_t)(0xf000u + offset);

    image[offset++] = 0x4cu; /* JMP loop */
    image[offset++] = (uint8_t)(loop_address & 0x00ffu);
    image[offset] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static void build_color_poly_audio(uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    size_t offset = 0u;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    emit_audio_write(image, &offset, 0x15u, 1u);  /* AUDC0 poly4 */
    emit_audio_write(image, &offset, 0x17u, 0u);  /* AUDF0 minimum */
    emit_audio_write(image, &offset, 0x19u, 31u); /* AUDV0 masks to15 */
    emit_audio_write(image, &offset, 0x16u, 8u);  /* AUDC1 poly9 */
    emit_audio_write(image, &offset, 0x18u, 0u);  /* AUDF1 minimum */
    emit_audio_write(image, &offset, 0x1au, 31u); /* AUDV1 masks to15 */
    emit_loop(image, offset);
}

/* One channel configured before the first processed A at clock 72, so the
 * documented zero-start table applies from the first enabled B. */
static void build_documented_guest(uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                                   uint8_t control)
{
    size_t offset = 0u;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    emit_audio_write(image, &offset, 0x15u, control);
    emit_audio_write(image, &offset, 0x17u, 0u);
    emit_audio_write(image, &offset, 0x19u, 15u);
    emit_loop(image, offset);
}

static int emit_audio_write_at_clock(
    uint8_t image[TWX_DIAG_FIXTURE_SIZE],
    size_t *offset,
    unsigned int *elapsed_cpu_cycles,
    uint64_t color_clock,
    uint8_t address,
    uint8_t value)
{
    unsigned int remaining;
    unsigned int target_cycle;

    if (color_clock < 21u || (color_clock - 21u) % 3u != 0u) {
        return 0;
    }
    target_cycle = (unsigned int)((color_clock - 21u) / 3u);
    if (target_cycle < *elapsed_cpu_cycles + 5u) {
        return 0;
    }
    remaining = target_cycle - *elapsed_cpu_cycles - 5u;
    if (remaining % 2u != 0u) {
        if (remaining < 3u) {
            return 0;
        }
        image[(*offset)++] = 0x24u; /* BIT $80, a three-cycle quiet read */
        image[(*offset)++] = 0x80u;
        remaining -= 3u;
    }
    while (remaining != 0u) {
        image[(*offset)++] = 0xeau; /* NOP */
        remaining -= 2u;
    }
    emit_audio_write(image, offset, address, value);
    *elapsed_cpu_cycles = target_cycle;
    return 1;
}

static void build_color_edge_audio(
    uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    size_t offset = 0u;
    unsigned int elapsed_cpu_cycles = 0u;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    emit_audio_write(image, &offset, 0x15u, 1u); /* AUDC0 poly4 */
    elapsed_cpu_cycles += 5u;
    emit_audio_write(image, &offset, 0x19u, 31u); /* AUDV0 masks to15 */
    elapsed_cpu_cycles += 5u;
    if (!emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 81u,
                                   0x18u, 127u) || /* AUDF1 masked to31 */
        !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 114u,
                                   0x16u, 8u) || /* AUDC1 on the old edge */
        !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 129u,
                                   0x1au, 31u) || /* AUDV1 masked after edge */
        !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 150u,
                                   0x17u, 90u)) { /* AUDF0 masked to26 */
        memset(image, 0u, TWX_DIAG_FIXTURE_SIZE);
        return;
    }
    emit_loop(image, offset);
}

static int build_color_retained_audio(
    uint8_t image[TWX_DIAG_FIXTURE_SIZE],
    uint8_t initial_volume,
    int include_mode_switches)
{
    size_t offset = 0u;
    unsigned int elapsed_cpu_cycles = 0u;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    emit_audio_write(image, &offset, 0x15u, 1u); /* AUDC0 poly4 */
    elapsed_cpu_cycles += 5u;
    emit_audio_write(image, &offset, 0x17u, 0u); /* AUDF0 minimum */
    elapsed_cpu_cycles += 5u;
    emit_audio_write(image, &offset, 0x19u, initial_volume);
    elapsed_cpu_cycles += 5u;
    if (include_mode_switches) {
        if (!emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles,
                                       459u, 0x15u, 8u) ||
            !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles,
                                       1599u, 0x15u, 1u) ||
            !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles,
                                       1713u, 0x15u, 8u)) {
            memset(image, 0u, TWX_DIAG_FIXTURE_SIZE);
            return 0;
        }
    } else if (!emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles,
                                          1029u, 0x19u, 15u)) {
        memset(image, 0u, TWX_DIAG_FIXTURE_SIZE);
        return 0;
    }
    emit_loop(image, offset);
    return 1;
}

static int advance_capture(twx_machine *machine,
                           uint64_t clocks,
                           uint32_t channels,
                           twx_av_sample *samples,
                           size_t capacity,
                           uint64_t expected_after,
                           twx_stop_reason expected_reason);

static int verify_samples(const twx_av_sample *samples,
                          size_t count,
                          size_t first_clock,
                          int variant,
                          const uint8_t *levels,
                          uint32_t channels)
{
    size_t index;

    for (index = 0u; index < count; index++) {
        const size_t clock = first_clock + index;
        const uint8_t expected_color =
            (channels & (uint32_t)TWX_CAPTURE_VIDEO) != 0u && clock >= 51u
                ? (uint8_t)(variant ? TWX_DIAG_AUDIO_VARIANT_RAW_COLOR
                                    : TWX_DIAG_AUDIO_RAW_COLOR)
                : 0u;
        const uint8_t expected_video_flags =
            (channels & (uint32_t)TWX_CAPTURE_VIDEO) != 0u &&
                    clock % TWX_DIAG_TIMER_COLOR_CLOCKS_PER_LINE <
                        TWX_DIAG_TIMER_HBLANK_CLOCKS
                ? (uint8_t)TWX_VIDEO_HBLANK
                : 0u;
        const uint8_t expected_0 =
            (channels & (uint32_t)TWX_CAPTURE_AUDIO) != 0u
                ? levels[clock * 2u]
                : 0u;
        const uint8_t expected_1 =
            (channels & (uint32_t)TWX_CAPTURE_AUDIO) != 0u
                ? levels[clock * 2u + 1u]
                : 0u;

        if (samples[index].color_code != expected_color ||
            samples[index].video_flags != expected_video_flags ||
            samples[index].audio_channel_0 != expected_0 ||
            samples[index].audio_channel_1 != expected_1) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: clock %zu got color/flags/audio "
                          "%u/%u/%u/%u expected %u/%u/%u/%u\n",
                          clock, (unsigned int)samples[index].color_code,
                          (unsigned int)samples[index].video_flags,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)samples[index].audio_channel_1,
                          (unsigned int)expected_color,
                          (unsigned int)expected_video_flags,
                          (unsigned int)expected_0,
                          (unsigned int)expected_1);
            return 0;
        }
    }
    return 1;
}

static int verify_marker(twx_machine *machine, int variant)
{
    uint8_t result[2] = {0u, 0u};
    uint8_t input_values[2] = {0u, 0u};
    const size_t offset = variant ? TWX_DIAG_AUDIO_VARIANT_MARKER_OFFSET
                                  : TWX_DIAG_AUDIO_MARKER_OFFSET;
    const uint8_t marker = variant ? TWX_DIAG_AUDIO_VARIANT_MARKER
                                   : TWX_DIAG_AUDIO_MARKER;
    const size_t input_offset = variant
                                    ? TWX_DIAG_AUDIO_VARIANT_INPUT_OFFSET
                                    : TWX_DIAG_AUDIO_INPUT_OFFSET;
    const size_t fire_offset = variant
                                   ? TWX_DIAG_AUDIO_VARIANT_FIRE_OFFSET
                                   : TWX_DIAG_AUDIO_FIRE_OFFSET;
    const int marker_read =
        twx_machine_read_riot_ram(machine, offset, result, sizeof(result));
    const int input_read =
        twx_machine_read_riot_ram(machine, input_offset, input_values, 1u);
    const int fire_read =
        twx_machine_read_riot_ram(machine, fire_offset, &input_values[1], 1u);

    if (marker_read != TWX_OK || input_read != TWX_OK || fire_read != TWX_OK ||
        result[0] != marker || result[1] != 0u ||
        input_values[0] !=
            (TWX_DIAG_INPUT_RELEASED_MASK |
             TWX_DIAG_INPUT_P1_DIRECTIONS_RELEASED) ||
        (input_values[1] & 0x80u) != TWX_DIAG_INPUT_FIRE_RELEASED_BIT) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: marker/input RAM %02x/%02x %02x/%02x "
                      "expected %02x/00 %02x/%02x reads %d/%d/%d\n",
                      (unsigned int)result[0], (unsigned int)result[1],
                      (unsigned int)input_values[0],
                      (unsigned int)input_values[1], (unsigned int)marker,
                      (unsigned int)(TWX_DIAG_INPUT_RELEASED_MASK |
                                     TWX_DIAG_INPUT_P1_DIRECTIONS_RELEASED),
                      (unsigned int)TWX_DIAG_INPUT_FIRE_RELEASED_BIT,
                      marker_read, input_read, fire_read);
        return 0;
    }
    return 1;
}

static int verify_guest_input_observations(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE], int variant,
    const uint8_t *levels)
{
    twx_av_sample samples[400u];
    twx_machine *machine = create_loaded(image);
    twx_input input = {0};
    twx_output_buffers output = {
        samples, sizeof(samples) / sizeof(samples[0]),
        (uint32_t)TWX_CAPTURE_AUDIO
    };
    twx_advance_result result;
    uint8_t observed[2] = {0u, 0u};
    const size_t input_offset = variant
                                    ? TWX_DIAG_AUDIO_VARIANT_INPUT_OFFSET
                                    : TWX_DIAG_AUDIO_INPUT_OFFSET;
    const size_t fire_offset = variant
                                   ? TWX_DIAG_AUDIO_VARIANT_FIRE_OFFSET
                                   : TWX_DIAG_AUDIO_FIRE_OFFSET;
    int ok;

    if (machine == NULL) {
        return 0;
    }
    input.joystick_up = true;
    input.joystick_left = true;
    input.joystick_fire = true;
    ok = twx_machine_advance(machine, &input,
                             sizeof(samples) / sizeof(samples[0]), &output,
                             &result) == TWX_OK &&
         result.consumed_color_clocks ==
             sizeof(samples) / sizeof(samples[0]) &&
         result.valid_channels == (uint32_t)TWX_CAPTURE_AUDIO &&
         result.samples_written == sizeof(samples) / sizeof(samples[0]) &&
         verify_samples(samples, sizeof(samples) / sizeof(samples[0]), 0u,
                        variant, levels, (uint32_t)TWX_CAPTURE_AUDIO) &&
         twx_machine_read_riot_ram(machine, input_offset, observed, 1u) ==
             TWX_OK &&
         twx_machine_read_riot_ram(machine, fire_offset, &observed[1], 1u) ==
             TWX_OK &&
         observed[0] == TWX_DIAG_AUDIO_INPUT_VALUE &&
         (observed[1] & 0x80u) ==
             TWX_DIAG_AUDIO_FIRE_PRESSED_VALUE;
    twx_machine_destroy(machine);
    return ok;
}

static int advance_capture(twx_machine *machine,
                           uint64_t clocks,
                           uint32_t channels,
                           twx_av_sample *samples,
                           size_t capacity,
                           uint64_t expected_after,
                           twx_stop_reason expected_reason)
{
    const twx_input input = {0};
    twx_output_buffers output = {samples, capacity, channels};
    twx_advance_result result = {0};
    twx_status status =
        twx_machine_advance(machine, &input, clocks, &output, &result);
    const size_t expected_samples = channels == 0u ? 0u :
                                                        (size_t)result.consumed_color_clocks;

    if (status != TWX_OK || result.requested_color_clocks != clocks ||
        result.consumed_color_clocks != clocks ||
        result.guest_color_clock_after != expected_after ||
        result.stop_reason != expected_reason ||
        result.valid_channels != channels ||
        result.samples_written != expected_samples) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: capture result status=%d request=%llu "
                      "consumed=%llu after=%llu valid=%u samples=%zu\n",
                      (int)status,
                      (unsigned long long)result.requested_color_clocks,
                      (unsigned long long)result.consumed_color_clocks,
                      (unsigned long long)result.guest_color_clock_after,
                      result.valid_channels, result.samples_written);
        return 0;
    }
    return 1;
}

static int capture_whole(const uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                         int variant,
                         uint32_t channels,
                         twx_av_sample *samples,
                         size_t count,
                         const uint8_t *levels)
{
    twx_machine *machine = create_loaded(image);
    int ok;

    if (machine == NULL) {
        return 0;
    }
    memset(samples, 0xa5, count * sizeof(*samples));
    ok = advance_capture(machine, count, channels, samples, count, count,
                         TWX_STOP_BUDGET_EXHAUSTED) &&
         verify_samples(samples, count, 0u, variant, levels, channels) &&
         verify_marker(machine, variant);
    twx_machine_destroy(machine);
    return ok;
}

static const size_t split_ends[] = {
    1u, 65u, 66u, 83u, 84u, 98u, 99u, 113u, 114u, 115u,
    227u, 228u, 239u, 240u, 254u, 255u, 341u, 342u, 3647u,
    3648u, 3761u, 3762u, 7295u, 7296u, 11087u, 11088u,
    14735u, 14736u, 18383u, 18384u, 18504u, 18505u, 19503u,
    19504u, AUDIO_TEST_CLOCKS
};

static int capture_split(twx_machine *machine,
                         twx_av_sample *samples,
                         int variant,
                         const uint8_t *levels)
{
    size_t start = 0u;
    size_t point;

    for (point = 0u; point < sizeof(split_ends) / sizeof(split_ends[0]);
         point++) {
        const size_t end = split_ends[point];
        const size_t length = end - start;

        if (!advance_capture(machine, length, (uint32_t)TWX_CAPTURE_AUDIO,
                             &samples[start], length, end,
                             TWX_STOP_BUDGET_EXHAUSTED) ||
            !verify_samples(&samples[start], length, start, variant, levels,
                            (uint32_t)TWX_CAPTURE_AUDIO)) {
            return 0;
        }
        start = end;
    }
    return start == AUDIO_TEST_CLOCKS;
}

/* Documented first-40 P3 outputs from a zero start at AUDF 0, transcribed from
 * the cited waveform table. Only controls whose emitted level is P3 * volume
 * are used as level oracles here; mode 0 is silent by the explicit predicate. */
static const char *const documented_p3[16] = {
    "0001111111111111111111111111111111111111",
    "0001001101011110001001101011110001001101",
    "0000000000000000000000000000000000000000",
    "0000000000011100110000100111111000000000",
    "0001010101010101010101010101010101010101",
    "0001010101010101010101010101010101010101",
    "0000000000000000000000000000000000000000",
    "0000000000011101010000100101100111110001",
    "0000000010000100011000010011100101010110",
    "0000000010010110011111000110111010100001",
    "0000000000000000000000000000000000000000",
    "0000000000011111111111111111111111111111",
    "0001110001110001110001110001110001110001",
    "0001110001110001110001110001110001110001",
    "0000000000000000000000000000000000000000",
    "0000000000011111000000111100000111111111"
};

/* The k-th enabled B from a zero start at AUDF 0. */
static size_t documented_b_clock(size_t step)
{
    return (step % 2u == 0u) ? 228u * (step / 2u) + 144u
                             : 228u * (step / 2u) + 260u;
}

static int verify_color_documented_sequences(void)
{
    static const uint8_t controls[2] = {1u, 8u};
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample *samples = NULL;
    size_t control_index;
    int ok = 0;

    samples = (twx_av_sample *)malloc(AUDIO_DOCUMENTED_CAPTURE *
                                      sizeof(*samples));
    if (samples == NULL) {
        return 0;
    }
    for (control_index = 0u; control_index < 2u; control_index++) {
        const uint8_t control = controls[control_index];
        twx_machine *machine;
        size_t step;

        build_documented_guest(image, control);
        machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
        if (machine == NULL ||
            !advance_capture(machine, AUDIO_DOCUMENTED_CAPTURE,
                             (uint32_t)TWX_CAPTURE_AUDIO, samples,
                             AUDIO_DOCUMENTED_CAPTURE,
                             AUDIO_DOCUMENTED_CAPTURE,
                             TWX_STOP_BUDGET_EXHAUSTED)) {
            twx_machine_destroy(machine);
            goto done;
        }
        for (step = 0u; step < AUDIO_DOCUMENTED_STEPS; step++) {
            const size_t clock = documented_b_clock(step);
            const uint8_t expected =
                documented_p3[control][step] == '1' ? 15u : 0u;

            if (samples[clock].audio_channel_0 != expected ||
                samples[clock].audio_channel_1 != 0u) {
                (void)fprintf(stderr,
                              "ORACLE_MISMATCH: documented control %u step %zu "
                              "clock %zu got %u expected %u\n",
                              (unsigned int)control, step, clock,
                              (unsigned int)samples[clock].audio_channel_0,
                              (unsigned int)expected);
                twx_machine_destroy(machine);
                goto done;
            }
        }
        twx_machine_destroy(machine);
    }
    ok = 1;

done:
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: documented 16-AUDC recurrence sequence\n");
    }
    return ok;
}

static int verify_color_timed_writes(void)
{
    enum { COLOR_EDGE_CLOCKS = 2000u };
    static const audio_write writes[] = {
        {36u, 0x15u, 1u}, {51u, 0x19u, 31u}, {81u, 0x18u, 127u},
        {114u, 0x16u, 8u}, {129u, 0x1au, 31u}, {150u, 0x17u, 90u}
    };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t levels[COLOR_EDGE_CLOCKS * 2u];
    twx_av_sample *samples = NULL;
    twx_machine *machine = NULL;
    size_t index;
    int ok = 0;

    build_color_edge_audio(image);
    if (image[0] == 0u) {
        return 0;
    }
    build_oracle_levels(levels, COLOR_EDGE_CLOCKS, writes,
                        sizeof(writes) / sizeof(writes[0]));
    samples = (twx_av_sample *)malloc(COLOR_EDGE_CLOCKS * sizeof(*samples));
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (samples == NULL || machine == NULL) {
        goto done;
    }
    memset(samples, 0xa5, COLOR_EDGE_CLOCKS * sizeof(*samples));
    if (!advance_capture(machine, 113u, (uint32_t)TWX_CAPTURE_AUDIO,
                         samples, 113u, 113u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, 1u, (uint32_t)TWX_CAPTURE_AUDIO,
                         &samples[113], 1u, 114u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, 1u, (uint32_t)TWX_CAPTURE_AUDIO,
                         &samples[114], 1u, 115u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, 113u, (uint32_t)TWX_CAPTURE_AUDIO,
                         &samples[115], 113u, 228u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, 1u, (uint32_t)TWX_CAPTURE_AUDIO,
                         &samples[228], 1u, 229u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, COLOR_EDGE_CLOCKS - 229u,
                         (uint32_t)TWX_CAPTURE_AUDIO, &samples[229],
                         COLOR_EDGE_CLOCKS - 229u, COLOR_EDGE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED)) {
        goto done;
    }
    for (index = 0u; index < COLOR_EDGE_CLOCKS; index++) {
        if (samples[index].audio_channel_0 != levels[index * 2u] ||
            samples[index].audio_channel_1 != levels[index * 2u + 1u]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color timed sample %zu got %u/%u "
                          "expected %u/%u\n",
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)samples[index].audio_channel_1,
                          (unsigned int)levels[index * 2u],
                          (unsigned int)levels[index * 2u + 1u]);
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color timed writes, AUDF masks, or "
                      "113/114/115 split\n");
    }
    return ok;
}

static int verify_color_mode_switch_retention(void)
{
    enum { COLOR_SWITCH_CLOCKS = 1900u };
    static const audio_write writes[] = {
        {36u, 0x15u, 1u}, {51u, 0x17u, 0u}, {66u, 0x19u, 15u},
        {459u, 0x15u, 8u}, {1599u, 0x15u, 1u}, {1713u, 0x15u, 8u}
    };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t levels[COLOR_SWITCH_CLOCKS * 2u];
    twx_av_sample *samples = NULL;
    twx_machine *machine = NULL;
    size_t index;
    int ok = 0;

    if (!build_color_retained_audio(image, 15u, 1)) {
        return 0;
    }
    build_oracle_levels(levels, COLOR_SWITCH_CLOCKS, writes,
                        sizeof(writes) / sizeof(writes[0]));
    samples = (twx_av_sample *)malloc(COLOR_SWITCH_CLOCKS * sizeof(*samples));
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (samples == NULL || machine == NULL) {
        goto done;
    }
    if (!advance_capture(machine, COLOR_SWITCH_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, samples,
                         COLOR_SWITCH_CLOCKS, COLOR_SWITCH_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED)) {
        goto done;
    }
    for (index = 0u; index < COLOR_SWITCH_CLOCKS; index++) {
        if (samples[index].audio_channel_0 != levels[index * 2u] ||
            samples[index].audio_channel_1 != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color mode-switch sample %zu got "
                          "%u expected %u\n",
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)levels[index * 2u]);
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color mode-switch recurrence retention\n");
    }
    return ok;
}

static int verify_color_muted_progression(void)
{
    enum { COLOR_MUTE_CLOCKS = 1400u };
    static const audio_write writes[] = {
        {36u, 0x15u, 1u}, {51u, 0x17u, 0u}, {66u, 0x19u, 0u},
        {1029u, 0x19u, 15u}
    };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t levels[COLOR_MUTE_CLOCKS * 2u];
    twx_av_sample *samples = NULL;
    twx_machine *machine = NULL;
    size_t index;
    int ok = 0;

    if (!build_color_retained_audio(image, 0u, 0)) {
        return 0;
    }
    build_oracle_levels(levels, COLOR_MUTE_CLOCKS, writes,
                        sizeof(writes) / sizeof(writes[0]));
    samples = (twx_av_sample *)malloc(COLOR_MUTE_CLOCKS * sizeof(*samples));
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (samples == NULL || machine == NULL) {
        goto done;
    }
    if (!advance_capture(machine, COLOR_MUTE_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, samples,
                         COLOR_MUTE_CLOCKS, COLOR_MUTE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED)) {
        goto done;
    }
    for (index = 0u; index < COLOR_MUTE_CLOCKS; index++) {
        if (samples[index].audio_channel_0 != levels[index * 2u] ||
            samples[index].audio_channel_1 != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color mute sample %zu got %u "
                          "expected %u\n",
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)levels[index * 2u]);
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color muted sequence progression\n");
    }
    return ok;
}

static int same_audio_fields(const twx_av_sample *left,
                             const twx_av_sample *right,
                             size_t count)
{
    size_t index;

    for (index = 0u; index < count; index++) {
        if (left[index].audio_channel_0 != right[index].audio_channel_0 ||
            left[index].audio_channel_1 != right[index].audio_channel_1) {
            return 0;
        }
    }
    return 1;
}

static int verify_color_capture_path_invariance(void)
{
    enum { COLOR_LIFECYCLE_CLOCKS = 1400u };
    static const size_t split_ends[] = {113u, 114u, 115u, 228u,
                                        COLOR_LIFECYCLE_CLOCKS};
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t alternate_image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample reference[COLOR_LIFECYCLE_CLOCKS];
    twx_av_sample alternate_reference[COLOR_LIFECYCLE_CLOCKS];
    twx_av_sample trial[COLOR_LIFECYCLE_CLOCKS];
    twx_av_sample interleaved_alternate[228u];
    twx_machine *machine = NULL;
    twx_machine *other = NULL;
    twx_advance_result refused_result;
    twx_advance_result untouched_result;
    twx_output_buffers refused_output;
    twx_av_sample refused_sample;
    twx_av_sample untouched_sample;
    twx_input input = {0};
    size_t start;
    size_t point;
    int ok = 0;

    build_color_poly_audio(image);
    build_color_edge_audio(alternate_image);
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, reference,
                         COLOR_LIFECYCLE_CLOCKS, COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, alternate_image);
    if (machine == NULL ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, alternate_reference,
                         COLOR_LIFECYCLE_CLOCKS, COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, 333u, 0u, NULL, 0u, 333u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS - 333u,
                         (uint32_t)TWX_CAPTURE_AUDIO, trial,
                         COLOR_LIFECYCLE_CLOCKS - 333u,
                         COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !same_audio_fields(trial, &reference[333],
                           COLOR_LIFECYCLE_CLOCKS - 333u)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, 333u, (uint32_t)TWX_CAPTURE_VIDEO,
                         trial, 333u, 333u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS - 333u,
                         (uint32_t)TWX_CAPTURE_AUDIO, &trial[333],
                         COLOR_LIFECYCLE_CLOCKS - 333u,
                         COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !same_audio_fields(&trial[333], &reference[333],
                           COLOR_LIFECYCLE_CLOCKS - 333u)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS,
                         (uint32_t)TWX_CAPTURE_VIDEO |
                             (uint32_t)TWX_CAPTURE_AUDIO,
                         trial, COLOR_LIFECYCLE_CLOCKS,
                         COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !same_audio_fields(trial, reference, COLOR_LIFECYCLE_CLOCKS)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL) {
        goto done;
    }
    memset(trial, 0xa5, sizeof(trial));
    start = 0u;
    for (point = 0u; point < sizeof(split_ends) / sizeof(split_ends[0]);
         point++) {
        const size_t end = split_ends[point];
        if (!advance_capture(machine, end - start,
                             (uint32_t)TWX_CAPTURE_AUDIO, &trial[start],
                             end - start, end,
                             TWX_STOP_BUDGET_EXHAUSTED)) {
            goto done;
        }
        start = end;
    }
    if (start != COLOR_LIFECYCLE_CLOCKS ||
        !same_audio_fields(trial, reference, COLOR_LIFECYCLE_CLOCKS)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, 333u, 0u, NULL, 0u, 333u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        twx_machine_reset(machine) != TWX_OK ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, trial,
                         COLOR_LIFECYCLE_CLOCKS, COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !same_audio_fields(trial, reference, COLOR_LIFECYCLE_CLOCKS)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, 333u, 0u, NULL, 0u, 333u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                   alternate_image,
                                   TWX_DIAG_FIXTURE_SIZE) != TWX_OK ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, trial,
                         COLOR_LIFECYCLE_CLOCKS, COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !same_audio_fields(trial, alternate_reference,
                           COLOR_LIFECYCLE_CLOCKS)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, 333u, 0u, NULL, 0u, 333u,
                         TWX_STOP_BUDGET_EXHAUSTED)) {
        goto done;
    }
    memset(&refused_result, 0xa5, sizeof(refused_result));
    untouched_result = refused_result;
    memset(&refused_sample, 0xa5, sizeof(refused_sample));
    untouched_sample = refused_sample;
    refused_output = (twx_output_buffers){&refused_sample, 0u,
                                          (uint32_t)TWX_CAPTURE_AUDIO};
    if (twx_machine_advance(machine, &input, 1u, &refused_output,
                            &refused_result) != TWX_OUTPUT_TOO_SMALL ||
        memcmp(&refused_result, &untouched_result,
               sizeof(refused_result)) != 0 ||
        memcmp(&refused_sample, &untouched_sample,
               sizeof(refused_sample)) != 0 ||
        twx_machine_load_cartridge(machine, (twx_cartridge_id)99,
                                   alternate_image,
                                   TWX_DIAG_FIXTURE_SIZE) !=
            TWX_UNSUPPORTED_CARTRIDGE ||
        !advance_capture(machine, COLOR_LIFECYCLE_CLOCKS - 333u,
                         (uint32_t)TWX_CAPTURE_AUDIO, trial,
                         COLOR_LIFECYCLE_CLOCKS - 333u,
                         COLOR_LIFECYCLE_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !same_audio_fields(trial, &reference[333],
                           COLOR_LIFECYCLE_CLOCKS - 333u)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    other = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, alternate_image);
    if (machine == NULL || other == NULL ||
        !advance_capture(machine, 113u, 0u, NULL, 0u, 113u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(other, 228u, 0u, NULL, 0u, 228u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, 228u, (uint32_t)TWX_CAPTURE_AUDIO,
                         trial, 228u, 341u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(other, 228u, (uint32_t)TWX_CAPTURE_AUDIO,
                         interleaved_alternate, 228u, 456u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !same_audio_fields(trial, &reference[113], 228u) ||
        !same_audio_fields(interleaved_alternate,
                           &alternate_reference[228], 228u)) {
        goto done;
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    twx_machine_destroy(other);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color capture mask, lifecycle, refusal, or instance isolation changed raw audio\n");
    }
    return ok;
}

/* The old unsupported-audio guest, now a legal-control guest. AUDF stays at
 * its zero reset value, so the documented zero-start table applies. */
static void build_audio_mode_guest(uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                                   uint8_t control,
                                   uint8_t volume)
{
    size_t offset = 0u;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    emit_audio_write(image, &offset, 0x15u, control);
    emit_audio_write(image, &offset, 0x19u, volume);
    emit_loop(image, offset);
}

static int capture_mode_lane(uint8_t control,
                             uint8_t volume,
                             twx_av_sample *samples,
                             size_t count)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_machine *machine;

    build_audio_mode_guest(image, control, volume);
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL) {
        return 0;
    }
    if (!advance_capture(machine, count, (uint32_t)TWX_CAPTURE_AUDIO, samples,
                         count, count, TWX_STOP_BUDGET_EXHAUSTED)) {
        twx_machine_destroy(machine);
        return 0;
    }
    twx_machine_destroy(machine);
    return 1;
}

static int verify_documented_mode4_lane(void)
{
    enum { MODE4_CLOCKS = 1000u };
    twx_av_sample samples[MODE4_CLOCKS];
    size_t index;
    size_t first_high = MODE4_CLOCKS;
    int ok = 1;

    if (!capture_mode_lane(4u, 15u, samples, MODE4_CLOCKS)) {
        return 0;
    }
    for (index = 0u; index < MODE4_CLOCKS; index++) {
        if (samples[index].audio_channel_0 != 0u &&
            first_high == MODE4_CLOCKS) {
            first_high = index;
        }
        if (samples[index].audio_channel_1 != 0u) {
            ok = 0;
        }
    }
    /* Zero start at AUDF 0: steps 0..2 are low, so the first high is B_3. */
    if (first_high != 488u ||
        samples[488].audio_channel_0 != 15u ||
        samples[600].audio_channel_0 != 0u ||
        samples[716].audio_channel_0 != 15u ||
        samples[828].audio_channel_0 != 0u) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: documented mode-4 lane first_high=%zu "
                      "levels=%u/%u/%u/%u\n",
                      first_high,
                      (unsigned int)samples[488].audio_channel_0,
                      (unsigned int)samples[600].audio_channel_0,
                      (unsigned int)samples[716].audio_channel_0,
                      (unsigned int)samples[828].audio_channel_0);
        ok = 0;
    }
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: documented mode-4 first high or "
                      "alternating 112/116 transition spacing\n");
    }
    return ok;
}

static int verify_zero_lane(uint8_t control, uint8_t volume, const char *name)
{
    enum { ZERO_CLOCKS = 1000u };
    twx_av_sample samples[ZERO_CLOCKS];
    size_t index;

    if (!capture_mode_lane(control, volume, samples, ZERO_CLOCKS)) {
        return 0;
    }
    for (index = 0u; index < ZERO_CLOCKS; index++) {
        if (samples[index].audio_channel_0 != 0u ||
            samples[index].audio_channel_1 != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: %s sample %zu got %u/%u\n", name,
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)samples[index].audio_channel_1);
            return 0;
        }
    }
    return 1;
}

/* Sweep all sixteen legal AUDC controls at nonzero volume from the documented
 * zero start and compare every captured channel-0 sample to the independent
 * model in tests/fixtures/tia_audio_model.h. The oracle is the model, never a
 * captured machine trace: the model is reset, the three registers are written
 * before the first tick, and each sample is observed before the tick that
 * advances the color clock (the machine's sample-before-tick order). The tick
 * receives the next horizontal clock, so the line-0 A at clock 0 is skipped
 * exactly as the machine skips it. */
static int verify_documented_mode_sweep(void)
{
    twx_av_sample *samples = NULL;
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    unsigned int control;
    int ok = 0;

    samples = (twx_av_sample *)malloc(AUDIO_TEST_CLOCKS * sizeof(*samples));
    if (samples == NULL) {
        return 0;
    }
    for (control = 0u; control < 16u; control++) {
        twx_audio_model_state model;
        twx_machine *machine;
        size_t clock;
        int saw_nonzero = 0;

        build_audio_mode_guest(image, (uint8_t)control, 15u);
        machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
        if (machine == NULL ||
            !advance_capture(machine, AUDIO_TEST_CLOCKS,
                             (uint32_t)TWX_CAPTURE_AUDIO, samples,
                             AUDIO_TEST_CLOCKS, AUDIO_TEST_CLOCKS,
                             TWX_STOP_BUDGET_EXHAUSTED)) {
            twx_machine_destroy(machine);
            goto done;
        }
        twx_audio_model_reset(&model);
        twx_audio_model_write(&model, TWX_AUDIO_MODEL_AUDC,
                              (uint8_t)control);
        twx_audio_model_write(&model, TWX_AUDIO_MODEL_AUDF, 0u);
        twx_audio_model_write(&model, TWX_AUDIO_MODEL_AUDV, 15u);
        for (clock = 0u; clock < AUDIO_TEST_CLOCKS; clock++) {
            const uint8_t expected = twx_audio_model_level(&model);
            const uint8_t actual = samples[clock].audio_channel_0;

            if (actual != expected) {
                (void)fprintf(stderr,
                              "SWEEP_MISMATCH: control=%u clock=%zu "
                              "expected=%u actual=%u\n",
                              control, clock, (unsigned int)expected,
                              (unsigned int)actual);
                twx_machine_destroy(machine);
                goto done;
            }
            if (actual != 0u) {
                saw_nonzero = 1;
            }
            twx_audio_model_tick(
                &model,
                (unsigned int)((clock + 1u) % AUDIO_COLOR_CLOCKS_PER_LINE));
        }
        twx_machine_destroy(machine);

        if (control == 0u && saw_nonzero) {
            (void)fprintf(stderr,
                          "SWEEP_MISMATCH: control=0 is not silent at volume "
                          "15\n");
            goto done;
        }
        /* The long-period controls are silent through their startup window;
         * require an observed nonzero sample so an all-zero window can never
         * be accepted as a pass. */
        if ((control == 2u || control == 6u || control == 10u ||
             control == 14u) &&
            !saw_nonzero) {
            (void)fprintf(stderr,
                          "SWEEP_MISMATCH: control=%u produced no nonzero "
                          "sample\n",
                          control);
            goto done;
        }
        (void)printf("# SWEEP_PASS: control=%u samples=%u\n", control,
                     (unsigned int)AUDIO_TEST_CLOCKS);

        /* Volume 0 mutes every legal control. This is the AUDC-04 companion
         * to the mode-0 silence assertion above. */
        build_audio_mode_guest(image, (uint8_t)control, 0u);
        machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
        if (machine == NULL ||
            !advance_capture(machine, AUDIO_TEST_CLOCKS,
                             (uint32_t)TWX_CAPTURE_AUDIO, samples,
                             AUDIO_TEST_CLOCKS, AUDIO_TEST_CLOCKS,
                             TWX_STOP_BUDGET_EXHAUSTED)) {
            twx_machine_destroy(machine);
            goto done;
        }
        for (clock = 0u; clock < AUDIO_TEST_CLOCKS; clock++) {
            if (samples[clock].audio_channel_0 != 0u) {
                (void)fprintf(stderr,
                              "SWEEP_MISMATCH: control=%u volume=0 clock=%zu "
                              "actual=%u\n",
                              control, clock,
                              (unsigned int)samples[clock].audio_channel_0);
                twx_machine_destroy(machine);
                goto done;
            }
        }
        twx_machine_destroy(machine);
    }
    ok = 1;

done:
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "SWEEP_MISMATCH: documented 16-control mode sweep\n");
    }
    return ok;
}

/* The volume ladder: one non-silent AUDC control with AUDF at its zero reset
 * value, sweeping AUDV0 0..15. The expected peak level comes from the
 * independent model in tests/fixtures/tia_audio_model.h, never from the
 * machine. For control 1 the documented zero-start P3 sequence reaches 1
 * within the window, so the model's peak is exactly the volume; the machine's
 * raw channel-0 peak must equal it and never decrease as volume rises.
 *
 * The in-range ladder (peak 15 per channel, 30 for both) stays below the
 * output stage's int16 clamp, so the sustained-clip counter must remain zero.
 * The separate audio_output_clip_control lane proves that same counter moves
 * when the pre-clamp level exceeds int16, so the zero assertion is not
 * vacuous. */
static unsigned model_peak_level(uint8_t control, uint8_t volume,
                                 size_t clocks)
{
    twx_audio_model_state model;
    unsigned peak = 0u;
    size_t clock;

    twx_audio_model_reset(&model);
    twx_audio_model_write(&model, TWX_AUDIO_MODEL_AUDC, control);
    twx_audio_model_write(&model, TWX_AUDIO_MODEL_AUDF, 0u);
    twx_audio_model_write(&model, TWX_AUDIO_MODEL_AUDV, volume);
    for (clock = 0u; clock < clocks; clock++) {
        const uint8_t level = twx_audio_model_level(&model);

        if (level > peak) {
            peak = level;
        }
        twx_audio_model_tick(
            &model,
            (unsigned int)((clock + 1u) % AUDIO_COLOR_CLOCKS_PER_LINE));
    }
    return peak;
}

/* Capture one ladder step: the raw channel-0 peak, whether the whole window
 * is silent, and the persistent pre-clamp clip counter after the advance. */
static int capture_ladder_step(uint8_t control, uint8_t volume, size_t clocks,
                               unsigned *peak, int *silent, uint32_t *clips)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample *samples = NULL;
    twx_machine *machine = NULL;
    int16_t pcm[256];
    size_t written = 0u;
    twx_audio_output_info info;
    size_t index;
    int ok = 0;

    samples = (twx_av_sample *)malloc(clocks * sizeof(*samples));
    if (samples == NULL) {
        return 0;
    }
    build_audio_mode_guest(image, control, volume);
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (machine == NULL ||
        !advance_capture(machine, clocks, (uint32_t)TWX_CAPTURE_AUDIO,
                         samples, clocks, clocks,
                         TWX_STOP_BUDGET_EXHAUSTED)) {
        goto done;
    }
    *peak = 0u;
    *silent = 1;
    for (index = 0u; index < clocks; index++) {
        const unsigned level = samples[index].audio_channel_0;

        if (level != 0u) {
            *silent = 0;
        }
        if (level > *peak) {
            *peak = level;
        }
    }
    if (twx_machine_audio_read(machine, pcm,
                               sizeof(pcm) / sizeof(pcm[0]), &written,
                               &info) != TWX_OK) {
        goto done;
    }
    *clips = info.preclamp_clip_count;
    ok = 1;

done:
    twx_machine_destroy(machine);
    free(samples);
    return ok;
}

static int ladder_is_monotonic(const unsigned *levels, size_t count)
{
    size_t index;

    for (index = 1u; index < count; index++) {
        if (levels[index] < levels[index - 1u]) {
            return 0;
        }
    }
    return 1;
}

static int verify_volume_ladder(void)
{
    enum { LADDER_CLOCKS = 1000u, LADDER_STEPS = 16u };
    static const uint8_t control = 1u; /* documented poly4 family */
    unsigned model_levels[LADDER_STEPS];
    unsigned machine_levels[LADDER_STEPS];
    unsigned volume;

    for (volume = 0u; volume < LADDER_STEPS; volume++) {
        unsigned peak = 0u;
        uint32_t clips = 0xffffffffu;
        int silent = 0;

        model_levels[volume] =
            model_peak_level(control, (uint8_t)volume, LADDER_CLOCKS);
        if (!capture_ladder_step(control, (uint8_t)volume, LADDER_CLOCKS,
                                 &peak, &silent, &clips)) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: volume ladder capture failed at "
                          "volume %u\n",
                          volume);
            return 0;
        }
        machine_levels[volume] = peak;
        if (model_levels[volume] != volume) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: model peak %u at volume %u\n",
                          model_levels[volume], volume);
            return 0;
        }
        if (peak != model_levels[volume]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: volume %u machine peak %u "
                          "expected %u\n",
                          volume, peak, model_levels[volume]);
            return 0;
        }
        if (clips != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: volume %u in-range ladder clipped "
                          "%u samples\n",
                          volume, (unsigned)clips);
            return 0;
        }
        if (volume == 0u && (!silent || peak != 0u)) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: volume 0 is not exactly silent\n");
            return 0;
        }
    }

    if (!ladder_is_monotonic(model_levels, LADDER_STEPS) ||
        !ladder_is_monotonic(machine_levels, LADDER_STEPS)) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: the volume ladder is not monotonic\n");
        return 0;
    }

    /* Control: the same predicate must reject a one-step decrease. This keeps
     * the monotonic assertion from passing vacuously on a broken comparator. */
    {
        unsigned broken[LADDER_STEPS];
        size_t index;
        const size_t at = LADDER_STEPS / 2u;

        for (index = 0u; index < LADDER_STEPS; index++) {
            broken[index] = machine_levels[index];
        }
        broken[at] = broken[at - 1u] > 0u ? broken[at - 1u] - 1u : 0u;
        if (ladder_is_monotonic(broken, LADDER_STEPS)) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: the monotonic predicate accepted "
                          "a decrease\n");
            return 0;
        }
    }

    (void)printf("AUDIO_VOLUME_LADDER_PASS steps=16 monotonic=1\n");
    (void)printf("AUDIO_VOLUME_LADDER_CONTROL_PASS steps=16 rejected=1\n");
    return 1;
}

int main(void)
{
    const char *directory = getenv("TWX_DIAGNOSTIC_PROBE_DIR");
    static const audio_write base_writes[] = {
        {66u, 0x15u, 4u}, {81u, 0x17u, 31u}, {96u, 0x19u, 15u},
        {111u, 0x18u, 31u}, {132u, 0x16u, 4u}, {147u, 0x1au, 15u},
        {18504u, 0x19u, 0u}, {19503u, 0x19u, 15u}
    };
    static const audio_write variant_writes[] = {
        {84u, 0x15u, 4u}, {99u, 0x17u, 31u}, {114u, 0x19u, 15u},
        {129u, 0x18u, 31u}, {240u, 0x16u, 4u}, {255u, 0x1au, 15u},
        {18504u, 0x19u, 0u}, {19503u, 0x19u, 15u}
    };
    static uint8_t base_levels[AUDIO_TEST_CLOCKS * 2u];
    static uint8_t variant_levels[AUDIO_TEST_CLOCKS * 2u];
    fixture_pair fixtures;
    twx_av_sample *base_whole = NULL;
    twx_av_sample *base_reset = NULL;
    twx_av_sample *variant_whole = NULL;
    twx_av_sample *split_output = NULL;
    twx_av_sample *interleaved_base = NULL;
    twx_av_sample *interleaved_variant = NULL;
    twx_av_sample *video_only = NULL;
    twx_av_sample *later_audio = NULL;
    twx_machine *machine = NULL;
    twx_machine *base_machine = NULL;
    twx_machine *variant_machine = NULL;
    const char *failed_at = "audio fixture inputs";
    size_t index;
    int ok = 0;

    (void)printf("1..1\n");
    if (directory == NULL ||
        !read_image(directory, "audio.bin", fixtures.base) ||
        !read_image(directory, "audio-variant.bin", fixtures.variant) ||
        memcmp(fixtures.base, fixtures.variant, sizeof(fixtures.base)) == 0) {
        (void)fprintf(stderr, "ORACLE_INPUT_INVALID: audio fixtures unavailable\n");
        goto done;
    }
    build_oracle_levels(base_levels, AUDIO_TEST_CLOCKS, base_writes,
                        sizeof(base_writes) / sizeof(base_writes[0]));
    build_oracle_levels(variant_levels, AUDIO_TEST_CLOCKS, variant_writes,
                        sizeof(variant_writes) / sizeof(variant_writes[0]));

    base_whole = (twx_av_sample *)malloc(AUDIO_TEST_CLOCKS * sizeof(*base_whole));
    base_reset = (twx_av_sample *)malloc(AUDIO_TEST_CLOCKS * sizeof(*base_reset));
    variant_whole = (twx_av_sample *)malloc(AUDIO_TEST_CLOCKS * sizeof(*variant_whole));
    split_output = (twx_av_sample *)malloc(AUDIO_TEST_CLOCKS * sizeof(*split_output));
    interleaved_base = (twx_av_sample *)malloc(AUDIO_TEST_CLOCKS * sizeof(*interleaved_base));
    interleaved_variant = (twx_av_sample *)malloc(AUDIO_TEST_CLOCKS * sizeof(*interleaved_variant));
    video_only = (twx_av_sample *)malloc(512u * sizeof(*video_only));
    later_audio = (twx_av_sample *)malloc(256u * sizeof(*later_audio));
    if (base_whole == NULL || base_reset == NULL || variant_whole == NULL ||
        split_output == NULL || interleaved_base == NULL ||
        interleaved_variant == NULL || video_only == NULL ||
        later_audio == NULL) {
        (void)fprintf(stderr, "ORACLE_INPUT_INVALID: test buffer allocation failed\n");
        goto done;
    }

    failed_at = "fresh and reset base waveform";
    machine = create_loaded(fixtures.base);
    if (machine == NULL ||
        !advance_capture(machine, AUDIO_TEST_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, base_whole,
                         AUDIO_TEST_CLOCKS, AUDIO_TEST_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !verify_samples(base_whole, AUDIO_TEST_CLOCKS, 0u, 0, base_levels,
                        (uint32_t)TWX_CAPTURE_AUDIO) ||
        !verify_marker(machine, 0)) {
        goto done;
    }
    /* The documented anchors are literals, independent of the oracle table. */
    if (base_whole[11088].audio_channel_0 != 15u ||
        base_whole[14736].audio_channel_0 != 0u ||
        base_whole[18384].audio_channel_0 != 15u ||
        base_whole[18503].audio_channel_0 != 15u ||
        base_whole[18504].audio_channel_0 != 0u ||
        base_whole[19502].audio_channel_0 != 0u ||
        base_whole[19503].audio_channel_0 != 15u) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: documented first-high or mute/restore anchors\n");
        goto done;
    }
    for (index = 18504u; index <= 19502u; index++) {
        if (base_whole[index].audio_channel_0 != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: mute window sample %zu is %u\n",
                          index,
                          (unsigned int)base_whole[index].audio_channel_0);
            goto done;
        }
    }
    for (index = 19503u; index < AUDIO_TEST_CLOCKS; index++) {
        if (base_whole[index].audio_channel_0 != 15u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: restored window sample %zu is %u\n",
                          index,
                          (unsigned int)base_whole[index].audio_channel_0);
            goto done;
        }
    }
    if (twx_machine_reset(machine) != TWX_OK ||
        !advance_capture(machine, AUDIO_TEST_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, base_reset,
                         AUDIO_TEST_CLOCKS, AUDIO_TEST_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !verify_samples(base_reset, AUDIO_TEST_CLOCKS, 0u, 0, base_levels,
                        (uint32_t)TWX_CAPTURE_AUDIO) ||
        memcmp(base_whole, base_reset,
               AUDIO_TEST_CLOCKS * sizeof(*base_whole)) != 0 ||
        !verify_marker(machine, 0)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    failed_at = "variant waveform and guest input";
    if (!capture_whole(fixtures.variant, 1,
                       (uint32_t)TWX_CAPTURE_AUDIO, variant_whole,
                       AUDIO_TEST_CLOCKS, variant_levels) ||
        !verify_guest_input_observations(fixtures.base, 0, base_levels) ||
        !verify_guest_input_observations(fixtures.variant, 1,
                                         variant_levels)) {
        goto done;
    }
    failed_at = "split base waveform";
    base_machine = create_loaded(fixtures.base);
    variant_machine = create_loaded(fixtures.variant);
    if (base_machine == NULL || variant_machine == NULL ||
        !capture_split(base_machine, split_output, 0, base_levels) ||
        memcmp(split_output, base_whole,
               AUDIO_TEST_CLOCKS * sizeof(*base_whole)) != 0) {
        goto done;
    }
    twx_machine_destroy(base_machine);
    base_machine = NULL;
    twx_machine_destroy(variant_machine);
    variant_machine = NULL;

    failed_at = "replacement restarts the variant guest";
    machine = create_loaded(fixtures.base);
    if (machine == NULL ||
        !advance_capture(machine, 400u, 0u, NULL, 0u, 400u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                   fixtures.variant,
                                   TWX_DIAG_FIXTURE_SIZE) != TWX_OK) {
        goto done;
    }
    memset(split_output, 0xa5, AUDIO_TEST_CLOCKS * sizeof(*split_output));
    if (!advance_capture(machine, AUDIO_TEST_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, split_output,
                         AUDIO_TEST_CLOCKS, AUDIO_TEST_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !verify_samples(split_output, AUDIO_TEST_CLOCKS, 0u, 1,
                        variant_levels, (uint32_t)TWX_CAPTURE_AUDIO) ||
        memcmp(split_output, variant_whole,
               AUDIO_TEST_CLOCKS * sizeof(*variant_whole)) != 0 ||
        !verify_marker(machine, 1)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    failed_at = "interleaved variant waveforms";
    base_machine = create_loaded(fixtures.base);
    variant_machine = create_loaded(fixtures.variant);
    if (base_machine == NULL || variant_machine == NULL) {
        goto done;
    }
    {
        size_t start = 0u;
        size_t point;
        for (point = 0u; point < sizeof(split_ends) / sizeof(split_ends[0]);
             point++) {
            const size_t end = split_ends[point];
            const size_t length = end - start;
            if (!advance_capture(base_machine, length,
                                 (uint32_t)TWX_CAPTURE_AUDIO,
                                 &interleaved_base[start], length, end,
                                 TWX_STOP_BUDGET_EXHAUSTED) ||
                !advance_capture(variant_machine, length,
                                 (uint32_t)TWX_CAPTURE_AUDIO,
                                 &interleaved_variant[start], length, end,
                                 TWX_STOP_BUDGET_EXHAUSTED) ||
                !verify_samples(&interleaved_base[start], length, start, 0,
                                base_levels, (uint32_t)TWX_CAPTURE_AUDIO) ||
                !verify_samples(&interleaved_variant[start], length, start, 1,
                                variant_levels,
                                (uint32_t)TWX_CAPTURE_AUDIO)) {
                goto done;
            }
            start = end;
        }
        if (start != AUDIO_TEST_CLOCKS ||
            memcmp(interleaved_base, base_whole,
                   AUDIO_TEST_CLOCKS * sizeof(*base_whole)) != 0 ||
            memcmp(interleaved_variant, variant_whole,
                   AUDIO_TEST_CLOCKS * sizeof(*variant_whole)) != 0 ||
            !verify_marker(base_machine, 0) ||
            !verify_marker(variant_machine, 1)) {
            goto done;
        }
    }
    twx_machine_destroy(base_machine);
    base_machine = NULL;
    twx_machine_destroy(variant_machine);
    variant_machine = NULL;

    failed_at = "video-only and no-capture progression";
    machine = create_loaded(fixtures.base);
    if (machine == NULL ||
        !advance_capture(machine, 512u, (uint32_t)TWX_CAPTURE_VIDEO,
                         video_only, 512u, 512u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !verify_samples(video_only, 512u, 0u, 0, base_levels,
                        (uint32_t)TWX_CAPTURE_VIDEO)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;
    machine = create_loaded(fixtures.base);
    if (machine == NULL ||
        !advance_capture(machine, 333u, 0u, NULL, 0u, 333u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !advance_capture(machine, 256u, (uint32_t)TWX_CAPTURE_AUDIO,
                         later_audio, 256u, 589u,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !verify_samples(later_audio, 256u, 333u, 0, base_levels,
                        (uint32_t)TWX_CAPTURE_AUDIO)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    failed_at = "documented 16-AUDC recurrence sequences";
    if (!verify_color_documented_sequences()) {
        goto done;
    }

    failed_at = "Color timed writes and source AUDF masks";
    if (!verify_color_timed_writes()) {
        goto done;
    }

    failed_at = "Color mode-switch generator retention";
    if (!verify_color_mode_switch_retention()) {
        goto done;
    }

    failed_at = "Color muted generator progression";
    if (!verify_color_muted_progression()) {
        goto done;
    }

    failed_at = "Color capture mask, split, and reset invariance";
    if (!verify_color_capture_path_invariance()) {
        goto done;
    }

    failed_at = "documented mode-4 lane";
    if (!verify_documented_mode4_lane()) {
        goto done;
    }

    failed_at = "mode-0 and zero-volume predicates";
    if (!verify_zero_lane(0u, 15u, "mode-0 at volume 15") ||
        !verify_zero_lane(4u, 0u, "mode-4 at volume 0")) {
        goto done;
    }

    failed_at = "documented 16-control mode sweep against the independent model";
    if (!verify_documented_mode_sweep()) {
        goto done;
    }

    failed_at = "volume ladder monotonicity against the independent model";
    if (!verify_volume_ladder()) {
        goto done;
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    twx_machine_destroy(base_machine);
    twx_machine_destroy(variant_machine);
    free(base_whole);
    free(base_reset);
    free(variant_whole);
    free(split_output);
    free(interleaved_base);
    free(interleaved_variant);
    free(video_only);
    free(later_audio);
    if (ok) {
        (void)printf("ok 1 - audio_semantics\n");
        return 0;
    }
    (void)fprintf(stderr, "ORACLE_MISMATCH: %s\n", failed_at);
    (void)printf("not ok 1 - audio_semantics\n");
    return 1;
}
