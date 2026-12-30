#ifndef TWX_TITLE_REPLAY_CAPTURE_H
#define TWX_TITLE_REPLAY_CAPTURE_H

#include "internal/twx_internal.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Phase 41 TITLE-01 silent-loop evidence. This is a test-only reduction over
 * the opt-in PC ring from Plan 41-01: the core never reads it, and it never
 * changes machine output. The chunk bound is restated locally so the capture
 * does not depend on a host adapter header; the static assertion below ties the
 * local constant to the presentation's documented clock bound instead of
 * leaving a silent copy. */

/* One raster line, the adapter's bounded advance step (a color-clock count,
 * never a host clock). */
#define TWX_TITLE_CHUNK 228u

/* The derived no-sync chunk bound: 228 clocks per line times the
 * presentation's 320-line maximum frame length is 72,960 clocks, which is
 * reached exactly at chunk 320, so the refusal fires on chunk 321. That is the
 * bound after a frame boundary; before the first one it is 600 lines. */
#define TWX_TITLE_NO_SYNC_CHUNKS 321u

_Static_assert((uint64_t)TWX_TITLE_NO_SYNC_CHUNKS * (uint64_t)TWX_TITLE_CHUNK >
                   (uint64_t)228u * (uint64_t)320u,
               "the no-sync chunk bound must exceed the presentation's clock bound");

/* A bounded tail of the chunks a no-sync run consumed. Fixed capacity: no
 * allocation, and overwrites are counted rather than silently discarded. */
#define TWX_TITLE_CHUNK_CAPACITY 64u

typedef struct twx_chunk_descriptor {
    uint32_t index;               /* 0-based chunk ordinal in the run */
    uint64_t consumed_color_clocks;
    uint32_t samples_written;
    uint32_t stop_reason;
    bool refused;                 /* a presentation refused this span */
} twx_chunk_descriptor;

typedef struct twx_chunk_capture {
    twx_chunk_descriptor descriptors[TWX_TITLE_CHUNK_CAPACITY];
    size_t next;                  /* next physical slot to write */
    size_t count;                 /* retained descriptors, saturating */
    uint64_t overwrites;
} twx_chunk_capture;

/* Zero the capture. A null capture is a no-op. */
void twx_chunk_capture_clear(twx_chunk_capture *capture);

/* Append one descriptor, overwriting the oldest when full. A null capture or
 * descriptor is refused and returns false. */
bool twx_chunk_capture_record(twx_chunk_capture *capture,
                              const twx_chunk_descriptor *descriptor);

/* Retained descriptor count, saturating at TWX_TITLE_CHUNK_CAPACITY. */
size_t twx_chunk_capture_count(const twx_chunk_capture *capture);

/* Descriptors discarded because the capture was full. */
uint64_t twx_chunk_capture_overwrites(const twx_chunk_capture *capture);

/* Copy the descriptor at index (0 = oldest retained) using the same modulo
 * mapping as the PC ring. An out-of-range index, a null capture or a null
 * output is refused and returns false. */
bool twx_chunk_capture_get(const twx_chunk_capture *capture, size_t index,
                           twx_chunk_descriptor *descriptor);

/* Fail-closed classification of a retained PC ring tail. UNCLASSIFIED is the
 * zero value so a caller that forgets to check a status sees the safe answer. */
typedef enum twx_silent_loop_class {
    TWX_SILENT_LOOP_UNCLASSIFIED = 0,
    TWX_SILENT_LOOP_LOGIC = 1,
    TWX_SILENT_LOOP_WAIT = 2
} twx_silent_loop_class;

/* The counts a classification is derived from, so a class is never asserted
 * without its numbers. distinct_pc_count saturates at 256; a real title tail
 * has far fewer distinct PCs. */
typedef struct twx_silent_loop_evidence {
    size_t record_count;
    size_t read_count;
    size_t write_count;
    size_t distinct_pc_count;
    uint16_t pc_min;
    uint16_t pc_max;
    uint32_t pc_span;
    uint64_t frames_observed;
} twx_silent_loop_evidence;

/* Classify a retained PC ring tail.
 *
 * A LOGIC loop shows repeated bus writes over a PC span wider than eight bytes:
 * the PC advances across a bounded code region and writes state each pass. A
 * hardware WAIT shows no writes at all, at least one read, and a PC pinned to a
 * small polling region. Every other shape fails closed as UNCLASSIFIED,
 * including an empty ring and any run that observed a frame boundary.
 *
 * Pure: no globals, no I/O, no allocation. The evidence output is optional and
 * is zeroed on an unclassifiable input. */
twx_silent_loop_class twx_silent_loop_classify(
    const twx_pc_trace_record *records, size_t count,
    uint64_t frame_boundaries, twx_silent_loop_evidence *evidence);

/* Classify a retained PC ring tail without the frame-boundary gate. This is
 * the post-boundary window sibling: the driver clears the ring at each observed
 * boundary, so the retained tail is the window after the last boundary. The
 * legacy twx_silent_loop_classify above keeps its n/a contract for a syncing
 * run and is not redefined.
 *
 * Same LOGIC/WAIT body as the legacy classifier: a LOGIC loop shows repeated
 * bus writes over a PC span wider than eight bytes; a hardware WAIT shows no
 * writes, at least one read and a PC pinned to a small polling region. An
 * empty ring fails closed as UNCLASSIFIED. Pure: no globals, I/O or
 * allocation. */
twx_silent_loop_class twx_silent_loop_classify_window(
    const twx_pc_trace_record *records, size_t count,
    twx_silent_loop_evidence *evidence);

#endif
