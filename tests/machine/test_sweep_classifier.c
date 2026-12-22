#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"
#include "replay_capture.h"
#include "sweep_capture.h"
#include "sweep_classify.h"
#include "sweep_expected_rungs.h"

#include <stdio.h>
#include <string.h>

/* Phase 45 SWEEP-02 ladder classifier lane. The lane feeds receipt-shaped
 * evidence to the pure reduction and requires exactly one class and one static
 * fault token. It also runs real authored guests through the capture fold, so
 * the sparse write log, the ring epoch and the read histogram are proven on
 * real evidence rather than on a synthetic struct. Every control returns a
 * distinct nonzero code and prints a named marker; a fixture path, digest or
 * cartridge byte is never printed.
 *
 * The frozen authored rung table in sweep_expected_rungs.h is independent data:
 * it is shape-checked here and is never updated by copying a run's class. */

enum {
    IMAGE_SIZE = 4096
};

/* Project-authored diagnostic guests assembled from documented 6507
 * instructions. No upstream binary, game or firmware is used. */

/* LDA #$A5; STA $80; LDA #$5A; STA $81; loop: LDA $0280; BNE loop; JMP loop.
 * The two initialization writes land in the sparse log before tail eviction,
 * and the poll of RIOT port A dominates the read histogram. */
