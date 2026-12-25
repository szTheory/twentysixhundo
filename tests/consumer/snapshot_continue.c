#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/snapshot_continue_fixture.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if !defined(TWX_CONSUMER_PATHS_RELOCATED) || \
    TWX_CONSUMER_PATHS_RELOCATED != 1
#error "snapshot continuation must consume the relocated installed package"
#endif

enum {
    RAM_SIZE = 128,
    SNAPSHOT_SIZE = 692,
    LEGACY_V5_SIZE = 561,
    SAMPLE_CAPACITY = 640,
    PCM_CAPACITY = 1024,
    CAPTURE_BOTH = TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
};

typedef struct profile_name {
    const char *token;
    twx_profile_id id;
} profile_name;

static const profile_name profiles[] = {
    {"diagnostic", TWX_PROFILE_NTSC_DIAGNOSTIC},
    {"color", TWX_PROFILE_NTSC_COLOR}};

typedef struct board_name {
    const char *token;
    twx_cartridge_id id;
    size_t image_size;
    uint8_t signature;
} board_name;

static const board_name boards[] = {
    {"2k", TWX_CART_UNBANKED_2K, 2048u, 0xa2u},
    {"4k", TWX_CART_UNBANKED_4K, 4096u, 0xa4u},
    {"f8", TWX_CART_BANKED_F8_8K, 8192u, 0xa0u},
    {"f6", TWX_CART_BANKED_F6_16K, 16384u, 0xa0u},
    {"f4", TWX_CART_BANKED_F4_32K, 32768u, 0xa0u}};

typedef enum cut_kind {
    CUT_CPU_49,
    CUT_RIOT_169,
    CUT_TRACER_214,
    CUT_AUDIO_700,
    CUT_FRAME_703,
    CUT_BANK_973,
    CUT_OPEN_BUS
} cut_kind;

typedef struct continuation_cut {
    cut_kind kind;
    uint64_t clock;
} continuation_cut;

typedef enum comparison_code {
    COMPARISON_EQUAL = 0,
    COMPARISON_RESULT_MISMATCH,
    COMPARISON_SAMPLE_MISMATCH,
    COMPARISON_PCM_MISMATCH
} comparison_code;

typedef struct comparison_failure {
    comparison_code code;
    const char *field;
    uint64_t guest_color_clock;
    uint64_t reference_value;
    uint64_t target_value;
} comparison_failure;

static int report(const char *kind, const char *detail)
{
    (void)fprintf(stderr, "%s: %s\n", kind, detail);
    return 1;
}

static void set_mismatch(comparison_failure *failure, comparison_code code,
                         const char *field, uint64_t guest_color_clock,
                         uint64_t reference_value, uint64_t target_value)
{
    failure->code = code;
    failure->field = field;
    failure->guest_color_clock = guest_color_clock;
    failure->reference_value = reference_value;
    failure->target_value = target_value;
}

static const profile_name *find_profile(const char *token)
{
    size_t index;

    for (index = 0u; index < sizeof(profiles) / sizeof(profiles[0]); index++) {
        if (strcmp(profiles[index].token, token) == 0) {
            return &profiles[index];
        }
    }
    return NULL;
}

static const board_name *find_board(const char *token)
{
    size_t index;

    for (index = 0u; index < sizeof(boards) / sizeof(boards[0]); index++) {
        if (strcmp(boards[index].token, token) == 0) {
            return &boards[index];
        }
    }
    return NULL;
}

static int check_canary_tail(const twx_av_sample samples[SAMPLE_CAPACITY],
                             size_t written)
{
    const unsigned char *bytes = (const unsigned char *)samples;
    size_t used;
    size_t index;

    if (written > SAMPLE_CAPACITY) {
        return report("HARNESS_FAILURE", "sample extent exceeds fixed storage");
    }
    used = written * sizeof(samples[0]);
    for (index = used; index < sizeof(twx_av_sample) *
                                   (size_t)SAMPLE_CAPACITY;
         index++) {
        if (bytes[index] != 0xa5u) {
            return report("ORACLE_MISMATCH",
                          "output changed a canary past its valid prefix");
        }
    }
    return 0;
}

static int check_pcm_canary(const int16_t pcm[PCM_CAPACITY], size_t written)
{
    const unsigned char *bytes = (const unsigned char *)pcm;
    size_t used;
    size_t index;

    if (written > PCM_CAPACITY) {
        return report("HARNESS_FAILURE", "PCM extent exceeds fixed storage");
    }
    used = written * sizeof(pcm[0]);
    for (index = used; index < sizeof(int16_t) * (size_t)PCM_CAPACITY;
         index++) {
        if (bytes[index] != 0xa5u) {
            return report("ORACLE_MISMATCH",
                          "PCM read changed a canary past its valid prefix");
        }
    }
    return 0;
}

static int read_ram(twx_machine *machine, uint8_t ram[RAM_SIZE])
{
    if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
        return report("HARNESS_FAILURE", "public RIOT RAM read refused");
    }
    return 0;
}

static int compare_ram(twx_machine *reference, twx_machine *target)
{
    uint8_t reference_ram[RAM_SIZE];
    uint8_t target_ram[RAM_SIZE];
    size_t index;

    if (read_ram(reference, reference_ram) != 0 ||
        read_ram(target, target_ram) != 0) {
        return 1;
    }
    for (index = 0u; index < RAM_SIZE; index++) {
        if (reference_ram[index] != target_ram[index]) {
            (void)fprintf(stderr,
                          "RESULT_MISMATCH: RIOT RAM[%02zx] reference=%02x target=%02x\n",
                          index, (unsigned)reference_ram[index],
                          (unsigned)target_ram[index]);
            return 1;
        }
    }
    return 0;
}

static int check_ram_byte(twx_machine *machine, size_t offset,
                          uint8_t expected, const char *description)
{
    uint8_t actual;

    if (offset >= RAM_SIZE ||
        twx_machine_read_riot_ram(machine, offset, &actual, 1u) != TWX_OK) {
        return report("HARNESS_FAILURE", "public RIOT RAM checkpoint refused");
    }
    if (actual != expected) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: %s expected=%02x actual=%02x at RAM[%02zx]\n",
                      description, (unsigned)expected, (unsigned)actual,
                      offset);
        return 1;
    }
    return 0;
}

static int compare_results(const twx_advance_result *reference,
                           const twx_advance_result *target,
                           uint64_t guest_clock,
                           comparison_failure *failure)
{
#define CHECK_RESULT_FIELD(field)                                             \
    do {                                                                      \
        if (reference->field != target->field) {                              \
            set_mismatch(failure, COMPARISON_RESULT_MISMATCH, #field,         \
                         guest_clock, (uint64_t)reference->field,            \
                         (uint64_t)target->field);                            \
            return 1;                                                         \
        }                                                                     \
    } while (0)
    CHECK_RESULT_FIELD(requested_color_clocks);
    CHECK_RESULT_FIELD(consumed_color_clocks);
    CHECK_RESULT_FIELD(guest_color_clock_after);
    CHECK_RESULT_FIELD(stop_reason);
    CHECK_RESULT_FIELD(valid_channels);
    CHECK_RESULT_FIELD(samples_written);
    CHECK_RESULT_FIELD(observed_frame_boundaries);
#undef CHECK_RESULT_FIELD
    return 0;
}

