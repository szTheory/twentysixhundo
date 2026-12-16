#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/diagnostic_expectations.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO_TEST_CLOCKS 17500u
#define AUDIO_UNSUPPORTED_EDGE 114u
#define AUDIO_UNKNOWN_STOP_BUDGET 200u
#define AUDIO_PATH_CAPACITY 4096u

typedef struct fixture_pair {
    uint8_t base[TWX_DIAG_FIXTURE_SIZE];
    uint8_t variant[TWX_DIAG_FIXTURE_SIZE];
} fixture_pair;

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

static void build_color_poly_audio(
    uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    size_t offset = 0u;
    uint16_t loop_address;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    emit_audio_write(image, &offset, 0x15u, 1u);  /* AUDC0 poly4 */
    emit_audio_write(image, &offset, 0x17u, 0u);  /* AUDF0 minimum */
    emit_audio_write(image, &offset, 0x19u, 31u); /* AUDV0 masks to15 */
    emit_audio_write(image, &offset, 0x16u, 8u);  /* AUDC1 poly9 */
    emit_audio_write(image, &offset, 0x18u, 0u);  /* AUDF1 minimum */
    emit_audio_write(image, &offset, 0x1au, 31u); /* AUDV1 masks to15 */
    loop_address = (uint16_t)(0xf000u + offset);
    image[offset++] = 0x4cu; /* JMP loop */
    image[offset++] = (uint8_t)(loop_address & 0x00ffu);
    image[offset] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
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
    uint16_t loop_address;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    emit_audio_write(image, &offset, 0x15u, 1u); /* AUDC0 poly4 */
    elapsed_cpu_cycles += 5u;
    emit_audio_write(image, &offset, 0x19u, 31u); /* AUDV0 masks to15 */
    elapsed_cpu_cycles += 5u;
    if (!emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 81u,
                                   0x18u, 127u) || /* AUDF1 masked to31 */
        !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 114u,
                                   0x16u, 8u) || /* AUDC1 on the TIA edge */
        !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 129u,
                                   0x1au, 31u) || /* AUDV1 masked after edge */
        !emit_audio_write_at_clock(image, &offset, &elapsed_cpu_cycles, 150u,
                                   0x17u, 90u)) { /* AUDF0 masked to26 */
        memset(image, 0u, TWX_DIAG_FIXTURE_SIZE);
        return;
    }
    loop_address = (uint16_t)(0xf000u + offset);
    image[offset++] = 0x4cu;
    image[offset++] = (uint8_t)(loop_address & 0x00ffu);
    image[offset] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static int build_color_retained_audio(
    uint8_t image[TWX_DIAG_FIXTURE_SIZE],
    uint8_t initial_volume,
    int include_mode_switches)
{
    size_t offset = 0u;
    unsigned int elapsed_cpu_cycles = 0u;
    uint16_t loop_address;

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
    loop_address = (uint16_t)(0xf000u + offset);
    image[offset++] = 0x4cu;
    image[offset++] = (uint8_t)(loop_address & 0x00ffu);
    image[offset] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
    return 1;
}

static int advance_capture(twx_machine *machine,
                           uint64_t clocks,
                           uint32_t channels,
                           twx_av_sample *samples,
                           size_t capacity,
                           uint64_t expected_after,
                           twx_stop_reason expected_reason);

static uint8_t poly_next(uint16_t *state, unsigned int width)
{
    const unsigned int tap = width == 4u ? 1u : 4u;
    const uint8_t output = (uint8_t)(*state & 1u);
    const uint16_t feedback =
        (uint16_t)(((*state >> tap) ^ *state) & 1u);

    *state = (uint16_t)((*state >> 1u) | (feedback << (width - 1u)));
    return output;
}

