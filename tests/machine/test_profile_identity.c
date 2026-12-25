/* Phase 57: profile identity and capability refactor byte-identity lane.
 *
 * The positive mode pins the five pre-refactor NTSC values (frame hash,
 * native-index hash, PCM hash, 562-byte snapshot hash and the three exact work
 * counters) so the capability refactor is proven behaviour-neutral. The
 * --observe mode prints the measured values without comparing so the bootstrap
 * capture can paste them in.
 *
 * FNV-1a 64 is the streaming form of the existing palette/savestate helper:
 * offset basis 0xcbf29ce484222325 and prime 0x100000001b3. No second hash
 * algorithm is introduced.
 *
 * The frame-probe stream carries the full A/V plane and the native-index plane;
 * its audio is silent, so the PCM hash also folds the non-silent audio-probe
 * stream (the authored first high is at CC 14,624, inside 60 frames). */

#include "internal/twx_internal.h"
#include "diagnostic_recipe_internal.h"
#include "../fixtures/snapshot_wire_expectations.h"

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FNV_OFFSET UINT64_C(0xcbf29ce484222325)
#define FNV_PRIME UINT64_C(0x100000001b3)

#define IDENTITY_FRAMES 600u
#define IDENTITY_LINES 262u
#define IDENTITY_LINE_CLOCKS 228u
#define AUDIO_STRENGTH_FRAMES 60u

/* Captured on the pre-refactor NTSC path and re-checked by this lane. The lane
 * as committed also exercises the PAL identity, so --observe requires the
 * post-refactor tree. */
#define EXPECTED_FRAME_HASH UINT64_C(7602683869418837571)
#define EXPECTED_NATIVE_HASH UINT64_C(18196259452062719113)
#define EXPECTED_PCM_HASH UINT64_C(15990880932421064153)
#define EXPECTED_SNAPSHOT_HASH UINT64_C(1547194505937469062)
#define EXPECTED_COLOR_CLOCKS UINT64_C(35841600)
#define EXPECTED_CPU_CYCLES UINT64_C(11947200)
#define EXPECTED_BUS_ACCESSES UINT64_C(1276831)
/* Labelled phase-57 baseline: deterministic and re-pinned in Phase 58 when the
 * PAL palette and geometry land. It is a path proof, not a fidelity claim. */
#define EXPECTED_PAL_HASH UINT64_C(11999817139601505856)

typedef struct identity_values {
    uint64_t frame_hash;
    uint64_t native_hash;
    uint64_t pcm_hash;
    uint64_t snapshot_hash;
    uint64_t pal_hash;
    uint64_t color_clocks;
    uint64_t cpu_cycles;
    uint64_t bus_accesses;
} identity_values;

static uint64_t fnv1a_update(uint64_t hash, const void *data, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)data;
    size_t i;

    for (i = 0u; i < size; ++i) {
        hash ^= bytes[i];
        hash *= FNV_PRIME;
    }
    return hash;
}

static int report_failure(const char *lane, const char *reason)
{
    printf("PROFILE_IDENTITY_FAIL: %s\n", reason);
    printf("not ok 1 - %s\n# %s\n", lane, reason);
    return 1;
}

/* Advance one 228-clock line with video capture and fold the full sample plane
 * and the native-index (color_code) plane into their hashes. */
static int advance_capture_line(twx_machine *machine,
                                const twx_input *input,
                                twx_av_sample *samples,
                                uint8_t *codes,
                                uint64_t *frame_hash,
                                uint64_t *native_hash)
{
    twx_output_buffers output;
    twx_advance_result result;
    size_t i;

    output.samples = samples;
    output.capacity_color_clocks = IDENTITY_LINE_CLOCKS;
    output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
    if (twx_machine_advance(machine, input, IDENTITY_LINE_CLOCKS, &output,
                            &result) != TWX_OK) {
        return 0;
    }
    if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
        return 0;
    }
    *frame_hash = fnv1a_update(*frame_hash, samples,
                               result.samples_written * sizeof(twx_av_sample));
    for (i = 0u; i < result.samples_written; ++i) {
        codes[i] = samples[i].color_code;
    }
    *native_hash = fnv1a_update(*native_hash, codes, result.samples_written);
    return 1;
}

