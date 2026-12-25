#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

enum {
    UNBANKED_ROM_SIZE = 4096,
    F8_ROM_SIZE = 8192,
    SNAPSHOT_SIZE = 692,
    SNAPSHOT_ACTIVE_BANK_OFFSET = 371,
    FOLLOWUP_CLOCKS = 96
};

enum {
    SNAPSHOT_OFF_PROFILE = 16,
    SNAPSHOT_OFF_BOARD = 20,
    SNAPSHOT_OFF_HEADER_SIZE = 10,
    SNAPSHOT_OFF_RESERVED = 12,
    SNAPSHOT_OFF_PAYLOAD_SIZE = 28,
    SNAPSHOT_OFF_CPU_DIVIDER = 342,
    SNAPSHOT_OFF_UNSUPPORTED_EXECUTION = 363,
    SNAPSHOT_OFF_ACTIVE_BANK = 371,
    SNAPSHOT_OFF_V5_NOISE_REGISTER = 394,
    SNAPSHOT_OFF_V5_RESAMPLE_PHASE = 405
};

/* Project-authored diagnostic guests. Their bytes are assembled here from
 * documented 6502 instructions; no upstream binary, game, or firmware is
 * used. The expected RAM markers are literal guest-visible effects. */
static void build_unbanked_probe(uint8_t image[UNBANKED_ROM_SIZE],
                                 uint8_t marker)
{
    static const uint8_t prefix[] = {0xa9u}; /* LDA #marker */
    size_t offset = sizeof(prefix);
    uint16_t loop_address;

    memset(image, 0xeau, UNBANKED_ROM_SIZE);
    memcpy(image, prefix, sizeof(prefix));
    image[offset++] = marker;
    image[offset++] = 0x85u; /* STA $80 */
    image[offset++] = 0x80u;
    loop_address = (uint16_t)(0xf000u + offset);
    image[offset++] = 0x4cu; /* JMP loop_address */
    image[offset++] = (uint8_t)loop_address;
    image[offset] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

/* Bank 1 boots by selecting F8 bank 0. The first instruction at the same PC
 * in bank 0 writes 0x11 to RIOT RAM and loops. The reset vector is valid in
 * both banks so host reset can deliberately move a target back to bank 1. */
static void build_f8_probe(uint8_t image[F8_ROM_SIZE])
{
    static const uint8_t bank0_continuation[] = {
        0xa9u, 0x11u,             /* F005: LDA #$11 */
        0x85u, 0x80u,             /* F007: STA $80 */
        0x4cu, 0x09u, 0xf0u      /* F009: JMP $F009 */
    };
    static const uint8_t bank1_reset_program[] = {
        0xa9u, 0x00u,             /* F000: LDA #$00 */
        0x8du, 0xf8u, 0x1fu      /* F002: STA F8 hotspot, select bank 0 */
    };

    memset(image, 0xeau, F8_ROM_SIZE);
    memcpy(image + 5u, bank0_continuation, sizeof(bank0_continuation));
    memcpy(image + 4096u, bank1_reset_program,
           sizeof(bank1_reset_program));
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
    image[4096u + 0xffcu] = 0x00u;
    image[4096u + 0xffdu] = 0xf0u;
}

static void build_stop_probe(uint8_t image[UNBANKED_ROM_SIZE])
{
    memset(image, 0xeau, UNBANKED_ROM_SIZE);
    image[0] = 0x02u; /* Project-authored unsupported 6507 opcode. */
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static bool begin_machine(twx_machine **machine,
                          twx_profile_id profile,
                          twx_cartridge_id board,
                          const uint8_t *image,
                          size_t image_size)
{
    *machine = NULL;
    if (twx_machine_create(profile, machine) != TWX_OK || *machine == NULL) {
        return false;
    }
    if (twx_machine_load_cartridge(*machine, board, image, image_size) !=
        TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
        return false;
    }
    return true;
}

static bool advance_plain(twx_machine *machine,
                          uint64_t budget,
                          uint64_t expected_clock_after)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result = {0};

    return twx_machine_advance(machine, &input, budget, &output, &result) ==
               TWX_OK &&
           result.requested_color_clocks == budget &&
           result.consumed_color_clocks == budget &&
           result.guest_color_clock_after == expected_clock_after &&
           result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result.valid_channels == 0u && result.samples_written == 0u;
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

static bool same_sample(const twx_av_sample *left,
                        const twx_av_sample *right)
{
    return left->color_code == right->color_code &&
           left->video_flags == right->video_flags &&
           left->audio_channel_0 == right->audio_channel_0 &&
           left->audio_channel_1 == right->audio_channel_1;
}

static bool same_samples(const twx_av_sample *left,
                         const twx_av_sample *right,
                         size_t count)
{
    size_t i;
    for (i = 0u; i < count; ++i) {
        if (!same_sample(&left[i], &right[i])) {
            return false;
        }
    }
    return true;
}

static bool advance_capture(twx_machine *machine,
                            const twx_input *input,
                            twx_av_sample samples[FOLLOWUP_CLOCKS + 2],
                            twx_advance_result *result)
{
    twx_output_buffers output = {
        samples,
        FOLLOWUP_CLOCKS,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    memset(samples, 0xa5, sizeof(twx_av_sample) * (FOLLOWUP_CLOCKS + 2u));
    return twx_machine_advance(machine, input, FOLLOWUP_CLOCKS, &output,
                               result) == TWX_OK;
}

static bool advance_to_unsupported_stop(twx_machine *machine)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    unsigned int clock;

    for (clock = 0u; clock < 64u; ++clock) {
        twx_advance_result result = {0};
        if (twx_machine_advance(machine, &input, 1u, &output, &result) !=
                TWX_OK ||
            result.requested_color_clocks != 1u ||
            result.consumed_color_clocks > 1u ||
            (result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION &&
             result.consumed_color_clocks != 1u)) {
            return false;
        }
        if (result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION) {
            return result.guest_color_clock_after > 0u;
        }
    }
    return false;
}

static bool save_snapshot(twx_machine *machine,
                          uint8_t bytes[SNAPSHOT_SIZE])
{
    size_t written = 0u;
    return twx_machine_save_snapshot(machine, bytes, SNAPSHOT_SIZE, &written) ==
               TWX_OK &&
           written == SNAPSHOT_SIZE;
}

static bool same_allocation_stats(twx_test_allocation_stats left,
                                  twx_test_allocation_stats right)
{
    return left.attempts == right.attempts &&
           left.successes == right.successes &&
           left.requested_bytes == right.requested_bytes &&
           left.live_bytes == right.live_bytes &&
           left.peak_bytes == right.peak_bytes;
}

static size_t count_different_bytes(const uint8_t *left,
                                    const uint8_t *right,
                                    size_t begin,
                                    size_t end)
{
    size_t count = 0u;
    size_t index;
    for (index = begin; index < end; ++index) {
        if (left[index] != right[index]) {
            ++count;
        }
    }
    return count;
}

static bool snapshot_equal(twx_machine *left,
                           twx_machine *right,
                           uint8_t left_bytes[SNAPSHOT_SIZE],
                           uint8_t right_bytes[SNAPSHOT_SIZE])
{
    size_t left_written = 0u;
    size_t right_written = 0u;

    return twx_machine_save_snapshot(left, left_bytes, SNAPSHOT_SIZE,
                                     &left_written) == TWX_OK &&
           twx_machine_save_snapshot(right, right_bytes, SNAPSHOT_SIZE,
                                     &right_written) == TWX_OK &&
           left_written == SNAPSHOT_SIZE && right_written == SNAPSHOT_SIZE &&
           memcmp(left_bytes, right_bytes, SNAPSHOT_SIZE) == 0;
}

static bool test_partial_clock_contract(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    uint8_t saved[SNAPSHOT_SIZE + 4u];
    uint8_t repeated[SNAPSHOT_SIZE + 4u];
    uint8_t target_after[SNAPSHOT_SIZE];
    uint8_t source_ram[TWX_RIOT_RAM_SIZE];
    uint8_t target_ram[TWX_RIOT_RAM_SIZE];
    uint8_t source_marker = 0u;
    twx_av_sample source_samples[FOLLOWUP_CLOCKS + 2u];
    twx_av_sample target_samples[FOLLOWUP_CLOCKS + 2u];
    twx_advance_result source_result = {0};
    twx_advance_result target_result = {0};
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    const twx_input input = {true, false, false, false, true, false, false};
    size_t queried_size = 0u;
    size_t written = SIZE_MAX;
    bool ok = false;

    build_unbanked_probe(image, 0x5au);
    if (!begin_machine(&source, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image)) ||
        !begin_machine(&target, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image))) {
        goto cleanup;
    }
    if (!advance_plain(source, 65u, 65u) ||
        !advance_plain(target, 101u, 101u) ||
        twx_machine_read_riot_ram(source, 0u, &source_marker, 1u) !=
            TWX_OK ||
        source_marker != 0x5au) {
        goto cleanup;
    }
    if (twx_machine_snapshot_size(source, &queried_size) != TWX_OK ||
        queried_size != SNAPSHOT_SIZE) {
        goto cleanup;
    }

    memset(saved, 0xa5, sizeof(saved));
    memset(repeated, 0xa5, sizeof(repeated));
    if (twx_machine_save_snapshot(source, saved, sizeof(saved), &written) !=
            TWX_OK ||
        written != SNAPSHOT_SIZE ||
        twx_machine_save_snapshot(source, repeated, sizeof(repeated),
                                  &written) != TWX_OK ||
        written != SNAPSHOT_SIZE ||
        memcmp(saved, repeated, SNAPSHOT_SIZE) != 0 ||
        memcmp(saved + SNAPSHOT_SIZE, "\xa5\xa5\xa5\xa5", 4u) != 0 ||
        memcmp(repeated + SNAPSHOT_SIZE, "\xa5\xa5\xa5\xa5", 4u) != 0) {
        goto cleanup;
    }

    if (twx_machine_restore_snapshot(target, saved, SNAPSHOT_SIZE) != TWX_OK ||
        twx_machine_save_snapshot(target, target_after, sizeof(target_after),
                                  &written) != TWX_OK ||
        written != SNAPSHOT_SIZE ||
        memcmp(target_after, saved, SNAPSHOT_SIZE) != 0 ||
        memcmp(saved, repeated, SNAPSHOT_SIZE) != 0) {
        goto cleanup;
    }

    if (!advance_capture(source, &input, source_samples, &source_result) ||
        !advance_capture(target, &input, target_samples, &target_result) ||
        !same_result(&source_result, &target_result) ||
        source_result.requested_color_clocks != FOLLOWUP_CLOCKS ||
        source_result.consumed_color_clocks != FOLLOWUP_CLOCKS ||
        source_result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        source_result.guest_color_clock_after != 161u ||
        source_result.valid_channels !=
            (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        source_result.samples_written != FOLLOWUP_CLOCKS ||
        source_result.observed_frame_boundaries != 0u ||
        !same_samples(source_samples, target_samples, FOLLOWUP_CLOCKS) ||
        !same_sample(&source_samples[FOLLOWUP_CLOCKS],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&source_samples[FOLLOWUP_CLOCKS + 1u],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&target_samples[FOLLOWUP_CLOCKS],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&target_samples[FOLLOWUP_CLOCKS + 1u],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        twx_machine_read_riot_ram(source, 0u, source_ram,
                                  sizeof(source_ram)) != TWX_OK ||
        twx_machine_read_riot_ram(target, 0u, target_ram,
                                  sizeof(target_ram)) != TWX_OK ||
        memcmp(source_ram, target_ram, sizeof(source_ram)) != 0 ||
        source_ram[0u] != 0x5au) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_machine_destroy(source);
    twx_machine_destroy(target);
    return ok;
}

static bool test_active_f8_bank_restore(void)
{
    uint8_t image[F8_ROM_SIZE];
    uint8_t source_snapshot[SNAPSHOT_SIZE];
    uint8_t target_bank1_snapshot[SNAPSHOT_SIZE];
    uint8_t restored_snapshot[SNAPSHOT_SIZE];
    twx_av_sample source_samples[FOLLOWUP_CLOCKS + 2u];
    twx_av_sample target_samples[FOLLOWUP_CLOCKS + 2u];
    twx_advance_result source_result = {0};
    twx_advance_result target_result = {0};
    uint8_t source_marker = 0u;
    uint8_t target_marker = 0u;
    uint8_t source_ram[TWX_RIOT_RAM_SIZE];
    uint8_t target_ram[TWX_RIOT_RAM_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    const twx_input input = {0};
    size_t source_written = 0u;
    size_t target_written = 0u;
    size_t restored_written = 0u;
    bool ok = false;

    build_f8_probe(image);
    if (!begin_machine(&source, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_BANKED_F8_8K, image, sizeof(image)) ||
        !begin_machine(&target, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_BANKED_F8_8K, image, sizeof(image))) {
        goto cleanup;
    }

    /* The guest selects F8 bank 0; the bank-specific continuation writes
     * 0x11, giving an independent semantic observation of the selected ROM. */
    if (!advance_plain(source, 65u, 65u) ||
        !advance_plain(target, 65u, 65u) ||
        twx_machine_read_riot_ram(source, 0u, &source_marker, 1u) !=
            TWX_OK ||
        source_marker != 0x11u ||
        twx_machine_read_riot_ram(target, 0u, &target_marker, 1u) !=
            TWX_OK ||
        target_marker != 0x11u ||
        twx_machine_save_snapshot(source, source_snapshot,
                                  sizeof(source_snapshot),
                                  &source_written) != TWX_OK ||
        source_written != SNAPSHOT_SIZE ||
        source_snapshot[SNAPSHOT_ACTIVE_BANK_OFFSET] != 0u) {
        goto cleanup;
    }

    /* Drive the target through bank 0, then the public reset call restores
     * its documented starting bank (F8 bank 1) before applying the snapshot. */
    if (twx_machine_reset(target) != TWX_OK ||
        twx_machine_save_snapshot(target, target_bank1_snapshot,
                                  sizeof(target_bank1_snapshot),
                                  &target_written) != TWX_OK ||
        target_written != SNAPSHOT_SIZE ||
        target_bank1_snapshot[SNAPSHOT_ACTIVE_BANK_OFFSET] != 1u ||
        twx_machine_restore_snapshot(target, source_snapshot,
                                     SNAPSHOT_SIZE) != TWX_OK ||
        twx_machine_save_snapshot(target, restored_snapshot,
                                  sizeof(restored_snapshot),
                                  &restored_written) != TWX_OK ||
        restored_written != SNAPSHOT_SIZE ||
        memcmp(restored_snapshot, source_snapshot, SNAPSHOT_SIZE) != 0) {
        goto cleanup;
    }

    if (!advance_capture(source, &input, source_samples, &source_result) ||
        !advance_capture(target, &input, target_samples, &target_result) ||
        !same_result(&source_result, &target_result) ||
        source_result.requested_color_clocks != FOLLOWUP_CLOCKS ||
        source_result.consumed_color_clocks != FOLLOWUP_CLOCKS ||
        source_result.guest_color_clock_after != 161u ||
        source_result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        source_result.valid_channels !=
            (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        source_result.samples_written != FOLLOWUP_CLOCKS ||
        source_result.observed_frame_boundaries != 0u ||
        !same_samples(source_samples, target_samples, FOLLOWUP_CLOCKS) ||
        !same_sample(&source_samples[FOLLOWUP_CLOCKS],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&source_samples[FOLLOWUP_CLOCKS + 1u],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&target_samples[FOLLOWUP_CLOCKS],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&target_samples[FOLLOWUP_CLOCKS + 1u],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        twx_machine_read_riot_ram(source, 0u, source_ram,
                                  sizeof(source_ram)) != TWX_OK ||
        twx_machine_read_riot_ram(target, 0u, target_ram,
                                  sizeof(target_ram)) != TWX_OK ||
        memcmp(source_ram, target_ram, sizeof(source_ram)) != 0 ||
        source_ram[0u] != 0x11u) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_machine_destroy(source);
    twx_machine_destroy(target);
    return ok;
}

static bool test_stopped_state_restore(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    uint8_t snapshot[SNAPSHOT_SIZE];
    uint8_t restored[SNAPSHOT_SIZE];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    const twx_input input = {0};
    twx_av_sample source_samples[3];
    twx_av_sample target_samples[3];
    twx_output_buffers source_output = {
        source_samples, 3u, (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    twx_output_buffers target_output = {
        target_samples, 3u, (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    twx_advance_result source_result = {0};
    twx_advance_result target_result = {0};
    bool ok = false;

    build_stop_probe(image);
    if (!begin_machine(&source, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image)) ||
        !begin_machine(&target, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image)) ||
        !advance_to_unsupported_stop(source) || !save_snapshot(source, snapshot) ||
        twx_machine_restore_snapshot(target, snapshot, sizeof(snapshot)) !=
            TWX_OK ||
        !save_snapshot(target, restored) ||
        memcmp(snapshot, restored, sizeof(snapshot)) != 0) {
        goto cleanup;
    }

    memset(source_samples, 0xa5, sizeof(source_samples));
    memset(target_samples, 0xa5, sizeof(target_samples));
    if (twx_machine_advance(source, &input, 3u, &source_output,
                            &source_result) != TWX_OK ||
        twx_machine_advance(target, &input, 3u, &target_output,
                            &target_result) != TWX_OK ||
        !same_result(&source_result, &target_result) ||
        source_result.requested_color_clocks != 3u ||
        source_result.consumed_color_clocks != 0u ||
        source_result.guest_color_clock_after == 0u ||
        source_result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        source_result.valid_channels !=
            (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        source_result.samples_written != 0u ||
        memcmp(source_samples, "\xa5\xa5\xa5\xa5\xa5\xa5\xa5\xa5\xa5\xa5\xa5\xa5",
               sizeof(source_samples)) != 0 ||
        memcmp(target_samples, source_samples, sizeof(source_samples)) != 0) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_machine_destroy(source);
    twx_machine_destroy(target);
    return ok;
}

static bool make_probe_snapshot(twx_profile_id profile,
                                twx_cartridge_id board,
                                const uint8_t *image,
                                size_t image_size,
                                uint64_t clocks,
                                uint8_t snapshot[SNAPSHOT_SIZE])
{
    twx_machine *machine = NULL;
    const bool ok = begin_machine(&machine, profile, board, image, image_size) &&
                    advance_plain(machine, clocks, clocks) &&
                    save_snapshot(machine, snapshot);
    twx_machine_destroy(machine);
    return ok;
}

static bool refused_restore_preserves(twx_profile_id profile,
                                      twx_cartridge_id board,
                                      const uint8_t *image,
                                      size_t image_size,
                                      const uint8_t *candidate,
                                      size_t candidate_size,
                                      twx_status expected_status)
{
    uint8_t before[SNAPSHOT_SIZE];
    uint8_t after[SNAPSHOT_SIZE];
    uint8_t candidate_before[SNAPSHOT_SIZE + 1u];
    uint8_t subject_ram[TWX_RIOT_RAM_SIZE];
    uint8_t control_ram[TWX_RIOT_RAM_SIZE];
    twx_av_sample subject_samples[FOLLOWUP_CLOCKS + 2];
    twx_av_sample control_samples[FOLLOWUP_CLOCKS + 2];
    twx_advance_result subject_result = {0};
    twx_advance_result control_result = {0};
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    const twx_input input = {true, false, true, false, true, false, true};
    const bool check_candidate =
        candidate != NULL && candidate_size <= sizeof(candidate_before);
    bool ok = false;

    /* A refusal must leave the caller's buffer byte-identical as well as the
     * live machine. Keep a private copy of exactly the offered span. */
    if (check_candidate) {
        memcpy(candidate_before, candidate, candidate_size);
    }
    if (!begin_machine(&subject, profile, board, image, image_size) ||
        !begin_machine(&control, profile, board, image, image_size) ||
        !advance_plain(subject, 65u, 65u) ||
        !advance_plain(control, 65u, 65u) ||
        !save_snapshot(subject, before) ||
        twx_machine_restore_snapshot(subject, candidate, candidate_size) !=
            expected_status ||
        (check_candidate &&
         memcmp(candidate_before, candidate, candidate_size) != 0) ||
        !save_snapshot(subject, after) ||
        memcmp(before, after, sizeof(before)) != 0 ||
        !advance_capture(subject, &input, subject_samples, &subject_result) ||
        !advance_capture(control, &input, control_samples, &control_result) ||
        !same_result(&subject_result, &control_result) ||
        subject_result.requested_color_clocks != FOLLOWUP_CLOCKS ||
        subject_result.consumed_color_clocks != FOLLOWUP_CLOCKS ||
        subject_result.guest_color_clock_after != 161u ||
        subject_result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        subject_result.valid_channels !=
            (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) ||
        subject_result.samples_written != FOLLOWUP_CLOCKS ||
        !same_samples(subject_samples, control_samples, FOLLOWUP_CLOCKS) ||
        !same_sample(&subject_samples[FOLLOWUP_CLOCKS],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&subject_samples[FOLLOWUP_CLOCKS + 1u],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&control_samples[FOLLOWUP_CLOCKS],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        !same_sample(&control_samples[FOLLOWUP_CLOCKS + 1u],
                     &(twx_av_sample){0xa5u, 0xa5u, 0xa5u, 0xa5u}) ||
        twx_machine_read_riot_ram(subject, 0u, subject_ram,
                                  sizeof(subject_ram)) != TWX_OK ||
        twx_machine_read_riot_ram(control, 0u, control_ram,
                                  sizeof(control_ram)) != TWX_OK ||
        memcmp(subject_ram, control_ram, sizeof(subject_ram)) != 0) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

static bool test_save_refusal_and_span_contract(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    uint8_t expected[SNAPSHOT_SIZE];
    uint8_t exact[SNAPSHOT_SIZE];
    uint8_t larger[SNAPSHOT_SIZE + 8u];
    uint8_t guarded[SNAPSHOT_SIZE + 8u];
    uint8_t original[SNAPSHOT_SIZE + 8u];
    twx_machine *empty = NULL;
    twx_machine *loaded = NULL;
    size_t queried = 0x1234u;
    size_t written = SIZE_MAX;
    bool ok = false;

    build_unbanked_probe(image, 0x5au);
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &empty) != TWX_OK ||
        empty == NULL ||
        !begin_machine(&loaded, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image))) {
        goto cleanup;
    }

    if (twx_machine_snapshot_size(loaded, NULL) != TWX_INVALID_ARGUMENT ||
        twx_machine_snapshot_size(NULL, &queried) != TWX_INVALID_ARGUMENT ||
        queried != 0x1234u ||
        twx_machine_snapshot_size(empty, &queried) != TWX_NO_CARTRIDGE ||
        queried != 0x1234u ||
        twx_machine_save_snapshot(NULL, guarded, sizeof(guarded), &written) !=
            TWX_INVALID_ARGUMENT ||
        written != 0u) {
        goto cleanup;
    }

    memset(guarded, 0x6du, sizeof(guarded));
    memcpy(original, guarded, sizeof(guarded));
    written = 0xfeedu;
    if (twx_machine_save_snapshot(empty, guarded, sizeof(guarded), &written) !=
            TWX_NO_CARTRIDGE ||
        written != 0u || memcmp(guarded, original, sizeof(guarded)) != 0) {
        goto cleanup;
    }
    written = 0xfeedu;
    if (twx_machine_save_snapshot(loaded, NULL, sizeof(guarded), &written) !=
            TWX_INVALID_ARGUMENT ||
        written != 0u ||
        twx_machine_save_snapshot(loaded, guarded, sizeof(guarded), NULL) !=
            TWX_INVALID_ARGUMENT ||
        memcmp(guarded, original, sizeof(guarded)) != 0) {
        goto cleanup;
    }

    if (twx_machine_snapshot_size(loaded, &queried) != TWX_OK ||
        queried != SNAPSHOT_SIZE ||
        twx_machine_save_snapshot(loaded, exact, sizeof(exact), &written) !=
            TWX_OK ||
        written != SNAPSHOT_SIZE || !save_snapshot(loaded, expected) ||
        memcmp(exact, expected, sizeof(exact)) != 0 ||
        exact[8] != 8u || exact[392] != 68u) {
        goto cleanup;
    }

    memset(guarded, 0x6du, sizeof(guarded));
    memcpy(original, guarded, sizeof(guarded));
    written = 0xfeedu;
    if (twx_machine_save_snapshot(loaded, guarded, 0u, &written) !=
            TWX_OUTPUT_TOO_SMALL ||
        written != 0u || memcmp(guarded, original, sizeof(guarded)) != 0) {
        goto cleanup;
    }
    written = 0xfeedu;
    /* Both the historic capacity and one byte short of the current extent must
     * report TWX_OUTPUT_TOO_SMALL with written 0 and leave both the destination
     * prefix and the canary tail untouched. */
    if (twx_machine_save_snapshot(loaded, guarded, 561u, &written) !=
            TWX_OUTPUT_TOO_SMALL || written != 0u ||
        memcmp(guarded, original, sizeof(guarded)) != 0) goto cleanup;
    written = 0xfeedu;
    if (twx_machine_save_snapshot(loaded, guarded, 691u, &written) !=
            TWX_OUTPUT_TOO_SMALL ||
        written != 0u || memcmp(guarded, original, sizeof(guarded)) != 0) {
        goto cleanup;
    }
    memset(larger, 0x6du, sizeof(larger));
    written = 0u;
    if (twx_machine_save_snapshot(loaded, larger, sizeof(larger), &written) !=
            TWX_OK ||
        written != SNAPSHOT_SIZE ||
        memcmp(larger, expected, SNAPSHOT_SIZE) != 0 ||
        memcmp(larger + SNAPSHOT_SIZE, "\x6d\x6d\x6d\x6d\x6d\x6d\x6d\x6d",
               sizeof(larger) - SNAPSHOT_SIZE) != 0) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_machine_destroy(empty);
    twx_machine_destroy(loaded);
    return ok;
}

static bool test_restore_refusal_matrix(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    uint8_t other_image[UNBANKED_ROM_SIZE];
    uint8_t f8_image[F8_ROM_SIZE];
    uint8_t subject_state[SNAPSHOT_SIZE];
    uint8_t offered[SNAPSHOT_SIZE];
    uint8_t malformed[SNAPSHOT_SIZE + 1u];

    build_unbanked_probe(image, 0x5au);
    build_unbanked_probe(other_image, 0x7bu);
    build_f8_probe(f8_image);
    if (!make_probe_snapshot(TWX_PROFILE_NTSC_DIAGNOSTIC,
                             TWX_CART_UNBANKED_4K, image, sizeof(image),
                             101u, offered)) {
        return false;
    }
    if (!make_probe_snapshot(TWX_PROFILE_NTSC_DIAGNOSTIC,
                             TWX_CART_UNBANKED_4K, image, sizeof(image),
                             65u, subject_state)) {
        return false;
    }
    memcpy(malformed, offered, sizeof(offered));
    malformed[SNAPSHOT_SIZE] = 0xa5u;
    malformed[SNAPSHOT_OFF_HEADER_SIZE] = 63u;
    /* Check historic extents as well as zero and both current boundaries. */
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   offered, 0u, TWX_INVALID_SNAPSHOT) ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   offered, 559u, TWX_INVALID_SNAPSHOT) ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   offered, 560u, TWX_INVALID_SNAPSHOT) ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   offered, 561u, TWX_INVALID_SNAPSHOT) ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   offered, 691u, TWX_INVALID_SNAPSHOT) ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE + 1u,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }

    memcpy(malformed, offered, sizeof(offered));
    malformed[0] ^= 0x01u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    memcpy(malformed, offered, sizeof(offered));
    malformed[SNAPSHOT_OFF_HEADER_SIZE] = 63u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    memcpy(malformed, offered, sizeof(offered));
    malformed[SNAPSHOT_OFF_RESERVED] = 1u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    memcpy(malformed, offered, sizeof(offered));
    malformed[SNAPSHOT_OFF_PAYLOAD_SIZE] = 0x33u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    /* Version 9 is a known version (PAL); on an NTSC record it is a version x
     * profile domain mismatch, which is INVALID rather than UNSUPPORTED. */
    memcpy(malformed, offered, sizeof(offered));
    malformed[8] = 9u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    /* Version 10 stays outside the known set and must remain UNSUPPORTED. */
    memcpy(malformed, offered, sizeof(offered));
    malformed[8] = 10u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_UNSUPPORTED_SNAPSHOT_VERSION)) {
        return false;
    }

    /* Named control: encoder-impossible appended fields. resample_phase at
     * 39,375,000 (0x0258d098) is the resampler denominator, one step outside
     * the domain; noise_register 32 is one step above its five-bit maximum.
     * Both are refused as invalid before the commit boundary. */
    memcpy(malformed, offered, sizeof(offered));
    malformed[SNAPSHOT_OFF_V5_RESAMPLE_PHASE] = 0x98u;
    malformed[SNAPSHOT_OFF_V5_RESAMPLE_PHASE + 1u] = 0xd0u;
    malformed[SNAPSHOT_OFF_V5_RESAMPLE_PHASE + 2u] = 0x58u;
    malformed[SNAPSHOT_OFF_V5_RESAMPLE_PHASE + 3u] = 0x02u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    memcpy(malformed, offered, sizeof(offered));
    malformed[SNAPSHOT_OFF_V5_NOISE_REGISTER] = 32u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }

    memcpy(malformed, offered, sizeof(offered));
    malformed[SNAPSHOT_OFF_UNSUPPORTED_EXECUTION] = 2u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    memcpy(malformed, offered, sizeof(offered));
    malformed[64] ^= 0x11u;
    malformed[65] ^= 0x22u;
    malformed[66] ^= 0x33u;
    malformed[SNAPSHOT_OFF_ACTIVE_BANK] = 1u;
    if (count_different_bytes(subject_state, malformed, 64u,
                              SNAPSHOT_OFF_CPU_DIVIDER) < 3u ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }
    memcpy(malformed, offered, sizeof(offered));
    malformed[64] ^= 0x11u;
    malformed[65] ^= 0x22u;
    malformed[66] ^= 0x33u;
    malformed[SNAPSHOT_OFF_CPU_DIVIDER] =
        (uint8_t)((malformed[SNAPSHOT_OFF_CPU_DIVIDER] + 1u) % 3u);
    if (count_different_bytes(subject_state, malformed, 64u,
                              SNAPSHOT_OFF_CPU_DIVIDER) < 3u ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_INVALID_SNAPSHOT)) {
        return false;
    }

    /* Named control: wrong cartridge identity. A single flipped digest byte
     * and a different known board both refuse as identity mismatches. */
    memcpy(malformed, offered, sizeof(offered));
    malformed[32] ^= 0x01u;
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_SNAPSHOT_MISMATCH)) {
        return false;
    }
    if (!refused_restore_preserves(TWX_PROFILE_NTSC_COLOR,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   offered, SNAPSHOT_SIZE,
                                   TWX_SNAPSHOT_MISMATCH) ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, other_image,
                                   sizeof(other_image), offered, SNAPSHOT_SIZE,
                                   TWX_SNAPSHOT_MISMATCH)) {
        return false;
    }
    if (!make_probe_snapshot(TWX_PROFILE_NTSC_DIAGNOSTIC,
                             TWX_CART_BANKED_F8_8K, f8_image,
                             sizeof(f8_image), 101u, malformed) ||
        !refused_restore_preserves(TWX_PROFILE_NTSC_DIAGNOSTIC,
                                   TWX_CART_UNBANKED_4K, image, sizeof(image),
                                   malformed, SNAPSHOT_SIZE,
                                   TWX_SNAPSHOT_MISMATCH)) {
        return false;
    }
    return true;
}

