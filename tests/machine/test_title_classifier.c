#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"
#include "replay_capture.h"

#include <stdio.h>
#include <string.h>

/* Phase 41 TITLE-01 silent-loop attribution. The lane links twx_title_core, so
 * the PC ring is populated by every bus access. Two authored guests supply the
 * extremes: a logic loop (advancing PC, repeated writes, no VSYNC) and a
 * hardware wait (a stable polling PC, reads only, no VSYNC). Three named
 * controls require the classifier to fail closed, so it cannot pass by
 * answering one class unconditionally. */

enum {
    IMAGE_SIZE = 4096
};

/* The adapter chunk and its derived no-sync bound come from replay_capture.h,
 * so the lane runs with the same values the static assertion guards. */

/* Project-authored diagnostic guests assembled from documented 6507
 * instructions. No upstream binary, game or firmware is used. */

/* INC $80 (read-modify-write), STA COLUBK (write), six NOPs, then JMP back to
 * the start. The loop body spans 13 bytes, so the retained PC tail spans more
 * than the classifier's eight-byte logic threshold, and each pass writes $80
 * and COLUBK. */
static void build_logic_loop(uint8_t image[IMAGE_SIZE])
{
    size_t index = 0u;
    uint16_t loop_address;

    memset(image, 0xeau, IMAGE_SIZE);
    loop_address = (uint16_t)(0xf000u + index);
    image[index++] = 0xe6u; image[index++] = 0x80u; /* INC $80 */
    image[index++] = 0x85u; image[index++] = 0x09u; /* STA COLUBK */
    image[index++] = 0xeau; /* NOP */
    image[index++] = 0xeau; /* NOP */
    image[index++] = 0xeau; /* NOP */
    image[index++] = 0xeau; /* NOP */
    image[index++] = 0xeau; /* NOP */
    image[index++] = 0xeau; /* NOP */
    image[index++] = 0x4cu;                        /* JMP loop */
    image[index++] = (uint8_t)(loop_address & 0xffu);
    image[index++] = (uint8_t)(loop_address >> 8u);
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

/* LDA $0280 (RIOT port A; $FF with no input), BNE back to the LDA. The PC is
 * pinned to five bytes of polling code and the guest never writes. */
static void build_wait_loop(uint8_t image[IMAGE_SIZE])
{
    size_t index = 0u;

    memset(image, 0xeau, IMAGE_SIZE);
    image[index++] = 0xadu; image[index++] = 0x80u; image[index++] = 0x02u;
    image[index++] = 0xd0u; image[index++] = 0xfbu;
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

typedef struct guest_run {
    size_t record_count;
    uint64_t frame_boundaries;
    uint64_t pc_overwrites;
    twx_chunk_capture chunks;
} guest_run;

/* Advance one authored guest in 228-clock chunks to the derived no-sync bound,
 * recording each chunk descriptor and copying the retained PC ring tail. */
static bool run_guest(const uint8_t image[IMAGE_SIZE],
                      twx_pc_trace_record *records, size_t capacity,
                      guest_run *run)
{
    twx_machine *machine = NULL;
    twx_av_sample samples[TWX_TITLE_CHUNK];
    const twx_input input = {0};
    twx_output_buffers output = {
        samples, TWX_TITLE_CHUNK,
        (uint32_t)(TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO)
    };
    unsigned chunk;
    bool ok;

    memset(run, 0, sizeof(*run));
    twx_chunk_capture_clear(&run->chunks);
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                    IMAGE_SIZE) == TWX_OK;
    for (chunk = 0u; ok && chunk < (unsigned)TWX_TITLE_NO_SYNC_CHUNKS; chunk++) {
        twx_advance_result result;
        twx_chunk_descriptor descriptor;

        memset(&result, 0, sizeof(result));
        ok = twx_machine_advance(machine, &input, TWX_TITLE_CHUNK, &output,
                                 &result) == TWX_OK &&
             result.requested_color_clocks == TWX_TITLE_CHUNK &&
             result.consumed_color_clocks == TWX_TITLE_CHUNK &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED;
        run->frame_boundaries += result.observed_frame_boundaries;
        descriptor.index = chunk;
        descriptor.consumed_color_clocks = result.consumed_color_clocks;
        descriptor.samples_written = (uint32_t)result.samples_written;
        descriptor.stop_reason = (uint32_t)result.stop_reason;
        descriptor.refused = false;
        ok = ok && twx_chunk_capture_record(&run->chunks, &descriptor);
    }
    if (ok) {
        size_t count = twx_pc_trace_count(machine);
        size_t i;

        if (count > capacity) {
            count = capacity;
        }
        for (i = 0u; ok && i < count; i++) {
            ok = twx_pc_trace_get(machine, i, &records[i]);
        }
        run->record_count = count;
        run->pc_overwrites = twx_pc_trace_overwrites(machine);
    }
    twx_machine_destroy(machine);
    return ok;
}

static int run_positive(void)
{
    static twx_pc_trace_record records[TWX_PC_TRACE_CAPACITY];
    uint8_t image[IMAGE_SIZE];
    guest_run run;
    twx_silent_loop_evidence evidence;
    twx_silent_loop_class cls;

    /* Logic loop: a write-heavy guest whose PC advances across a bounded
     * region, captured to the full descriptor capacity. */
    build_logic_loop(image);
    if (!run_guest(image, records, TWX_PC_TRACE_CAPACITY, &run) ||
        run.frame_boundaries != 0u ||
        twx_chunk_capture_count(&run.chunks) != TWX_TITLE_CHUNK_CAPACITY ||
        twx_chunk_capture_overwrites(&run.chunks) == 0u ||
        run.pc_overwrites == 0u) {
        (void)puts("TITLE_SILENT_LOOP_FAIL: logic-loop capture did not saturate");
        return 1;
    }
    cls = twx_silent_loop_classify(records, run.record_count, 0u, &evidence);
    if (cls != TWX_SILENT_LOOP_LOGIC || evidence.write_count < 2u ||
        evidence.pc_span <= 8u) {
        (void)printf("TITLE_SILENT_LOOP_FAIL: logic loop classified %d "
                     "writes=%zu distinct_pc=%zu pc_span=%u\n",
                     (int)cls, evidence.write_count,
                     evidence.distinct_pc_count, (unsigned)evidence.pc_span);
        return 1;
    }
    (void)printf("TITLE_SILENT_LOOP_LOGIC_PASS: writes=%zu distinct_pc=%zu "
                 "pc_span=%u\n",
                 evidence.write_count, evidence.distinct_pc_count,
                 (unsigned)evidence.pc_span);

    /* Hardware wait: a read-only poll of a stable PC region. */
    build_wait_loop(image);
    if (!run_guest(image, records, TWX_PC_TRACE_CAPACITY, &run) ||
        run.frame_boundaries != 0u) {
        (void)puts("TITLE_SILENT_LOOP_FAIL: wait-loop capture did not run");
        return 1;
    }
    cls = twx_silent_loop_classify(records, run.record_count, 0u, &evidence);
    if (cls != TWX_SILENT_LOOP_WAIT || evidence.write_count != 0u ||
        evidence.distinct_pc_count > 8u) {
        (void)printf("TITLE_SILENT_LOOP_FAIL: wait loop classified %d "
                     "writes=%zu distinct_pc=%zu pc_span=%u\n",
                     (int)cls, evidence.write_count,
                     evidence.distinct_pc_count, (unsigned)evidence.pc_span);
        return 1;
    }
    (void)printf("TITLE_SILENT_LOOP_WAIT_PASS: writes=0 distinct_pc=%zu "
                 "pc_span=%u\n",
                 evidence.distinct_pc_count, (unsigned)evidence.pc_span);
    return 0;
}

static int run_control(const char *name)
{
    static twx_pc_trace_record records[TWX_PC_TRACE_CAPACITY];
    twx_silent_loop_evidence evidence;
    twx_silent_loop_class cls;

    if (strcmp(name, "empty") == 0) {
        cls = twx_silent_loop_classify(NULL, 0u, 0u, &evidence);
        if (cls == TWX_SILENT_LOOP_UNCLASSIFIED) {
            (void)printf("TITLE_SILENT_LOOP_EMPTY_PASS: an empty ring is "
                         "UNCLASSIFIED records=%zu\n",
                         evidence.record_count);
            return 10;
        }
        (void)puts("TITLE_SILENT_LOOP_EMPTY_FAIL: an empty ring was classified");
        return 1;
    }
    if (strcmp(name, "syncing") == 0) {
        uint8_t image[IMAGE_SIZE];
        guest_run run;
        twx_silent_loop_evidence without_frames_evidence;
        twx_silent_loop_class without_frames;

        build_logic_loop(image);
        if (!run_guest(image, records, TWX_PC_TRACE_CAPACITY, &run)) {
            (void)puts("TITLE_SILENT_LOOP_SYNCING_FAIL: capture failed");
            return 1;
        }
        /* The same retained ring must classify LOGIC at zero frame boundaries
         * and UNCLASSIFIED at one: the answer follows the evidence, not the
         * call order. */
        without_frames = twx_silent_loop_classify(
            records, run.record_count, 0u, &without_frames_evidence);
        cls = twx_silent_loop_classify(records, run.record_count, 1u, &evidence);
        if (without_frames == TWX_SILENT_LOOP_LOGIC &&
            cls == TWX_SILENT_LOOP_UNCLASSIFIED) {
            (void)printf("TITLE_SILENT_LOOP_SYNCING_PASS: a frame-bearing run "
                         "is never a silent loop frames=1 writes=%zu "
                         "distinct_pc=%zu pc_span=%u\n",
                         without_frames_evidence.write_count,
                         without_frames_evidence.distinct_pc_count,
                         (unsigned)without_frames_evidence.pc_span);
            return 11;
        }
        (void)puts("TITLE_SILENT_LOOP_SYNCING_FAIL: a frame-bearing run was "
                   "classified or the ring was not a logic loop without it");
        return 1;
    }
    if (strcmp(name, "single-write") == 0) {
        twx_pc_trace_record single[4];

        /* One write, three distinct PCs, a span of two bytes: not enough
         * repeated writing for LOGIC and not write-free for WAIT. */
        memset(single, 0, sizeof(single));
        single[0].pc = 0xf000u;
        single[1].pc = 0xf001u;
        single[2].pc = 0xf002u;
        single[2].write = true;
        single[3].pc = 0xf001u;
        cls = twx_silent_loop_classify(single, 4u, 0u, &evidence);
        if (cls == TWX_SILENT_LOOP_UNCLASSIFIED) {
            (void)printf("TITLE_SILENT_LOOP_SINGLE_WRITE_PASS: one write, "
                         "three PCs, span two is neither logic nor wait "
                         "writes=%zu distinct_pc=%zu pc_span=%u\n",
                         evidence.write_count, evidence.distinct_pc_count,
                         (unsigned)evidence.pc_span);
            return 12;
        }
        (void)puts("TITLE_SILENT_LOOP_SINGLE_WRITE_FAIL: a single write was "
                   "classified");
        return 1;
    }
    (void)puts("CONTROL_INVALID: unknown title-classifier control");
    return 64;
}

/* Run every fail-closed control inside the registered lane and require its
 * documented numeric result, so the empty, frame-bearing and single-write
 * branches are exercised by the canonical CTest run instead of being
 * reachable only through a manual `--control` invocation. */
static int run_controls(void)
{
    static const struct {
        const char *name;
        int expected;
    } controls[] = {
        {"empty", 10},
        {"syncing", 11},
        {"single-write", 12}
    };
    size_t i;

    for (i = 0u; i < sizeof(controls) / sizeof(controls[0]); i++) {
        const int code = run_control(controls[i].name);

        if (code != controls[i].expected) {
            (void)printf("TITLE_SILENT_LOOP_FAIL: control %s returned %d, "
                         "expected %d\n",
                         controls[i].name, code, controls[i].expected);
            return 1;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--control") == 0) {
        return run_control(argv[2]);
    }
    if (argc != 1) {
        (void)puts("CONTROL_INVALID: expected no arguments or "
                   "--control <empty|syncing|single-write>");
        return 64;
    }
    if (run_positive() != 0) {
        return 1;
    }
    return run_controls();
}