static void build_poll_guest(uint8_t image[IMAGE_SIZE])
{
    size_t index = 0u;
    uint16_t loop_address;

    memset(image, 0xeau, IMAGE_SIZE);
    image[index++] = 0xa9u; image[index++] = 0xa5u; /* LDA #$A5 */
    image[index++] = 0x85u; image[index++] = 0x80u; /* STA $80 */
    image[index++] = 0xa9u; image[index++] = 0x5au; /* LDA #$5A */
    image[index++] = 0x85u; image[index++] = 0x81u; /* STA $81 */
    loop_address = (uint16_t)(0xf000u + index);
    image[index++] = 0xadu; image[index++] = 0x80u; image[index++] = 0x02u;
    image[index++] = 0xd0u; image[index++] = 0xfbu; /* BNE loop */
    image[index++] = 0x4cu;
    image[index++] = (uint8_t)(loop_address & 0xffu);
    image[index++] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

/* LDA #$02; STA VSYNC; LDX #$03; loop: STA WSYNC; DEX; BNE loop;
 * LDA #$00; STA VSYNC; poll: LDA $0280; BNE poll; JMP poll.
 * The three WSYNC-aligned VSYNC lines qualify one frame boundary, then the
 * guest polls, so the epoch clear leaves a non-empty post-boundary window. */
static void build_frame_guest(uint8_t image[IMAGE_SIZE])
{
    size_t index = 0u;
    uint16_t wsync_loop;
    uint16_t poll_loop;

    memset(image, 0xeau, IMAGE_SIZE);
    image[index++] = 0xa9u; image[index++] = 0x02u; /* LDA #$02 */
    image[index++] = 0x85u; image[index++] = 0x00u; /* STA VSYNC */
    image[index++] = 0xa2u; image[index++] = 0x03u; /* LDX #$03 */
    wsync_loop = (uint16_t)(0xf000u + index);
    image[index++] = 0x85u; image[index++] = 0x02u; /* STA WSYNC */
    image[index++] = 0xcau;                         /* DEX */
    image[index++] = 0xd0u; image[index++] = 0xfbu; /* BNE wsync_loop */
    image[index++] = 0xa9u; image[index++] = 0x00u; /* LDA #$00 */
    image[index++] = 0x85u; image[index++] = 0x00u; /* STA VSYNC */
    poll_loop = (uint16_t)(0xf000u + index);
    image[index++] = 0xadu; image[index++] = 0x80u; image[index++] = 0x02u;
    image[index++] = 0xd0u; image[index++] = 0xfbu; /* BNE poll_loop */
    image[index++] = 0x4cu;
    image[index++] = (uint8_t)(poll_loop & 0xffu);
    image[index++] = (uint8_t)(poll_loop >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

typedef struct lane_run {
    twx_sweep_capture capture;
    uint64_t boundaries;
    uint64_t epoch_clears;
    size_t ring_count;
    uint64_t ring_overwrites;
} lane_run;

/* Advance one authored guest in 228-clock chunks and fold the ring after every
 * advance. When clear_epochs is true the ring is cleared at the start of the
 * chunk after a boundary, matching the driver's pending-clear epoch, so the
 * boundary chunk's tail is retained until the next chunk begins. */
static bool run_guest_folded(const uint8_t image[IMAGE_SIZE],
                             twx_profile_id profile, bool clear_epochs,
                             lane_run *run)
{
    twx_machine *machine = NULL;
    twx_av_sample samples[TWX_TITLE_CHUNK];
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, TWX_TITLE_CHUNK,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    bool epoch_pending = false;
    unsigned chunk;
    bool ok;

    memset(run, 0, sizeof(*run));
    twx_sweep_capture_clear(&run->capture);
    ok = twx_machine_create(profile, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                    IMAGE_SIZE) == TWX_OK;
    for (chunk = 0u; ok && chunk < (unsigned)TWX_TITLE_NO_SYNC_CHUNKS; chunk++) {
        twx_advance_result result;

        memset(&result, 0, sizeof(result));
        if (clear_epochs && epoch_pending) {
            twx_pc_trace_clear(machine);
            twx_sweep_capture_begin_epoch(&run->capture);
            run->epoch_clears++;
            epoch_pending = false;
        }
        ok = twx_machine_advance(machine, &input, TWX_TITLE_CHUNK, &output,
                                 &result) == TWX_OK;
        run->boundaries += result.observed_frame_boundaries;
        twx_sweep_capture_fold(&run->capture, machine);
        if (clear_epochs && result.observed_frame_boundaries > 0u) {
            epoch_pending = true;
        }
    }
    if (ok) {
        run->ring_count = twx_pc_trace_count(machine);
        run->ring_overwrites = twx_pc_trace_overwrites(machine);
    }
    twx_machine_destroy(machine);
    return ok;
}

static void video_evidence(twx_sweep_evidence *evidence)
{
    memset(evidence, 0, sizeof(*evidence));
    evidence->admitted = true;
    evidence->published = 1u;
    evidence->distinct_codes = 1u;
    evidence->stop_call_cap = true;
}

static bool verdict_is(const twx_sweep_verdict *verdict, twx_sweep_class cls,
                       const char *fault)
{
    return verdict->class == cls && strcmp(verdict->fault, fault) == 0;
}

static int run_positive(void)
{
    twx_sweep_evidence evidence;
    twx_sweep_verdict verdict;

    video_evidence(&evidence);
    twx_sweep_classify(&evidence, &verdict);
    if (!verdict_is(&verdict, TWX_SWEEP_CLASS_VIDEO, "call_cap")) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: video evidence classified "
                     "%s fault=%s\n",
                     twx_sweep_class_token(verdict.class), verdict.fault);
        return 1;
    }
    (void)printf("TITLE_SWEEP_CLASSIFIER_PASS: class=video fault=call_cap "
                 "published=%llu distinct=%u\n",
                 (unsigned long long)evidence.published,
                 (unsigned)evidence.distinct_codes);
    return 0;
}

static int run_control(const char *name)
{
    twx_sweep_evidence evidence;
    twx_sweep_verdict verdict;

    if (strcmp(name, "no-video") == 0) {
        video_evidence(&evidence);
        evidence.published = 0u;
        evidence.distinct_codes = 0u;
        twx_sweep_classify(&evidence, &verdict);
        if (verdict.class == TWX_SWEEP_CLASS_ADMITTED) {
            (void)printf("TITLE_SWEEP_CLASSIFIER_NO_VIDEO_PASS: zero published "
                         "frames is admitted, never video\n");
            return 20;
        }
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: zero published frames "
                     "classified %s\n",
                     twx_sweep_class_token(verdict.class));
        return 1;
    }
    if (strcmp(name, "two-codes") == 0) {
        video_evidence(&evidence);
        evidence.distinct_codes = 2u;
        twx_sweep_classify(&evidence, &verdict);
        if (verdict.class == TWX_SWEEP_CLASS_NON_UNIFORM) {
            (void)printf("TITLE_SWEEP_CLASSIFIER_TWO_CODES_PASS: two distinct "
                         "codes is non-uniform\n");
            return 21;
        }
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: two distinct codes "
                     "classified %s\n",
                     twx_sweep_class_token(verdict.class));
        return 1;
    }
    if (strcmp(name, "null") == 0) {
        twx_sweep_classify(NULL, &verdict);
        if (verdict_is(&verdict, TWX_SWEEP_CLASS_REFUSED, "load_refused")) {
            (void)printf("TITLE_SWEEP_CLASSIFIER_NULL_PASS: null evidence is "
                         "refused with load_refused\n");
            return 22;
        }
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: null evidence classified "
                     "%s fault=%s\n",
                     twx_sweep_class_token(verdict.class), verdict.fault);
        return 1;
    }
    (void)puts("CONTROL_INVALID: unknown sweep-classifier control");
    return 64;
}