static bool test_restore_argument_refusals(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    uint8_t snapshot[SNAPSHOT_SIZE];
    twx_machine *empty = NULL;
    twx_machine *loaded = NULL;
    bool ok = false;

    build_unbanked_probe(image, 0x5au);
    if (!make_probe_snapshot(TWX_PROFILE_NTSC_DIAGNOSTIC,
                             TWX_CART_UNBANKED_4K, image, sizeof(image),
                             10u, snapshot) ||
        twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &empty) != TWX_OK ||
        empty == NULL ||
        !begin_machine(&loaded, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image))) {
        goto cleanup;
    }
    if (twx_machine_restore_snapshot(NULL, snapshot, sizeof(snapshot)) !=
            TWX_INVALID_ARGUMENT ||
        twx_machine_restore_snapshot(loaded, NULL, sizeof(snapshot)) !=
            TWX_INVALID_ARGUMENT ||
        twx_machine_restore_snapshot(empty, snapshot, sizeof(snapshot)) !=
            TWX_NO_CARTRIDGE) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_machine_destroy(empty);
    twx_machine_destroy(loaded);
    return ok;
}

static bool test_preservation_control_detects_difference(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    uint8_t before[SNAPSHOT_SIZE];
    uint8_t offered[SNAPSHOT_SIZE];
    uint8_t after[SNAPSHOT_SIZE];
    twx_machine *subject = NULL;
    bool ok = false;

    build_unbanked_probe(image, 0x5au);
    if (!begin_machine(&subject, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image)) ||
        !advance_plain(subject, 65u, 65u) || !save_snapshot(subject, before) ||
        !make_probe_snapshot(TWX_PROFILE_NTSC_DIAGNOSTIC,
                             TWX_CART_UNBANKED_4K, image, sizeof(image),
                             101u, offered) ||
        twx_machine_restore_snapshot(subject, offered, sizeof(offered)) !=
            TWX_OK ||
        !save_snapshot(subject, after)) {
        goto cleanup;
    }
    if (memcmp(before, after, sizeof(before)) == 0) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_machine_destroy(subject);
    return ok;
}

