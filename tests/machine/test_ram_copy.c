#include "twentysixhundo/twentysixhundo.h"

#include <stdio.h>
#include <string.h>

#define ROM_SIZE 4096u
#define TAP_TEST_COUNT 3u

static void build_ram_probe(uint8_t image[ROM_SIZE])
{
    static const uint8_t code[] = {
        0xa9u, 0xa5u, 0x85u, 0x80u, /* LDA #$A5; STA RAM[0] */
        0xa9u, 0x3cu, 0x85u, 0xffu, /* LDA #$3C; STA RAM[127] */
        0x4cu, 0x08u, 0xf0u        /* JMP to the loop */
    };

    memset(image, 0xeau, ROM_SIZE);
    memcpy(image, code, sizeof(code));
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

static bool advance(twx_machine *machine,
                    uint64_t clocks,
                    twx_av_sample *samples,
                    size_t capacity,
                    twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {samples, capacity,
                                 samples == NULL ? 0u :
                                     (uint32_t)TWX_CAPTURE_VIDEO};
    return twx_machine_advance(machine, &input, clocks, &output, result) ==
           TWX_OK;
}

static bool test_copy_bounds_and_expected_ram(void)
{
    uint8_t image[ROM_SIZE];
    uint8_t ram[128];
    uint8_t tail;
    twx_machine *machine = NULL;
    twx_advance_result result;
    bool ok;
    size_t i;

    build_ram_probe(image);
    ok = begin_machine(&machine, image) && advance(machine, 300u, NULL, 0u,
                                                   &result) &&
         result.consumed_color_clocks == 300u &&
         twx_machine_read_riot_ram(machine, 0u, ram, sizeof(ram)) == TWX_OK &&
         twx_machine_read_riot_ram(machine, 127u, &tail, 1u) == TWX_OK &&
         tail == 0x3cu && ram[0] == 0xa5u && ram[127] == 0x3cu &&
         twx_machine_read_riot_ram(machine, 0u, NULL, 0u) == TWX_OK &&
         twx_machine_read_riot_ram(machine, 128u, NULL, 0u) == TWX_OK;
    for (i = 1u; ok && i < 127u; ++i) {
        ok = ram[i] == 0u;
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool test_invalid_ranges_preserve_destination(void)
{
    uint8_t image[ROM_SIZE];
    uint8_t destination[132];
    uint8_t before[132];
    twx_machine *machine = NULL;
    bool ok;

    build_ram_probe(image);
    memset(destination, 0xa5, sizeof(destination));
    memcpy(before, destination, sizeof(before));
    ok = begin_machine(&machine, image) &&
         twx_machine_read_riot_ram(machine, 127u, destination, 2u) ==
             TWX_INVALID_ARGUMENT &&
         memcmp(destination, before, sizeof(destination)) == 0 &&
         twx_machine_read_riot_ram(machine, 128u, destination, 1u) ==
             TWX_INVALID_ARGUMENT &&
         memcmp(destination, before, sizeof(destination)) == 0 &&
         twx_machine_read_riot_ram(machine, 129u, NULL, 0u) ==
             TWX_INVALID_ARGUMENT &&
         twx_machine_read_riot_ram(machine, SIZE_MAX, NULL, 0u) ==
             TWX_INVALID_ARGUMENT &&
         twx_machine_read_riot_ram(machine, 0u, destination, 129u) ==
             TWX_INVALID_ARGUMENT &&
         memcmp(destination, before, sizeof(destination)) == 0 &&
         twx_machine_read_riot_ram(machine, 0u, destination, SIZE_MAX) ==
             TWX_INVALID_ARGUMENT &&
         memcmp(destination, before, sizeof(destination)) == 0 &&
         twx_machine_read_riot_ram(machine, 0u, NULL, 1u) ==
             TWX_INVALID_ARGUMENT &&
         twx_machine_read_riot_ram(NULL, 0u, destination, 1u) ==
             TWX_INVALID_ARGUMENT;
    twx_machine_destroy(machine);
    return ok;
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

static bool test_reads_are_side_effect_free(void)
{
    uint8_t image[ROM_SIZE];
    uint8_t ram[128];
    uint8_t subject_ram[128];
    uint8_t control_ram[128];
    twx_av_sample subject_samples[120];
    twx_av_sample control_samples[120];
    twx_advance_result subject_result;
    twx_advance_result control_result;
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    const twx_input input = {0};
    twx_output_buffers no_output = {NULL, 0u, 0u};
    bool ok;
    size_t i;

    build_ram_probe(image);
    ok = begin_machine(&subject, image) && begin_machine(&control, image) &&
         twx_machine_advance(subject, &input, 37u, &no_output,
                             &subject_result) == TWX_OK &&
         twx_machine_advance(control, &input, 37u, &no_output,
                             &control_result) == TWX_OK;
    for (i = 0u; ok && i < 32u; ++i) {
        ok = twx_machine_read_riot_ram(subject, 0u, ram, sizeof(ram)) ==
                 TWX_OK &&
             twx_machine_read_riot_ram(subject, 0u, subject_ram,
                                       sizeof(subject_ram)) == TWX_OK &&
             memcmp(ram, subject_ram, sizeof(ram)) == 0;
    }
    ok = ok && advance(subject, 120u, subject_samples, 120u,
                       &subject_result) &&
         advance(control, 120u, control_samples, 120u, &control_result) &&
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
    return ok;
}

static void tap_result(unsigned int number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
}

int main(void)
{
    const bool bounds = test_copy_bounds_and_expected_ram();
    const bool invalid = test_invalid_ranges_preserve_destination();
    const bool side_effects = test_reads_are_side_effect_free();
    const unsigned int failed = (!bounds ? 1u : 0u) +
                                (!invalid ? 1u : 0u) +
                                (!side_effects ? 1u : 0u);

    (void)printf("1..%u\n", TAP_TEST_COUNT);
    tap_result(1u, "bounded_ram_copy_returns_guest_written_offsets", bounds);
    tap_result(2u, "invalid_ranges_preserve_destination_and_avoid_overflow",
               invalid);
    tap_result(3u, "repeated_ram_reads_do_not_advance_machine", side_effects);
    return failed == 0u ? 0 : 1;
}