static int verify_color_poly_sequences(void)
{
    static const uint8_t poly4_prefix[15] = {
        1u, 1u, 1u, 1u, 0u, 0u, 0u, 1u, 0u, 0u, 1u, 1u, 0u, 1u, 0u
    };
    static const uint8_t poly9_prefix[15] = {
        1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 0u, 0u, 0u, 0u, 0u, 1u
    };
    enum { COLOR_POLY_CLOCKS = 114u + 511u * 114u + 1u };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample *samples = NULL;
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input = {0};
    twx_machine *machine = NULL;
    uint8_t poly4_bits[512];
    uint8_t poly9_bits[512];
    uint16_t poly4_state = 0x0fu;
    uint16_t poly9_state = 0x1ffu;
    size_t index;
    int ok = 0;

    build_color_poly_audio(image);
    samples = (twx_av_sample *)malloc(COLOR_POLY_CLOCKS * sizeof(*samples));
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (samples == NULL || machine == NULL) {
        goto done;
    }
    for (index = 0u; index < 512u; index++) {
        poly4_bits[index] = poly_next(&poly4_state, 4u);
        poly9_bits[index] = poly_next(&poly9_state, 9u);
    }
    if (memcmp(poly4_bits, poly4_prefix, sizeof(poly4_prefix)) != 0 ||
        memcmp(poly9_bits, poly9_prefix, sizeof(poly9_prefix)) != 0 ||
        poly4_bits[15] != poly4_bits[0] ||
        poly9_bits[511] != poly9_bits[0]) {
        goto done;
    }

    output = (twx_output_buffers){samples, COLOR_POLY_CLOCKS,
                                  (uint32_t)TWX_CAPTURE_AUDIO};
    if (twx_machine_advance(machine, &input, COLOR_POLY_CLOCKS, &output,
                            &result) != TWX_OK ||
        result.consumed_color_clocks != COLOR_POLY_CLOCKS ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.samples_written != COLOR_POLY_CLOCKS) {
        goto done;
    }
    for (index = 0u; index < COLOR_POLY_CLOCKS; index++) {
        const size_t step = index < 114u ? 0u : (index / 114u) - 1u;
        const uint8_t expected_0 =
            index < 114u ? 0u : (uint8_t)(poly4_bits[step % 15u] * 15u);
        const uint8_t expected_1 =
            index < 114u ? 0u : (uint8_t)(poly9_bits[step % 511u] * 15u);

        if (samples[index].audio_channel_0 != expected_0 ||
            samples[index].audio_channel_1 != expected_1) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color polynomial sample %zu got %u/%u expected %u/%u\n",
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)samples[index].audio_channel_1,
                          (unsigned int)expected_0,
                          (unsigned int)expected_1);
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color mode1/8 literal sequence or period\n");
    }
    return ok;
}

static int verify_color_edge_masks(void)
{
    enum { COLOR_EDGE_CLOCKS = 33061u };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t poly4_bits[16];
    uint8_t poly9_bits[512];
    uint16_t poly4_state = 0x0fu;
    uint16_t poly9_state = 0x1ffu;
    twx_av_sample *samples = NULL;
    twx_machine *machine = NULL;
    size_t index;
    int ok = 0;

    build_color_edge_audio(image);
    if (image[0] == 0u) {
        return 0;
    }
    for (index = 0u; index < sizeof(poly4_bits); index++) {
        poly4_bits[index] = poly_next(&poly4_state, 4u);
    }
    for (index = 0u; index < sizeof(poly9_bits); index++) {
        poly9_bits[index] = poly_next(&poly9_state, 9u);
    }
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
        uint8_t expected_0 = 0u;
        uint8_t expected_1 = 0u;

        if (index >= 114u) {
            const size_t step = index < 228u
                                    ? 0u
                                    : 1u + (index - 228u) / (27u * 114u);
            expected_0 = (uint8_t)(poly4_bits[step % 15u] * 15u);
        }
        if (index >= 228u) {
            const size_t step = (index - 228u) / (32u * 114u);
            expected_1 = (uint8_t)(poly9_bits[step % 511u] * 15u);
        }
        if (samples[index].audio_channel_0 != expected_0 ||
            samples[index].audio_channel_1 != expected_1) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color edge sample %zu got %u/%u expected %u/%u\n",
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)samples[index].audio_channel_1,
                          (unsigned int)expected_0,
                          (unsigned int)expected_1);
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color timed writes, AUDF masks, or 113/114/115 split\n");
    }
    return ok;
}

