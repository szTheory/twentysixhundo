#include "sweep_capture.h"

#include <string.h>

/* Saturating counters: the evidence is bounded and never wraps into a small
 * number that could be mistaken for a real count. */
static uint64_t sat_increment(uint64_t value)
{
    return value == UINT64_MAX ? value : value + 1u;
}

/* The aggregate covers the writable TIA register window, the RIOT I/O window
 * and the cartridge hotspot window. Reads elsewhere are histogram-only. */
static bool is_register_address(uint16_t address)
{
    return address <= 0x003fu ||
           (address >= 0x0280u && address <= 0x0297u) ||
           (address >= 0x1ff4u && address <= 0x1ffbu);
}

void twx_sweep_capture_clear(twx_sweep_capture *capture)
{
    if (capture == NULL) {
        return;
    }
    memset(capture, 0, sizeof(*capture));
}

void twx_sweep_capture_begin_epoch(twx_sweep_capture *capture)
{
    if (capture == NULL) {
        return;
    }
    /* Only the ring bookkeeping is re-based. The evidence accumulators are
     * whole-run: resetting vsync_writes or wsync_writes here would report a
     * syncing title that later stalls as "never wrote VSYNC". */
    capture->last_count = 0u;
    capture->last_overwrites = 0u;
}

/* Insert or update one register row, keeping the array sorted by address so
 * the receipt order is fixed. The 96 possible addresses are below capacity. */
static void observe_register(twx_sweep_capture *capture,
                             const twx_pc_trace_record *record)
{
    size_t index;

    for (index = 0u; index < capture->register_count; index++) {
        if (capture->registers[index].address == record->address) {
            capture->registers[index].count =
                sat_increment(capture->registers[index].count);
            capture->registers[index].last_clock = record->guest_color_clock;
            capture->registers[index].last_value = record->value;
            return;
        }
    }
    if (capture->register_count >= TWX_SWEEP_REGISTER_CAPACITY) {
        return;
    }
    index = capture->register_count;
    while (index > 0u &&
           capture->registers[index - 1u].address > record->address) {
        capture->registers[index] = capture->registers[index - 1u];
        index--;
    }
    capture->registers[index].address = record->address;
    capture->registers[index].count = 1u;
    capture->registers[index].first_clock = record->guest_color_clock;
    capture->registers[index].last_clock = record->guest_color_clock;
    capture->registers[index].last_value = record->value;
    capture->register_count++;
}

static twx_sweep_read_entry *find_read(twx_sweep_capture *capture,
                                       uint16_t address)
{
    size_t index;

    for (index = 0u; index < capture->read_count; index++) {
        if (capture->reads[index].address == address) {
            return &capture->reads[index];
        }
    }
    return NULL;
}

/* Return a slot for a new read address. When the top-eight set is full the
 * lowest-count row is evicted, breaking ties toward the larger address, so the
 * retained set is deterministic for a given run. */
static twx_sweep_read_entry *allocate_read(twx_sweep_capture *capture,
                                           uint16_t address)
{
    twx_sweep_read_entry *entry;
    size_t index;
    size_t victim = 0u;

    if (capture->read_count < TWX_SWEEP_READ_TOP) {
        entry = &capture->reads[capture->read_count++];
    } else {
        for (index = 1u; index < capture->read_count; index++) {
            if (capture->reads[index].count <
                    capture->reads[victim].count ||
                (capture->reads[index].count ==
                     capture->reads[victim].count &&
                 capture->reads[index].address >
                     capture->reads[victim].address)) {
                victim = index;
            }
        }
        entry = &capture->reads[victim];
    }
    memset(entry, 0, sizeof(*entry));
    entry->address = address;
    return entry;
}

static void observe_read(twx_sweep_capture *capture,
                         const twx_pc_trace_record *record)
{
    twx_sweep_read_entry *entry;
    size_t index;

    /* Counted before the value-set early return, so every read contributes to
     * the whole-run total. */
    capture->total_reads = sat_increment(capture->total_reads);
    entry = find_read(capture, record->address);

    if (entry == NULL) {
        entry = allocate_read(capture, record->address);
    }
    entry->count = sat_increment(entry->count);
    if (entry->count == 1u) {
        entry->value_min = record->value;
        entry->value_max = record->value;
    } else {
        if (record->value < entry->value_min) {
            entry->value_min = record->value;
        }
        if (record->value > entry->value_max) {
            entry->value_max = record->value;
        }
    }
    for (index = 0u; index < entry->value_count; index++) {
        if (entry->values[index] == record->value) {
            return;
        }
    }
    if (entry->value_count < TWX_SWEEP_VALUE_SET) {
        entry->values[entry->value_count++] = record->value;
    }
}

/* Sort by count descending then address ascending so the same run always
 * emits the same bytes. Insertion sort is fine over at most eight rows. */
