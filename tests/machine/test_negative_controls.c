#include "twentysixhundo/twentysixhundo.h"
#include "diagnostic_expectations.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>

static bool load_image(const char *path, uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    FILE *file = fopen(path, "rb");
    size_t read_count;
    int extra;
    bool ok;

    if (file == NULL) {
        return false;
    }
    read_count = fread(image, 1u, TWX_DIAG_FIXTURE_SIZE, file);
    extra = fgetc(file);
    ok = read_count == TWX_DIAG_FIXTURE_SIZE && extra == EOF;
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok;
}

static bool begin_machine(twx_machine **machine,
                          const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) != TWX_OK ||
        *machine == NULL) {
        return false;
    }
    if (twx_machine_load_cartridge(*machine, TWX_CART_UNBANKED_4K, image,
                                   TWX_DIAG_FIXTURE_SIZE) != TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
        return false;
    }
    return true;
}

static twx_status advance_video(twx_machine *machine,
                               uint64_t clocks,
                               twx_av_sample *samples,
                               size_t capacity,
                               twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, capacity, (uint32_t)TWX_CAPTURE_VIDEO
    };
    return twx_machine_advance(machine, &input, clocks, &output, result);
}

static twx_status advance_without_capture(twx_machine *machine,
                                          uint64_t clocks,
                                          twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    return twx_machine_advance(machine, &input, clocks, &output, result);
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

static bool run_fixture(const uint8_t image[TWX_DIAG_FIXTURE_SIZE],
                       twx_machine **machine,
                       twx_advance_result *result,
                       twx_av_sample samples[TWX_DIAG_CAPTURE_CLOCKS],
                       uint8_t *marker)
{
    if (!begin_machine(machine, image) ||
        advance_video(*machine, TWX_DIAG_CAPTURE_CLOCKS, samples,
                      TWX_DIAG_CAPTURE_CLOCKS, result) != TWX_OK ||
        result->stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result->consumed_color_clocks != TWX_DIAG_CAPTURE_CLOCKS ||
        result->samples_written != TWX_DIAG_CAPTURE_CLOCKS ||
        twx_machine_read_riot_ram(*machine, TWX_DIAG_BOOT_RAM_OFFSET,
                                  marker, 1u) != TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
        return false;
    }
    return true;
}

static bool test_wrong_marker_oracle(const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_machine *machine = NULL;
    twx_advance_result result;
    twx_av_sample samples[TWX_DIAG_CAPTURE_CLOCKS];
    uint8_t marker = 0u;
    const uint8_t wrong_expected = (uint8_t)(TWX_DIAG_BOOT_MARKER ^ 0xffu);
    const bool ok = run_fixture(image, &machine, &result, samples, &marker) &&
                    marker == TWX_DIAG_BOOT_MARKER &&
                    marker != wrong_expected;
    twx_machine_destroy(machine);
    if (ok) {
        (void)printf("# ORACLE_MISMATCH: wrong marker $%02X rejected; actual $%02X\n",
                     wrong_expected, marker);
    }
    return ok;
}

static bool test_wrong_raster_oracle(const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_machine *machine = NULL;
    twx_advance_result result;
    twx_av_sample samples[TWX_DIAG_CAPTURE_CLOCKS];
    uint8_t marker = 0u;
    const uint8_t wrong_expected = (uint8_t)(TWX_DIAG_BOOT_RAW_COLOR ^ 1u);
    const bool ok = run_fixture(image, &machine, &result, samples, &marker) &&
                    samples[TWX_DIAG_RAW_COLOR_SAMPLE].color_code ==
                        TWX_DIAG_BOOT_RAW_COLOR &&
                    samples[TWX_DIAG_RAW_COLOR_SAMPLE].color_code !=
                        wrong_expected;
    twx_machine_destroy(machine);
    if (ok) {
        (void)printf("# ORACLE_MISMATCH: wrong raster $%02X rejected; actual $%02X\n",
                     wrong_expected,
                     samples[TWX_DIAG_RAW_COLOR_SAMPLE].color_code);
    }
    return ok;
}

static bool test_malformed_image_preserves_session(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    twx_advance_result result;
    twx_advance_result ignored;
    twx_advance_result subject_result;
    twx_advance_result control_result;
    twx_av_sample subject_samples[TWX_DIAG_CAPTURE_CLOCKS];
    twx_av_sample control_samples[TWX_DIAG_CAPTURE_CLOCKS];
    uint8_t subject_ram = 0u;
    uint8_t control_ram = 0u;
    bool ok = begin_machine(&subject, image) && begin_machine(&control, image);

    if (ok) {
        ok = advance_without_capture(subject, 17u, &result) == TWX_OK &&
             advance_without_capture(control, 17u, &ignored) == TWX_OK &&
             twx_machine_load_cartridge(subject, TWX_CART_UNBANKED_4K, image,
                                        TWX_DIAG_FIXTURE_SIZE - 1u) ==
                 TWX_INVALID_IMAGE_SIZE &&
             advance_video(subject, TWX_DIAG_CAPTURE_CLOCKS, subject_samples,
                           TWX_DIAG_CAPTURE_CLOCKS, &subject_result) == TWX_OK &&
             advance_video(control, TWX_DIAG_CAPTURE_CLOCKS, control_samples,
                           TWX_DIAG_CAPTURE_CLOCKS, &control_result) == TWX_OK &&
             same_result(&subject_result, &control_result) &&
             memcmp(subject_samples, control_samples,
                    sizeof(subject_samples)) == 0 &&
             twx_machine_read_riot_ram(subject, TWX_DIAG_BOOT_RAM_OFFSET,
                                       &subject_ram, 1u) == TWX_OK &&
             twx_machine_read_riot_ram(control, TWX_DIAG_BOOT_RAM_OFFSET,
                                       &control_ram, 1u) == TWX_OK &&
             subject_ram == control_ram;
    }
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    if (ok) {
        (void)puts("# MALFORMED_IMAGE: refused and preserved machine continuation");
    }
    return ok;
}

static bool test_unsupported_instruction_stops_truthfully(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    uint8_t unsupported[TWX_DIAG_FIXTURE_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result;
    twx_av_sample samples[TWX_DIAG_CAPTURE_CLOCKS];
    uint8_t marker = 0u;
    bool ok;

    memcpy(unsupported, image, sizeof(unsupported));
    unsupported[0x008u] = 0x4cu;
    unsupported[0x009u] = 0x0bu;
    unsupported[0x00au] = 0xf0u;
    unsupported[0x00bu] = 0x02u;
    ok = begin_machine(&machine, unsupported) &&
         advance_video(machine, TWX_DIAG_CAPTURE_CLOCKS, samples,
                       TWX_DIAG_CAPTURE_CLOCKS, &result) == TWX_OK &&
         result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION &&
         result.consumed_color_clocks > 0u &&
         result.consumed_color_clocks < TWX_DIAG_CAPTURE_CLOCKS &&
         result.samples_written == result.consumed_color_clocks &&
         twx_machine_read_riot_ram(machine, TWX_DIAG_BOOT_RAM_OFFSET,
                                   &marker, 1u) == TWX_OK &&
         marker == TWX_DIAG_BOOT_MARKER;
    twx_machine_destroy(machine);
    if (ok) {
        (void)puts("# UNSUPPORTED_EXECUTION: stop and output prefix remain explicit");
    }
    return ok;
}

static bool test_missing_capture_refusal_preserves_state(
    const uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    twx_advance_result result;
    twx_advance_result ignored;
    twx_advance_result sentinel;
    twx_advance_result subject_result;
    twx_advance_result control_result;
    twx_output_buffers output = {NULL, 0u, (uint32_t)TWX_CAPTURE_VIDEO};
    twx_output_buffers output_copy = output;
    twx_av_sample subject_samples[TWX_DIAG_CAPTURE_CLOCKS];
    twx_av_sample control_samples[TWX_DIAG_CAPTURE_CLOCKS];
    const twx_input input = {0};
    bool ok = begin_machine(&subject, image) && begin_machine(&control, image);

    memset(&sentinel, 0xa5, sizeof(sentinel));
    subject_result = sentinel;
    if (ok) {
        ok = advance_without_capture(subject, 17u, &result) == TWX_OK &&
             advance_without_capture(control, 17u, &ignored) == TWX_OK &&
             twx_machine_advance(subject, &input, TWX_DIAG_CAPTURE_CLOCKS,
                                 &output, &subject_result) ==
                 TWX_INVALID_ARGUMENT &&
             memcmp(&subject_result, &sentinel, sizeof(sentinel)) == 0 &&
             memcmp(&output, &output_copy, sizeof(output)) == 0 &&
             advance_video(subject, TWX_DIAG_CAPTURE_CLOCKS, subject_samples,
                           TWX_DIAG_CAPTURE_CLOCKS, &subject_result) == TWX_OK &&
             advance_video(control, TWX_DIAG_CAPTURE_CLOCKS, control_samples,
                           TWX_DIAG_CAPTURE_CLOCKS, &control_result) == TWX_OK &&
             same_result(&subject_result, &control_result) &&
             memcmp(subject_samples, control_samples,
                    sizeof(subject_samples)) == 0;
    }
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    if (ok) {
        (void)puts("# MISSING_CAPTURE: refused and preserved result, request, and continuation");
    }
    return ok;
}

static bool test_wrong_audio_expectation(void)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample samples[180u];
    twx_machine *machine = NULL;
    twx_advance_result result;
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, 180u, (uint32_t)TWX_CAPTURE_AUDIO
    };
    size_t index = 0u;
    uint16_t loop_address;
    const uint8_t independently_expected = 14u;
    bool ok;

    /* Source-authored guest timing: reset takes seven CPU cycles; the three
     * immediate store sequences make AUDC/AUDF/AUDV effective at reference
     * edge 114. Sampling occurs before the tick, so the first high sample is
     * 115. This is the selected model schedule, not hardware qualification. */
    memset(image, 0xeau, sizeof(image));
    image[index++] = 0xa9u; image[index++] = 0x04u; /* LDA #4 */
    image[index++] = 0x85u; image[index++] = 0x15u; /* STA AUDC0 */
    image[index++] = 0xa9u; image[index++] = 0x1fu; /* LDA #31 */
    image[index++] = 0x85u; image[index++] = 0x17u; /* STA AUDF0 */
    image[index++] = 0xa9u; image[index++] = 0x0fu; /* LDA #15 */
    image[index++] = 0x85u; image[index++] = 0x19u; /* STA AUDV0 */
    loop_address = (uint16_t)(0xf000u + index);
    image[index++] = 0x4cu; /* JMP to hold pure tone */
    image[index++] = (uint8_t)(loop_address & 0xffu);
    image[index++] = (uint8_t)(loop_address >> 8);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;

    ok = begin_machine(&machine, image) &&
         twx_machine_advance(machine, &input, 180u, &output, &result) ==
             TWX_OK &&
         result.requested_color_clocks == 180u &&
         result.consumed_color_clocks == 180u &&
         result.guest_color_clock_after == 180u &&
         result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
         result.valid_channels == (uint32_t)TWX_CAPTURE_AUDIO &&
         result.samples_written == 180u &&
         samples[115u].audio_channel_0 == 15u &&
         samples[115u].audio_channel_1 == 0u &&
         samples[115u].audio_channel_0 != independently_expected;
    twx_machine_destroy(machine);
    if (ok) {
        (void)printf("ORACLE_MISMATCH: wrong audio expectation at sample 115; expected %u, observed 15\n",
                     (unsigned int)independently_expected);
    }
    return ok;
}