static bool test_snapshot_calls_do_not_allocate(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    uint8_t snapshot[SNAPSHOT_SIZE];
    uint8_t malformed[SNAPSHOT_SIZE];
    uint8_t short_snapshot[SNAPSHOT_SIZE - 2u];
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    size_t size = 0u;
    size_t written = 0u;
    twx_test_allocation_stats before;
    twx_test_allocation_stats after;
    bool guard_pending;
    bool ok = false;

    build_unbanked_probe(image, 0x5au);
    if (!begin_machine(&source, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image)) ||
        !begin_machine(&target, TWX_PROFILE_NTSC_DIAGNOSTIC,
                       TWX_CART_UNBANKED_4K, image, sizeof(image)) ||
        !advance_plain(source, 65u, 65u) || !save_snapshot(source, snapshot)) {
        goto cleanup;
    }
    memcpy(malformed, snapshot, sizeof(malformed));
    malformed[SNAPSHOT_OFF_ACTIVE_BANK] = 1u;
    before = twx_test_allocation_query();
    twx_test_fail_next_machine_allocation();
    if (twx_machine_snapshot_size(source, &size) != TWX_OK ||
        size != SNAPSHOT_SIZE ||
        twx_machine_snapshot_size(source, NULL) != TWX_INVALID_ARGUMENT ||
        twx_machine_save_snapshot(source, snapshot, sizeof(snapshot),
                                  &written) != TWX_OK ||
        written != SNAPSHOT_SIZE ||
        twx_machine_restore_snapshot(target, snapshot, sizeof(snapshot)) !=
            TWX_OK ||
        twx_machine_save_snapshot(source, snapshot, sizeof(snapshot) - 1u,
                                  &written) != TWX_OUTPUT_TOO_SMALL ||
        written != 0u ||
        twx_machine_restore_snapshot(target, short_snapshot,
                                     sizeof(short_snapshot)) !=
            TWX_INVALID_SNAPSHOT ||
        twx_machine_restore_snapshot(target, malformed, sizeof(malformed)) !=
            TWX_INVALID_SNAPSHOT) {
        twx_test_clear_machine_allocation_failure();
        goto cleanup;
    }
    guard_pending = twx_test_machine_allocation_failure_pending();
    after = twx_test_allocation_query();
    twx_test_clear_machine_allocation_failure();
    if (!guard_pending || !same_allocation_stats(before, after)) {
        goto cleanup;
    }
    ok = true;