/* Run every fail-closed control inside the registered lane and require its
 * documented numeric result, so the empty, zero-video and two-code branches are
 * exercised by the canonical CTest run. */
static int run_controls(void)
{
    static const struct {
        const char *name;
        int expected;
    } controls[] = {
        {"no-video", 20},
        {"two-codes", 21},
        {"null", 22}
    };
    size_t index;

    for (index = 0u; index < sizeof(controls) / sizeof(controls[0]); index++) {
        const int code = run_control(controls[index].name);

        if (code != controls[index].expected) {
            (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: control %s returned %d, "
                         "expected %d\n",
                         controls[index].name, code, controls[index].expected);
            return 1;
        }
    }
    return 0;
}

/* Build the positive evidence for one ladder rung. Each higher rung adds the
 * signal the monotone ladder requires, so the evidence below it cannot reach
 * the higher class. */
static void rung_evidence(size_t rung, twx_sweep_evidence *evidence)
{
    memset(evidence, 0, sizeof(*evidence));
    if (rung == 0u) {
        evidence->refused = true;
        evidence->refusal_reason = TWX_SWEEP_REFUSAL_EXTENT;
        return;
    }
    evidence->admitted = true;
    if (rung == 1u) {
        return;
    }
    evidence->published = 1u;
    evidence->distinct_codes = 1u;
    if (rung == 2u) {
        return;
    }
    evidence->distinct_codes = 2u;
    if (rung == 3u) {
        return;
    }
    evidence->audio_batches = 1u;
    if (rung == 4u) {
        return;
    }
    evidence->schedule_present = true;
    evidence->progress_delta = true;
    if (rung == 5u) {
        return;
    }
    evidence->stop_call_cap = true;
    evidence->diagnostics_count = 0u;
}

/* Every rung has a positive evidence case. The lane requires the classifier to
 * answer exactly the evidence's own class, so an answer one rung up (the
 * "wrong class") fails here rather than passing silently. A successful control
 * returns its own distinct nonzero code; a wrong class prints FAIL and returns
 * 1. */
static int run_rung_control(size_t index, const char *name,
                            twx_sweep_class expected, int code)
{
    twx_sweep_evidence evidence;
    twx_sweep_verdict verdict;

    rung_evidence(index, &evidence);
    twx_sweep_classify(&evidence, &verdict);
    if (verdict.class != expected) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: rung %s classified %s\n",
                     name, twx_sweep_class_token(verdict.class));
        return 1;
    }
    (void)printf("TITLE_SWEEP_CLASSIFIER_RUNG_PASS: rung=%s class=%s "
                 "fault=%s code=%d\n",
                 name, twx_sweep_class_token(verdict.class), verdict.fault,
                 code);
    return code;
}