static int verify_color_mode_switch_retention(void)
{
    enum { COLOR_SWITCH_CLOCKS = 1900u };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t poly4_bits[16];
    uint8_t poly9_bits[512];
    uint16_t poly4_state = 0x0fu;
    uint16_t poly9_state = 0x1ffu;
    twx_av_sample *samples = NULL;
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input = {0};
    twx_machine *machine = NULL;
    size_t index;
    int ok = 0;

    if (!build_color_retained_audio(image, 15u, 1)) {
        return 0;
    }
    for (index = 0u; index < sizeof(poly4_bits); index++) {
        poly4_bits[index] = poly_next(&poly4_state, 4u);
    }
    for (index = 0u; index < sizeof(poly9_bits); index++) {
        poly9_bits[index] = poly_next(&poly9_state, 9u);
    }
    samples = (twx_av_sample *)malloc(COLOR_SWITCH_CLOCKS * sizeof(*samples));
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (samples == NULL || machine == NULL) {
        goto done;
    }
    output = (twx_output_buffers){samples, COLOR_SWITCH_CLOCKS,
                                  (uint32_t)TWX_CAPTURE_AUDIO};
    if (twx_machine_advance(machine, &input, COLOR_SWITCH_CLOCKS, &output,
                            &result) != TWX_OK ||
        result.consumed_color_clocks != COLOR_SWITCH_CLOCKS ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.samples_written != COLOR_SWITCH_CLOCKS) {
        goto done;
    }
    for (index = 0u; index < COLOR_SWITCH_CLOCKS; index++) {
        uint8_t expected = 0u;

        if (index >= 114u && index < 570u) {
            expected = (uint8_t)(poly4_bits[((index - 114u) / 114u) % 15u] * 15u);
        } else if (index >= 570u && index < 1710u) {
            expected = (uint8_t)(poly9_bits[((index - 570u) / 114u) % 511u] * 15u);
        } else if (index >= 1710u && index < 1824u) {
            expected = (uint8_t)(poly4_bits[4u] * 15u);
        } else if (index >= 1824u) {
            const size_t step = 10u + (index - 1824u) / 114u;
            expected = (uint8_t)(poly9_bits[step % 511u] * 15u);
        }
        if (samples[index].audio_channel_0 != expected ||
            samples[index].audio_channel_1 != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color mode-switch sample %zu got %u expected %u\n",
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)expected);
            goto done;
        }
    }
    ok = 1;

done:
    twx_machine_destroy(machine);
    free(samples);
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: Color mode1/mode8 sequence retention\n");
    }
    return ok;
}

static int verify_color_muted_progression(void)
{
    enum { COLOR_MUTE_CLOCKS = 1400u };
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t poly4_bits[16];
    uint16_t poly4_state = 0x0fu;
    twx_av_sample *samples = NULL;
    twx_output_buffers output;
    twx_advance_result result;
    twx_input input = {0};
    twx_machine *machine = NULL;
    size_t index;
    int ok = 0;

    if (!build_color_retained_audio(image, 0u, 0)) {
        return 0;
    }
    for (index = 0u; index < sizeof(poly4_bits); index++) {
        poly4_bits[index] = poly_next(&poly4_state, 4u);
    }
    samples = (twx_av_sample *)malloc(COLOR_MUTE_CLOCKS * sizeof(*samples));
    machine = create_loaded_profile(TWX_PROFILE_NTSC_COLOR, image);
    if (samples == NULL || machine == NULL) {
        goto done;
    }
    output = (twx_output_buffers){samples, COLOR_MUTE_CLOCKS,
                                  (uint32_t)TWX_CAPTURE_AUDIO};
    if (twx_machine_advance(machine, &input, COLOR_MUTE_CLOCKS, &output,
                            &result) != TWX_OK ||
        result.consumed_color_clocks != COLOR_MUTE_CLOCKS ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.samples_written != COLOR_MUTE_CLOCKS) {
        goto done;
    }
    for (index = 0u; index < COLOR_MUTE_CLOCKS; index++) {
        const uint8_t expected = index < 1140u
                                     ? 0u
                                     : (uint8_t)(poly4_bits[
                                           ((index - 114u) / 114u) % 15u] * 15u);
        if (samples[index].audio_channel_0 != expected ||
            samples[index].audio_channel_1 != 0u) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: Color mute sample %zu got %u expected %u\n",
                          index,
                          (unsigned int)samples[index].audio_channel_0,
                          (unsigned int)expected);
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

static uint8_t expected_level(size_t clock, int variant, unsigned channel)
{
    size_t oscillator_start;
    size_t first_visible;

    if (channel == 0u) {
        oscillator_start = TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH;
        first_visible = variant
                            ? TWX_DIAG_AUDIO_VARIANT_CHANNEL_0_FIRST_HIGH
                            : TWX_DIAG_AUDIO_BASE_CHANNEL_0_FIRST_HIGH;
    } else {
        oscillator_start = variant
                               ? TWX_DIAG_AUDIO_VARIANT_CHANNEL_1_FIRST_HIGH
                               : TWX_DIAG_AUDIO_BASE_CHANNEL_1_FIRST_HIGH;
        first_visible = oscillator_start;
    }
    if (clock < first_visible || clock < oscillator_start ||
        (channel == 0u &&
         clock >= TWX_DIAG_AUDIO_VOLUME_MUTE_EFFECTIVE &&
         clock < TWX_DIAG_AUDIO_VOLUME_RESTORE_EFFECTIVE)) {
        return 0u;
    }
    return ((clock - oscillator_start) /
            TWX_DIAG_AUDIO_TRANSITION_SPACING) %
                       2u ==
                   0u
               ? 15u
               : 0u;
}

static int verify_samples(const twx_av_sample *samples,
                          size_t count,
                          size_t first_clock,
                          int variant,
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
                ? expected_level(clock, variant, 0u)
                : 0u;
        const uint8_t expected_1 =
            (channels & (uint32_t)TWX_CAPTURE_AUDIO) != 0u
                ? expected_level(clock, variant, 1u)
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
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE], int variant)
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
                        variant, (uint32_t)TWX_CAPTURE_AUDIO) &&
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
                         size_t count)
{
    twx_machine *machine = create_loaded(image);
    int ok;

    if (machine == NULL) {
        return 0;
    }
    memset(samples, 0xa5, count * sizeof(*samples));
    ok = advance_capture(machine, count, channels, samples, count, count,
                         TWX_STOP_BUDGET_EXHAUSTED) &&
         verify_samples(samples, count, 0u, variant, channels) &&
         verify_marker(machine, variant);
    twx_machine_destroy(machine);
    return ok;
}