static int compare_samples(const twx_av_sample *reference,
                           const twx_av_sample *target, size_t count,
                           uint64_t start_clock,
                           comparison_failure *failure)
{
    size_t index;

    for (index = 0u; index < count; index++) {
#define CHECK_SAMPLE_FIELD(field)                                             \
        do {                                                                  \
            if (reference[index].field != target[index].field) {              \
                set_mismatch(failure, COMPARISON_SAMPLE_MISMATCH, #field,     \
                             start_clock + (uint64_t)index,                   \
                             reference[index].field, target[index].field);    \
                return 1;                                                     \
            }                                                                 \
        } while (0)
        CHECK_SAMPLE_FIELD(color_code);
        CHECK_SAMPLE_FIELD(video_flags);
        CHECK_SAMPLE_FIELD(audio_channel_0);
        CHECK_SAMPLE_FIELD(audio_channel_1);
#undef CHECK_SAMPLE_FIELD
    }
    return 0;
}

/* Compare the int16 PCM the two paired advances produced. The restored stage
 * carries the resampler and blocker state, so a mid-waveform continuation must
 * be sample-exact and not merely level-equal. */
static int compare_pcm(const int16_t *reference, const int16_t *target,
                       size_t count, uint64_t start_clock,
                       comparison_failure *failure)
{
    size_t index;

    for (index = 0u; index < count; index++) {
        if (reference[index] != target[index]) {
            (void)fprintf(stderr,
                          "PCM_MISMATCH: sample %zu at advance CC %llu reference=%d target=%d\n",
                          index, (unsigned long long)start_clock,
                          (int)reference[index], (int)target[index]);
            set_mismatch(failure, COMPARISON_PCM_MISMATCH, "pcm",
                         start_clock + (uint64_t)index,
                         (uint64_t)(int64_t)reference[index],
                         (uint64_t)(int64_t)target[index]);
            return 1;
        }
    }
    return 0;
}

static int advance_without_capture(twx_machine *machine, const twx_input *input,
                                   uint64_t budget, uint64_t max_budget,
                                   uint64_t expected_after,
                                   uint64_t expected_boundaries)
{
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;

    if (budget == 0u || budget > max_budget) {
        return report("HARNESS_FAILURE", "pre-cut budget exceeds the profile limit");
    }
    memset(&result, 0xa5, sizeof(result));
    if (twx_machine_advance(machine, input, budget, &output, &result) != TWX_OK) {
        return report("HARNESS_FAILURE", "pre-cut advance refused");
    }
    if (result.requested_color_clocks != budget ||
        result.consumed_color_clocks != budget ||
        result.guest_color_clock_after != expected_after ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != 0u || result.samples_written != 0u ||
        result.observed_frame_boundaries != expected_boundaries) {
        return report("ORACLE_MISMATCH", "pre-cut advance missed its exact clock or boundary anchor");
    }
    return 0;
}

static int advance_single_capture(
    twx_machine *machine, const twx_input *input, uint64_t start_clock,
    uint64_t budget, uint64_t max_budget, twx_advance_result *result,
    twx_av_sample samples[SAMPLE_CAPACITY])
{
    twx_output_buffers output = {samples, SAMPLE_CAPACITY, CAPTURE_BOTH};

    if (budget == 0u || budget > max_budget || budget > SAMPLE_CAPACITY) {
        return report("HARNESS_FAILURE", "single-path capture exceeds profile or output bounds");
    }
    memset(samples, 0xa5, sizeof(twx_av_sample) * SAMPLE_CAPACITY);
    memset(result, 0xa5, sizeof(*result));
    if (twx_machine_advance(machine, input, budget, &output, result) != TWX_OK) {
        return report("HARNESS_FAILURE", "single-path capture advance refused");
    }
    if (result->requested_color_clocks != budget ||
        result->consumed_color_clocks != budget ||
        result->guest_color_clock_after != start_clock + budget ||
        result->stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result->valid_channels != CAPTURE_BOTH ||
        result->samples_written != budget ||
        result->observed_frame_boundaries > 1u ||
        check_canary_tail(samples, result->samples_written) != 0) {
        return report("ORACLE_MISMATCH", "single-path capture returned an invalid prefix or clock result");
    }
    return 0;
}