static int run_full_ladder(void)
{
    static const struct {
        const char *name;
        twx_sweep_class expected;
        int code;
    } rungs[] = {
        {"refused", TWX_SWEEP_CLASS_REFUSED, 30},
        {"admitted", TWX_SWEEP_CLASS_ADMITTED, 31},
        {"video", TWX_SWEEP_CLASS_VIDEO, 32},
        {"non-uniform", TWX_SWEEP_CLASS_NON_UNIFORM, 33},
        {"audio", TWX_SWEEP_CLASS_AUDIO, 34},
        {"responds", TWX_SWEEP_CLASS_RESPONDS, 35},
        {"playable", TWX_SWEEP_CLASS_PLAYABLE, 36}
    };
    size_t index;

    for (index = 0u; index < sizeof(rungs) / sizeof(rungs[0]); index++) {
        const int code = run_rung_control(index, rungs[index].name,
                                          rungs[index].expected,
                                          rungs[index].code);

        if (code != rungs[index].code) {
            (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: rung control %s "
                         "returned %d, expected %d\n",
                         rungs[index].name, code, rungs[index].code);
            return 1;
        }
    }
    return 0;
}

static int check_fault(twx_sweep_evidence *evidence, const char *expected,
                       const char *label)
{
    twx_sweep_verdict verdict;

    twx_sweep_classify(evidence, &verdict);
    if (strcmp(verdict.fault, expected) != 0) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: %s fault=%s expected=%s\n",
                     label, verdict.fault, expected);
        return 1;
    }
    (void)printf("TITLE_SWEEP_FAULT_PRIORITY_PASS: %s fault=%s\n", label,
                 verdict.fault);
    return 0;
}

/* Fault-priority controls: exactly one token is chosen, strongest first. */
static int run_fault_priority(void)
{
    twx_sweep_evidence evidence;

    /* guest_stopped outranks presentation_refused. */
    memset(&evidence, 0, sizeof(evidence));
    evidence.admitted = true;
    evidence.stop_guest_stopped = true;
    evidence.stop_presentation_refused = true;
    evidence.fault_domain = TWX_DIAG_DOMAIN_CPU;
    evidence.fault_stage = TWX_DIAG_STAGE_EXECUTE;
    if (check_fault(&evidence, "guest_stopped:cpu:execute",
                    "guest_stopped-over-presentation") != 0) {
        return 1;
    }

    /* presentation_refused splits on the observed frame-boundary count, not the
     * raw VSYNC-address write count. Four cases pin the boundary, including the
     * "wrote but never asserted" negative control a value-0 deassert used to
     * promote into the gt0 group. */
    memset(&evidence, 0, sizeof(evidence));
    evidence.admitted = true;
    evidence.stop_presentation_refused = true;
    evidence.vsync_writes = 0u;
    evidence.boundaries = 0u;
    if (check_fault(&evidence, "presentation_refused:vsync_writes_0",
                    "presentation-vsync-zero") != 0) {
        return 1;
    }
    evidence.vsync_writes = 5u;
    evidence.boundaries = 0u;
    if (check_fault(&evidence, "presentation_refused:vsync_writes_0",
                    "presentation-write-no-boundary") != 0) {
        return 1;
    }
    evidence.vsync_writes = 0u;
    evidence.boundaries = 1u;
    if (check_fault(&evidence, "presentation_refused:vsync_writes_gt0",
                    "presentation-boundary-no-write") != 0) {
        return 1;
    }
    evidence.vsync_writes = 5u;
    evidence.boundaries = 1u;
    if (check_fault(&evidence, "presentation_refused:vsync_writes_gt0",
                    "presentation-boundary-and-write") != 0) {
        return 1;
    }

    /* no_video uses the post-boundary window classification. */
    memset(&evidence, 0, sizeof(evidence));
    evidence.admitted = true;
    evidence.window_wait = true;
    if (check_fault(&evidence, "no_video:wait", "no-video-wait") != 0) {
        return 1;
    }
    memset(&evidence, 0, sizeof(evidence));
    evidence.admitted = true;
    evidence.window_logic = true;
    if (check_fault(&evidence, "no_video:logic", "no-video-logic") != 0) {
        return 1;
    }
    memset(&evidence, 0, sizeof(evidence));
    evidence.admitted = true;
    if (check_fault(&evidence, "no_video:unclassified",
                    "no-video-unclassified") != 0) {
        return 1;
    }
    return 0;
}