static const size_t split_ends[] = {
    1u, 65u, 66u, 83u, 84u, 98u, 99u, 113u, 114u, 115u,
    227u, 228u, 239u, 240u, 254u, 255u, 341u, 342u, 3647u,
    3648u, 3761u, 3762u, 7295u, 7296u, 16073u, 16074u,
    17099u, 17100u, AUDIO_TEST_CLOCKS
};

static int capture_split(twx_machine *machine,
                         twx_av_sample *samples,
                         int variant)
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
            !verify_samples(&samples[start], length, start, variant,
                            (uint32_t)TWX_CAPTURE_AUDIO)) {
            return 0;
        }
        start = end;
    }
    return start == AUDIO_TEST_CLOCKS;
}

static void build_unsupported_audio(uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                                    uint8_t control,
                                    uint8_t volume)
{
    static const uint8_t nops[9] = {
        0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau, 0xeau
    };
    const uint8_t program[] = {
        0xa9u, control, 0x85u, 0x15u, /* AUDC0 */
        0xa9u, volume, 0x85u, 0x19u  /* AUDV0 */
    };
    size_t offset = 0u;
    uint16_t loop_address;

    memset(image, 0xeau, TWX_DIAG_FIXTURE_SIZE);
    memcpy(&image[offset], program, sizeof(program));
    offset += sizeof(program);
    memcpy(&image[offset], nops, sizeof(nops));
    offset += sizeof(nops);
    image[offset++] = 0x85u;
    image[offset++] = 0x80u; /* must not reach this store at edge 114 */
    loop_address = (uint16_t)(0xf000u + offset);
    image[offset++] = 0x4cu;
    image[offset++] = (uint8_t)(loop_address & 0x00ffu);
    image[offset++] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}


/* A zero volume mutes the channel regardless of control: no stop, no audio. */
static int verify_silent_unsupported(twx_profile_id profile, uint8_t control,
                                     uint8_t volume)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_machine *machine;
    const twx_input input = {0};
    const uint32_t channels = (uint32_t)TWX_CAPTURE_VIDEO |
                              (uint32_t)TWX_CAPTURE_AUDIO;
    uint64_t remaining = AUDIO_TEST_CLOCKS;
    twx_av_sample samples[1024];
    int ok = 1;

    build_unsupported_audio(image, control, volume);
    machine = create_loaded_profile(profile, image);
    if (machine == NULL) {
        return 0;
    }
    while (remaining > 0u && ok) {
        twx_output_buffers output;
        twx_advance_result result;
        uint64_t budget = remaining < 1024u ? remaining : 1024u;
        size_t i;
        memset(&result, 0, sizeof(result));
        output = (twx_output_buffers){samples, 1024u, channels};
        if (twx_machine_advance(machine, &input, budget, &output, &result) !=
                TWX_OK ||
            result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
            ok = 0;
            break;
        }
        for (i = 0u; i < result.samples_written; ++i) {
            if (samples[i].audio_channel_0 != 0u ||
                samples[i].audio_channel_1 != 0u) {
                ok = 0;
            }
        }
        remaining -= result.consumed_color_clocks;
    }
    twx_machine_destroy(machine);
    return ok;
}