static comparison_code advance_pair(
    twx_machine *reference_machine, twx_machine *target_machine,
    const twx_input *input, uint64_t start_clock, uint64_t budget,
    uint64_t max_budget, bool expect_unsupported_stop,
    twx_advance_result *reference_result_out,
    twx_advance_result *target_result_out,
    twx_av_sample reference_samples[SAMPLE_CAPACITY],
    twx_av_sample target_samples[SAMPLE_CAPACITY],
    comparison_failure *failure)
{
    twx_output_buffers reference_output = {
        reference_samples, SAMPLE_CAPACITY, CAPTURE_BOTH};
    twx_output_buffers target_output = {
        target_samples, SAMPLE_CAPACITY, CAPTURE_BOTH};
    int16_t reference_pcm[PCM_CAPACITY];
    int16_t target_pcm[PCM_CAPACITY];
    size_t reference_pcm_count = 0u;
    size_t target_pcm_count = 0u;
    twx_status status;
    const twx_stop_reason expected_stop =
        expect_unsupported_stop ? TWX_STOP_UNSUPPORTED_EXECUTION
                                : TWX_STOP_BUDGET_EXHAUSTED;

    if (budget == 0u || budget > max_budget || budget > SAMPLE_CAPACITY) {
        (void)report("HARNESS_FAILURE", "replay budget exceeds profile or sample bounds");
        return COMPARISON_RESULT_MISMATCH;
    }
    memset(reference_samples, 0xa5, sizeof(twx_av_sample) * SAMPLE_CAPACITY);
    memset(target_samples, 0xa5, sizeof(twx_av_sample) * SAMPLE_CAPACITY);
    memset(reference_result_out, 0xa5, sizeof(*reference_result_out));
    memset(target_result_out, 0xa5, sizeof(*target_result_out));

    status = twx_machine_advance(reference_machine, input, budget,
                                 &reference_output, reference_result_out);
    if (status != TWX_OK) {
        (void)report("HARNESS_FAILURE", "reference replay advance refused");
        return COMPARISON_RESULT_MISMATCH;
    }
    status = twx_machine_advance(target_machine, input, budget,
                                 &target_output, target_result_out);
    if (status != TWX_OK) {
        (void)report("HARNESS_FAILURE", "target replay advance refused");
        return COMPARISON_RESULT_MISMATCH;
    }

    if (reference_result_out->requested_color_clocks != budget ||
        target_result_out->requested_color_clocks != budget ||
        reference_result_out->consumed_color_clocks > budget ||
        target_result_out->consumed_color_clocks > budget ||
        reference_result_out->samples_written !=
            reference_result_out->consumed_color_clocks ||
        target_result_out->samples_written !=
            target_result_out->consumed_color_clocks ||
        reference_result_out->valid_channels != CAPTURE_BOTH ||
        target_result_out->valid_channels != CAPTURE_BOTH ||
        reference_result_out->samples_written > SAMPLE_CAPACITY ||
        target_result_out->samples_written > SAMPLE_CAPACITY ||
        reference_result_out->guest_color_clock_after !=
            start_clock + reference_result_out->consumed_color_clocks ||
        target_result_out->guest_color_clock_after !=
            start_clock + target_result_out->consumed_color_clocks) {
        (void)report("ORACLE_MISMATCH", "advance returned an invalid sample or guest-clock extent");
        return COMPARISON_RESULT_MISMATCH;
    }
    if (reference_result_out->stop_reason != expected_stop ||
        target_result_out->stop_reason != expected_stop) {
        (void)report("ORACLE_MISMATCH", "guest stopped at an unexpected replay boundary");
        return COMPARISON_RESULT_MISMATCH;
    }
    if (check_canary_tail(reference_samples,
                          reference_result_out->samples_written) != 0 ||
        check_canary_tail(target_samples,
                          target_result_out->samples_written) != 0) {
        return COMPARISON_RESULT_MISMATCH;
    }
    if (compare_results(reference_result_out, target_result_out, start_clock,
                        failure) != 0) {
        (void)fprintf(stderr,
                      "RESULT_MISMATCH: %s at CC %llu reference=%llu target=%llu\n",
                      failure->field,
                      (unsigned long long)failure->guest_color_clock,
                      (unsigned long long)failure->reference_value,
                      (unsigned long long)failure->target_value);
        failure->code = COMPARISON_RESULT_MISMATCH;
        return failure->code;
    }
    if (compare_samples(reference_samples, target_samples,
                        reference_result_out->samples_written, start_clock,
                        failure) != 0) {
        (void)fprintf(stderr,
                      "SAMPLE_MISMATCH: %s at CC %llu reference=%llu target=%llu\n",
                      failure->field,
                      (unsigned long long)failure->guest_color_clock,
                      (unsigned long long)failure->reference_value,
                      (unsigned long long)failure->target_value);
        return failure->code;
    }
    /* Every paired advance also compares the int16 PCM prefix the core
     * produced, so the restored resampler and blocker state is proven exact
     * rather than inferred from equal channel levels. */
    memset(reference_pcm, 0xa5, sizeof(reference_pcm));
    memset(target_pcm, 0xa5, sizeof(target_pcm));
    if (twx_machine_audio_read(reference_machine, reference_pcm, PCM_CAPACITY,
                               &reference_pcm_count, NULL) != TWX_OK ||
        twx_machine_audio_read(target_machine, target_pcm, PCM_CAPACITY,
                               &target_pcm_count, NULL) != TWX_OK) {
        (void)report("HARNESS_FAILURE", "post-advance PCM read refused");
        return COMPARISON_RESULT_MISMATCH;
    }
    if (check_pcm_canary(reference_pcm, reference_pcm_count) != 0 ||
        check_pcm_canary(target_pcm, target_pcm_count) != 0) {
        return COMPARISON_RESULT_MISMATCH;
    }
    if (reference_pcm_count != target_pcm_count) {
        (void)fprintf(stderr,
                      "PCM_MISMATCH: count at advance CC %llu reference=%zu target=%zu\n",
                      (unsigned long long)start_clock, reference_pcm_count,
                      target_pcm_count);
        failure->code = COMPARISON_PCM_MISMATCH;
        return failure->code;
    }
    if (compare_pcm(reference_pcm, target_pcm, reference_pcm_count,
                    start_clock, failure) != 0) {
        return failure->code;
    }
    if (compare_ram(reference_machine, target_machine) != 0) {
        failure->code = COMPARISON_RESULT_MISMATCH;
        return failure->code;
    }
    return COMPARISON_EQUAL;
}

static int check_sample_anchor(uint64_t clock, const twx_av_sample *sample)
{
    if (clock == 214u) {
        if (sample->color_code != 0x40u ||
            (sample->video_flags & TWX_VIDEO_HBLANK) != 0u ||
            (sample->video_flags & TWX_VIDEO_VSYNC) == 0u ||
            sample->audio_channel_0 != 0u) {
            return report("ORACLE_MISMATCH", "CC 214 expected background 0x40, visible VSYNC, audio 0 before the first enabled B");
        }
    } else if (clock == 228u || clock == 456u || clock == 684u) {
        if (sample->color_code != 0x40u ||
            (sample->video_flags & TWX_VIDEO_HBLANK) == 0u ||
            (sample->video_flags & TWX_VIDEO_VSYNC) == 0u) {
            return report("ORACLE_MISMATCH", "CC 228 expected background 0x40 with HBLANK and VSYNC");
        }
    } else if (clock == 342u) {
        if (sample->color_code != 0x40u ||
            (sample->video_flags & TWX_VIDEO_HBLANK) != 0u ||
            (sample->video_flags & TWX_VIDEO_VSYNC) == 0u ||
            sample->audio_channel_0 != 0u) {
            return report("ORACLE_MISMATCH", "CC 342 expected background 0x40, visible VSYNC, audio 0");
        }
    } else if (clock == 971u) {
        if ((sample->video_flags & TWX_VIDEO_VSYNC) == 0u) {
            return report("ORACLE_MISMATCH", "CC 971 expected VSYNC high before the falling write");
        }
    } else if (clock == 972u) {
        if ((sample->video_flags & TWX_VIDEO_VSYNC) != 0u) {
            return report("ORACLE_MISMATCH", "CC 972 expected VSYNC low after the falling write");
        }
    } else if (clock == 702u) {
        if (sample->color_code != 0x40u ||
            (sample->video_flags & TWX_VIDEO_VSYNC) == 0u) {
            return report("ORACLE_MISMATCH", "CC 702 expected the common background and pre-cut VSYNC high");
        }
    }
    return 0;
}

static int capture_one(twx_machine *machine, const twx_input *input,
                       uint64_t clock, uint64_t max_budget,
                       uint64_t expected_boundaries)
{
    twx_advance_result result;
    twx_av_sample samples[SAMPLE_CAPACITY];

    if (advance_single_capture(machine, input, clock, 1u, max_budget,
                               &result, samples) != 0 ||
        result.observed_frame_boundaries != expected_boundaries) {
        return report("ORACLE_MISMATCH", "single-sample boundary count differed from its source anchor");
    }
    return check_sample_anchor(clock, &samples[0]);
}

static int capture_background_audio_anchors(
    twx_machine *reference, const twx_input *neutral, uint64_t max_budget)
{
    twx_advance_result result;
    twx_av_sample samples[SAMPLE_CAPACITY];

    if (advance_single_capture(reference, neutral, 214u, 14u, max_budget,
                               &result, samples) != 0 ||
        result.observed_frame_boundaries != 0u ||
        check_sample_anchor(214u, &samples[0]) != 0) {
        return 1;
    }
    if (capture_one(reference, neutral, 228u, max_budget, 0u) != 0) {
        return 1;
    }
    if (advance_without_capture(reference, neutral, 113u, max_budget,
                                342u, 0u) != 0 ||
        capture_one(reference, neutral, 342u, max_budget, 0u) != 0 ||
        advance_without_capture(reference, neutral, 113u, max_budget,
                                456u, 0u) != 0 ||
        capture_one(reference, neutral, 456u, max_budget, 0u) != 0 ||
        advance_without_capture(reference, neutral, 227u, max_budget,
                                684u, 0u) != 0 ||
        capture_one(reference, neutral, 684u, max_budget, 0u) != 0 ||
        advance_without_capture(reference, neutral, 1u, max_budget,
                                686u, 0u) != 0) {
        return 1;
    }
    return 0;
}