/* A real polling guest proves the fold keeps the initialization writes after
 * the ring wraps and that the read histogram names the polled register. */
static int run_capture_eviction_proof(void)
{
    uint8_t image[IMAGE_SIZE];
    lane_run run;
    twx_sweep_read_entry top;
    bool has_top;
    size_t write_count;

    build_poll_guest(image);
    if (!run_guest_folded(image, TWX_PROFILE_NTSC_DIAGNOSTIC, false, &run)) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: the eviction guest did not "
                   "run");
        return 1;
    }
    write_count = twx_sweep_capture_write_log_count(&run.capture);
    has_top = twx_sweep_capture_read_get(&run.capture, 0u, &top);
    if (run.ring_overwrites == 0u || write_count == 0u || !has_top ||
        top.address != 0x0280u) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: eviction proof "
                     "overwrites=%llu write_log=%zu top=0x%04x\n",
                     (unsigned long long)run.ring_overwrites, write_count,
                     has_top ? (unsigned)top.address : 0u);
        return 1;
    }
    (void)printf("TITLE_SWEEP_CAPTURE_EVICTION_PASS: overwrites=%llu "
                 "write_log=%zu top=0x%04x\n",
                 (unsigned long long)run.ring_overwrites, write_count,
                 (unsigned)top.address);
    return 0;
}

/* A real frame guest proves the pending-clear epoch increments and leaves a
 * non-empty post-boundary window. It also proves the boundary clear keeps the
 * whole-run VSYNC count: the guest writes VSYNC before the boundary, so a
 * per-epoch reset would erase it and misreport a later stall as
 * presentation_refused:vsync_writes_0. */
static int run_capture_epoch_proof(void)
{
    uint8_t image[IMAGE_SIZE];
    lane_run run;
    uint64_t vsync;

    build_frame_guest(image);
    if (!run_guest_folded(image, TWX_PROFILE_NTSC_COLOR, true, &run)) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: the frame guest did not run");
        return 1;
    }
    vsync = twx_sweep_capture_vsync_writes(&run.capture);
    if (run.epoch_clears == 0u || run.ring_count == 0u || vsync == 0u) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: epoch proof clears=%llu "
                     "window=%zu boundaries=%llu vsync=%llu\n",
                     (unsigned long long)run.epoch_clears, run.ring_count,
                     (unsigned long long)run.boundaries,
                     (unsigned long long)vsync);
        return 1;
    }
    (void)printf("TITLE_SWEEP_EPOCH_PASS: clears=%llu window=%zu "
                 "boundaries=%llu vsync=%llu\n",
                 (unsigned long long)run.epoch_clears, run.ring_count,
                 (unsigned long long)run.boundaries,
                 (unsigned long long)vsync);
    return 0;
}

/* Seed the opt-in PC ring with synthetic records. The fold is the
 * machine-driven reduction, so this drives the same path a real guest would
 * without authoring a guest that performs more than 256 writes. */
static bool seed_pc_ring(twx_machine *machine,
                         const twx_pc_trace_record *records, size_t count)
{
    if (count > (size_t)TWX_PC_TRACE_CAPACITY) {
        return false;
    }
    memcpy(machine->pc_trace_records, records, count * sizeof(*records));
    machine->pc_trace_next = count % TWX_PC_TRACE_CAPACITY;
    machine->pc_trace_count = count;
    machine->pc_trace_overwrites = 0u;
    return true;
}