cleanup:
    twx_test_clear_machine_allocation_failure();
    twx_machine_destroy(source);
    twx_machine_destroy(target);
    return ok;
}

static int run_contract(void)
{
    if (TWX_SNAPSHOT_FORMAT_VERSION != 8u) {
        (void)printf("# SNAPSHOT_API_MISMATCH: public_format_version expected=8 actual=%u\n",
                     (unsigned)TWX_SNAPSHOT_FORMAT_VERSION);
        return 1;
    }
    const bool partial = test_partial_clock_contract();
    const bool active_bank = test_active_f8_bank_restore();
    const bool stopped = test_stopped_state_restore();
    if (!partial) {
        (void)printf("# SNAPSHOT_API_MISMATCH: contract field=partial_clock\n");
    }
    if (!active_bank) {
        (void)printf("# SNAPSHOT_API_MISMATCH: contract field=active_f8_bank\n");
    }
    if (!stopped) {
        (void)printf("# SNAPSHOT_API_MISMATCH: contract field=stopped_state\n");
    }
    if (partial && active_bank && stopped) {
        (void)printf("SNAPSHOT_API_CONTRACT_PASS size=692 partial_clock=1 f8_bank=1 stopped=1\n");
        return 0;
    }
    return 1;
}

static int run_save_refusal(void)
{
    const bool passed = test_save_refusal_and_span_contract();
    if (passed) {
        (void)printf("SNAPSHOT_SAVE_REFUSAL_PASS canaries=1 written_zero=1\n");
        return 0;
    }
    (void)printf("# SNAPSHOT_API_MISMATCH: save_refusal\n");
    return 1;
}