static int run_frame_probe(identity_values *values)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_av_sample samples[IDENTITY_LINE_CLOCKS];
    uint8_t codes[IDENTITY_LINE_CLOCKS];
    int16_t pcm[TWX_AUDIO_PCM_CAPACITY];
    uint8_t snapshot[TWX_SNAPSHOT_SIZE];
    uint8_t historical[562];
    twx_machine *machine = NULL;
    twx_input input;
    uint64_t frame_hash = FNV_OFFSET;
    uint64_t native_hash = FNV_OFFSET;
    uint64_t pcm_hash = FNV_OFFSET;
    size_t written = 0u;
    unsigned frame;
    unsigned line;
    int ok = 0;

    memset(&input, 0, sizeof input);
    if (twx_fixture_build_frame_probe(image, sizeof image) != sizeof image) {
        return 0;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        return 0;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof image) != TWX_OK) {
        goto done;
    }
    for (frame = 0u; frame < IDENTITY_FRAMES; ++frame) {
        for (line = 0u; line < IDENTITY_LINES; ++line) {
            size_t count = 0u;

            if (!advance_capture_line(machine, &input, samples, codes,
                                      &frame_hash, &native_hash)) {
                goto done;
            }
            if (twx_machine_audio_read(machine, pcm, TWX_AUDIO_PCM_CAPACITY,
                                       &count, NULL) != TWX_OK) {
                goto done;
            }
            pcm_hash = fnv1a_update(pcm_hash, pcm,
                                    count * sizeof(int16_t));
        }
    }
    if (twx_machine_save_snapshot(machine, snapshot, sizeof snapshot,
                                  &written) != TWX_OK) {
        goto done;
    }
    if (written != 692u || !snapshot65_project(historical, snapshot, 1u)) {
        goto done;
    }
    {
        twx_test_work_stats stats = twx_test_work_query(machine);

        values->color_clocks = stats.color_clocks;
        values->cpu_cycles = stats.cpu_cycles;
        values->bus_accesses = stats.bus_accesses;
    }
    values->frame_hash = frame_hash;
    values->native_hash = native_hash;
    values->pcm_hash = pcm_hash;
    values->snapshot_hash = fnv1a_update(FNV_OFFSET, historical, sizeof historical);
    ok = 1;
done:
    twx_machine_destroy(machine);
    return ok;
}

/* Non-silent PCM stream: the audio-probe guest runs 60 frames so the authored
 * first high at CC 14,624 and its steady state are covered. */
static int run_audio_probe(uint64_t *pcm_hash)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    int16_t pcm[TWX_AUDIO_PCM_CAPACITY];
    twx_machine *machine = NULL;
    twx_input input;
    unsigned frame;
    unsigned line;
    int ok = 0;

    memset(&input, 0, sizeof input);
    if (twx_fixture_build_audio_probe(image, sizeof image) != sizeof image) {
        return 0;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        return 0;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof image) != TWX_OK) {
        goto done;
    }
    for (frame = 0u; frame < AUDIO_STRENGTH_FRAMES; ++frame) {
        for (line = 0u; line < IDENTITY_LINES; ++line) {
            twx_output_buffers output;
            twx_advance_result result;
            size_t count = 0u;

            memset(&output, 0, sizeof output);
            if (twx_machine_advance(machine, &input, IDENTITY_LINE_CLOCKS,
                                    &output, &result) != TWX_OK) {
                goto done;
            }
            if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
                goto done;
            }
            if (twx_machine_audio_read(machine, pcm, TWX_AUDIO_PCM_CAPACITY,
                                       &count, NULL) != TWX_OK) {
                goto done;
            }
            *pcm_hash = fnv1a_update(*pcm_hash, pcm,
                                     count * sizeof(int16_t));
        }
    }
    ok = 1;
done:
    twx_machine_destroy(machine);
    return ok;
}

/* PAL path proof: run the object-probe guest (COLUP0/GRP0 writes exercise the
 * object/colour path) for two 262-line frames and hash the native-index plane.
 * PAL and NTSC Color must agree; Diagnostic must differ. */
static int run_object_probe(twx_profile_id profile, uint64_t *hash)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_av_sample samples[IDENTITY_LINE_CLOCKS];
    uint8_t codes[IDENTITY_LINE_CLOCKS];
    twx_machine *machine = NULL;
    twx_input input;
    uint64_t h = FNV_OFFSET;
    unsigned frame;
    unsigned line;
    int ok = 0;

    memset(&input, 0, sizeof input);
    if (twx_fixture_build_object_probe(image, sizeof image) != sizeof image) {
        return 0;
    }
    if (twx_machine_create(profile, &machine) != TWX_OK) {
        return 0;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof image) != TWX_OK) {
        goto done;
    }
    for (frame = 0u; frame < 2u; ++frame) {
        for (line = 0u; line < IDENTITY_LINES; ++line) {
            twx_output_buffers output;
            twx_advance_result result;
            size_t i;

            output.samples = samples;
            output.capacity_color_clocks = IDENTITY_LINE_CLOCKS;
            output.requested_channels = (uint32_t)TWX_CAPTURE_VIDEO;
            if (twx_machine_advance(machine, &input, IDENTITY_LINE_CLOCKS,
                                    &output, &result) != TWX_OK) {
                goto done;
            }
            if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
                goto done;
            }
            for (i = 0u; i < result.samples_written; ++i) {
                codes[i] = samples[i].color_code;
            }
            h = fnv1a_update(h, codes, result.samples_written);
        }
    }
    *hash = h;
    ok = 1;