static int verify_unsupported_prefix(twx_profile_id profile,
                                     uint8_t control,
                                     uint8_t volume,
                                     int split, int no_capture)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_machine *machine;
    twx_output_buffers output;
    twx_advance_result result;
    const twx_input input = {0};
    const uint32_t channels = (uint32_t)TWX_CAPTURE_VIDEO |
                              (uint32_t)TWX_CAPTURE_AUDIO;
    twx_av_sample prefix[AUDIO_UNSUPPORTED_EDGE];
    twx_av_sample edge_sample[1];
    twx_av_sample sentinel[1];
    uint8_t marker = 0xffu;
    twx_status status;
    int ok = 0;

    build_unsupported_audio(image, control, volume);
    machine = create_loaded_profile(profile, image);
    if (machine == NULL) {
        return 0;
    }
    memset(prefix, 0xa5, sizeof(prefix));
    if (split) {
        output = (twx_output_buffers){prefix, AUDIO_UNSUPPORTED_EDGE - 1u,
                                      channels};
        status = twx_machine_advance(machine, &input,
                                     AUDIO_UNSUPPORTED_EDGE - 1u, &output,
                                     &result);
        if (status != TWX_OK ||
            result.consumed_color_clocks != AUDIO_UNSUPPORTED_EDGE - 1u ||
            result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
            result.valid_channels != channels ||
            result.samples_written != AUDIO_UNSUPPORTED_EDGE - 1u) {
            goto done;
        }
        output = (twx_output_buffers){edge_sample, 1u, channels};
        status = twx_machine_advance(machine, &input, 1u, &output, &result);
        if (status != TWX_OK || result.requested_color_clocks != 1u ||
            result.consumed_color_clocks != 1u ||
            result.guest_color_clock_after != AUDIO_UNSUPPORTED_EDGE ||
            result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
            result.valid_channels != channels || result.samples_written != 1u ||
            edge_sample[0].audio_channel_0 != 0u ||
            edge_sample[0].audio_channel_1 != 0u) {
            goto done;
        }
    } else {
        output = (twx_output_buffers){NULL, 0u, 0u};
        status = twx_machine_advance(machine, &input, AUDIO_UNKNOWN_STOP_BUDGET,
                                     &output, &result);
        if (status != TWX_OK ||
            result.requested_color_clocks != AUDIO_UNKNOWN_STOP_BUDGET ||
            result.consumed_color_clocks != AUDIO_UNSUPPORTED_EDGE ||
            result.guest_color_clock_after != AUDIO_UNSUPPORTED_EDGE ||
            result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
            result.valid_channels != 0u || result.samples_written != 0u) {
            goto done;
        }
    }

    output = (twx_output_buffers){NULL, 0u, 0u};
    status = twx_machine_advance(machine, &input, 1u, &output, &result);
    if (status != TWX_OK || result.consumed_color_clocks != 0u ||
        result.guest_color_clock_after != AUDIO_UNSUPPORTED_EDGE ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        result.valid_channels != 0u || result.samples_written != 0u ||
        twx_machine_read_riot_ram(machine, 0u, &marker, 1u) != TWX_OK ||
        marker != 0u) {
        goto done;
    }

    memset(sentinel, 0xa5, sizeof(sentinel));
    output = (twx_output_buffers){sentinel, 1u,
                                  (uint32_t)TWX_CAPTURE_AUDIO};
    status = twx_machine_advance(machine, &input, 1u, &output, &result);
    if (status != TWX_OK || result.consumed_color_clocks != 0u ||
        result.valid_channels != (uint32_t)TWX_CAPTURE_AUDIO ||
        result.samples_written != 0u ||
        ((const uint8_t *)sentinel)[0] != 0xa5u) {
        goto done;
    }
    if (split) {
        size_t index;
        for (index = 0u; index < AUDIO_UNSUPPORTED_EDGE - 1u; index++) {
            const uint8_t flags =
                index % TWX_DIAG_TIMER_COLOR_CLOCKS_PER_LINE <
                        TWX_DIAG_TIMER_HBLANK_CLOCKS
                    ? (uint8_t)TWX_VIDEO_HBLANK
                    : 0u;
            if (prefix[index].color_code != 0u ||
                prefix[index].video_flags != flags ||
                prefix[index].audio_channel_0 != 0u ||
                prefix[index].audio_channel_1 != 0u) {
                goto done;
            }
        }
    }
    ok = 1;