static int prepare_reference(twx_machine *reference,
                             const twx_input *neutral,
                             const board_name *board,
                             const continuation_cut *cut,
                             uint64_t max_budget)
{
    uint8_t ram[RAM_SIZE];
    twx_advance_result result;
    twx_av_sample samples[SAMPLE_CAPACITY];

    if (cut->kind == CUT_CPU_49 || cut->kind == CUT_RIOT_169 ||
        cut->kind == CUT_TRACER_214 || cut->kind == CUT_AUDIO_700) {
        if (advance_without_capture(reference, neutral, cut->clock,
                                    max_budget, cut->clock, 0u) != 0) {
            return 1;
        }
        return 0;
    }

    if (advance_without_capture(reference, neutral, 214u, max_budget,
                                214u, 0u) != 0 ||
        capture_background_audio_anchors(reference, neutral,
                                         max_budget) != 0) {
        return 1;
    }
    /* The anchor helper sampled h=0 at 228, 456, and 684, then leaves the
     * uninterrupted machine at CC 686 for the selected pre-cut observation. */
    if (cut->kind == CUT_FRAME_703) {
        if (advance_single_capture(reference, neutral, 686u, 17u,
                                   max_budget, &result, samples) != 0 ||
            result.observed_frame_boundaries != 0u ||
            check_sample_anchor(702u, &samples[16]) != 0) {
            return report("ORACLE_MISMATCH", "frame-observer cut did not retain its high VSYNC pre-cut anchor");
        }
    } else if (cut->kind == CUT_BANK_973) {
        if (advance_without_capture(reference, neutral, 285u, max_budget,
                                    971u, 0u) != 0 ||
            advance_single_capture(reference, neutral, 971u, 1u,
                                   max_budget, &result, samples) != 0 ||
            result.observed_frame_boundaries != 1u ||
            check_sample_anchor(971u, &samples[0]) != 0 ||
            capture_one(reference, neutral, 972u, max_budget, 0u) != 0) {
            return report("ORACLE_MISMATCH", "bank cut must retain the pre-cut counted frame and low VSYNC");
        }
    } else {
        return report("HARNESS_FAILURE", "unexpected continuation cut kind");
    }

    if (twx_machine_read_riot_ram(reference, 0u, ram, RAM_SIZE) != TWX_OK) {
        return report("HARNESS_FAILURE", "pre-cut RAM read refused");
    }
    if (ram[0] != board->signature) {
        return report("ORACLE_MISMATCH", "source-derived board signature was absent before the selected cut");
    }
    if (cut->kind == CUT_FRAME_703) {
        if (cut->clock != 703u) {
            return report("HARNESS_FAILURE", "frame observer cut clock is not 703");
        }
    } else if (cut->kind == CUT_BANK_973) {
        if (cut->clock != 973u || ram[3] != 0u) {
            return report("ORACLE_MISMATCH", "CC 973 must precede the first post-cut bank signature store");
        }
    }
    return 0;
}

static int create_pair(twx_profile_id profile, const board_name *board,
                       const uint8_t *image, size_t image_size,
                       twx_machine **reference, twx_machine **target)
{
    if (twx_machine_create(profile, reference) != TWX_OK ||
        twx_machine_create(profile, target) != TWX_OK) {
        return report("HARNESS_FAILURE", "machine creation failed");
    }
    if (twx_machine_load_cartridge(*reference, board->id, image,
                                   image_size) != TWX_OK ||
        twx_machine_load_cartridge(*target, board->id, image,
                                   image_size) != TWX_OK) {
        return report("HARNESS_FAILURE", "explicit profile/board image load failed");
    }
    return 0;
}

static int save_reference_snapshot(twx_machine *reference,
                                   uint8_t snapshot[SNAPSHOT_SIZE + 1],
                                   size_t *written)
{
    size_t snapshot_size = 0u;

    if (twx_machine_snapshot_size(reference, &snapshot_size) != TWX_OK ||
        snapshot_size != SNAPSHOT_SIZE) {
        return report("HARNESS_FAILURE", "format-8 snapshot size was not 692 bytes");
    }
    memset(snapshot, 0xa5, SNAPSHOT_SIZE + 1u);
    if (twx_machine_save_snapshot(reference, snapshot, SNAPSHOT_SIZE,
                                  written) != TWX_OK ||
        *written != SNAPSHOT_SIZE || snapshot[SNAPSHOT_SIZE] != 0xa5u) {
        return report("HARNESS_FAILURE", "snapshot save extent or trailing canary failed");
    }
    if (snapshot[8] != 8u || snapshot[9] != 0u ||
        snapshot[28] != 0x74u || snapshot[29] != 0x02u ||
        snapshot[30] != 0u || snapshot[31] != 0u) {
        return report("HARNESS_FAILURE", "snapshot is not format 8 with payload 628");
    }
    return 0;
}

static int check_pre_restore_divergence(
    twx_machine *reference, twx_machine *target, const board_name *board,
    const continuation_cut *cut, const twx_input *neutral,
    const twx_input *right, uint64_t max_budget)
{
    uint8_t reference_ram[RAM_SIZE];
    uint8_t target_ram[RAM_SIZE];
    uint64_t target_clock = 22u;

    if (cut->kind == CUT_TRACER_214) {
        target_clock = 214u;
        if (advance_without_capture(target, right, target_clock,
                                    max_budget, target_clock, 0u) != 0) {
            return 1;
        }
    } else {
        /* The CPU cut has a zero reference marker, so advance its target until
         * the source-derived signature is visible before restoring. */
        if (cut->kind == CUT_CPU_49) {
            target_clock = 54u;
        }
        if (advance_without_capture(target, neutral, target_clock,
                                    max_budget, target_clock, 0u) != 0) {
            return 1;
        }
    }
    if (read_ram(reference, reference_ram) != 0 ||
        read_ram(target, target_ram) != 0) {
        return 1;
    }
    if (cut->kind == CUT_TRACER_214) {
        if (reference_ram[1] != 0xffu || target_ram[1] != 0x7fu) {
            return report("ORACLE_MISMATCH", "214 tracer did not expose the neutral/right SWCHA divergence");
        }
    } else if (cut->kind == CUT_CPU_49) {
        if (reference_ram[0] != 0u || target_ram[0] != board->signature) {
            return report("ORACLE_MISMATCH", "49/54 CPU marker divergence was not source-visible");
        }
    } else if (reference_ram[0] != board->signature || target_ram[0] != 0u) {
        return report("ORACLE_MISMATCH", "22-clock restore target did not differ at the guest signature marker");
    }
    return 0;
}

