#include "twentysixhundo/twentysixhundo.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A bounded, project-authored malformed cartridge and snapshot corpus. Every
 * byte is assembled here from documented 6502 instructions or derived from a
 * valid 692-byte format-8 record this process saves itself. No upstream
 * binary, game, firmware, external file or random source participates, and no
 * case allocates more than 32 KiB plus 693 bytes.
 *
 * Each case asserts one exact twx_status derived from the documented refusal
 * contract in include/twentysixhundo/twentysixhundo.h: a wrong load extent is
 * TWX_INVALID_IMAGE_SIZE, a null load pointer is TWX_INVALID_ARGUMENT, an
 * unknown board is TWX_UNSUPPORTED_CARTRIDGE, malformed snapshot data is
 * TWX_INVALID_SNAPSHOT, an unknown format version is
 * TWX_UNSUPPORTED_SNAPSHOT_VERSION, and a different loaded identity is
 * TWX_SNAPSHOT_MISMATCH. Every refusal is required to leave the live machine
 * (its public 692-byte re-encode) and the caller's bytes byte-identical. */

enum {
    SNAPSHOT_SIZE = 692,
    ROM_2K_SIZE = 2048,
    ROM_4K_SIZE = 4096,
    ROM_8K_SIZE = 8192,
    ROM_16K_SIZE = 16384,
    ROM_32K_SIZE = 32768,
    STARTUP_CLOCKS = 65,
    FOLLOWUP_CLOCKS = 96,
    MAX_CANDIDATE = SNAPSHOT_SIZE + 1,
    MAX_CART_CASES = 20,
    MAX_SNAPSHOT_CASES = 80
};

/* Snapshot header offsets shared with src/snapshot.c and named by
 * docs/snapshot-format-v6.md. */
enum {
    SNAPSHOT_OFF_VERSION = 8,
    SNAPSHOT_OFF_HEADER_SIZE = 10,
    SNAPSHOT_OFF_RESERVED = 12,
    SNAPSHOT_OFF_PROFILE = 16,
    SNAPSHOT_OFF_BOARD = 20,
    SNAPSHOT_OFF_PAYLOAD_SIZE = 28,
    SNAPSHOT_OFF_DIGEST = 32,
    SNAPSHOT_OFF_PAYLOAD = 64,
    SNAPSHOT_OFF_PLAYER_PHASE = 292,
    SNAPSHOT_OFF_TIA_AUDIO_PHASE = 302,
    SNAPSHOT_OFF_CPU_DIVIDER = 342,
    SNAPSHOT_OFF_UNSUPPORTED_EXECUTION = 363,
    SNAPSHOT_OFF_ACTIVE_BANK = 371,
    SNAPSHOT_OFF_MISSILE_PHASE = 374,
    SNAPSHOT_OFF_V5_NOISE_REGISTER = 394,
    SNAPSHOT_OFF_V5_RESAMPLE_PHASE = 405
};

typedef struct cart_case {
    const char *name;
    twx_cartridge_id board;
    const uint8_t *bytes;
    size_t size;
    twx_status expected_status;
} cart_case;

typedef struct snapshot_case {
    const char *name;
    const uint8_t *bytes;
    size_t size;
    twx_status expected_status;
    bool truncation;
    /* Offer the record from an exact-size heap allocation so ASan catches a
     * read past the declared span (for example byte 561 of a 561-byte record). */
    bool exact_heap;
} snapshot_case;

/* Project-authored diagnostic guest: LDA #marker; STA $80; JMP self. The
 * expected RIOT RAM marker is a literal guest-visible effect. */