static int run_restore_refusal(void)
{
    const bool arguments = test_restore_argument_refusals();
    const bool preservation = test_restore_refusal_matrix();
    if (arguments && preservation) {
        (void)printf("SNAPSHOT_RESTORE_REFUSAL_PASS identity=1 framing=1 preservation=1\n");
        return 0;
    }
    if (!arguments) {
        (void)printf("# SNAPSHOT_API_MISMATCH: restore_refusal field=arguments\n");
    }
    if (!preservation) {
        (void)printf("# SNAPSHOT_API_MISMATCH: restore_refusal field=matrix_or_continuation\n");
    }
    return 1;
}

static int run_preservation_control(void)
{
    if (!test_preservation_control_detects_difference()) {
        (void)printf("# SNAPSHOT_CONTROL_FAILURE: expected state difference was not detected\n");
        return 1;
    }
    (void)printf("SNAPSHOT_PRESERVATION_CONTROL detected expected state difference\n");
    return 0;
}

static int run_allocation(void)
{
    if (!test_snapshot_calls_do_not_allocate()) {
        (void)printf("# SNAPSHOT_API_MISMATCH: allocation_attempted_or_guard_consumed\n");
        return 1;
    }
    (void)printf("SNAPSHOT_ALLOCATION_PASS attempts=0 guard=preserved\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        (void)fprintf(stderr,
                      "usage: %s --case={contract|save-refusal|restore-refusal|preservation-control|allocation}\n",
                      argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "--case=contract") == 0) {
        return run_contract();
    }
    if (strcmp(argv[1], "--case=save-refusal") == 0) {
        return run_save_refusal();
    }
    if (strcmp(argv[1], "--case=restore-refusal") == 0) {
        return run_restore_refusal();
    }
    if (strcmp(argv[1], "--case=preservation-control") == 0) {
        return run_preservation_control();
    }
    if (strcmp(argv[1], "--case=allocation") == 0) {
        return run_allocation();
    }
    (void)fprintf(stderr, "unknown snapshot API case: %s\n", argv[1]);
    return 2;
}