/* More than 256 writes fills the sparse write log: it keeps the first 256
 * events, records the truncation, and the per-register aggregate still keeps
 * the last clock and value for the observed register. */
static int run_write_truncation_proof(void)
{
    enum { WRITE_COUNT = 300 };
    twx_pc_trace_record records[WRITE_COUNT];
    twx_machine *machine = NULL;
    twx_sweep_capture capture;
    twx_sweep_register reg;
    twx_sweep_write_event first;
    size_t index;
    bool seeded;

    memset(records, 0, sizeof(records));
    for (index = 0u; index < WRITE_COUNT; index++) {
        records[index].guest_color_clock = (uint64_t)index + 1u;
        records[index].pc = (uint16_t)(0xf000u + (index % 4u));
        records[index].address = 0x0000u; /* VSYNC: an observed register */
        records[index].value = (uint8_t)(index & 0xffu);
        records[index].device = TWX_BUS_TIA;
        records[index].write = true;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: the truncation machine did "
                   "not start");
        return 1;
    }
    seeded = seed_pc_ring(machine, records, WRITE_COUNT);
    twx_sweep_capture_clear(&capture);
    if (seeded) {
        twx_sweep_capture_fold(&capture, machine);
    }
    twx_machine_destroy(machine);
    if (!seeded) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: the truncation ring could not "
                   "be seeded");
        return 1;
    }
    if (twx_sweep_capture_write_log_count(&capture) != 256u ||
        !twx_sweep_capture_write_log_truncated(&capture) ||
        twx_sweep_capture_write_total(&capture) != (uint64_t)WRITE_COUNT ||
        twx_sweep_capture_vsync_writes(&capture) != (uint64_t)WRITE_COUNT ||
        twx_sweep_capture_register_count(&capture) != 1u ||
        !twx_sweep_capture_register_get(&capture, 0u, &reg) ||
        reg.address != 0x0000u || reg.count != (uint64_t)WRITE_COUNT ||
        reg.last_clock != (uint64_t)WRITE_COUNT ||
        reg.last_value != (uint8_t)((WRITE_COUNT - 1) & 0xff) ||
        !twx_sweep_capture_write_log_get(&capture, 0u, &first) ||
        first.guest_color_clock != 1u) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: write truncation "
                     "write_log=%zu truncated=%u total=%llu register=%zu\n",
                     twx_sweep_capture_write_log_count(&capture),
                     (unsigned)twx_sweep_capture_write_log_truncated(&capture),
                     (unsigned long long)twx_sweep_capture_write_total(
                         &capture),
                     twx_sweep_capture_register_count(&capture));
        return 1;
    }
    (void)printf("TITLE_SWEEP_WRITE_TRUNCATION_PASS: write_log=256 "
                 "truncated=1 register_last_clock=%llu register_last_value=%u\n",
                 (unsigned long long)reg.last_clock,
                 (unsigned)reg.last_value);
    return 0;
}

/* An empty PC ring yields zero counts, no detail entries, an unclassified
 * post-boundary window and no fault. */