static void sort_reads(twx_sweep_capture *capture)
{
    size_t index;

    for (index = 1u; index < capture->read_count; index++) {
        const twx_sweep_read_entry value = capture->reads[index];
        size_t position = index;

        while (position > 0u &&
               (capture->reads[position - 1u].count < value.count ||
                (capture->reads[position - 1u].count == value.count &&
                 capture->reads[position - 1u].address > value.address))) {
            capture->reads[position] = capture->reads[position - 1u];
            position--;
        }
        capture->reads[position] = value;
    }
}

static void fold_write(twx_sweep_capture *capture,
                       const twx_pc_trace_record *record)
{
    capture->total_writes = sat_increment(capture->total_writes);
    if (capture->write_count < TWX_SWEEP_WRITE_LOG_CAPACITY) {
        twx_sweep_write_event *event =
            &capture->writes[capture->write_count++];

        event->guest_color_clock = record->guest_color_clock;
        event->pc = record->pc;
        event->address = record->address;
        event->value = record->value;
    } else {
        capture->write_truncated = true;
    }
    if (record->address == 0x0000u) {
        capture->vsync_writes = sat_increment(capture->vsync_writes);
    }
    if (record->address == 0x0002u) {
        capture->wsync_writes = sat_increment(capture->wsync_writes);
    }
    if (is_register_address(record->address)) {
        observe_register(capture, record);
    }
}

void twx_sweep_capture_fold(twx_sweep_capture *capture,
                            const twx_machine *machine)
{
    size_t count;
    uint64_t overwrites;
    uint64_t fresh64;
    size_t fresh;
    size_t first;
    size_t index;

    if (capture == NULL || machine == NULL) {
        return;
    }
    count = twx_pc_trace_count(machine);
    overwrites = twx_pc_trace_overwrites(machine);
    /* A ring cleared behind the capture's back is a fresh epoch, not an
     * underflow: re-base instead of subtracting past zero. */
    if (capture->last_count > count || capture->last_overwrites > overwrites) {
        capture->last_count = 0u;
        capture->last_overwrites = 0u;
    }
    fresh64 = (uint64_t)(count - capture->last_count) +
              (overwrites - capture->last_overwrites);
    fresh = fresh64 > (uint64_t)count ? count : (size_t)fresh64;
    first = count - fresh;
    for (index = 0u; index < fresh; index++) {
        twx_pc_trace_record record;

        if (!twx_pc_trace_get(machine, first + index, &record)) {
            break;
        }
        if (record.write) {
            fold_write(capture, &record);
        } else {
            observe_read(capture, &record);
        }
    }
    capture->last_count = count;
    capture->last_overwrites = overwrites;
    sort_reads(capture);
}

size_t twx_sweep_capture_write_log_count(const twx_sweep_capture *capture)
{
    return capture == NULL ? 0u : capture->write_count;
}

bool twx_sweep_capture_write_log_get(const twx_sweep_capture *capture,
                                     size_t index,
                                     twx_sweep_write_event *event)
{
    if (capture == NULL || event == NULL || index >= capture->write_count) {
        return false;
    }
    *event = capture->writes[index];
    return true;
}

bool twx_sweep_capture_write_log_truncated(const twx_sweep_capture *capture)
{
    return capture == NULL ? false : capture->write_truncated;
}

size_t twx_sweep_capture_register_count(const twx_sweep_capture *capture)
{
    return capture == NULL ? 0u : capture->register_count;
}

bool twx_sweep_capture_register_get(const twx_sweep_capture *capture,
                                    size_t index, twx_sweep_register *out)
{
    if (capture == NULL || out == NULL || index >= capture->register_count) {
        return false;
    }
    *out = capture->registers[index];
    return true;
}

size_t twx_sweep_capture_read_count(const twx_sweep_capture *capture)
{
    return capture == NULL ? 0u : capture->read_count;
}

bool twx_sweep_capture_read_get(const twx_sweep_capture *capture, size_t index,
                                twx_sweep_read_entry *out)
{
    if (capture == NULL || out == NULL || index >= capture->read_count) {
        return false;
    }
    *out = capture->reads[index];
    return true;
}

uint64_t twx_sweep_capture_write_total(const twx_sweep_capture *capture)
{
    return capture == NULL ? 0u : capture->total_writes;
}

uint64_t twx_sweep_capture_read_total(const twx_sweep_capture *capture)
{
    return capture == NULL ? 0u : capture->total_reads;
}

uint64_t twx_sweep_capture_vsync_writes(const twx_sweep_capture *capture)
{
    return capture == NULL ? 0u : capture->vsync_writes;
}

uint64_t twx_sweep_capture_wsync_writes(const twx_sweep_capture *capture)
{
    return capture == NULL ? 0u : capture->wsync_writes;
}