static void build_probe(uint8_t image[ROM_4K_SIZE], uint8_t marker)
{
    size_t offset = 0u;
    uint16_t loop_address;

    memset(image, 0xeau, ROM_4K_SIZE);
    image[offset++] = 0xa9u; /* LDA #marker */
    image[offset++] = marker;
    image[offset++] = 0x85u; /* STA $80 */
    image[offset++] = 0x80u;
    loop_address = (uint16_t)(0xf000u + offset);
    image[offset++] = 0x4cu; /* JMP loop_address */
    image[offset++] = (uint8_t)(loop_address & 0xffu);
    image[offset++] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static bool begin_machine(twx_machine **machine,
                          twx_cartridge_id board,
                          const uint8_t *image,
                          size_t image_size)
{
    *machine = NULL;
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) != TWX_OK ||
        *machine == NULL) {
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

static bool advance_capture(twx_machine *machine,
                            const twx_input *input,
                            twx_av_sample samples[FOLLOWUP_CLOCKS + 1u],
                            twx_advance_result *result)
{
    twx_output_buffers output = {
        samples,
        FOLLOWUP_CLOCKS,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };

    memset(samples, 0xa5, sizeof(twx_av_sample) * (FOLLOWUP_CLOCKS + 1u));
    return twx_machine_advance(machine, input, FOLLOWUP_CLOCKS, &output,
                               result) == TWX_OK &&
           result->requested_color_clocks == FOLLOWUP_CLOCKS &&
           result->consumed_color_clocks == FOLLOWUP_CLOCKS &&
           result->guest_color_clock_after ==
               STARTUP_CLOCKS + FOLLOWUP_CLOCKS &&
           result->stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
           result->valid_channels ==
               (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO) &&
           result->samples_written == FOLLOWUP_CLOCKS;
}

static bool save_state(twx_machine *machine, uint8_t out[SNAPSHOT_SIZE])
{
    size_t written = 0u;
    return twx_machine_save_snapshot(machine, out, SNAPSHOT_SIZE, &written) ==
               TWX_OK &&
           written == SNAPSHOT_SIZE;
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

static bool same_sample(const twx_av_sample *left, const twx_av_sample *right)
{
    return left->color_code == right->color_code &&
           left->video_flags == right->video_flags &&
           left->audio_channel_0 == right->audio_channel_0 &&
           left->audio_channel_1 == right->audio_channel_1;
}

static bool sample_is_canary(const twx_av_sample *sample)
{
    return sample->color_code == 0xa5u && sample->video_flags == 0xa5u &&
           sample->audio_channel_0 == 0xa5u &&
           sample->audio_channel_1 == 0xa5u;
}

/* A refused load must preserve the prior cartridge and complete machine
 * session. Compare the public 561-byte re-encode, the caller's offered bytes,
 * and a 96-clock continuation (result and captured samples) against an
 * independent control machine. The opaque machine struct is never inspected. */
static bool cart_refusal_preserves(const uint8_t *probe,
                                   const cart_case *request)
{
    uint8_t before[SNAPSHOT_SIZE];
    uint8_t after[SNAPSHOT_SIZE];
    uint8_t input_copy[ROM_4K_SIZE];
    twx_av_sample subject_samples[FOLLOWUP_CLOCKS + 1u];
    twx_av_sample control_samples[FOLLOWUP_CLOCKS + 1u];
    twx_advance_result subject_result = {0};
    twx_advance_result control_result = {0};
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    const twx_input followup = {true, false, true, false, true, false, true};
    const size_t copy_len =
        request->bytes != NULL && request->size <= sizeof(input_copy)
            ? request->size
            : sizeof(input_copy);
    bool source_unchanged = true;
    bool ok;

    if (request->bytes != NULL) {
        memcpy(input_copy, request->bytes, copy_len);
    }
    ok = begin_machine(&subject, TWX_CART_UNBANKED_4K, probe, ROM_4K_SIZE) &&
         begin_machine(&control, TWX_CART_UNBANKED_4K, probe, ROM_4K_SIZE) &&
         advance_plain(subject, STARTUP_CLOCKS, STARTUP_CLOCKS) &&
         advance_plain(control, STARTUP_CLOCKS, STARTUP_CLOCKS) &&
         save_state(subject, before);
    if (!ok) {
        goto done;
    }

    ok = twx_machine_load_cartridge(subject, request->board, request->bytes,
                                    request->size) ==
         request->expected_status;
    if (request->bytes != NULL) {
        source_unchanged =
            memcmp(input_copy, request->bytes, copy_len) == 0;
    }
    ok = ok && source_unchanged && save_state(subject, after) &&
         memcmp(before, after, sizeof(before)) == 0;
    ok = ok && advance_capture(subject, &followup, subject_samples,
                               &subject_result) &&
         advance_capture(control, &followup, control_samples,
                         &control_result) &&
         same_result(&subject_result, &control_result) &&
         memcmp(subject_samples, control_samples,
                FOLLOWUP_CLOCKS * sizeof(subject_samples[0])) == 0 &&
         sample_is_canary(&subject_samples[FOLLOWUP_CLOCKS]) &&
         sample_is_canary(&control_samples[FOLLOWUP_CLOCKS]);

done:
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

/* A refused restore must leave the complete live machine and the caller's
 * buffer unchanged. The public 561-byte re-encode is compared before and
 * after the refusal and against an independent control machine. */
static bool snapshot_refusal_preserves(const uint8_t *probe,
                                       const snapshot_case *request)
{
    uint8_t before[SNAPSHOT_SIZE];
    uint8_t after[SNAPSHOT_SIZE];
    uint8_t control_state[SNAPSHOT_SIZE];
    uint8_t candidate_before[MAX_CANDIDATE];
    twx_machine *subject = NULL;
    twx_machine *control = NULL;
    const bool check_candidate =
        request->bytes != NULL && request->size <= MAX_CANDIDATE;
    bool ok;

    if (check_candidate) {
        memcpy(candidate_before, request->bytes, request->size);
    }
    ok = begin_machine(&subject, TWX_CART_UNBANKED_4K, probe, ROM_4K_SIZE) &&
         begin_machine(&control, TWX_CART_UNBANKED_4K, probe, ROM_4K_SIZE) &&
         advance_plain(subject, STARTUP_CLOCKS, STARTUP_CLOCKS) &&
         advance_plain(control, STARTUP_CLOCKS, STARTUP_CLOCKS) &&
         save_state(subject, before) && save_state(control, control_state);
    if (!ok) {
        goto done;
    }

    ok = twx_machine_restore_snapshot(subject, request->bytes,
                                      request->size) ==
             request->expected_status &&
         (!check_candidate ||
          memcmp(candidate_before, request->bytes, request->size) == 0) &&
         save_state(subject, after) &&
         memcmp(before, after, sizeof(before)) == 0 &&
         memcmp(after, control_state, sizeof(after)) == 0;

done:
    twx_machine_destroy(subject);
    twx_machine_destroy(control);
    return ok;
}

/* Offer a refusal row from an exact-size heap allocation. The static storage
 * path backs every row with MAX_CANDIDATE bytes, which hides a decoder read of
 * byte 561 past a 561-byte span; this path copies exactly `size` bytes so ASan
 * proves no byte-561 over-read. */
static bool snapshot_refusal_preserves_exact(const uint8_t *probe,
                                             const snapshot_case *source)
{
    const size_t allocation = source->size > 0u ? source->size : 1u;
    uint8_t *heap = malloc(allocation);
    snapshot_case request;
    bool ok;

    if (heap == NULL) {
        (void)printf("# heap allocation failed: %s\n", source->name);
        return false;
    }
    if (source->size > 0u) {
        memcpy(heap, source->bytes, source->size);
    }
    request = *source;
    request.bytes = heap;
    ok = snapshot_refusal_preserves(probe, &request);
    free(heap);
    return ok;
}

static bool make_base_snapshot(const uint8_t *probe,
                               uint8_t out[SNAPSHOT_SIZE])
{
    twx_machine *machine = NULL;
    const bool ok =
        begin_machine(&machine, TWX_CART_UNBANKED_4K, probe, ROM_4K_SIZE) &&
        advance_plain(machine, STARTUP_CLOCKS, STARTUP_CLOCKS) &&
        save_state(machine, out);
    twx_machine_destroy(machine);
    return ok;
}

/* The accept control proves the corpus is not vacuously refusing every input:
 * the unmutated valid record restores with TWX_OK and re-saves identically. */
static bool accept_control(const uint8_t *probe)
{
    uint8_t base[SNAPSHOT_SIZE];
    uint8_t after[SNAPSHOT_SIZE];
    twx_machine *machine = NULL;
    const bool ok =
        begin_machine(&machine, TWX_CART_UNBANKED_4K, probe, ROM_4K_SIZE) &&
        advance_plain(machine, STARTUP_CLOCKS, STARTUP_CLOCKS) &&
        save_state(machine, base) &&
        twx_machine_restore_snapshot(machine, base, SNAPSHOT_SIZE) ==
            TWX_OK &&
        save_state(machine, after) &&
        memcmp(base, after, sizeof(base)) == 0;
    twx_machine_destroy(machine);
    return ok;
}

static void add_cart_case(cart_case cases[MAX_CART_CASES],
                          size_t *count,
                          const char *name,
                          twx_cartridge_id board,
                          const uint8_t *bytes,
                          size_t size,
                          twx_status expected_status)
{
    cases[*count].name = name;
    cases[*count].board = board;
    cases[*count].bytes = bytes;
    cases[*count].size = size;
    cases[*count].expected_status = expected_status;
    ++*count;
}

static size_t build_cart_cases(cart_case cases[MAX_CART_CASES],
                               const uint8_t *probe)
{
    size_t count = 0u;

    /* Wrong extents at every board size plus the 0/1-byte boundaries. The API
     * validates the size before it reads a byte, so a large declared size over
     * the bounded probe is safe and still exercises the exact refusal. */
    add_cart_case(cases, &count, "zero_byte_image", TWX_CART_UNBANKED_2K,
                  probe, 0u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "one_byte_image", TWX_CART_UNBANKED_2K,
                  probe, 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "two_k_short", TWX_CART_UNBANKED_2K, probe,
                  ROM_2K_SIZE - 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "two_k_long", TWX_CART_UNBANKED_2K, probe,
                  ROM_2K_SIZE + 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "four_k_short", TWX_CART_UNBANKED_4K, probe,
                  ROM_4K_SIZE - 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "four_k_long", TWX_CART_UNBANKED_4K, probe,
                  ROM_4K_SIZE + 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "eight_k_short", TWX_CART_BANKED_F8_8K,
                  probe, ROM_8K_SIZE - 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "eight_k_long", TWX_CART_BANKED_F8_8K,
                  probe, ROM_8K_SIZE + 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "sixteen_k_short", TWX_CART_BANKED_F6_16K,
                  probe, ROM_16K_SIZE - 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "sixteen_k_long", TWX_CART_BANKED_F6_16K,
                  probe, ROM_16K_SIZE + 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "thirtytwo_k_short", TWX_CART_BANKED_F4_32K,
                  probe, ROM_32K_SIZE - 1u, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "thirtytwo_k_long", TWX_CART_BANKED_F4_32K,
                  probe, ROM_32K_SIZE + 1u, TWX_INVALID_IMAGE_SIZE);

    /* A wrong board/size pairing for each of the five boards. */
    add_cart_case(cases, &count, "two_k_board_four_k_size",
                  TWX_CART_UNBANKED_2K, probe, ROM_4K_SIZE,
                  TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "four_k_board_two_k_size",
                  TWX_CART_UNBANKED_4K, probe, ROM_2K_SIZE,
                  TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "f8_board_four_k_size",
                  TWX_CART_BANKED_F8_8K, probe, ROM_4K_SIZE,
                  TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "f6_board_eight_k_size",
                  TWX_CART_BANKED_F6_16K, probe, ROM_8K_SIZE,
                  TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "f4_board_sixteen_k_size",
                  TWX_CART_BANKED_F4_32K, probe, ROM_16K_SIZE,
                  TWX_INVALID_IMAGE_SIZE);

    add_cart_case(cases, &count, "size_max", TWX_CART_UNBANKED_2K, probe,
                  SIZE_MAX, TWX_INVALID_IMAGE_SIZE);
    add_cart_case(cases, &count, "null_bytes", TWX_CART_UNBANKED_2K, NULL,
                  ROM_2K_SIZE, TWX_INVALID_ARGUMENT);
    add_cart_case(cases, &count, "unknown_board", (twx_cartridge_id)99, probe,
                  ROM_2K_SIZE, TWX_UNSUPPORTED_CARTRIDGE);
    return count;
}

static void add_snapshot_case(snapshot_case cases[MAX_SNAPSHOT_CASES],
                              size_t *count,
                              const char *name,
                              const uint8_t *bytes,
                              size_t size,
                              twx_status expected_status,
                              bool truncation)
{
    if (*count >= MAX_SNAPSHOT_CASES) abort();
    cases[*count].name = name;
    cases[*count].bytes = bytes;
    cases[*count].size = size;
    cases[*count].expected_status = expected_status;
    cases[*count].truncation = truncation;
    cases[*count].exact_heap = truncation;
    ++*count;
}

/* Register a named row at an explicit size (the plain add_mutation helper
 * always registers SNAPSHOT_SIZE) and offer it from an exact-size heap
 * allocation. */
static uint8_t *add_sized_row(snapshot_case cases[MAX_SNAPSHOT_CASES],
                              size_t *count,
                              uint8_t storage[MAX_SNAPSHOT_CASES][MAX_CANDIDATE],
                              const uint8_t *base,
                              const char *name,
                              size_t size,
                              twx_status expected_status)
{
    uint8_t *row;
    if (*count >= MAX_SNAPSHOT_CASES) abort();
    row = storage[*count];
    memcpy(row, base, size);
    add_snapshot_case(cases, count, name, row, size, expected_status, false);
    cases[*count - 1u].exact_heap = true;
    return row;
}

/* Register a full-length mutation row and return it so the caller can apply
 * the named field edit. The row outlives the call because storage is static. */
static uint8_t *add_mutation(snapshot_case cases[MAX_SNAPSHOT_CASES],
                             size_t *count,
                             uint8_t storage[MAX_SNAPSHOT_CASES][MAX_CANDIDATE],
                             const uint8_t *base,
                             const char *name,
                             twx_status expected_status)
{
    uint8_t *row;
    if (*count >= MAX_SNAPSHOT_CASES) abort();
    row = storage[*count];
    memcpy(row, base, SNAPSHOT_SIZE);
    add_snapshot_case(cases, count, name, row, SNAPSHOT_SIZE,
                      expected_status, false);
    return row;
}

static size_t build_snapshot_cases(const uint8_t *base,
                                   snapshot_case cases[MAX_SNAPSHOT_CASES],
                                   size_t *offsets)
{
    static uint8_t storage[MAX_SNAPSHOT_CASES][MAX_CANDIDATE];
    /* Truncation at every header offset (0..28) and at the named boundaries
     * that separate the format-4 prefix, the Group A/B append and the exact
     * historical and current tail extents. */
    static const size_t tail_truncations[] = {
        371u, 393u, 405u, 559u, 560u, 561u, 562u, 563u,
        689u, 690u, 691u
    };
    size_t count = 0u;
    size_t truncation_count = 0u;
    size_t index;
    uint8_t *row;

    for (index = 0u; index <= 28u; ++index) {
        if (count >= MAX_SNAPSHOT_CASES) abort();
        row = storage[count];
        memcpy(row, base, index);
        add_snapshot_case(cases, &count, "header_truncation", row, index,
                          TWX_INVALID_SNAPSHOT, true);
        ++truncation_count;
    }
    for (index = 0u;
         index < sizeof(tail_truncations) / sizeof(tail_truncations[0]);
         ++index) {
        if (count >= MAX_SNAPSHOT_CASES) abort();
        row = storage[count];
        memcpy(row, base, tail_truncations[index]);
        add_snapshot_case(cases, &count, "tail_truncation", row,
                          tail_truncations[index], TWX_INVALID_SNAPSHOT,
                          true);
        ++truncation_count;
    }

    /* Both extensions retain the matching record header and actual span. */
    row = add_sized_row(cases, &count, storage, base, "extended_563", 563u,
                        TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_VERSION] = 6u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE] = 0xf2u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE + 1u] = 0x01u;
    row[562] = 0xa5u;
    if (count >= MAX_SNAPSHOT_CASES) abort();
    row = storage[count];
    memcpy(row, base, SNAPSHOT_SIZE);
    row[SNAPSHOT_SIZE] = 0xa5u;
    add_snapshot_case(cases, &count, "extended_693", row, 693u,
                      TWX_INVALID_SNAPSHOT, false);
    cases[count - 1u].exact_heap = true;

    row = add_sized_row(cases, &count, storage, base, "version6_at_561",
                        561u, TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_VERSION] = 6u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE] = 0xf2u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE + 1u] = 0x01u;
    row = add_sized_row(cases, &count, storage, base, "version5_at_562",
                        562u, TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_VERSION] = 5u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE] = 0xf1u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE + 1u] = 0x01u;

    row = add_mutation(cases, &count, storage, base, "magic_flip",
                       TWX_INVALID_SNAPSHOT);
    row[0] ^= 0x01u;

    row = add_mutation(cases, &count, storage, base, "header_size_63",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_HEADER_SIZE] = 63u;

    row = add_mutation(cases, &count, storage, base, "reserved_nonzero",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_RESERVED] = 1u;

    row = add_mutation(cases, &count, storage, base, "payload_size_wrong",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_PAYLOAD_SIZE] = 0x33u;

    row = add_sized_row(cases, &count, storage, base, "version_7_ntsc_domain",
                        562u, TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_VERSION] = 7u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE] = 0xf2u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE + 1u] = 0x01u;
    row = add_sized_row(cases, &count, storage, base, "version_10_legacy_extent",
                        562u, TWX_UNSUPPORTED_SNAPSHOT_VERSION);
    row[SNAPSHOT_OFF_VERSION] = 10u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE] = 0xf2u;
    row[SNAPSHOT_OFF_PAYLOAD_SIZE + 1u] = 0x01u;
    row = add_mutation(cases, &count, storage, base, "version_10_current_extent",
                       TWX_UNSUPPORTED_SNAPSHOT_VERSION);
    row[SNAPSHOT_OFF_VERSION] = 10u;
    row = add_mutation(cases, &count, storage, base, "version_8_pal_domain",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_PROFILE] = 2u;
    row = add_mutation(cases, &count, storage, base, "version_9_ntsc_domain",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_VERSION] = 9u;

    row = add_mutation(cases, &count, storage, base, "profile_flip",
                       TWX_SNAPSHOT_MISMATCH);
    row[SNAPSHOT_OFF_PROFILE] ^= 0x01u;

    row = add_mutation(cases, &count, storage, base, "board_flip",
                       TWX_SNAPSHOT_MISMATCH);
    row[SNAPSHOT_OFF_BOARD] ^= 0x01u;

    row = add_mutation(cases, &count, storage, base, "identity_flip",
                       TWX_SNAPSHOT_MISMATCH);
    row[SNAPSHOT_OFF_DIGEST] ^= 0x01u;

    row = add_mutation(cases, &count, storage, base, "payload_all_zero",
                       TWX_INVALID_SNAPSHOT);
    memset(row + SNAPSHOT_OFF_PAYLOAD, 0x00u,
           SNAPSHOT_SIZE - SNAPSHOT_OFF_PAYLOAD);

    row = add_mutation(cases, &count, storage, base, "payload_all_ff",
                       TWX_INVALID_SNAPSHOT);
    memset(row + SNAPSHOT_OFF_PAYLOAD, 0xffu,
           SNAPSHOT_SIZE - SNAPSHOT_OFF_PAYLOAD);

    row = add_mutation(cases, &count, storage, base, "player_phase_flip",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_PLAYER_PHASE] = 1u;

    row = add_mutation(cases, &count, storage, base, "missile_phase_flip",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_MISSILE_PHASE] = 1u;

    row = add_mutation(cases, &count, storage, base, "audio_phase_flip",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_TIA_AUDIO_PHASE] =
        (uint8_t)((base[SNAPSHOT_OFF_TIA_AUDIO_PHASE] + 1u) % 114u);

    row = add_mutation(cases, &count, storage, base, "cpu_divider_flip",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_CPU_DIVIDER] =
        (uint8_t)((base[SNAPSHOT_OFF_CPU_DIVIDER] + 1u) % 3u);

    row = add_mutation(cases, &count, storage, base, "active_bank_flip",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_ACTIVE_BANK] = 1u;

    /* The three encoder-impossible format-5 domains named by the existing
     * snapshot API matrix: resample phase at the denominator, noise register
     * one step above its five-bit maximum, and a non-canonical boolean. */
    row = add_mutation(cases, &count, storage, base,
                       "resample_phase_out_of_domain", TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_V5_RESAMPLE_PHASE] = 0x98u;
    row[SNAPSHOT_OFF_V5_RESAMPLE_PHASE + 1u] = 0xd0u;
    row[SNAPSHOT_OFF_V5_RESAMPLE_PHASE + 2u] = 0x58u;
    row[SNAPSHOT_OFF_V5_RESAMPLE_PHASE + 3u] = 0x02u;

    row = add_mutation(cases, &count, storage, base,
                       "noise_register_out_of_domain", TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_V5_NOISE_REGISTER] = 32u;

    row = add_mutation(cases, &count, storage, base,
                       "unsupported_execution_noncanonical",
                       TWX_INVALID_SNAPSHOT);
    row[SNAPSHOT_OFF_UNSUPPORTED_EXECUTION] = 2u;

    *offsets = truncation_count;
    return count;
}