static int run_empty_ring_proof(void)
{
    twx_machine *machine = NULL;
    twx_sweep_capture capture;
    twx_sweep_write_event write_event;
    twx_sweep_read_entry read_entry;
    twx_sweep_register register_entry;
    twx_silent_loop_evidence window_evidence;
    twx_diagnostic_event events[4];
    twx_diagnostics diagnostics;
    twx_diagnostic_first_fault fault;
    twx_silent_loop_class window;

    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: the empty-ring machine did "
                   "not start");
        return 1;
    }
    twx_sweep_capture_clear(&capture);
    twx_sweep_capture_fold(&capture, machine);
    twx_machine_destroy(machine);

    memset(&window_evidence, 0, sizeof(window_evidence));
    window = twx_silent_loop_classify_window(NULL, 0u, &window_evidence);
    memset(&fault, 0, sizeof(fault));
    if (twx_diagnostics_init(&diagnostics, events, 4u) != TWX_OK ||
        twx_diagnostics_first_fault(&diagnostics, &fault) != TWX_OK) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: the empty diagnostics ring "
                   "could not be read");
        return 1;
    }
    if (twx_sweep_capture_write_log_count(&capture) != 0u ||
        twx_sweep_capture_read_count(&capture) != 0u ||
        twx_sweep_capture_register_count(&capture) != 0u ||
        twx_sweep_capture_write_total(&capture) != 0u ||
        twx_sweep_capture_read_total(&capture) != 0u ||
        twx_sweep_capture_write_log_get(&capture, 0u, &write_event) ||
        twx_sweep_capture_read_get(&capture, 0u, &read_entry) ||
        twx_sweep_capture_register_get(&capture, 0u, &register_entry) ||
        window != TWX_SILENT_LOOP_UNCLASSIFIED || fault.present != 0u) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: empty ring "
                     "write_log=%zu read_top=%zu window=%d fault=%u\n",
                     twx_sweep_capture_write_log_count(&capture),
                     twx_sweep_capture_read_count(&capture), (int)window,
                     (unsigned)fault.present);
        return 1;
    }
    (void)printf("TITLE_SWEEP_EMPTY_RING_PASS: write_log=0 read_top=0 "
                 "window=unclassified fault_present=0\n");
    return 0;
}

/* The differing-evidence progress branch: the pure helper is true when any of
 * the four measured counters differs and false when the evidence is equal. */
static int run_progress_delta_proof(void)
{
    twx_sweep_evidence neutral;
    twx_sweep_evidence scheduled;

    memset(&neutral, 0, sizeof(neutral));
    memset(&scheduled, 0, sizeof(scheduled));
    neutral.boundaries = 3u;
    scheduled.boundaries = 3u;
    neutral.published = 2u;
    scheduled.published = 2u;
    neutral.distinct_codes = 4u;
    scheduled.distinct_codes = 4u;
    neutral.non_background = 5u;
    scheduled.non_background = 5u;
    if (twx_sweep_progress_delta(&neutral, &scheduled) ||
        twx_sweep_progress_delta(NULL, &scheduled) ||
        twx_sweep_progress_delta(&neutral, NULL)) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: equal or null evidence "
                   "reported progress");
        return 1;
    }
    {
        twx_sweep_evidence changed = scheduled;

        changed.boundaries++;
        if (!twx_sweep_progress_delta(&neutral, &changed)) {
            (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: a boundary change "
                       "reported no progress");
            return 1;
        }
        changed = scheduled;
        changed.published++;
        if (!twx_sweep_progress_delta(&neutral, &changed)) {
            (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: a published change "
                       "reported no progress");
            return 1;
        }
        changed = scheduled;
        changed.distinct_codes++;
        if (!twx_sweep_progress_delta(&neutral, &changed)) {
            (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: a distinct-code change "
                       "reported no progress");
            return 1;
        }
        changed = scheduled;
        changed.non_background++;
        if (!twx_sweep_progress_delta(&neutral, &changed)) {
            (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: a non-background change "
                       "reported no progress");
            return 1;
        }
    }
    (void)puts("TITLE_SWEEP_PROGRESS_DELTA_PASS: equal=0 boundary=1 "
               "published=1 distinct_codes=1 non_background=1");
    return 0;
}