static int check_terminal_ram(twx_machine *machine, uint8_t signature)
{
    const uint8_t expected[] = {signature, 0xffu, 0x02u,
                                signature, 0xbfu, 0x80u};
    uint8_t actual[sizeof(expected)];

    if (twx_machine_read_riot_ram(machine, 0u, actual, sizeof(actual)) != TWX_OK) {
        return report("HARNESS_FAILURE", "terminal RIOT RAM read refused");
    }
    if (memcmp(actual, expected, sizeof(expected)) != 0) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: terminal RAM $80..$85=%02x %02x %02x %02x %02x %02x\n",
                      (unsigned)actual[0], (unsigned)actual[1],
                      (unsigned)actual[2], (unsigned)actual[3],
                      (unsigned)actual[4], (unsigned)actual[5]);
        return 1;
    }
    return 0;
}

static int run_pair_segment(
    twx_machine *reference, twx_machine *target, const twx_input *input,
    uint64_t start_clock, uint64_t budget, uint64_t max_budget,
    twx_advance_result *reference_result, twx_advance_result *target_result,
    twx_av_sample reference_samples[SAMPLE_CAPACITY],
    twx_av_sample target_samples[SAMPLE_CAPACITY],
    comparison_failure *failure)
{
    return advance_pair(reference, target, input, start_clock, budget,
                        max_budget, false, reference_result, target_result,
                        reference_samples, target_samples, failure) ==
                   COMPARISON_EQUAL
               ? 0
               : 1;
}

static int run_common_from_214(
    twx_machine *reference, twx_machine *target, const twx_input *neutral,
    uint64_t max_budget,
    twx_advance_result *reference_result, twx_advance_result *target_result,
    twx_av_sample reference_samples[SAMPLE_CAPACITY],
    twx_av_sample target_samples[SAMPLE_CAPACITY],
    comparison_failure *failure)
{
    if (run_pair_segment(reference, target, neutral, 214u, 14u,
                         max_budget, reference_result, target_result,
                         reference_samples, target_samples, failure) != 0 ||
        check_sample_anchor(214u, &reference_samples[0]) != 0 ||
        run_pair_segment(reference, target, neutral, 228u, 114u,
                         max_budget, reference_result, target_result,
                         reference_samples, target_samples, failure) != 0 ||
        check_sample_anchor(228u, &reference_samples[0]) != 0 ||
        run_pair_segment(reference, target, neutral, 342u, 629u,
                         max_budget, reference_result, target_result,
                         reference_samples, target_samples, failure) != 0 ||
        check_sample_anchor(342u, &reference_samples[0]) != 0 ||
        reference_result->observed_frame_boundaries != 0u ||
        reference_result->guest_color_clock_after != 971u) {
        return report("ORACLE_MISMATCH", "common raster/audio replay missed its source-derived pre-frame anchors");
    }
    return 0;
}