done:
    if (!ok) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: unsupported mode %u volume %u split=%d no_capture=%d\n",
                      (unsigned int)control, (unsigned int)volume, split,
                      no_capture);
    }
    twx_machine_destroy(machine);
    return ok;
}

int main(void)
{
    const char *directory = getenv("TWX_DIAGNOSTIC_PROBE_DIR");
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
    twx_advance_result result;
    const twx_input input = {0};
    const char *failed_at = "audio fixture inputs";
    int ok = 0;

    (void)printf("1..1\n");
    if (directory == NULL ||
        !read_image(directory, "audio.bin", fixtures.base) ||
        !read_image(directory, "audio-variant.bin", fixtures.variant) ||
        memcmp(fixtures.base, fixtures.variant, sizeof(fixtures.base)) == 0) {
        (void)fprintf(stderr, "ORACLE_INPUT_INVALID: audio fixtures unavailable\n");
        goto done;
    }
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
        !verify_samples(base_whole, AUDIO_TEST_CLOCKS, 0u, 0,
                        (uint32_t)TWX_CAPTURE_AUDIO) ||
        !verify_marker(machine, 0)) {
        goto done;
    }
    if (twx_machine_reset(machine) != TWX_OK ||
        !advance_capture(machine, AUDIO_TEST_CLOCKS,
                         (uint32_t)TWX_CAPTURE_AUDIO, base_reset,
                         AUDIO_TEST_CLOCKS, AUDIO_TEST_CLOCKS,
                         TWX_STOP_BUDGET_EXHAUSTED) ||
        !verify_samples(base_reset, AUDIO_TEST_CLOCKS, 0u, 0,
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
                       AUDIO_TEST_CLOCKS) ||
        !verify_guest_input_observations(fixtures.base, 0) ||
        !verify_guest_input_observations(fixtures.variant, 1)) {
        goto done;
    }
    failed_at = "split base waveform";
    base_machine = create_loaded(fixtures.base);
    variant_machine = create_loaded(fixtures.variant);
    if (base_machine == NULL || variant_machine == NULL ||
        !capture_split(base_machine, split_output, 0) ||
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
                        (uint32_t)TWX_CAPTURE_AUDIO) ||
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
                                (uint32_t)TWX_CAPTURE_AUDIO) ||
                !verify_samples(&interleaved_variant[start], length, start, 1,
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
        !verify_samples(video_only, 512u, 0u, 0,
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
        !verify_samples(later_audio, 256u, 333u, 0,
                        (uint32_t)TWX_CAPTURE_AUDIO)) {
        goto done;
    }
    twx_machine_destroy(machine);
    machine = NULL;

    failed_at = "Color poly4/poly9 literal sequences and periods";
    if (!verify_color_poly_sequences()) {
        goto done;
    }

    failed_at = "Color timed writes and source AUDF masks";
    if (!verify_color_edge_masks()) {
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

    failed_at = "unsupported audio stop prefixes";
    if (!verify_unsupported_prefix(TWX_PROFILE_NTSC_DIAGNOSTIC, 0u, 1u,
                                   1, 0) ||
        !verify_unsupported_prefix(TWX_PROFILE_NTSC_COLOR, 5u, 8u, 1, 0)) {
        goto done;
    }

    failed_at = "zero-volume mute for unsupported controls";
    if (!verify_silent_unsupported(TWX_PROFILE_NTSC_COLOR, 5u, 0u) ||
        !verify_silent_unsupported(TWX_PROFILE_NTSC_COLOR, 2u, 0u) ||
        !verify_silent_unsupported(TWX_PROFILE_NTSC_DIAGNOSTIC, 1u, 0u)) {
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