done:
    twx_machine_destroy(machine);
    return ok;
}

/* Check the current PAL version 9 record, a valid historical version 7
 * projection, and refusal of both NTSC versions paired with PAL wire 2. */
#define SNAP_VERSION_OFFSET 8u
#define SNAP_PROFILE_OFFSET 16u

static uint16_t read_u16_le(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8u));
}

static uint32_t read_u32_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8u) |
           ((uint32_t)bytes[2] << 16u) | ((uint32_t)bytes[3] << 24u);
}

static int check_pal_snapshot_version7(void)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t snapshot[TWX_SNAPSHOT_SIZE];
    uint8_t interim[562];
    uint8_t current_interim[TWX_SNAPSHOT_SIZE];
    twx_machine *machine = NULL;
    size_t written = 0u;

    if (twx_fixture_build_object_probe(image, sizeof image) != sizeof image) {
        return 1;
    }
    if (twx_machine_create(TWX_PROFILE_PAL_COLOR, &machine) != TWX_OK ||
        machine == NULL) {
        return 1;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof image) != TWX_OK ||
        twx_machine_save_snapshot(machine, snapshot, sizeof snapshot,
                                  &written) != TWX_OK ||
        written != TWX_SNAPSHOT_SIZE) {
        twx_machine_destroy(machine);
        return 1;
    }
    if (written != 692u || read_u16_le(snapshot + SNAP_VERSION_OFFSET) != 9u ||
        read_u32_le(snapshot + SNAP_PROFILE_OFFSET) != 2u ||
        !snapshot65_project(interim, snapshot, 2u) ||
        read_u16_le(interim + SNAP_VERSION_OFFSET) != 7u ||
        twx_snapshot_decode(machine, interim, sizeof interim) !=
            TWX_SNAPSHOT_RESULT_OK) {
        twx_machine_destroy(machine);
        return report_failure("profile_identity", "PAL current or historic snapshot shape moved");
    }
    interim[SNAP_VERSION_OFFSET] = 6u;
    if (twx_snapshot_decode(machine, interim, sizeof interim) !=
            TWX_SNAPSHOT_RESULT_INVALID) {
        twx_machine_destroy(machine);
        return report_failure("profile_identity", "PAL version-6 interim was not refused");
    }
    memcpy(current_interim, snapshot, sizeof current_interim);
    current_interim[SNAP_VERSION_OFFSET] = 8u;
    if (twx_snapshot_decode(machine, current_interim, sizeof current_interim) !=
            TWX_SNAPSHOT_RESULT_INVALID) {
        twx_machine_destroy(machine);
        return report_failure("profile_identity", "PAL version-8 pairing was not refused");
    }
    twx_machine_destroy(machine);
    return 0;
}

static int check_identity(void)
{
    const twx_profile_row *pal = twx_profile_row_find(TWX_PROFILE_PAL_COLOR);
    const twx_profile_row *color =
        twx_profile_row_find(TWX_PROFILE_NTSC_COLOR);
    const twx_profile_row *diag =
        twx_profile_row_find(TWX_PROFILE_NTSC_DIAGNOSTIC);
    twx_profile_info info;
    twx_machine *machine = NULL;

    if (pal == NULL || color == NULL || diag == NULL) {
        return report_failure("profile_identity", "a profile row is missing");
    }
    if (pal->wire != 2u ||
        pal->capabilities != TWX_PROFILE_CAP_COLOR_OBJECTS ||
        pal->audio_step != 528000u ||
        pal->audio_denominator != 39015834u ||
        pal->timing_domain != 1u) {
        return report_failure("profile_identity", "PAL row values are wrong");
    }
    if (color->capabilities != TWX_PROFILE_CAP_COLOR_OBJECTS ||
        diag->capabilities != TWX_PROFILE_CAP_DIAGNOSTIC_PATH) {
        return report_failure("profile_identity",
                              "NTSC capability flags are wrong");
    }
    if (twx_profile_row_find((twx_profile_id)3) != NULL) {
        return report_failure("profile_identity", "id 3 has a profile row");
    }
    if (twx_profile_get(TWX_PROFILE_PAL_COLOR, &info) != TWX_OK ||
        info.id != TWX_PROFILE_PAL_COLOR ||
        strcmp(info.name, "2600-pal-color-joystick-p0") != 0 ||
        info.color_clocks_per_cpu_cycle_num != 3u ||
        info.color_clocks_per_cpu_cycle_den != 1u) {
        return report_failure("profile_identity", "PAL public record is wrong");
    }
    if (twx_profile_get((twx_profile_id)3, &info) != TWX_UNSUPPORTED_PROFILE) {
        return report_failure("profile_identity",
                              "id 3 profile_get was not refused");
    }
    if (twx_machine_create((twx_profile_id)3, &machine) !=
            TWX_UNSUPPORTED_PROFILE ||
        machine != NULL) {
        return report_failure("profile_identity",
                              "id 3 create was not refused");
    }
    if (twx_machine_create(TWX_PROFILE_PAL_COLOR, &machine) != TWX_OK ||
        machine == NULL) {
        return report_failure("profile_identity", "PAL create failed");
    }
    twx_machine_destroy(machine);
    return 0;
}