static int continue_after_restore(
    twx_machine *reference, twx_machine *target, const twx_input *neutral,
    const twx_input *left, const board_name *board,
    const continuation_cut *cut, uint64_t max_budget,
    twx_advance_result *reference_result, twx_advance_result *target_result,
    twx_av_sample reference_samples[SAMPLE_CAPACITY],
    twx_av_sample target_samples[SAMPLE_CAPACITY],
    comparison_failure *failure)
{
    uint64_t clock = cut->clock;

    if (cut->kind == CUT_CPU_49) {
        if (run_pair_segment(reference, target, neutral, 49u, 4u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 53u ||
            check_ram_byte(reference, 0u, 0u, "CPU marker at CC 53") != 0 ||
            check_ram_byte(target, 0u, 0u, "restored CPU marker at CC 53") != 0 ||
            run_pair_segment(reference, target, neutral, 53u, 1u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 54u ||
            check_ram_byte(reference, 0u, board->signature,
                           "CPU signature at CC 54") != 0 ||
            check_ram_byte(target, 0u, board->signature,
                           "restored CPU signature at CC 54") != 0) {
            return report("ORACLE_MISMATCH", "partial STA cut did not cross the independent CC 53/54 RAM markers");
        }
        clock = 54u;
    } else if (cut->kind == CUT_RIOT_169) {
        /* TIM64T was written at CC 153. The single pre-underflow INTIM read
         * completes at 189 and must return 2. The selected 64-cycle phase
         * reaches zero at 540 and underflows at 732, before the terminal
         * TIMINT read returns D7 at CC 1035. */
        if (run_pair_segment(reference, target, neutral, 169u, 20u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 189u ||
            check_ram_byte(reference, 2u, 0x02u,
                           "pre-underflow INTIM read at CC 189") != 0 ||
            check_ram_byte(target, 2u, 0x02u,
                           "restored pre-underflow INTIM read at CC 189") != 0 ||
            run_pair_segment(reference, target, neutral, 189u, 351u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 540u ||
            run_pair_segment(reference, target, neutral, 540u, 192u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 732u) {
            return report("ORACLE_MISMATCH", "RIOT timer phase did not reach the derived zero and underflow clocks");
        }
        clock = 732u;
    } else if (cut->kind == CUT_AUDIO_700) {
        bool saw_high = false;
        bool saw_low = false;
        size_t sample_index;
        size_t sample_count;

        if (run_pair_segment(reference, target, neutral, 700u, 200u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 900u ||
            reference_result->observed_frame_boundaries != 0u) {
            return report("ORACLE_MISMATCH", "mid-waveform cut did not reach CC 900 with no frame boundary");
        }
        sample_count = (size_t)reference_result->samples_written;
        for (sample_index = 0u; sample_index < sample_count; sample_index++) {
            if (reference_samples[sample_index].audio_channel_0 == 5u) {
                saw_high = true;
            } else if (reference_samples[sample_index].audio_channel_0 == 0u) {
                saw_low = true;
            }
        }
        if (!saw_high || !saw_low) {
            return report("ORACLE_MISMATCH", "mid-waveform cut window did not cross the channel-0 transition at CC 828");
        }
        clock = 900u;
    } else if (cut->kind == CUT_FRAME_703) {
        if (run_pair_segment(reference, target, neutral, 703u, 269u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 972u ||
            reference_result->observed_frame_boundaries != 1u ||
            (reference_samples[0].video_flags & TWX_VIDEO_VSYNC) == 0u ||
            (reference_samples[268].video_flags & TWX_VIDEO_VSYNC) == 0u) {
            return report("ORACLE_MISMATCH", "profile observer did not count exactly one fall after its pre-cut high state");
        }
        if (run_pair_segment(reference, target, neutral, 972u, 1u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            check_sample_anchor(972u, &reference_samples[0]) != 0 ||
            reference_result->observed_frame_boundaries != 0u) {
            return report("ORACLE_MISMATCH", "VSYNC did not become low after the counted falling write");
        }
        clock = 973u;
    } else if (cut->kind == CUT_BANK_973) {
        if (run_pair_segment(reference, target, neutral, 973u, 19u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 992u ||
            reference_result->observed_frame_boundaries != 0u ||
            check_ram_byte(reference, 3u, 0u,
                           "bank read store before CC 993") != 0 ||
            check_ram_byte(target, 3u, 0u,
                           "restored bank read store before CC 993") != 0 ||
            run_pair_segment(reference, target, neutral, 992u, 1u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 993u ||
            reference_result->observed_frame_boundaries != 0u ||
            check_ram_byte(reference, 3u, board->signature,
                           "first bank-specific read at CC 993") != 0 ||
            check_ram_byte(target, 3u, board->signature,
                           "restored first bank-specific read at CC 993") != 0) {
            return report("ORACLE_MISMATCH", "restored active bank did not produce its first signature at CC 993");
        }
        clock = 993u;
    } else if (cut->kind != CUT_TRACER_214) {
        return report("HARNESS_FAILURE", "unknown continuation cut");
    }

    if (clock < 214u) {
        if (run_pair_segment(reference, target, neutral, clock, 214u - clock,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0) {
            return 1;
        }
        clock = 214u;
    }
    if (clock == 214u) {
        if (run_common_from_214(reference, target, neutral,
                                max_budget, reference_result, target_result,
                                reference_samples, target_samples, failure) != 0) {
            return 1;
        }
        clock = 971u;
    } else if (clock > 214u && clock < 971u) {
        if (run_pair_segment(reference, target, neutral, clock,
                             971u - clock, max_budget,
                             reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 971u ||
            reference_result->observed_frame_boundaries != 0u) {
            return report("ORACLE_MISMATCH", "restored path did not reach CC 971 before the VSYNC fall");
        }
        clock = 971u;
    } else if (clock == 971u) {
        /* The common path is used by all cuts before the observer event. */
    }

    if (clock == 971u) {
        if (run_pair_segment(reference, target, neutral, 971u, 1u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 972u ||
            reference_result->observed_frame_boundaries != 1u ||
            check_sample_anchor(971u, &reference_samples[0]) != 0) {
            return report("ORACLE_MISMATCH", "VSYNC falling write did not report the expected profile boundary");
        }
        clock = 972u;
    }
    if (clock == 972u) {
        if (run_pair_segment(reference, target, neutral, 972u, 1u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            check_sample_anchor(972u, &reference_samples[0]) != 0 ||
            reference_result->observed_frame_boundaries != 0u) {
            return report("ORACLE_MISMATCH", "post-fall VSYNC sample or observer count differed");
        }
        clock = 973u;
    }
    if (clock == 973u) {
        if (run_pair_segment(reference, target, neutral, 973u, 23u,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 996u ||
            reference_result->observed_frame_boundaries != 0u) {
            return report("ORACLE_MISMATCH", "post-frame continuation reached an unexpected boundary before input change");
        }
        clock = 996u;
    } else if (clock > 973u && clock < 996u) {
        if (run_pair_segment(reference, target, neutral, clock, 996u - clock,
                             max_budget, reference_result, target_result,
                             reference_samples, target_samples, failure) != 0 ||
            reference_result->guest_color_clock_after != 996u ||
            reference_result->observed_frame_boundaries != 0u) {
            return report("ORACLE_MISMATCH", "post-bank continuation failed to reach the next input boundary");
        }
        clock = 996u;
    }

    if (clock != 996u ||
        advance_pair(reference, target, left, 996u, 104u, max_budget, true,
                     reference_result, target_result, reference_samples,
                     target_samples, failure) != COMPARISON_EQUAL ||
        reference_result->requested_color_clocks != 104u ||
        reference_result->consumed_color_clocks != 42u ||
        reference_result->guest_color_clock_after != 1038u ||
        reference_result->samples_written != 42u ||
        reference_result->observed_frame_boundaries != 0u ||
        check_terminal_ram(reference, board->signature) != 0 ||
        check_terminal_ram(target, board->signature) != 0) {
        return report("ORACLE_MISMATCH", "intentional refused opcode missed the terminal continuation markers");
    }

    {
        twx_output_buffers reference_output = {
            reference_samples, SAMPLE_CAPACITY, CAPTURE_BOTH};
        twx_output_buffers target_output = {
            target_samples, SAMPLE_CAPACITY, CAPTURE_BOTH};

        memset(reference_samples, 0xa5,
               sizeof(twx_av_sample) * SAMPLE_CAPACITY);
        memset(target_samples, 0xa5,
               sizeof(twx_av_sample) * SAMPLE_CAPACITY);
        memset(reference_result, 0xa5, sizeof(*reference_result));
        memset(target_result, 0xa5, sizeof(*target_result));
        if (twx_machine_advance(reference, left, 5u, &reference_output,
                                reference_result) != TWX_OK ||
            twx_machine_advance(target, left, 5u, &target_output,
                                target_result) != TWX_OK ||
            reference_result->requested_color_clocks != 5u ||
            reference_result->consumed_color_clocks != 0u ||
            reference_result->guest_color_clock_after != 1038u ||
            reference_result->stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
            reference_result->valid_channels != CAPTURE_BOTH ||
            reference_result->samples_written != 0u ||
            reference_result->observed_frame_boundaries != 0u ||
            compare_results(reference_result, target_result, 1038u, failure) != 0 ||
            check_canary_tail(reference_samples, 0u) != 0 ||
            check_canary_tail(target_samples, 0u) != 0 ||
            compare_ram(reference, target) != 0) {
            return report("ORACLE_MISMATCH", "stopped guest changed state or emitted an output prefix");
        }
    }
    return 0;
}

static continuation_cut select_cut(const profile_name *profile,
                                   const board_name *board)
{
    continuation_cut cut;

    if (profile->id == TWX_PROFILE_NTSC_DIAGNOSTIC) {
        if (board->id == TWX_CART_UNBANKED_2K) {
            cut.kind = CUT_CPU_49;
            cut.clock = 49u;
        } else if (board->id == TWX_CART_UNBANKED_4K) {
            cut.kind = CUT_TRACER_214;
            cut.clock = 214u;
        } else {
            cut.kind = CUT_BANK_973;
            cut.clock = 973u;
        }
    } else if (board->id == TWX_CART_UNBANKED_2K) {
        cut.kind = CUT_RIOT_169;
        cut.clock = 169u;
    } else if (board->id == TWX_CART_UNBANKED_4K) {
        cut.kind = CUT_FRAME_703;
        cut.clock = 703u;
    } else {
        cut.kind = CUT_BANK_973;
        cut.clock = 973u;
    }
    return cut;
}

/* Restore one offered record into a freshly created, never-advanced machine and
 * require the value the unmodeled read consumes into RAM[0]. A decoder that
 * ignores byte 561 (seeding 0xFF) fails the 0x00 case; a decoder that seeds for
 * the current format fails the positive case. */
static int restore_open_bus_mutant(
    twx_profile_id profile, const board_name *board, const uint8_t *image,
    size_t image_size, const twx_input *neutral, uint64_t max_budget,
    const uint8_t *record, size_t size, uint8_t expected,
    const char *description)
{
    twx_machine *fresh = NULL;
    int result_code = 1;

    if (twx_machine_create(profile, &fresh) != TWX_OK ||
        twx_machine_load_cartridge(fresh, board->id, image, image_size) !=
            TWX_OK) {
        (void)report("HARNESS_FAILURE",
                     "fresh open-bus target creation failed");
        goto cleanup;
    }
    if (twx_machine_restore_snapshot(fresh, record, size) != TWX_OK) {
        (void)report("HARNESS_FAILURE", "open-bus mutant restore refused");
        goto cleanup;
    }
    if (advance_without_capture(fresh, neutral, 12u, max_budget, 54u, 0u) !=
        0) {
        goto cleanup;
    }
    if (check_ram_byte(fresh, 0u, expected, description) != 0) {
        goto cleanup;
    }
    result_code = 0;

cleanup:
    twx_machine_destroy(fresh);
    return result_code;
}

/* REDRV-04 open-bus route. The cut clock is derived from the instruction
 * schedule, never captured: reset is 7 CPU cycles (21 color clocks), LDA #$5A
 * is 2 (6), STA $2E is 3 (9), and LDA $0E is 3 (9) with the cut after its
 * operand-fetch cycle at CC 42. At that point byte 561 of the saved record is
 * 0x0E, the operand the guest drove; the next cycle reads $000E, which the TIA
 * leaves undriven and which therefore returns the latch. STA $80 consumes it
 * into RIOT RAM[0] at CC 54. The fresh target is created and loaded but never
 * advanced, so its pre-restore latch is the 0xFF seed. */
static int run_open_bus_cut(
    const profile_name *profile, const board_name *board,
    const uint8_t *image, size_t image_size, const continuation_cut *cut,
    const twx_input *neutral, uint64_t max_budget)
{
    int result_code = 1;
    uint8_t snapshot[SNAPSHOT_SIZE + 1u];
    size_t written = 0u;
    twx_machine *reference = NULL;
    twx_machine *target = NULL;
    twx_advance_result reference_result;
    twx_advance_result target_result;
    twx_av_sample reference_samples[SAMPLE_CAPACITY];
    twx_av_sample target_samples[SAMPLE_CAPACITY];
    comparison_failure failure = {COMPARISON_EQUAL, "", 0u, 0u, 0u};

    if (cut->kind != CUT_OPEN_BUS || cut->clock != 42u) {
        return report("HARNESS_FAILURE", "open-bus cut must be the derived CC 42");
    }
    if (create_pair(profile->id, board, image, image_size,
                    &reference, &target) != 0 ||
        advance_without_capture(reference, neutral, cut->clock, max_budget,
                                cut->clock, 0u) != 0 ||
        save_reference_snapshot(reference, snapshot, &written) != 0) {
        goto cleanup;
    }
    /* Non-vacuity guard: the cut is after the operand fetch and before the
     * unmodeled read, so the saved latch is the operand byte. A cut before the
     * fetch would leave a different latch and make the lane vacuous. */
    if (!(snapshot[561] == 0x0eu)) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: open-bus saved latch=%02x expected 0x0e\n",
                      (unsigned)snapshot[561]);
        goto cleanup;
    }
    if (twx_machine_restore_snapshot(target, snapshot, written) != TWX_OK) {
        (void)report("HARNESS_FAILURE", "open-bus restore refused the exact record");
        goto cleanup;
    }
    if (compare_ram(reference, target) != 0) {
        goto cleanup;
    }
    if (run_pair_segment(reference, target, neutral, cut->clock, 12u,
                         max_budget, &reference_result, &target_result,
                         reference_samples, target_samples, &failure) != 0 ||
        check_ram_byte(target, 0u, 0x0eu,
                       "open-bus unmodeled read consumed at RAM[0]") != 0) {
        goto cleanup;
    }
    (void)printf("SNAPSHOT_CONTINUE_OPEN_BUS_PASS profile=%s board=%s\n",
                 profile->token, board->token);

    /* Discriminating trio. Each offered record restores into a freshly created,
     * never-advanced machine, so byte 561 is the only difference that can
     * change the consumed value. The 0x00 case fails a decoder that ignores
     * byte 561 and seeds 0xFF; the legacy record proves the documented
     * pre-save-latch limit. */
    {
        uint8_t zeroed[SNAPSHOT_SIZE];
        uint8_t flipped[SNAPSHOT_SIZE];
        uint8_t legacy[LEGACY_V5_SIZE];

        memcpy(zeroed, snapshot, SNAPSHOT_SIZE);
        zeroed[561] = 0x00u;
        memcpy(flipped, snapshot, SNAPSHOT_SIZE);
        flipped[561] = 0xffu;
        memcpy(legacy, snapshot, sizeof legacy);
        legacy[8] = 5u;   /* version low byte */
        legacy[9] = 0u;   /* version high byte */
        legacy[28] = 0xf1u; /* payload 497 low byte */
        legacy[29] = 0x01u;
        legacy[30] = 0x00u;
        legacy[31] = 0x00u;

        if (restore_open_bus_mutant(profile->id, board, image, image_size,
                                    neutral, max_budget, zeroed, SNAPSHOT_SIZE,
                                    0x00u,
                                    "zeroed byte-561 mutant consumed at RAM[0]") != 0 ||
            restore_open_bus_mutant(profile->id, board, image, image_size,
                                    neutral, max_budget, flipped,
                                    SNAPSHOT_SIZE, 0xffu,
                                    "0xFF byte-561 mutant consumed at RAM[0]") != 0 ||
            restore_open_bus_mutant(profile->id, board, image, image_size,
                                    neutral, max_budget, legacy,
                                    sizeof legacy, 0xffu,
                                    "legacy V5 record seeds 0xFF at RAM[0]") != 0) {
            goto cleanup;
        }
    }
    (void)printf("SNAPSHOT_CONTINUE_OPEN_BUS_TRIO_PASS\n");

    /* Same-machine control. Restoring the exact record into the machine that
     * produced it also consumes 0x0E, but that machine already carried the
     * latch before the restore. This proves nothing about the wire and is
     * labeled non-discriminating; the fresh-machine trio above is the
     * evidence. */
    if (twx_machine_restore_snapshot(reference, snapshot, written) != TWX_OK ||
        advance_without_capture(reference, neutral, 12u, max_budget, 54u,
                                0u) != 0 ||
        check_ram_byte(reference, 0u, 0x0eu,
                       "same-machine open-bus restore at RAM[0]") != 0) {
        goto cleanup;
    }
    (void)printf("SNAPSHOT_CONTINUE_SAME_MACHINE_NONDISCRIMINATING profile=%s board=%s\n",
                 profile->token, board->token);
    result_code = 0;

cleanup:
    twx_machine_destroy(reference);
    twx_machine_destroy(target);
    return result_code;
}

static int run_continuation_cut(
    const profile_name *profile, const board_name *board,
    const uint8_t *image, size_t image_size,
    const continuation_cut *cut, bool skip_restore,
    const twx_input *neutral, const twx_input *right, const twx_input *left,
    uint64_t max_budget)
{
    int result_code = 1;
    uint8_t snapshot[SNAPSHOT_SIZE + 1u];
    size_t written = 0u;
    twx_machine *reference = NULL;
    twx_machine *target = NULL;
    twx_advance_result reference_result;
    twx_advance_result target_result;
    twx_av_sample reference_samples[SAMPLE_CAPACITY];
    twx_av_sample target_samples[SAMPLE_CAPACITY];
    comparison_failure failure = {COMPARISON_EQUAL, "", 0u, 0u, 0u};

    if (create_pair(profile->id, board, image, image_size,
                    &reference, &target) != 0 ||
        prepare_reference(reference, neutral, board, cut, max_budget) != 0 ||
        check_pre_restore_divergence(reference, target, board, cut,
                                     neutral, right, max_budget) != 0 ||
        save_reference_snapshot(reference, snapshot, &written) != 0) {
        goto cleanup;
    }
    if (!skip_restore &&
        twx_machine_restore_snapshot(target, snapshot, written) != TWX_OK) {
        (void)report("HARNESS_FAILURE", "restore refused the exact saved prefix");
        goto cleanup;
    }
    if (!skip_restore && compare_ram(reference, target) != 0) {
        goto cleanup;
    }
    if (!skip_restore) {
        uint8_t resaved[SNAPSHOT_SIZE];
        size_t resaved_written = 0u;

        if (twx_machine_save_snapshot(target, resaved, SNAPSHOT_SIZE,
                                      &resaved_written) != TWX_OK ||
            resaved_written != written ||
            memcmp(resaved, snapshot, written) != 0) {
            (void)report("HARNESS_FAILURE",
                         "restored machine did not re-save identically");
            goto cleanup;
        }
    }
    if (skip_restore) {
        comparison_code comparison = advance_pair(
            reference, target, neutral, cut->clock, 14u, max_budget, false,
            &reference_result, &target_result, reference_samples,
            target_samples, &failure);

        if (comparison != COMPARISON_SAMPLE_MISMATCH ||
            failure.field == NULL || strcmp(failure.field, "color_code") != 0 ||
            failure.guest_color_clock != 214u ||
            failure.reference_value != 0x40u || failure.target_value != 0u ||
            reference_result.requested_color_clocks !=
                target_result.requested_color_clocks ||
            reference_result.consumed_color_clocks !=
                target_result.consumed_color_clocks ||
            reference_result.guest_color_clock_after !=
                target_result.guest_color_clock_after ||
            reference_result.stop_reason != target_result.stop_reason ||
            reference_result.valid_channels != target_result.valid_channels ||
            reference_result.samples_written != target_result.samples_written ||
            reference_result.observed_frame_boundaries !=
                target_result.observed_frame_boundaries) {
            (void)report("ORACLE_MISMATCH", "skipped restore did not produce only the expected first-sample video mismatch");
            goto cleanup;
        }
        result_code = 0;
        goto cleanup;
    }
    if (continue_after_restore(reference, target, neutral, left, board, cut,
                               max_budget, &reference_result, &target_result,
                               reference_samples, target_samples,
                               &failure) != 0) {
        goto cleanup;
    }
    result_code = 0;

cleanup:
    twx_machine_destroy(reference);
    twx_machine_destroy(target);
    return result_code;
}

int main(int argc, char **argv)
{
    static const twx_input neutral = {false, false, false, false,
                                     false, false, false};
    static const twx_input right = {false, false, false, true,
                                    false, false, false};
    static const twx_input left = {false, false, true, false,
                                   false, false, false};
    const profile_name *profile;
    const board_name *board;
    bool skip_restore;
    uint8_t image[32768];
    uint8_t open_bus_image[32768];
    size_t image_size;
    size_t open_bus_image_size;
    twx_profile_info profile_info;
    twx_cartridge_info cartridge_info;
    continuation_cut cut;
    size_t cut_count = 1u;

    if ((argc != 3 && argc != 4) ||
        (profile = find_profile(argv[1])) == NULL ||
        (board = find_board(argv[2])) == NULL ||
        (argc == 4 && strcmp(argv[3], "--skip-restore") != 0)) {
        return report("HARNESS_FAILURE",
                      "usage: twx_snapshot_continue diagnostic|color 2k|4k|f8|f6|f4 [--skip-restore]");
    }
    skip_restore = argc == 4;
    if (skip_restore &&
        (profile->id != TWX_PROFILE_NTSC_DIAGNOSTIC ||
         board->id != TWX_CART_UNBANKED_4K)) {
        return report("HARNESS_FAILURE", "skip-restore control is pinned to diagnostic 4k at CC 214");
    }
    if (twx_profile_get(profile->id, &profile_info) != TWX_OK ||
        profile_info.id != profile->id ||
        profile_info.max_advance_color_clocks == 0u) {
        return report("HARNESS_FAILURE", "explicit profile query failed");
    }
    if (twx_cartridge_get_info(board->id, &cartridge_info) != TWX_OK ||
        cartridge_info.id != board->id ||
        cartridge_info.image_size != board->image_size) {
        return report("HARNESS_FAILURE", "public board metadata disagrees with the independent fixture extent");
    }
    image_size = twx_make_snapshot_continue_fixture(board->id, image,
                                                     sizeof(image));
    if (image_size != board->image_size ||
        image_size != cartridge_info.image_size) {
        return report("HARNESS_FAILURE", "bounded recipe extent disagrees with the explicit board size");
    }
    open_bus_image_size = twx_make_snapshot_continue_open_bus_fixture(
        board->id, open_bus_image, sizeof(open_bus_image));
    if (open_bus_image_size != board->image_size) {
        return report("HARNESS_FAILURE", "open-bus fixture extent disagrees with the explicit board size");
    }

    cut = select_cut(profile, board);
    if (skip_restore) {
        if (cut.kind != CUT_TRACER_214 ||
            run_continuation_cut(profile, board, image, image_size, &cut, true,
                                 &neutral, &right, &left,
                                 profile_info.max_advance_color_clocks) != 0) {
            return 1;
        }
        (void)puts("SNAPSHOT_CONTINUE_SKIP_RESTORE_CAUGHT");
        return 0;
    }

    if (run_continuation_cut(profile, board, image, image_size, &cut, false,
                             &neutral, &right, &left,
                             profile_info.max_advance_color_clocks) != 0) {
        return 1;
    }
    if (profile->id == TWX_PROFILE_NTSC_DIAGNOSTIC &&
        board->id == TWX_CART_UNBANKED_4K) {
        continuation_cut frame_cut = {CUT_FRAME_703, 703u};
        if (run_continuation_cut(profile, board, image, image_size,
                                 &frame_cut, false, &neutral, &right, &left,
                                 profile_info.max_advance_color_clocks) != 0) {
            return 1;
        }
        cut_count++;
    }
    if (profile->id == TWX_PROFILE_NTSC_COLOR &&
        board->id == TWX_CART_UNBANKED_4K) {
        continuation_cut audio_cut = {CUT_AUDIO_700, 700u};
        if (run_continuation_cut(profile, board, image, image_size,
                                 &audio_cut, false, &neutral, &right, &left,
                                 profile_info.max_advance_color_clocks) != 0) {
            return 1;
        }
        cut_count++;
    }
    {
        continuation_cut open_bus_cut = {CUT_OPEN_BUS, 42u};
        if (run_open_bus_cut(profile, board, open_bus_image,
                             open_bus_image_size, &open_bus_cut, &neutral,
                             profile_info.max_advance_color_clocks) != 0) {
            return 1;
        }
        cut_count++;
    }
    if (cut_count != ((board->id == TWX_CART_UNBANKED_4K &&
                       (profile->id == TWX_PROFILE_NTSC_DIAGNOSTIC ||
                        profile->id == TWX_PROFILE_NTSC_COLOR))
                          ? 3u
                          : 2u)) {
        return report("HARNESS_FAILURE", "positive case omitted a selected continuation cut");
    }
    (void)printf("SNAPSHOT_CONTINUE_PASS profile=%s board=%s\n",
                 profile->token, board->token);
    return 0;
}