static bool test_unsupported_audio_prefix(void)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample samples[228u];
    twx_machine *machine = NULL;
    twx_advance_result result;
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, 228u, (uint32_t)TWX_CAPTURE_AUDIO
    };
    size_t index = 0u;
    uint16_t loop_address;
    bool ok;

    memset(image, 0xeau, sizeof(image));
    image[index++] = 0xa9u; image[index++] = 0x01u; /* Unsupported AUDC. */
    image[index++] = 0x85u; image[index++] = 0x15u;
    image[index++] = 0xa9u; image[index++] = 0x08u; /* Nonzero AUDV0. */
    image[index++] = 0x85u; image[index++] = 0x19u;
    loop_address = (uint16_t)(0xf000u + index);
    image[index++] = 0x4cu;
    image[index++] = (uint8_t)(loop_address & 0xffu);
    image[index++] = (uint8_t)(loop_address >> 8);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
    memset(samples, 0xa5, sizeof(samples));

    ok = begin_machine(&machine, image) &&
         twx_machine_advance(machine, &input, 228u, &output, &result) ==
             TWX_OK &&
         result.requested_color_clocks == 228u &&
         result.consumed_color_clocks == 114u &&
         result.guest_color_clock_after == 114u &&
         result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION &&
         result.valid_channels == (uint32_t)TWX_CAPTURE_AUDIO &&
         result.samples_written == 114u &&
         samples[113u].audio_channel_0 == 0u &&
         samples[114u].audio_channel_0 == 0xa5u;
    twx_machine_destroy(machine);
    return ok;
}

