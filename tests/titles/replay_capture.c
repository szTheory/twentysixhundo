#include "replay_capture.h"

#include <string.h>

void twx_chunk_capture_clear(twx_chunk_capture *capture)
{
    if (capture == NULL) {
        return;
    }
    memset(capture, 0, sizeof(*capture));
}

bool twx_chunk_capture_record(twx_chunk_capture *capture,
                              const twx_chunk_descriptor *descriptor)
{
    if (capture == NULL || descriptor == NULL) {
        return false;
    }
    capture->descriptors[capture->next] = *descriptor;
    capture->next = (capture->next + 1u) % TWX_TITLE_CHUNK_CAPACITY;
    if (capture->count < TWX_TITLE_CHUNK_CAPACITY) {
        capture->count++;
    } else {
        capture->overwrites++;
    }
    return true;
}

size_t twx_chunk_capture_count(const twx_chunk_capture *capture)
{
    return capture == NULL ? 0u : capture->count;
}

uint64_t twx_chunk_capture_overwrites(const twx_chunk_capture *capture)
{
    return capture == NULL ? 0u : capture->overwrites;
}

bool twx_chunk_capture_get(const twx_chunk_capture *capture, size_t index,
                           twx_chunk_descriptor *descriptor)
{
    size_t physical;

    if (capture == NULL || descriptor == NULL || index >= capture->count) {
        return false;
    }
    physical = (capture->next + TWX_TITLE_CHUNK_CAPACITY - capture->count +
                index) %
               TWX_TITLE_CHUNK_CAPACITY;
    *descriptor = capture->descriptors[physical];
    return true;
}

/* The distinct-PC scan is bounded and allocation-free. Real title tails have a
 * handful of distinct PCs; the count saturates at this capacity, which is still
 * far above every threshold the classifier compares against. */
#define TWX_SILENT_LOOP_DISTINCT_CAPACITY 256u

twx_silent_loop_class twx_silent_loop_classify(
    const twx_pc_trace_record *records, size_t count,
    uint64_t frame_boundaries, twx_silent_loop_evidence *evidence)
{
    uint16_t distinct[TWX_SILENT_LOOP_DISTINCT_CAPACITY];
    size_t distinct_count = 0u;
    size_t read_count = 0u;
    size_t write_count = 0u;
    uint16_t pc_min;
    uint16_t pc_max;
    uint32_t pc_span;
    size_t i;
    size_t j;

    if (evidence != NULL) {
        memset(evidence, 0, sizeof(*evidence));
    }
    if (records == NULL || count == 0u || frame_boundaries > 0u) {
        return TWX_SILENT_LOOP_UNCLASSIFIED;
    }

    pc_min = records[0].pc;
    pc_max = records[0].pc;
    for (i = 0u; i < count; i++) {
        const uint16_t pc = records[i].pc;

        if (records[i].write) {
            write_count++;
        } else {
            read_count++;
        }
        if (pc < pc_min) {
            pc_min = pc;
        }
        if (pc > pc_max) {
            pc_max = pc;
        }
        if (distinct_count < TWX_SILENT_LOOP_DISTINCT_CAPACITY) {
            for (j = 0u; j < distinct_count; j++) {
                if (distinct[j] == pc) {
                    break;
                }
            }
            if (j == distinct_count) {
                distinct[distinct_count++] = pc;
            }
        }
    }
    pc_span = (uint32_t)pc_max - (uint32_t)pc_min;

    if (evidence != NULL) {
        evidence->record_count = count;
        evidence->read_count = read_count;
        evidence->write_count = write_count;
        evidence->distinct_pc_count = distinct_count;
        evidence->pc_min = pc_min;
        evidence->pc_max = pc_max;
        evidence->pc_span = pc_span;
        evidence->frames_observed = frame_boundaries;
    }

    /* Logic is tested first: a write-heavy advancing PC is a logic loop even
     * when its polling region is also narrow. */
    if (write_count >= 2u && distinct_count >= 4u && pc_span > 8u) {
        return TWX_SILENT_LOOP_LOGIC;
    }
    if (write_count == 0u && read_count >= 1u && distinct_count <= 8u &&
        pc_span <= 32u) {
        return TWX_SILENT_LOOP_WAIT;
    }
    return TWX_SILENT_LOOP_UNCLASSIFIED;
}

/* The window sibling applies the same LOGIC/WAIT body without the boundary
 * gate. It deliberately duplicates the body so the legacy classifier above
 * keeps its exact behavior, including the frame-probe classification=n/a
 * contract asserted by scripts/verify-title-replay.cmake. */
twx_silent_loop_class twx_silent_loop_classify_window(
    const twx_pc_trace_record *records, size_t count,
    twx_silent_loop_evidence *evidence)
{
    uint16_t distinct[TWX_SILENT_LOOP_DISTINCT_CAPACITY];
    size_t distinct_count = 0u;
    size_t read_count = 0u;
    size_t write_count = 0u;
    uint16_t pc_min;
    uint16_t pc_max;
    uint32_t pc_span;
    size_t i;
    size_t j;

    if (evidence != NULL) {
        memset(evidence, 0, sizeof(*evidence));
    }
    if (records == NULL || count == 0u) {
        return TWX_SILENT_LOOP_UNCLASSIFIED;
    }

    pc_min = records[0].pc;
    pc_max = records[0].pc;
    for (i = 0u; i < count; i++) {
        const uint16_t pc = records[i].pc;

        if (records[i].write) {
            write_count++;
        } else {
            read_count++;
        }
        if (pc < pc_min) {
            pc_min = pc;
        }
        if (pc > pc_max) {
            pc_max = pc;
        }
        if (distinct_count < TWX_SILENT_LOOP_DISTINCT_CAPACITY) {
            for (j = 0u; j < distinct_count; j++) {
                if (distinct[j] == pc) {
                    break;
                }
            }
            if (j == distinct_count) {
                distinct[distinct_count++] = pc;
            }
        }
    }
    pc_span = (uint32_t)pc_max - (uint32_t)pc_min;

    if (evidence != NULL) {
        evidence->record_count = count;
        evidence->read_count = read_count;
        evidence->write_count = write_count;
        evidence->distinct_pc_count = distinct_count;
        evidence->pc_min = pc_min;
        evidence->pc_max = pc_max;
        evidence->pc_span = pc_span;
        evidence->frames_observed = 0u;
    }

    if (write_count >= 2u && distinct_count >= 4u && pc_span > 8u) {
        return TWX_SILENT_LOOP_LOGIC;
    }
    if (write_count == 0u && read_count >= 1u && distinct_count <= 8u &&
        pc_span <= 32u) {
        return TWX_SILENT_LOOP_WAIT;
    }
    return TWX_SILENT_LOOP_UNCLASSIFIED;
}