static void tap_result(unsigned int number, const char *name, bool passed)
{
    (void)printf("%s %u - %s\n", passed ? "ok" : "not ok", number, name);
}

int main(int argc, char **argv)
{
    uint8_t probe[ROM_4K_SIZE];
    uint8_t base[SNAPSHOT_SIZE];
    cart_case cart_cases[MAX_CART_CASES];
    snapshot_case snapshot_cases[MAX_SNAPSHOT_CASES];
    const bool wrong = argc == 2 &&
                       strcmp(argv[1], "--wrong-expectation") == 0;
    size_t cart_count;
    size_t snapshot_count;
    size_t offsets = 0u;
    size_t index;
    bool cart_ok = true;
    bool snapshot_ok = true;
    bool accept_ok;
    unsigned int failed;

    build_probe(probe, 0x5au);
    cart_count = build_cart_cases(cart_cases, probe);

    if (wrong) {
        cart_case forced = cart_cases[0];
        bool rejected;
        forced.expected_status = TWX_OK;
        rejected = !cart_refusal_preserves(probe, &forced);
        (void)puts("1..1");
        tap_result(1u, "wrong_refusal_expectation_is_rejected", rejected);
        if (rejected) {
            (void)puts(
                "# ORACLE_MISMATCH: wrong refusal expectation was rejected");
            return 1;
        }
        return 0;
    }

    if (!make_base_snapshot(probe, base)) {
        (void)puts("not ok 1 - base_snapshot_is_available");
        return 1;
    }
    snapshot_count =
        build_snapshot_cases(base, snapshot_cases, &offsets);

    for (index = 0u; index < cart_count; ++index) {
        if (!cart_refusal_preserves(probe, &cart_cases[index])) {
            (void)printf("# cart case failed: %s\n", cart_cases[index].name);
            cart_ok = false;
        }
    }
    for (index = 0u; index < snapshot_count; ++index) {
        const bool preserved = snapshot_cases[index].exact_heap
            ? snapshot_refusal_preserves_exact(probe, &snapshot_cases[index])
            : snapshot_refusal_preserves(probe, &snapshot_cases[index]);
        if (!preserved) {
            (void)printf("# snapshot case failed: %s\n",
                         snapshot_cases[index].name);
            snapshot_ok = false;
        }
    }
    accept_ok = accept_control(probe);

    failed = (cart_ok ? 0u : 1u) + (snapshot_ok ? 0u : 1u) +
             (accept_ok ? 0u : 1u);
    (void)printf("1..3\n");
    tap_result(1u, "cart_refusals_preserve_live_state", cart_ok);
    tap_result(2u, "snapshot_refusals_preserve_live_state", snapshot_ok);
    tap_result(3u, "valid_snapshot_round_trips", accept_ok);
    if (failed == 0u) {
        (void)printf("MALFORMED_INPUTS_PASS: cart_cases=%zu "
                     "snapshot_cases=%zu offsets=%zu accept=ok\n",
                     cart_count, snapshot_count, offsets);
    }
    return failed == 0u ? 0 : 1;
}