static bool test_no_sync_guest_budget(void)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    twx_av_sample samples[228u];
    twx_machine *machine = NULL;
    twx_advance_result result;
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, 228u,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    bool ok;

    memset(image, 0xeau, sizeof(image));
    image[0] = 0x4cu;
    image[1] = 0x00u;
    image[2] = 0xf0u;
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
    ok = begin_machine(&machine, image) &&
         twx_machine_advance(machine, &input, 228u, &output, &result) ==
             TWX_OK &&
         result.requested_color_clocks == 228u &&
         result.consumed_color_clocks == 228u &&
         result.guest_color_clock_after == 228u &&
         result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
         result.valid_channels == output.requested_channels &&
         result.samples_written == 228u &&
         result.observed_frame_boundaries == 0u;
    twx_machine_destroy(machine);
    return ok;
}

static int run_named_control(const char *name, const char *image_path)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];

    if (strcmp(name, "harness-nonzero") == 0) {
        (void)puts("HARNESS_FAILURE: deliberate child returned nonzero");
        return 42;
    }
    if (strcmp(name, "crash") == 0) {
        (void)raise(SIGABRT);
        return 43;
    }
    if (strcmp(name, "wrong-audio") == 0) {
        return test_wrong_audio_expectation() ? 3 : 44;
    }
    if (image_path == NULL || !load_image(image_path, image)) {
        (void)puts("HARNESS_FAILURE: control fixture could not be loaded");
        return 2;
    }
    if (strcmp(name, "wrong-ram") == 0) {
        return test_wrong_marker_oracle(image) ? 3 : 44;
    }
    if (strcmp(name, "wrong-raster") == 0) {
        return test_wrong_raster_oracle(image) ? 3 : 44;
    }
    if (strcmp(name, "missing-output") == 0) {
        twx_machine *machine = NULL;
        twx_advance_result result;
        twx_advance_result result_copy;
        twx_input input = {0};
        twx_output_buffers output = {
            NULL, 0u, (uint32_t)TWX_CAPTURE_VIDEO
        };
        bool ok;
        memset(&result, 0xa5, sizeof(result));
        memcpy(&result_copy, &result, sizeof(result));
        ok = begin_machine(&machine, image) &&
             twx_machine_advance(machine, &input, 32u, &output, &result) ==
                 TWX_INVALID_ARGUMENT &&
             memcmp(&result, &result_copy, sizeof(result)) == 0;
        twx_machine_destroy(machine);
        if (ok) {
            (void)puts("MISSING_OUTPUT: capture request refused before result mutation");
            return 4;
        }
        return 44;
    }
    if (strcmp(name, "malformed-content") == 0) {
        twx_machine *machine = NULL;
        bool ok = begin_machine(&machine, image) &&
                  twx_machine_load_cartridge(
                      machine, TWX_CART_UNBANKED_4K, image,
                      TWX_DIAG_FIXTURE_SIZE - 1u) == TWX_INVALID_IMAGE_SIZE;
        twx_machine_destroy(machine);
        if (ok) {
            (void)puts("MALFORMED_CONTENT: truncated image returned TWX_INVALID_IMAGE_SIZE");
            return 5;
        }
        return 44;
    }
    if (strcmp(name, "unsupported-opcode") == 0) {
        if (test_unsupported_instruction_stops_truthfully(image)) {
            (void)puts("GUEST_UNSUPPORTED_OPCODE: explicit stopped prefix");
            return 6;
        }
        return 44;
    }
    if (strcmp(name, "unsupported-audio") == 0) {
        if (test_unsupported_audio_prefix()) {
            (void)puts("GUEST_UNSUPPORTED_AUDIO: stop at next reference edge with a 114-sample prefix");
            return 7;
        }
        return 44;
    }
    if (strcmp(name, "no-sync") == 0) {
        if (test_no_sync_guest_budget()) {
            (void)puts("GUEST_BUDGET_EXHAUSTED: named no-sync case returned at its exact guest budget");
            return 8;
        }
        return 44;
    }
    (void)puts("CONTROL_INVALID: unknown negative-control case");
    return 64;
}