static bool token_is_documented(const char *token)
{
    static const char *const fixed[] = {
        "refused",
        "refused:missing_manifest",
        "refused:ambiguous_manifest",
        "refused:malformed_manifest",
        "refused:unsafe_path",
        "refused:extent",
        "refused:digest",
        "refused:mapper",
        "load_refused",
        "presentation_refused:vsync_writes_0",
        "presentation_refused:vsync_writes_gt0",
        "no_video:wait",
        "no_video:logic",
        "no_video:unclassified",
        "call_cap"
    };
    size_t index;

    if (token == NULL) {
        return false;
    }
    for (index = 0u; index < sizeof(fixed) / sizeof(fixed[0]); index++) {
        if (strcmp(token, fixed[index]) == 0) {
            return true;
        }
    }
    /* The guest_stopped:<domain>:<stage> family is a documented static
     * taxonomy; every member is a fixed literal in sweep_classify.c. */
    return strncmp(token, "guest_stopped:", 14u) == 0;
}

/* The frozen authored table is shape-checked and compared against the snapshot
 * taken before the lane ran, so the run cannot have mutated it. */
static int run_table_shape(const twx_sweep_expected_rung *before)
{
    size_t row;
    size_t other;

    if (TWX_SWEEP_EXPECTED_RUNG_COUNT != 14u) {
        (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: table rows=%zu expected=14\n",
                     (size_t)TWX_SWEEP_EXPECTED_RUNG_COUNT);
        return 1;
    }
    for (row = 0u; row < TWX_SWEEP_EXPECTED_RUNG_COUNT; row++) {
        const twx_sweep_expected_rung *rung = &twx_sweep_expected_rungs[row];

        if (rung->name == NULL || rung->name[0] == '\0') {
            (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: table row %zu has no "
                         "name\n", row);
            return 1;
        }
        for (other = 0u; other < row; other++) {
            if (strcmp(rung->name, twx_sweep_expected_rungs[other].name) == 0) {
                (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: duplicate table "
                             "name at row %zu\n", row);
                return 1;
            }
        }
        if ((int)rung->class < (int)TWX_SWEEP_CLASS_REFUSED ||
            (int)rung->class > (int)TWX_SWEEP_CLASS_PLAYABLE) {
            (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: table row %zu class "
                         "out of range\n", row);
            return 1;
        }
        if (!token_is_documented(rung->fault)) {
            (void)printf("TITLE_SWEEP_CLASSIFIER_FAIL: table row %zu fault is "
                         "not a documented static token\n", row);
            return 1;
        }
    }
    if (memcmp(before, twx_sweep_expected_rungs, sizeof(twx_sweep_expected_rungs)) != 0) {
        (void)puts("TITLE_SWEEP_CLASSIFIER_FAIL: the run mutated the frozen "
                   "authored table");
        return 1;
    }
    (void)printf("TITLE_SWEEP_TABLE_PASS: rows=%zu names-unique classes-valid "
                 "tokens-static table-frozen\n",
                 (size_t)TWX_SWEEP_EXPECTED_RUNG_COUNT);
    return 0;
}

int main(int argc, char **argv)
{
    twx_sweep_expected_rung before[TWX_SWEEP_EXPECTED_RUNG_COUNT];

    if (argc == 3 && strcmp(argv[1], "--control") == 0) {
        return run_control(argv[2]);
    }
    if (argc != 1) {
        (void)puts("CONTROL_INVALID: expected no arguments or "
                   "--control <no-video|two-codes|null>");
        return 64;
    }
    memcpy(before, twx_sweep_expected_rungs, sizeof(before));
    if (run_positive() != 0) {
        return 1;
    }
    if (run_full_ladder() != 0) {
        return 1;
    }
    if (run_fault_priority() != 0) {
        return 1;
    }
    if (run_capture_eviction_proof() != 0) {
        return 1;
    }
    if (run_capture_epoch_proof() != 0) {
        return 1;
    }
    if (run_write_truncation_proof() != 0) {
        return 1;
    }
    if (run_empty_ring_proof() != 0) {
        return 1;
    }
    if (run_progress_delta_proof() != 0) {
        return 1;
    }
    if (run_table_shape(before) != 0) {
        return 1;
    }
    return run_controls();
}