static int check_expected(const identity_values *values)
{
    if (values->frame_hash != EXPECTED_FRAME_HASH) {
        return report_failure("profile_identity", "frame hash moved");
    }
    if (values->native_hash != EXPECTED_NATIVE_HASH) {
        return report_failure("profile_identity", "native-index hash moved");
    }
    if (values->pcm_hash != EXPECTED_PCM_HASH) {
        return report_failure("profile_identity", "PCM hash moved");
    }
    if (values->snapshot_hash != EXPECTED_SNAPSHOT_HASH) {
        return report_failure("profile_identity", "snapshot hash moved");
    }
    if (values->color_clocks != EXPECTED_COLOR_CLOCKS) {
        return report_failure("profile_identity", "color clock extent moved");
    }
    if (values->cpu_cycles != EXPECTED_CPU_CYCLES) {
        return report_failure("profile_identity", "cpu cycle extent moved");
    }
    if (values->bus_accesses != EXPECTED_BUS_ACCESSES) {
        return report_failure("profile_identity", "bus access extent moved");
    }
    return 0;
}

static void print_values(const char *marker, const identity_values *values)
{
    printf("%s: frame=%" PRIu64 " native=%" PRIu64 " pcm=%" PRIu64
           " snapshot=%" PRIu64 " pal=%" PRIu64 " color_clocks=%" PRIu64
           " cpu_cycles=%" PRIu64 " bus_accesses=%" PRIu64 "\n",
           marker, values->frame_hash, values->native_hash, values->pcm_hash,
           values->snapshot_hash, values->pal_hash, values->color_clocks,
           values->cpu_cycles, values->bus_accesses);
}

int main(int argc, char **argv)
{
    int observe = 0;
    identity_values values;

    puts("TAP version 13\n1..1");
    if (argc == 2 && strcmp(argv[1], "--observe") == 0) {
        observe = 1;
    } else if (argc != 1) {
        puts("not ok 1 - profile_identity\n"
             "# usage: twx_profile_identity [--observe]");
        return 2;
    }
    memset(&values, 0, sizeof values);
    if (!run_frame_probe(&values)) {
        return report_failure("profile_identity", "frame-probe workload failed");
    }
    if (!run_audio_probe(&values.pcm_hash)) {
        return report_failure("profile_identity", "audio-probe workload failed");
    }
    {
        uint64_t pal = 0u;
        uint64_t color = 0u;
        uint64_t diag = 0u;

        if (!run_object_probe(TWX_PROFILE_PAL_COLOR, &pal) ||
            !run_object_probe(TWX_PROFILE_NTSC_COLOR, &color) ||
            !run_object_probe(TWX_PROFILE_NTSC_DIAGNOSTIC, &diag)) {
            return report_failure("profile_identity",
                                  "object-probe workload failed");
        }
        if (pal != color) {
            return report_failure(
                "profile_identity", "PAL does not match Color on the object path");
        }
        if (pal == diag) {
            return report_failure(
                "profile_identity", "PAL matches Diagnostic on the object path");
        }
        values.pal_hash = pal;
    }
    if (observe) {
        print_values("PROFILE_IDENTITY_OBSERVE", &values);
        puts("ok 1 - profile_identity_observe");
        return 0;
    }
    if (check_identity() != 0) {
        return 1;
    }
    if (check_pal_snapshot_version7() != 0) {
        return 1;
    }
    if (check_expected(&values) != 0) {
        return 1;
    }
    if (values.pal_hash != EXPECTED_PAL_HASH) {
        return report_failure("profile_identity",
                              "PAL object-probe hash moved");
    }
    print_values("PROFILE_IDENTITY_PASS", &values);
    puts("ok 1 - profile_identity");
    return 0;
}