static int report_case(unsigned number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
    if (!passed) {
        (void)printf("# ORACLE_MISMATCH: negative control %s failed\n", name);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    unsigned failures = 0u;

    if (argc == 3 && strcmp(argv[1], "--wrong-oracle") == 0) {
        twx_machine *machine = NULL;
        twx_advance_result result;
        twx_av_sample samples[TWX_DIAG_CAPTURE_CLOCKS];
        uint8_t marker = 0u;
        const uint8_t wrong_expected = (uint8_t)(TWX_DIAG_BOOT_MARKER ^ 0xffu);
        if (!load_image(argv[2], image) ||
            !run_fixture(image, &machine, &result, samples, &marker)) {
            twx_machine_destroy(machine);
            (void)puts("HARNESS_FAILURE: wrong-oracle fixture could not run");
            return 2;
        }
        twx_machine_destroy(machine);
        if (marker == wrong_expected) {
            (void)puts("ORACLE_UNEXPECTED_MATCH: wrong marker matched guest output");
            return 0;
        }
        (void)printf("ORACLE_MISMATCH: expected $%02X, observed $%02X\n",
                     wrong_expected, marker);
        return 1;
    }
    if (argc == 4 && strcmp(argv[1], "--control") == 0) {
        return run_named_control(argv[2], argv[3]);
    }
    if (argc == 3 && strcmp(argv[1], "--control") == 0) {
        return run_named_control(argv[2], NULL);
    }
    if (argc != 2 || !load_image(argv[1], image)) {
        (void)fprintf(stderr,
                      "usage: test_negative_controls <diagnostic-image>\n");
        return 2;
    }

    (void)puts("1..5");
    failures += (unsigned)report_case(1u, "wrong marker oracle",
                                      test_wrong_marker_oracle(image) != false);
    failures += (unsigned)report_case(2u, "wrong raster oracle",
                                      test_wrong_raster_oracle(image) != false);
    failures += (unsigned)report_case(3u, "malformed image refusal",
                                      test_malformed_image_preserves_session(image) != false);
    failures += (unsigned)report_case(4u, "unsupported instruction stop",
                                      test_unsupported_instruction_stops_truthfully(image) != false);
    failures += (unsigned)report_case(5u, "missing capture refusal",
                                      test_missing_capture_refusal_preserves_state(image) != false);
    return failures == 0u ? 0 : 1;
}
