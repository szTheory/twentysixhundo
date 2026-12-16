#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

enum {
    UNBANKED_ROM_SIZE = 4096,
    DIAGNOSTIC_RING_CAPACITY = 4,
    FAULT_ADVANCE_BUDGET = 228,
    SNAPSHOT_SIZE = 393,
    /* Mirrors AUDIO_REFERENCE_PERIOD in src/tia.c: the audio seam evaluates
     * its channels every 114 color clocks. */
    AUDIO_REFERENCE_PERIOD = 114,
    AUDIO_FETCH_SETUP_CLOCKS = 128
};

/* Project-authored diagnostic guests assembled from documented 6507
 * instructions. No upstream binary, game, or firmware is used. */

/* 0x02 is a project-authored unsupported 6507 opcode at the reset vector. */
static void build_unsupported_opcode(uint8_t image[UNBANKED_ROM_SIZE])
{
    memset(image, 0xeau, UNBANKED_ROM_SIZE);
    image[0] = 0x02u;
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

/* LDA #$01; STA $15 selects unsupported AUDC0 mode 1, then the guest loops.
 * The TIA audio seam stops on its next reference edge. */
static void build_unsupported_audio(uint8_t image[UNBANKED_ROM_SIZE])
{
    static const uint8_t program[] = {
        0xa9u, 0x08u,       /* LDA #$08: nonzero volume keeps the stop path */
        0x85u, 0x19u,       /* STA $19 */
        0xa9u, 0x01u,       /* LDA #$01 */
        0x85u, 0x15u,       /* STA $15 */
        0x4cu, 0x08u, 0xf0u /* JMP $f008 */
    };

    memset(image, 0xeau, UNBANKED_ROM_SIZE);
    memcpy(image, program, sizeof(program));
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

/* LDA #$5a; STA $80; JMP $f004: a supported loop that never stops on its own,
 * so a fixed budget always exhausts. Project-authored guest. */
static void build_supported_loop(uint8_t image[UNBANKED_ROM_SIZE])
{
    static const uint8_t program[] = {
        0xa9u, 0x5au,       /* LDA #$5a */
        0x85u, 0x80u,       /* STA $80 */
        0x4cu, 0x04u, 0xf0u /* JMP $f004 */
    };

    memset(image, 0xeau, UNBANKED_ROM_SIZE);
    memcpy(image, program, sizeof(program));
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static bool begin_machine(twx_machine **machine,
                          const uint8_t *image,
                          size_t image_size)
{
    *machine = NULL;
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, machine) != TWX_OK ||
        *machine == NULL) {
        return false;
    }
    if (twx_machine_load_cartridge(*machine, TWX_CART_UNBANKED_4K, image,
                                   image_size) != TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
        return false;
    }
    return true;
}

static bool advance_machine(twx_machine *machine, twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};

    return twx_machine_advance(machine, &input, FAULT_ADVANCE_BUDGET, &output,
                               result) == TWX_OK;
}

static bool advance_one_clock(twx_machine *machine, twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};

    return twx_machine_advance(machine, &input, 1u, &output, result) == TWX_OK;
}

