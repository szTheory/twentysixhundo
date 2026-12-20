#ifndef TWX_SWEEP_CAPTURE_H
#define TWX_SWEEP_CAPTURE_H

#include "internal/twx_internal.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Phase 45 SWEEP-01 capture evidence. This is a test-only, allocation-free
 * reduction over the opt-in PC ring from Plan 41-01: the core never reads it,
 * and it never changes machine output or the 561-byte format-5 snapshot bytes.
 *
 * The evidence describes the whole run. The driver folds the ring after every
 * 228-clock chunk, so the sparse write log keeps the first writes of the run
 * (initialization traffic) instead of losing them to tail eviction. When the
 * driver clears the ring at a frame boundary it re-bases only the fold
 * bookkeeping; the totals, the write log, the register aggregate and the read
 * histogram keep accumulating. The per-register aggregate still records the
 * last clock and last value for every observed register even when the sparse
 * log is full, so a late VSYNC or WSYNC write stays visible. */

/* The sparse write log keeps the first N writes of the run. */
#define TWX_SWEEP_WRITE_LOG_CAPACITY 256u

/* TIA 0x00-0x3F (64), RIOT I/O 0x0280-0x0297 (24) and cartridge hotspots
 * 0x1FF4-0x1FFB (8) fit comfortably: 96 distinct addresses at most. */
#define TWX_SWEEP_REGISTER_CAPACITY 128u

/* The read histogram retains the top eight addresses. */
#define TWX_SWEEP_READ_TOP 8u

/* The bounded observed-value set per read address. */
#define TWX_SWEEP_VALUE_SET 8u

typedef struct twx_sweep_write_event {
    uint64_t guest_color_clock;
    uint16_t pc;
    uint16_t address;
    uint8_t value;
} twx_sweep_write_event;

typedef struct twx_sweep_register {
    uint16_t address;
    uint64_t count;
    uint64_t first_clock;
    uint64_t last_clock;
    uint8_t last_value;
} twx_sweep_register;

typedef struct twx_sweep_read_entry {
    uint16_t address;
    uint64_t count;
    uint8_t values[TWX_SWEEP_VALUE_SET];
    size_t value_count;
    uint8_t value_min;
    uint8_t value_max;
} twx_sweep_read_entry;

typedef struct twx_sweep_capture {
    size_t last_count;          /* retained ring count at the last fold */
    uint64_t last_overwrites;   /* ring overwrite count at the last fold */
    twx_sweep_write_event writes[TWX_SWEEP_WRITE_LOG_CAPACITY];
    size_t write_count;
    bool write_truncated;
    twx_sweep_register registers[TWX_SWEEP_REGISTER_CAPACITY];
    size_t register_count;      /* kept sorted by address ascending */
    twx_sweep_read_entry reads[TWX_SWEEP_READ_TOP];
    size_t read_count;          /* kept sorted by count desc, address asc */
    uint64_t total_writes;
    uint64_t total_reads;
    uint64_t vsync_writes;
    uint64_t wsync_writes;
} twx_sweep_capture;

/* Zero the capture. A null capture is a no-op. */
void twx_sweep_capture_clear(twx_sweep_capture *capture);

/* Re-base the fold bookkeeping after the driver clears the ring at a new
 * epoch. The evidence accumulators (totals, write log, register aggregate and
 * read histogram) are whole-run and are deliberately not reset: the fault
 * token depends on the whole run's VSYNC/WSYNC writes, so a boundary clear
 * must not erase them. */
void twx_sweep_capture_begin_epoch(twx_sweep_capture *capture);

/* Fold every record appended since the previous fold. A null capture or
 * machine is a no-op. The fold derives the exact fresh-record count from the
 * retained count and the overwrite delta, so a mid-chunk wrap is not lost. */
void twx_sweep_capture_fold(twx_sweep_capture *capture,
                            const twx_machine *machine);

/* Read-only accessors. Each returns zero/false for a null capture or an
 * out-of-range index. */
size_t twx_sweep_capture_write_log_count(const twx_sweep_capture *capture);
bool twx_sweep_capture_write_log_get(const twx_sweep_capture *capture,
                                     size_t index,
                                     twx_sweep_write_event *event);
bool twx_sweep_capture_write_log_truncated(const twx_sweep_capture *capture);
size_t twx_sweep_capture_register_count(const twx_sweep_capture *capture);
bool twx_sweep_capture_register_get(const twx_sweep_capture *capture,
                                    size_t index, twx_sweep_register *out);
size_t twx_sweep_capture_read_count(const twx_sweep_capture *capture);
bool twx_sweep_capture_read_get(const twx_sweep_capture *capture, size_t index,
                                twx_sweep_read_entry *out);
uint64_t twx_sweep_capture_write_total(const twx_sweep_capture *capture);
uint64_t twx_sweep_capture_read_total(const twx_sweep_capture *capture);
uint64_t twx_sweep_capture_vsync_writes(const twx_sweep_capture *capture);
uint64_t twx_sweep_capture_wsync_writes(const twx_sweep_capture *capture);

#endif