static bool advance_capture(twx_machine *machine,
                            twx_av_sample samples[FAULT_ADVANCE_BUDGET],
                            twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {
        samples,
        (size_t)FAULT_ADVANCE_BUDGET,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };

    memset(samples, 0xa5, sizeof(twx_av_sample) * (size_t)FAULT_ADVANCE_BUDGET);
    return twx_machine_advance(machine, &input, FAULT_ADVANCE_BUDGET, &output,
                               result) == TWX_OK;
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

static bool same_allocation_stats(twx_test_allocation_stats left,
                                  twx_test_allocation_stats right)
{
    return left.attempts == right.attempts &&
           left.successes == right.successes &&
           left.requested_bytes == right.requested_bytes &&
           left.live_bytes == right.live_bytes &&
           left.peak_bytes == right.peak_bytes;
}

static int run_first_fault(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    twx_diagnostic_first_fault fault;
    twx_machine *machine = NULL;
    twx_advance_result result;
    int status = 1;

    build_unsupported_opcode(image);
    if (!begin_machine(&machine, image, sizeof(image))) {
        (void)printf("# DIAGNOSTICS_FIRST_FAULT_FAIL machine_create\n");
        return 1;
    }
    if (twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
        TWX_OK) {
        (void)printf("# DIAGNOSTICS_FIRST_FAULT_FAIL init\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, &ring);
    if (!advance_machine(machine, &result)) {
        (void)printf("# DIAGNOSTICS_FIRST_FAULT_FAIL advance\n");
        goto cleanup;
    }
    if (twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        !fault.present ||
        fault.pc != 0xf000u ||
        fault.opcode != 0x02u ||
        fault.stage != TWX_DIAG_STAGE_FETCH ||
        fault.domain != TWX_DIAG_DOMAIN_CPU ||
        fault.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        fault.sequence != 0u ||
        fault.guest_color_clock != result.guest_color_clock_after ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_count(&ring) != 1u ||
        twx_diagnostics_overwrites(&ring) != 0u ||
        twx_diagnostics_sequence(&ring) != 1u ||
        machine->cpu_stage != TWX_CPU_STOPPED) {
        (void)printf("# DIAGNOSTICS_FIRST_FAULT_FAIL record\n");
        goto cleanup;
    }
    (void)printf("DIAGNOSTICS_FIRST_FAULT_PASS pc=%04x opcode=%02x stage=%u\n",
                 (unsigned)fault.pc, (unsigned)fault.opcode,
                 (unsigned)fault.stage);
    status = 0;

cleanup:
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    return status;
}

static int run_wrong_stop_site(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    twx_diagnostic_first_fault fault;
    twx_machine *machine = NULL;
    twx_advance_result result;
    int status = 1;

    /* The fetch stop must record the pre-stop stage while the live machine
     * stage is STOPPED. */
    build_unsupported_opcode(image);
    if (!begin_machine(&machine, image, sizeof(image)) ||
        twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_OK) {
        (void)printf("# DIAGNOSTICS_WRONG_STOP_SITE_FAIL fetch_setup\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, &ring);
    if (!advance_machine(machine, &result) ||
        twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        fault.stage != TWX_DIAG_STAGE_FETCH ||
        machine->cpu_stage != TWX_CPU_STOPPED) {
        (void)printf("# DIAGNOSTICS_WRONG_STOP_SITE_FAIL fetch\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    machine = NULL;

    /* The TIA audio site records domain AUDIO and leaves the live CPU stage
     * untouched. The three defensive execute/reset CPU defaults are
     * unreachable from a valid image, so their capture calls stay adjacent to
     * the assignments and are covered by this ordering proof. */
    build_unsupported_audio(image);
    if (!begin_machine(&machine, image, sizeof(image)) ||
        twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_OK) {
        (void)printf("# DIAGNOSTICS_WRONG_STOP_SITE_FAIL audio_setup\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, &ring);
    if (!advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        fault.domain != TWX_DIAG_DOMAIN_AUDIO ||
        fault.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        machine->cpu_stage == TWX_CPU_STOPPED) {
        (void)printf("# DIAGNOSTICS_WRONG_STOP_SITE_FAIL audio\n");
        goto cleanup;
    }

    /* An AUDIO fault that lands in the CPU FETCH interval records the current
     * program counter and last fetched opcode, not program_counter - 1. */
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    machine = NULL;
    if (!begin_machine(&machine, image, sizeof(image)) ||
        twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_OK) {
        (void)printf("# DIAGNOSTICS_WRONG_STOP_SITE_FAIL audio_fetch_setup\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, &ring);
    {
        unsigned clocks = 0u;
        bool ready = false;

        while (clocks < (unsigned)AUDIO_FETCH_SETUP_CLOCKS) {
            /* Hold the reference edge off until the guest has selected the
             * unsupported mode and the CPU sits between instructions. */
            machine->tia_audio_reference_phase = 0u;
            if (!advance_one_clock(machine, &result)) {
                break;
            }
            ++clocks;
            if (machine->tia_audio_channels[0].pending_control != 0u &&
                machine->cpu_stage == TWX_CPU_FETCH &&
                machine->program_counter == 0xf008u) {
                ready = true;
                break;
            }
        }
        if (!ready) {
            (void)printf("# DIAGNOSTICS_WRONG_STOP_SITE_FAIL audio_fetch_ready\n");
            goto cleanup;
        }
        machine->tia_audio_reference_phase =
            (uint8_t)(AUDIO_REFERENCE_PERIOD - 1);
        if (!advance_one_clock(machine, &result) ||
            result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
            twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
            fault.domain != TWX_DIAG_DOMAIN_AUDIO ||
            fault.stage != TWX_DIAG_STAGE_FETCH ||
            fault.pc != machine->program_counter ||
            fault.opcode != machine->opcode) {
            (void)printf("# DIAGNOSTICS_WRONG_STOP_SITE_FAIL audio_fetch "
                         "pc=%04x expected=%04x opcode=%02x expected=%02x\n",
                         (unsigned)fault.pc,
                         (unsigned)machine->program_counter,
                         (unsigned)fault.opcode, (unsigned)machine->opcode);
            goto cleanup;
        }
    }

    (void)printf("DIAGNOSTICS_WRONG_STOP_SITE_PASS fetch_stage=%u "
                 "audio_domain=%u\n",
                 (unsigned)TWX_DIAG_STAGE_FETCH, (unsigned)fault.domain);
    status = 0;

cleanup:
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    return status;
}

static int run_missing_capture(void)
{
    uint8_t image[UNBANKED_ROM_SIZE];
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    twx_diagnostic_first_fault fault;
    twx_machine *machine = NULL;
    twx_advance_result result;
    int status = 1;

    build_unsupported_opcode(image);
    if (!begin_machine(&machine, image, sizeof(image)) ||
        twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_OK) {
        (void)printf("# DIAGNOSTICS_MISSING_CAPTURE_FAIL setup\n");
        goto cleanup;
    }

    /* An unattached fault writes no record and no event. */
    if (!advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        fault.present ||
        twx_diagnostics_count(&ring) != 0u ||
        twx_diagnostics_sequence(&ring) != 0u) {
        (void)printf("# DIAGNOSTICS_MISSING_CAPTURE_FAIL unattached\n");
        goto cleanup;
    }

    /* Attaching after the stop must not retroactively capture: the already
     * stopped machine consumes zero clocks and appends nothing. */
    twx_machine_set_diagnostics(machine, &ring);
    if (!advance_machine(machine, &result) ||
        result.consumed_color_clocks != 0u ||
        twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        fault.present ||
        twx_diagnostics_count(&ring) != 0u) {
        (void)printf("# DIAGNOSTICS_MISSING_CAPTURE_FAIL attach_after_stop\n");
        goto cleanup;
    }

    /* A detached fault session leaves no event behind. */
    twx_machine_set_diagnostics(machine, NULL);
    if (twx_machine_reset(machine) != TWX_OK ||
        !advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION) {
        (void)printf("# DIAGNOSTICS_MISSING_CAPTURE_FAIL detached_fault\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, &ring);
    if (twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        fault.present ||
        twx_diagnostics_count(&ring) != 0u ||
        twx_diagnostics_sequence(&ring) != 0u) {
        (void)printf("# DIAGNOSTICS_MISSING_CAPTURE_FAIL detached_event\n");
        goto cleanup;
    }

    /* A null-machine attach is a safe no-op. */
    twx_machine_set_diagnostics(NULL, &ring);
    (void)printf("DIAGNOSTICS_MISSING_CAPTURE_PASS present=0 count=0 seq=0\n");
    status = 0;

cleanup:
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    return status;
}

static int run_ring_wrap(void)
{
    enum {
        WRAP_SESSIONS = DIAGNOSTIC_RING_CAPACITY + 3
    };
    static const uint64_t retained_sequences[DIAGNOSTIC_RING_CAPACITY] = {
        3u, 4u, 5u, 6u
    };
    uint8_t image[UNBANKED_ROM_SIZE];
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    twx_diagnostic_first_fault fault;
    twx_diagnostic_event event;
    twx_diagnostic_event unchanged;
    twx_machine *machine = NULL;
    twx_advance_result result;
    int status = 1;
    int session;
    size_t index;

    build_unsupported_opcode(image);
    if (!begin_machine(&machine, image, sizeof(image))) {
        (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL machine_create\n");
        return 1;
    }
    if (twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
        TWX_OK) {
        (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL init\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, &ring);

    /* A stopped machine short-circuits advance, so each session resets the
     * machine. Reset preserves the attached ring, which is what lets repeated
     * fault sessions drive the append index around the ring. */
    for (session = 0; session < WRAP_SESSIONS; session++) {
        const size_t sessions = (size_t)(session + 1);
        const size_t expected_count =
            sessions < (size_t)DIAGNOSTIC_RING_CAPACITY
                ? sessions
                : (size_t)DIAGNOSTIC_RING_CAPACITY;
        const uint64_t expected_overwrites =
            sessions > (size_t)DIAGNOSTIC_RING_CAPACITY
                ? (uint64_t)(sessions - (size_t)DIAGNOSTIC_RING_CAPACITY)
                : 0u;

        if (session != 0 && twx_machine_reset(machine) != TWX_OK) {
            (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL reset session=%d\n",
                         session);
            goto cleanup;
        }
        if (!advance_machine(machine, &result) ||
            result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION) {
            (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL advance session=%d\n",
                         session);
            goto cleanup;
        }
        if (twx_diagnostics_count(&ring) != expected_count ||
            twx_diagnostics_overwrites(&ring) != expected_overwrites ||
            twx_diagnostics_sequence(&ring) != (uint64_t)sessions) {
            (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL counters session=%d "
                         "count=%zu overwrites=%llu sequence=%llu\n",
                         session, twx_diagnostics_count(&ring),
                         (unsigned long long)twx_diagnostics_overwrites(&ring),
                         (unsigned long long)twx_diagnostics_sequence(&ring));
            goto cleanup;
        }
    }

    /* Seven sessions on four slots: count saturates, three oldest events are
     * evicted, and the retained set is the newest four in oldest-to-newest
     * logical order. */
    if (twx_diagnostics_count(&ring) != (size_t)DIAGNOSTIC_RING_CAPACITY ||
        twx_diagnostics_overwrites(&ring) != 3u ||
        twx_diagnostics_sequence(&ring) != (uint64_t)WRAP_SESSIONS) {
        (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL final_counters\n");
        goto cleanup;
    }
    for (index = 0; index < (size_t)DIAGNOSTIC_RING_CAPACITY; index++) {
        if (twx_diagnostics_get_event(&ring, index, &event) != TWX_OK ||
            event.sequence != retained_sequences[index] ||
            (index != 0u &&
             event.sequence != retained_sequences[index - 1u] + 1u)) {
            (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL retained index=%zu "
                         "sequence=%llu\n",
                         index, (unsigned long long)event.sequence);
            goto cleanup;
        }
    }

    /* The first fault is captured once, from the first session, and the wrap
     * never replaces it. */
    if (twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        !fault.present ||
        fault.sequence != 0u) {
        (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL first_fault\n");
        goto cleanup;
    }

    /* An out-of-range read is refused and the caller's output is untouched. */
    memset(&event, 0x3cu, sizeof(event));
    unchanged = event;
    if (twx_diagnostics_get_event(&ring, (size_t)DIAGNOSTIC_RING_CAPACITY,
                                  &event) != TWX_INVALID_ARGUMENT ||
        memcmp(&event, &unchanged, sizeof(event)) != 0) {
        (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL out_of_range\n");
        goto cleanup;
    }

    /* A non-power-of-two capacity exercises the modulo index arithmetic: five
     * sessions on three slots retain the newest three in oldest-to-newest
     * order and evict the oldest two. */
    {
        enum {
            ODD_CAPACITY = 3,
            ODD_SESSIONS = ODD_CAPACITY + 2
        };
        twx_diagnostic_event odd_events[ODD_CAPACITY];
        twx_diagnostics odd_ring;
        twx_diagnostic_event odd_event;
        int odd_session;

        if (twx_diagnostics_init(&odd_ring, odd_events, ODD_CAPACITY) !=
            TWX_OK) {
            (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL odd_init\n");
            goto cleanup;
        }
        twx_machine_set_diagnostics(machine, &odd_ring);
        for (odd_session = 0; odd_session < ODD_SESSIONS; odd_session++) {
            const size_t sessions = (size_t)(odd_session + 1);
            const size_t expected_count =
                sessions < (size_t)ODD_CAPACITY ? sessions
                                                : (size_t)ODD_CAPACITY;
            const uint64_t expected_overwrites =
                sessions > (size_t)ODD_CAPACITY
                    ? (uint64_t)(sessions - (size_t)ODD_CAPACITY)
                    : 0u;

            if (twx_machine_reset(machine) != TWX_OK ||
                !advance_machine(machine, &result) ||
                result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
                twx_diagnostics_count(&odd_ring) != expected_count ||
                twx_diagnostics_overwrites(&odd_ring) !=
                    expected_overwrites ||
                twx_diagnostics_sequence(&odd_ring) != (uint64_t)sessions) {
                (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL odd_session=%d\n",
                             odd_session);
                goto cleanup;
            }
        }
        for (index = 0; index < (size_t)ODD_CAPACITY; index++) {
            if (twx_diagnostics_get_event(&odd_ring, index, &odd_event) !=
                    TWX_OK ||
                odd_event.sequence !=
                    (uint64_t)(index +
                               (size_t)(ODD_SESSIONS - ODD_CAPACITY))) {
                (void)printf("# DIAGNOSTICS_RING_WRAP_FAIL odd_order "
                             "index=%zu sequence=%llu\n",
                             index, (unsigned long long)odd_event.sequence);
                goto cleanup;
            }
        }
        /* Restore the longer-lived ring attachment before the block exits. */
        twx_machine_set_diagnostics(machine, &ring);
    }

    (void)printf("DIAGNOSTICS_RING_WRAP_PASS count=%zu overwrites=%llu "
                 "sequence=%llu first=%llu\n",
                 twx_diagnostics_count(&ring),
                 (unsigned long long)twx_diagnostics_overwrites(&ring),
                 (unsigned long long)twx_diagnostics_sequence(&ring),
                 (unsigned long long)fault.sequence);
    status = 0;

cleanup:
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    return status;
}

static int run_overflow_sequence(void)
{
    enum {
        OVERFLOW_CAPACITY = 2
    };
    uint8_t image[UNBANKED_ROM_SIZE];
    twx_diagnostic_event events[OVERFLOW_CAPACITY];
    twx_diagnostics ring;
    twx_diagnostic_event event;
    twx_machine *machine = NULL;
    twx_advance_result result;
    int status = 1;

    build_unsupported_opcode(image);
    if (!begin_machine(&machine, image, sizeof(image))) {
        (void)printf("# DIAGNOSTICS_OVERFLOW_SEQUENCE_FAIL machine_create\n");
        return 1;
    }
    if (twx_diagnostics_init(&ring, events, OVERFLOW_CAPACITY) != TWX_OK) {
        (void)printf("# DIAGNOSTICS_OVERFLOW_SEQUENCE_FAIL init\n");
        goto cleanup;
    }
    /* The record is caller-owned, so seed the saturating counter at the
     * boundary without a mutation API. The canary stays valid. */
    ring.sequence = UINT64_MAX;
    twx_machine_set_diagnostics(machine, &ring);

    /* First append at the boundary records UINT64_MAX and does not wrap. */
    if (!advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_count(&ring) != 1u ||
        twx_diagnostics_overwrites(&ring) != 0u ||
        twx_diagnostics_sequence(&ring) != UINT64_MAX ||
        twx_diagnostics_get_event(&ring, 0u, &event) != TWX_OK ||
        event.sequence != UINT64_MAX) {
        (void)printf("# DIAGNOSTICS_OVERFLOW_SEQUENCE_FAIL first\n");
        goto cleanup;
    }

    /* The second session fills the two slots, both saturated. */
    if (twx_machine_reset(machine) != TWX_OK ||
        !advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_count(&ring) != 2u ||
        twx_diagnostics_overwrites(&ring) != 0u ||
        twx_diagnostics_sequence(&ring) != UINT64_MAX ||
        twx_diagnostics_get_event(&ring, 0u, &event) != TWX_OK ||
        event.sequence != UINT64_MAX ||
        twx_diagnostics_get_event(&ring, 1u, &event) != TWX_OK ||
        event.sequence != UINT64_MAX) {
        (void)printf("# DIAGNOSTICS_OVERFLOW_SEQUENCE_FAIL second\n");
        goto cleanup;
    }

    /* The third append evicts the oldest: count saturates, the independent
     * overwrite counter advances, and the sequence stays at the boundary. */
    if (twx_machine_reset(machine) != TWX_OK ||
        !advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_count(&ring) != 2u ||
        twx_diagnostics_overwrites(&ring) != 1u ||
        twx_diagnostics_sequence(&ring) != UINT64_MAX ||
        twx_diagnostics_get_event(&ring, 1u, &event) != TWX_OK ||
        event.sequence != UINT64_MAX) {
        (void)printf("# DIAGNOSTICS_OVERFLOW_SEQUENCE_FAIL third\n");
        goto cleanup;
    }

    (void)printf("DIAGNOSTICS_OVERFLOW_SEQUENCE_PASS count=%zu "
                 "overwrites=%llu sequence=%llu\n",
                 twx_diagnostics_count(&ring),
                 (unsigned long long)twx_diagnostics_overwrites(&ring),
                 (unsigned long long)twx_diagnostics_sequence(&ring));
    status = 0;

cleanup:
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    return status;
}

static int run_canary_bounds(void)
{
    enum {
        SENTINEL_SLOTS = 6
    };
    uint8_t image[UNBANKED_ROM_SIZE];
    twx_diagnostic_event events[SENTINEL_SLOTS];
    twx_diagnostic_event snapshot[SENTINEL_SLOTS];
    twx_diagnostic_event sentinel;
    twx_diagnostic_event event;
    twx_diagnostic_event event_unchanged;
    twx_diagnostics ring;
    twx_diagnostics pattern;
    twx_diagnostics pattern_unchanged;
    twx_diagnostic_first_fault fault;
    twx_diagnostic_first_fault fault_unchanged;
    twx_machine *machine = NULL;
    twx_advance_result result;
    size_t saved_count;
    uint64_t saved_sequence;
    uint64_t saved_overwrites;
    int status = 1;
    size_t index;

    build_unsupported_opcode(image);
    memset(events, 0xa5, sizeof(events));
    memset(&sentinel, 0xa5, sizeof(sentinel));

    if (!begin_machine(&machine, image, sizeof(image))) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL machine_create\n");
        return 1;
    }
    /* Capacity 4 over six sentinel slots: slots 4 and 5 are beyond capacity
     * and must never be written. */
    if (twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
        TWX_OK) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL init\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(machine, &ring);
    if (!advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL first_fault\n");
        goto cleanup;
    }
    for (index = (size_t)DIAGNOSTIC_RING_CAPACITY; index < SENTINEL_SLOTS;
         index++) {
        if (memcmp(&events[index], &sentinel, sizeof(sentinel)) != 0) {
            (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL sentinel index=%zu\n",
                         index);
            goto cleanup;
        }
    }

    /* Snapshot the whole ring, then corrupt the ownership canary. */
    memcpy(snapshot, events, sizeof(snapshot));
    saved_count = twx_diagnostics_count(&ring);
    saved_sequence = twx_diagnostics_sequence(&ring);
    saved_overwrites = twx_diagnostics_overwrites(&ring);
    ring.canary ^= 1u;
    /* The mismatch is reported immediately, before any write attempt. */
    if (!twx_diagnostics_corrupt(&ring)) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL canary_detected\n");
        goto cleanup;
    }

    if (twx_machine_reset(machine) != TWX_OK ||
        !advance_machine(machine, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL corrupt_fault\n");
        goto cleanup;
    }

    /* A mismatched canary sets corrupt and refuses the write before touching
     * any caller byte. */
    if (!twx_diagnostics_corrupt(&ring) ||
        twx_diagnostics_count(&ring) != saved_count ||
        twx_diagnostics_sequence(&ring) != saved_sequence ||
        twx_diagnostics_overwrites(&ring) != saved_overwrites ||
        memcmp(events, snapshot, sizeof(snapshot)) != 0) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL corrupt_state\n");
        goto cleanup;
    }

    /* Every read refuses without dereferencing events or touching the
     * output. */
    for (index = 0; index < SENTINEL_SLOTS; index++) {
        memset(&event, 0x3cu, sizeof(event));
        event_unchanged = event;
        if (twx_diagnostics_get_event(&ring, index, &event) !=
                TWX_INVALID_ARGUMENT ||
            memcmp(&event, &event_unchanged, sizeof(event)) != 0) {
            (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL get_event "
                         "index=%zu\n",
                         index);
            goto cleanup;
        }
    }
    memset(&fault, 0x3cu, sizeof(fault));
    fault_unchanged = fault;
    if (twx_diagnostics_first_fault(&ring, &fault) != TWX_INVALID_ARGUMENT ||
        memcmp(&fault, &fault_unchanged, sizeof(fault)) != 0) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL first_fault_refusal\n");
        goto cleanup;
    }

    /* Init refusals leave a pre-filled record byte-identical. */
    memset(&pattern, 0x5au, sizeof(pattern));
    pattern_unchanged = pattern;
    if (twx_diagnostics_init(NULL, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_INVALID_ARGUMENT ||
        twx_diagnostics_init(&pattern, NULL, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_INVALID_ARGUMENT ||
        twx_diagnostics_init(&pattern, events, 0u) != TWX_INVALID_ARGUMENT ||
        memcmp(&pattern, &pattern_unchanged, sizeof(pattern)) != 0) {
        (void)printf("# DIAGNOSTICS_CANARY_BOUNDS_FAIL init_refusal\n");
        goto cleanup;
    }

    (void)printf("DIAGNOSTICS_CANARY_BOUNDS_PASS slots=%zu count=%zu "
                 "corrupt=%u\n",
                 (size_t)SENTINEL_SLOTS, twx_diagnostics_count(&ring),
                 (unsigned)twx_diagnostics_corrupt(&ring));
    status = 0;

cleanup:
    twx_machine_set_diagnostics(machine, NULL);
    twx_machine_destroy(machine);
    return status;
}

static int run_bit_identity(void)
{
    uint8_t loop_image[UNBANKED_ROM_SIZE];
    uint8_t fault_image[UNBANKED_ROM_SIZE];
    twx_av_sample attached_samples[FAULT_ADVANCE_BUDGET];
    twx_av_sample absent_samples[FAULT_ADVANCE_BUDGET];
    twx_av_sample detached_samples[FAULT_ADVANCE_BUDGET];
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostic_event absent_events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    twx_diagnostics absent_ring;
    twx_diagnostic_first_fault fault;
    twx_diagnostic_first_fault absent_fault;
    twx_machine *attached = NULL;
    twx_machine *absent = NULL;
    twx_machine *detached = NULL;
    twx_advance_result attached_result;
    twx_advance_result absent_result;
    twx_advance_result detached_result;
    int status = 1;

    build_supported_loop(loop_image);
    build_unsupported_opcode(fault_image);
    if (twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_OK ||
        twx_diagnostics_init(&absent_ring, absent_events,
                             DIAGNOSTIC_RING_CAPACITY) != TWX_OK) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL init\n");
        return 1;
    }

    /* Normal budget run: attached, absent and attached-then-detached
     * diagnostics must produce identical results and samples. */
    if (!begin_machine(&attached, loop_image, sizeof(loop_image)) ||
        !begin_machine(&absent, loop_image, sizeof(loop_image)) ||
        !begin_machine(&detached, loop_image, sizeof(loop_image))) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL machine_create\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(attached, &ring);
    /* The detached machine genuinely attaches a ring and then detaches it, so
     * its advance runs with no attachment. */
    twx_machine_set_diagnostics(detached, &absent_ring);
    twx_machine_set_diagnostics(detached, NULL);
    if (!advance_capture(attached, attached_samples, &attached_result) ||
        !advance_capture(absent, absent_samples, &absent_result) ||
        !same_result(&attached_result, &absent_result) ||
        memcmp(attached_samples, absent_samples,
               sizeof(attached_samples)) != 0) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL normal_attached\n");
        goto cleanup;
    }
    if (twx_diagnostics_count(&ring) != 0u ||
        twx_diagnostics_sequence(&ring) != 0u) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL normal_record\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(attached, NULL);
    if (!advance_capture(detached, detached_samples, &detached_result) ||
        !same_result(&detached_result, &absent_result) ||
        memcmp(detached_samples, absent_samples,
               sizeof(detached_samples)) != 0) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL normal_detached\n");
        goto cleanup;
    }

    /* Fresh machines for the fault session: the unsupported opcode stops both
     * runs, and only the attached one records an event. */
    twx_machine_destroy(attached);
    twx_machine_destroy(absent);
    twx_machine_destroy(detached);
    attached = NULL;
    absent = NULL;
    detached = NULL;
    if (!begin_machine(&attached, fault_image, sizeof(fault_image)) ||
        !begin_machine(&absent, fault_image, sizeof(fault_image))) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL fault_create\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(attached, &ring);
    if (!advance_capture(attached, attached_samples, &attached_result) ||
        !advance_capture(absent, absent_samples, &absent_result) ||
        !same_result(&attached_result, &absent_result) ||
        memcmp(attached_samples, absent_samples,
               sizeof(attached_samples)) != 0) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL fault_compare\n");
        goto cleanup;
    }
    if (attached_result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_count(&ring) != 1u ||
        twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        !fault.present ||
        twx_diagnostics_count(&absent_ring) != 0u ||
        twx_diagnostics_sequence(&absent_ring) != 0u ||
        twx_diagnostics_first_fault(&absent_ring, &absent_fault) != TWX_OK ||
        absent_fault.present) {
        (void)printf("# DIAGNOSTICS_BIT_IDENTITY_FAIL fault_record\n");
        goto cleanup;
    }

    (void)printf("DIAGNOSTICS_BIT_IDENTITY_PASS normal=1 fault=1 "
                 "samples=%d\n",
                 (int)FAULT_ADVANCE_BUDGET);
    status = 0;

cleanup:
    twx_machine_set_diagnostics(attached, NULL);
    twx_machine_set_diagnostics(absent, NULL);
    twx_machine_set_diagnostics(detached, NULL);
    twx_machine_destroy(attached);
    twx_machine_destroy(absent);
    twx_machine_destroy(detached);
    return status;
}

static int run_snapshot_isolation(void)
{
    uint8_t fault_image[UNBANKED_ROM_SIZE];
    uint8_t loop_image[UNBANKED_ROM_SIZE];
    uint8_t attached_snapshot[SNAPSHOT_SIZE];
    uint8_t detached_snapshot[SNAPSHOT_SIZE];
    uint8_t restored_snapshot[SNAPSHOT_SIZE];
    uint8_t before_attach[SNAPSHOT_SIZE];
    uint8_t after_attach[SNAPSHOT_SIZE];
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostic_event target_events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostic_event probe_events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    twx_diagnostics target_ring;
    twx_diagnostics probe_ring;
    twx_diagnostic_first_fault fault;
    twx_diagnostic_first_fault saved_fault;
    twx_diagnostic_first_fault target_fault;
    twx_machine *source = NULL;
    twx_machine *target = NULL;
    twx_machine *probe = NULL;
    twx_advance_result result;
    size_t size = 0u;
    size_t written = 0u;
    size_t source_count;
    uint64_t source_sequence;
    uint64_t source_overwrites;
    int status = 1;

    build_unsupported_opcode(fault_image);
    build_supported_loop(loop_image);

    /* A stopped fault session with an attached ring: save, detach, save. */
    if (!begin_machine(&source, fault_image, sizeof(fault_image)) ||
        twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_OK) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL setup\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(source, &ring);
    if (!advance_machine(source, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_count(&ring) != 1u ||
        twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        !fault.present) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL fault\n");
        goto cleanup;
    }
    source_count = twx_diagnostics_count(&ring);
    source_sequence = twx_diagnostics_sequence(&ring);
    source_overwrites = twx_diagnostics_overwrites(&ring);
    saved_fault = fault;

    if (twx_machine_snapshot_size(source, &size) != TWX_OK ||
        size != (size_t)SNAPSHOT_SIZE ||
        TWX_SNAPSHOT_FORMAT_VERSION != 4u) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL size\n");
        goto cleanup;
    }
    if (twx_machine_save_snapshot(source, attached_snapshot,
                                  sizeof(attached_snapshot), &written) !=
            TWX_OK ||
        written != (size_t)SNAPSHOT_SIZE) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL save_attached\n");
        goto cleanup;
    }
    /* Saving is a pure observer of the caller-owned ring. */
    if (twx_diagnostics_count(&ring) != source_count ||
        twx_diagnostics_sequence(&ring) != source_sequence ||
        twx_diagnostics_overwrites(&ring) != source_overwrites) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL save_touched\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(source, NULL);
    if (twx_machine_save_snapshot(source, detached_snapshot,
                                  sizeof(detached_snapshot), &written) !=
            TWX_OK ||
        memcmp(attached_snapshot, detached_snapshot,
               sizeof(attached_snapshot)) != 0) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL isolation\n");
        goto cleanup;
    }

    /* Restore into a byte-identical machine: the bytes stay the same and the
     * restore never writes the attached ring. */
    if (!begin_machine(&target, fault_image, sizeof(fault_image)) ||
        twx_diagnostics_init(&target_ring, target_events,
                             DIAGNOSTIC_RING_CAPACITY) != TWX_OK) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL target_setup\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(target, &target_ring);
    if (twx_machine_restore_snapshot(target, attached_snapshot,
                                     sizeof(attached_snapshot)) != TWX_OK) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL restore\n");
        goto cleanup;
    }
    if (twx_machine_save_snapshot(target, restored_snapshot,
                                  sizeof(restored_snapshot), &written) !=
            TWX_OK ||
        memcmp(restored_snapshot, attached_snapshot,
               sizeof(attached_snapshot)) != 0) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL restored_bytes\n");
        goto cleanup;
    }
    if (twx_diagnostics_count(&target_ring) != 0u ||
        twx_diagnostics_first_fault(&target_ring, &target_fault) != TWX_OK ||
        target_fault.present) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL target_ring\n");
        goto cleanup;
    }

    /* Attaching a ring to the same live state does not change its snapshot. */
    if (!begin_machine(&probe, loop_image, sizeof(loop_image)) ||
        twx_diagnostics_init(&probe_ring, probe_events,
                             DIAGNOSTIC_RING_CAPACITY) != TWX_OK ||
        !advance_machine(probe, &result) ||
        twx_machine_save_snapshot(probe, before_attach,
                                  sizeof(before_attach), &written) != TWX_OK) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL probe\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(probe, &probe_ring);
    if (twx_machine_save_snapshot(probe, after_attach, sizeof(after_attach),
                                  &written) != TWX_OK ||
        memcmp(before_attach, after_attach, sizeof(before_attach)) != 0) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL attach_identity\n");
        goto cleanup;
    }

    /* The source ring survives every save, detach and restore unchanged. */
    if (twx_diagnostics_count(&ring) != source_count ||
        twx_diagnostics_sequence(&ring) != source_sequence ||
        twx_diagnostics_overwrites(&ring) != source_overwrites ||
        twx_diagnostics_first_fault(&ring, &fault) != TWX_OK ||
        memcmp(&fault, &saved_fault, sizeof(fault)) != 0) {
        (void)printf("# DIAGNOSTICS_SNAPSHOT_ISOLATION_FAIL source_ring\n");
        goto cleanup;
    }

    (void)printf("DIAGNOSTICS_SNAPSHOT_ISOLATION_PASS size=%zu format=%u\n",
                 size, (unsigned)TWX_SNAPSHOT_FORMAT_VERSION);
    status = 0;

cleanup:
    twx_machine_set_diagnostics(source, NULL);
    twx_machine_set_diagnostics(target, NULL);
    twx_machine_set_diagnostics(probe, NULL);
    twx_machine_destroy(source);
    twx_machine_destroy(target);
    twx_machine_destroy(probe);
    return status;
}

static int run_no_allocation(void)
{
    uint8_t loop_image[UNBANKED_ROM_SIZE];
    uint8_t fault_image[UNBANKED_ROM_SIZE];
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    twx_machine *normal = NULL;
    twx_machine *fault = NULL;
    twx_machine *detached = NULL;
    twx_advance_result result;
    twx_test_allocation_stats before;
    twx_test_allocation_stats after;
    bool guard_pending;
    int status = 1;

    build_supported_loop(loop_image);
    build_unsupported_opcode(fault_image);

    /* Machine construction allocates, so every machine exists before the
     * fail-next guard is armed. */
    if (!begin_machine(&normal, loop_image, sizeof(loop_image)) ||
        !begin_machine(&fault, fault_image, sizeof(fault_image)) ||
        !begin_machine(&detached, loop_image, sizeof(loop_image))) {
        (void)printf("# DIAGNOSTICS_NO_ALLOCATION_FAIL machine_create\n");
        goto cleanup;
    }
    if (twx_diagnostics_init(&ring, events, DIAGNOSTIC_RING_CAPACITY) !=
        TWX_OK) {
        (void)printf("# DIAGNOSTICS_NO_ALLOCATION_FAIL init\n");
        goto cleanup;
    }

    before = twx_test_allocation_query();
    twx_test_fail_next_machine_allocation();

    twx_machine_set_diagnostics(normal, &ring);
    if (!advance_machine(normal, &result) ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
        (void)printf("# DIAGNOSTICS_NO_ALLOCATION_FAIL normal_advance\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(normal, NULL);
    twx_machine_set_diagnostics(fault, &ring);
    if (!advance_machine(fault, &result) ||
        result.stop_reason != TWX_STOP_UNSUPPORTED_EXECUTION ||
        twx_diagnostics_count(&ring) != 1u) {
        (void)printf("# DIAGNOSTICS_NO_ALLOCATION_FAIL fault_advance\n");
        goto cleanup;
    }
    twx_machine_set_diagnostics(fault, NULL);
    if (!advance_machine(detached, &result) ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
        (void)printf("# DIAGNOSTICS_NO_ALLOCATION_FAIL detached_advance\n");
        goto cleanup;
    }

    guard_pending = twx_test_machine_allocation_failure_pending();
    after = twx_test_allocation_query();
    twx_test_clear_machine_allocation_failure();
    if (!guard_pending || !same_allocation_stats(before, after)) {
        (void)printf("# DIAGNOSTICS_NO_ALLOCATION_FAIL stats "
                     "guard=%u attempts=%llu->%llu\n",
                     (unsigned)guard_pending,
                     (unsigned long long)before.attempts,
                     (unsigned long long)after.attempts);
        goto cleanup;
    }

    (void)printf("DIAGNOSTICS_NO_ALLOCATION_PASS attempts=0 "
                 "guard=preserved\n");
    status = 0;

cleanup:
    twx_test_clear_machine_allocation_failure();
    twx_machine_set_diagnostics(normal, NULL);
    twx_machine_set_diagnostics(fault, NULL);
    twx_machine_set_diagnostics(detached, NULL);
    twx_machine_destroy(normal);
    twx_machine_destroy(fault);
    twx_machine_destroy(detached);
    return status;
}

static int run_api_layout(void)
{
    twx_diagnostic_event events[DIAGNOSTIC_RING_CAPACITY];
    twx_diagnostics ring;
    uint8_t before[sizeof(twx_diagnostics)];

    memset(&ring, 0x5au, sizeof(ring));
    memcpy(before, &ring, sizeof(before));

    if (TWX_API_VERSION != 1u ||
        TWX_SNAPSHOT_FORMAT_VERSION != 4u ||
        TWX_STOP_BUDGET_EXHAUSTED != 0 ||
        TWX_STOP_UNSUPPORTED_EXECUTION != 1 ||
        TWX_STOP_GUEST_FAULT != 2 ||
        TWX_INVALID_ARGUMENT != 1 ||
        TWX_CART_UNBANKED_4K != 0 ||
        TWX_DIAG_DOMAIN_CPU != 0 ||
        TWX_DIAG_STAGE_UNKNOWN != 0 ||
        TWX_DIAG_STAGE_FETCH != 1) {
        (void)printf("# DIAGNOSTICS_API_LAYOUT_FAIL enum\n");
        return 1;
    }
    if (twx_diagnostics_init(NULL, events, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_INVALID_ARGUMENT ||
        twx_diagnostics_init(&ring, NULL, DIAGNOSTIC_RING_CAPACITY) !=
            TWX_INVALID_ARGUMENT ||
        twx_diagnostics_init(&ring, events, 0u) != TWX_INVALID_ARGUMENT ||
        memcmp(&ring, before, sizeof(before)) != 0) {
        (void)printf("# DIAGNOSTICS_API_LAYOUT_FAIL init_refusal\n");
        return 1;
    }
    (void)printf("DIAGNOSTICS_API_LAYOUT_PASS api=%u snapshot=%u\n",
                 (unsigned)TWX_API_VERSION,
                 (unsigned)TWX_SNAPSHOT_FORMAT_VERSION);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        (void)fprintf(stderr,
                      "usage: %s --case={first-fault|api-layout|wrong-stop-site|missing-capture|ring-wrap|overflow-sequence|canary-bounds|bit-identity|snapshot-isolation|no-allocation}\n",
                      argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "--case=first-fault") == 0) {
        return run_first_fault();
    }
    if (strcmp(argv[1], "--case=bit-identity") == 0) {
        return run_bit_identity();
    }
    if (strcmp(argv[1], "--case=snapshot-isolation") == 0) {
        return run_snapshot_isolation();
    }
    if (strcmp(argv[1], "--case=no-allocation") == 0) {
        return run_no_allocation();
    }
    if (strcmp(argv[1], "--case=ring-wrap") == 0) {
        return run_ring_wrap();
    }
    if (strcmp(argv[1], "--case=overflow-sequence") == 0) {
        return run_overflow_sequence();
    }
    if (strcmp(argv[1], "--case=canary-bounds") == 0) {
        return run_canary_bounds();
    }
    if (strcmp(argv[1], "--case=api-layout") == 0) {
        return run_api_layout();
    }
    if (strcmp(argv[1], "--case=wrong-stop-site") == 0) {
        return run_wrong_stop_site();
    }
    if (strcmp(argv[1], "--case=missing-capture") == 0) {
        return run_missing_capture();
    }
    (void)fprintf(stderr, "unknown diagnostics case: %s\n", argv[1]);
    return 2;
}
