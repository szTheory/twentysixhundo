#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L

#include "replay_capture.h"
#include "replay_manifest.h"
#include "sweep_capture.h"
#include "sweep_classify.h"
#include "sweep_expected_rungs.h"
#include "presentation.h"
#include "video.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../portable_stat.h"

/* Phase 41 TITLE-01/TITLE-03 out-of-band private title replay.
 *
 * The driver mirrors the libretro adapter's bounded call: one call advances at
 * most TWX_LIBRETRO_MAX_CHUNKS chunks of TWX_LIBRETRO_CHUNK color clocks and
 * ends at the first new frame boundary, the first presentation refusal, a
 * guest stop or the chunk cap. It feeds the real hosts/sdl3/presentation.c
 * source, so the no-sync refusal is the presentation's own, never a copy.
 *
 * The fixture directory is owner-supplied untrusted input and is never echoed:
 * every failure is a fixed literal, and the receipt carries only the title
 * slug, the public mapper token and numeric counts. This target is never a
 * CTest lane and fails closed when no fixture directory is present. */

#define TWX_TITLE_DIAGNOSTIC_EVENTS 64u
/* The receipt is a bounded stream: a larger receipt fails with a fixed literal
 * and leaves no partial file. One formatted line never exceeds LINE. The
 * production bound stays 65536 bytes; a test-only target overrides it at
 * compile time so the overflow/cleanup branch is reachable from a real run. */
#ifndef TWX_TITLE_RECEIPT_CAPACITY
#define TWX_TITLE_RECEIPT_CAPACITY 65536u
#endif
#define TWX_TITLE_RECEIPT_LINE 2048u
#define TWX_TITLE_PATH_CAPACITY 4096u
#define TWX_TITLE_MANIFEST_SUFFIX ".manifest"

typedef struct twx_title_run {
    uint64_t boundaries;
    uint64_t published;
    uint64_t chunks;
    uint64_t audio_batches;
    uint64_t diagnostics;
    uint64_t ring_overwrites;
    size_t ring_count;
    size_t chunk_count;
    uint64_t chunk_overwrites;
    twx_chunk_descriptor chunk_first;
    twx_chunk_descriptor chunk_last;
    uint32_t calls;
    uint32_t stop_call;
    uint32_t first_audio_call;
    uint32_t last_audio_call;
    const char *stop;
    const char *classification;
    twx_silent_loop_evidence evidence;
    twx_sweep_capture capture;
    bool capture_enabled;
    twx_diagnostic_first_fault fault;
    uint64_t epoch_boundary_ordinal;
    uint64_t epoch_clock;
    uint64_t epoch_boundaries;
    uint64_t epoch_clears;
    const char *window_classification;
    uint32_t distinct_codes;
    uint32_t non_background;
    const char *mapper_source;
    const char *identity;
    twx_sweep_evidence sweep;
} twx_title_run;

typedef enum twx_run_mode {
    TWX_RUN_MODE_TITLE = 0,
    TWX_RUN_MODE_SWEEP = 1
} twx_run_mode;

typedef enum twx_schedule_mode {
    TWX_SCHEDULE_BOTH = 0,
    TWX_SCHEDULE_NEUTRAL = 1,
    TWX_SCHEDULE_SCHEDULED = 2
} twx_schedule_mode;

typedef enum twx_manifest_scan {
    TWX_MANIFEST_SCAN_OK = 0,
    TWX_MANIFEST_SCAN_MISSING = 1,
    TWX_MANIFEST_SCAN_AMBIGUOUS = 2,
    TWX_MANIFEST_SCAN_REFUSED = 3
} twx_manifest_scan;

static int fail_literal(const char *message)
{
    (void)fprintf(stderr, "HARNESS_FAILURE: %s\n", message);
    return 1;
}

static bool read_manifest_file(const char *path, uint8_t *buffer,
                               size_t capacity, size_t *size)
{
    FILE *file = fopen(path, "rb");
    size_t count;

    if (file == NULL) {
        return false;
    }
    count = fread(buffer, 1u, capacity, file);
    if (ferror(file)) {
        (void)fclose(file);
        return false;
    }
    if (fclose(file) != 0) {
        return false;
    }
    *size = count;
    return true;
}

/* Select the single `*.manifest` whose title equals `title`. A parse failure
 * is refused, so a malformed manifest in the fixture directory fails closed
 * rather than being skipped. */
static twx_manifest_scan find_manifest(const char *directory, const char *title,
                                       twx_title_manifest *selected)
{
    DIR *handle = opendir(directory);
    struct dirent *entry;
    bool found = false;

    if (handle == NULL) {
        return TWX_MANIFEST_SCAN_REFUSED;
    }
    while ((entry = readdir(handle)) != NULL) {
        const size_t name_length = strlen(entry->d_name);
        uint8_t buffer[TWX_TITLE_MANIFEST_MAX + 1u];
        char path[TWX_TITLE_PATH_CAPACITY];
        size_t size = 0u;
        twx_title_manifest candidate;
        twx_status status;
        int path_length;

        if (name_length <= strlen(TWX_TITLE_MANIFEST_SUFFIX) ||
            strcmp(entry->d_name + name_length -
                       strlen(TWX_TITLE_MANIFEST_SUFFIX),
                   TWX_TITLE_MANIFEST_SUFFIX) != 0) {
            continue;
        }
        path_length = snprintf(path, sizeof(path), "%s/%s", directory,
                               entry->d_name);
        if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
            (void)closedir(handle);
            return TWX_MANIFEST_SCAN_REFUSED;
        }
        /* A FIFO or device named `*.manifest` would block the bounded read
         * forever, so the candidate must be a real regular file before it is
         * opened, mirroring the image admission rule. */
        {
            struct stat info;

            if (twx_stat_nofollow(path, &info) != 0 ||
                !twx_stat_is_regular_file(&info)) {
                (void)closedir(handle);
                return TWX_MANIFEST_SCAN_REFUSED;
            }
        }
        if (!read_manifest_file(path, buffer, sizeof(buffer), &size)) {
            (void)closedir(handle);
            return TWX_MANIFEST_SCAN_REFUSED;
        }
        status = twx_title_manifest_parse(buffer, size, &candidate);
        if (status != TWX_OK) {
            (void)closedir(handle);
            return TWX_MANIFEST_SCAN_REFUSED;
        }
        if (strcmp(candidate.title, title) == 0) {
            if (found) {
                (void)closedir(handle);
                return TWX_MANIFEST_SCAN_AMBIGUOUS;
            }
            *selected = candidate;
            found = true;
        }
    }
    (void)closedir(handle);
    return found ? TWX_MANIFEST_SCAN_OK : TWX_MANIFEST_SCAN_MISSING;
}

/* One input snapshot for a call. The scheduled pass uses the schedule entry
 * whose call matches; the neutral pass ignores the manifest schedule entirely
 * and supplies an all-false snapshot. A non-null `hold` is OR-ed into the
 * snapshot after the schedule, so the discriminator can hold a button on every
 * call without editing the manifest. */
static void build_input(const twx_title_manifest *manifest, uint32_t call,
                        bool use_schedule, const twx_input *hold,
                        twx_input *input)
{
    memset(input, 0, sizeof(*input));
    if (use_schedule) {
        size_t i;

        for (i = 0u; i < manifest->input_count; i++) {
            if (manifest->inputs[i].call == call) {
                *input = manifest->inputs[i].input;
                break;
            }
        }
    }
    if (hold != NULL) {
        input->joystick_up = input->joystick_up || hold->joystick_up;
        input->joystick_down = input->joystick_down || hold->joystick_down;
        input->joystick_left = input->joystick_left || hold->joystick_left;
        input->joystick_right = input->joystick_right || hold->joystick_right;
        input->joystick_fire = input->joystick_fire || hold->joystick_fire;
        input->console_reset = input->console_reset || hold->console_reset;
        input->console_select = input->console_select || hold->console_select;
    }
}

/* Parse a comma-separated hold token set. An empty value, an unknown token or
 * a trailing comma is refused so a typo cannot silently become a no-hold run.
 * `none` is accepted and contributes no button. */
static bool parse_hold(const char *tokens, twx_input *hold)
{
    const char *cursor = tokens;

    memset(hold, 0, sizeof(*hold));
    if (tokens == NULL || tokens[0] == '\0') {
        return false;
    }
    while (*cursor != '\0') {
        const char *comma = strchr(cursor, ',');
        const size_t length =
            (comma != NULL) ? (size_t)(comma - cursor) : strlen(cursor);

        if (length == 0u) {
            return false;
        }
        if (length == 4u && strncmp(cursor, "fire", length) == 0) {
            hold->joystick_fire = true;
        } else if (length == 6u && strncmp(cursor, "select", length) == 0) {
            hold->console_select = true;
        } else if (length == 5u && strncmp(cursor, "reset", length) == 0) {
            hold->console_reset = true;
        } else if (length == 2u && strncmp(cursor, "up", length) == 0) {
            hold->joystick_up = true;
        } else if (length == 4u && strncmp(cursor, "down", length) == 0) {
            hold->joystick_down = true;
        } else if (length == 4u && strncmp(cursor, "left", length) == 0) {
            hold->joystick_left = true;
        } else if (length == 5u && strncmp(cursor, "right", length) == 0) {
            hold->joystick_right = true;
        } else if (length == 4u && strncmp(cursor, "none", length) == 0) {
            /* Accepted: an explicit no-hold discriminator run. */
        } else {
            return false;
        }
        if (comma == NULL) {
            break;
        }
        cursor = comma + 1;
        if (*cursor == '\0') {
            return false; /* trailing comma */
        }
    }
    return true;
}

/* Copy the single-pass counters into the receipt-shaped evidence. The
 * schedule fields are left false/zero: the caller merges the neutral and
 * scheduled passes before classification. Admission is true here because
 * run_machine only reaches this point after a successful create and load. */
static void populate_sweep_evidence(twx_title_run *run)
{
    twx_sweep_evidence *evidence = &run->sweep;

    memset(evidence, 0, sizeof(*evidence));
    evidence->admitted = true;
    evidence->published = run->published;
    evidence->boundaries = run->boundaries;
    evidence->distinct_codes = run->distinct_codes;
    evidence->non_background = run->non_background;
    evidence->audio_batches = run->audio_batches;
    evidence->diagnostics_count = run->diagnostics;
    evidence->vsync_writes = twx_sweep_capture_vsync_writes(&run->capture);
    evidence->fault_present = run->fault.present;
    evidence->fault_domain = run->fault.domain;
    evidence->fault_stage = run->fault.stage;
    evidence->window_wait =
        strcmp(run->window_classification, "wait") == 0;
    evidence->window_logic =
        strcmp(run->window_classification, "logic") == 0;
    evidence->window_unclassified =
        strcmp(run->window_classification, "unclassified") == 0;
    evidence->stop_call_cap = strcmp(run->stop, "call_cap") == 0;
    evidence->stop_presentation_refused =
        strcmp(run->stop, "presentation_refused") == 0;
    evidence->stop_guest_stopped = strcmp(run->stop, "guest_stopped") == 0;
}

static bool run_machine(const twx_title_manifest *manifest,
                        const uint8_t *image, size_t image_size,
                        const twx_input *hold, bool use_schedule,
                        bool capture_enabled, const char *snapshot_path,
                        twx_title_run *run)
{
    twx_machine *machine = NULL;
    twx_diagnostic_event events[TWX_TITLE_DIAGNOSTIC_EVENTS];
    twx_diagnostics ring;
    twx_av_sample samples[TWX_LIBRETRO_CHUNK];
    twx_chunk_capture chunks;
    twx_pc_trace_record *records = NULL;
    twx_presentation presentation;
    twx_silent_loop_class classification;
    size_t record_count = 0u;
    size_t i;
    uint32_t call;
    uint64_t chunk_ordinal = 0u;
    uint64_t last_guest_clock = 0u;
    bool epoch_pending = false;
    bool stopped = false;

    memset(run, 0, sizeof(*run));
    memset(&presentation, 0, sizeof(presentation));
    memset(&run->evidence, 0, sizeof(run->evidence));
    twx_chunk_capture_clear(&chunks);
    twx_sweep_capture_clear(&run->capture);
    run->capture_enabled = capture_enabled;
    run->window_classification = "unclassified";
    run->stop = "call_cap";
    /* A title-mode or manifest-backed sweep run is declared by a manifest and
     * checked against a digest; a manifest-less sweep run overrides these. */
    run->mapper_source = "declared";
    run->identity = "digest";

    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK ||
        machine == NULL) {
        return false;
    }
    if (twx_diagnostics_init(&ring, events, TWX_TITLE_DIAGNOSTIC_EVENTS) !=
            TWX_OK ||
        twx_machine_load_cartridge(machine, manifest->mapper, image,
                                   image_size) != TWX_OK) {
        twx_machine_destroy(machine);
        return false;
    }
    twx_machine_set_diagnostics(machine, &ring);
    twx_pc_trace_clear(machine);

    records = malloc(TWX_PC_TRACE_CAPACITY * sizeof(*records));
    if (records == NULL) {
        twx_machine_destroy(machine);
        return false;
    }

    for (call = 1u; call <= manifest->call_cap && !stopped; call++) {
        const uint64_t frames_before = presentation.frames;
        const uint64_t presentation_boundaries_before = presentation.boundaries;
        const uint64_t native_boundaries_before = run->boundaries;
        bool call_audio = false;
        unsigned chunk;

        run->calls = call;
        run->stop_call = call;

        for (chunk = 0u; chunk < TWX_LIBRETRO_MAX_CHUNKS; chunk++) {
            twx_output_buffers output;
            twx_advance_result result;
            twx_chunk_descriptor descriptor;
            twx_input input;

            /* A boundary observed by the previous chunk starts a new ring
             * epoch at this chunk's start, so the boundary chunk's
             * post-boundary tail stays in the retained window. Only the fold
             * bookkeeping re-bases; the whole-run evidence keeps accumulating. */
            if (capture_enabled && epoch_pending) {
                twx_pc_trace_clear(machine);
                run->epoch_boundary_ordinal = run->boundaries;
                run->epoch_clock = last_guest_clock;
                run->epoch_boundaries = 0u;
                run->epoch_clears++;
                twx_sweep_capture_begin_epoch(&run->capture);
                epoch_pending = false;
            }

            build_input(manifest, call, use_schedule, hold, &input);
            memset(&result, 0, sizeof(result));
            output.samples = samples;
            output.capacity_color_clocks = TWX_LIBRETRO_CHUNK;
            output.requested_channels =
                TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO;

            if (twx_machine_advance(machine, &input, TWX_LIBRETRO_CHUNK,
                                    &output, &result) != TWX_OK) {
                run->stop = "budget";
                stopped = true;
                break;
            }
            run->chunks++;
            run->boundaries += result.observed_frame_boundaries;
            last_guest_clock = result.guest_color_clock_after;
            if (capture_enabled) {
                twx_sweep_capture_fold(&run->capture, machine);
            }

            descriptor.index = (uint32_t)chunk_ordinal++;
            descriptor.consumed_color_clocks = result.consumed_color_clocks;
            descriptor.samples_written = (uint32_t)result.samples_written;
            descriptor.stop_reason = (uint32_t)result.stop_reason;
            descriptor.refused = false;

            if (result.samples_written != 0u) {
                size_t sample;

                for (sample = 0u; sample < result.samples_written; sample++) {
                    if (samples[sample].audio_channel_0 != 0u ||
                        samples[sample].audio_channel_1 != 0u) {
                        if (!call_audio) {
                            call_audio = true;
                            run->audio_batches++;
                            if (run->first_audio_call == 0u) {
                                run->first_audio_call = call;
                            }
                            run->last_audio_call = call;
                        }
                        break;
                    }
                }
                /* Any refusal, including the presentation's own no-sync
                 * clock bound, is fatal: the presentation may already have
                 * advanced partial state. */
                if (!twx_presentation_consume(&presentation, samples,
                                              result.samples_written)) {
                    descriptor.refused = true;
                    (void)twx_chunk_capture_record(&chunks, &descriptor);
                    run->stop = "presentation_refused";
                    stopped = true;
                    break;
                }
            }
            (void)twx_chunk_capture_record(&chunks, &descriptor);

            if (capture_enabled && result.observed_frame_boundaries > 0u) {
                run->epoch_boundaries += result.observed_frame_boundaries;
                epoch_pending = true;
            }

            if (result.consumed_color_clocks == 0u) {
                run->stop = "budget";
                stopped = true;
                break;
            }
            if (result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION ||
                result.stop_reason == TWX_STOP_GUEST_FAULT) {
                run->stop = "guest_stopped";
                stopped = true;
                break;
            }

            /* End the call at the first increase of any boundary counter, so
             * publication stays at most one frame per call, exactly like the
             * adapter. */
            if (result.observed_frame_boundaries > 0u ||
                presentation.frames != frames_before ||
                presentation.boundaries != presentation_boundaries_before ||
                run->boundaries != native_boundaries_before) {
                break;
            }
        }
    }
    if (!stopped) {
        run->stop = "call_cap";
        run->stop_call = manifest->call_cap;
        run->calls = manifest->call_cap;
    }

    /* A boundary still pending at the end of the run is the retained window:
     * finalize its ordinal and clock without clearing the ring. */
    if (capture_enabled && epoch_pending) {
        run->epoch_boundary_ordinal = run->boundaries;
        run->epoch_clock = last_guest_clock;
        run->epoch_boundaries = 0u;
        epoch_pending = false;
    }

    run->published = presentation.frames;
    run->diagnostics = (uint64_t)twx_diagnostics_count(&ring);
    run->ring_overwrites = twx_pc_trace_overwrites(machine);

    record_count = twx_pc_trace_count(machine);
    if (record_count > TWX_PC_TRACE_CAPACITY) {
        record_count = TWX_PC_TRACE_CAPACITY;
    }
    for (i = 0u; i < record_count; i++) {
        if (!twx_pc_trace_get(machine, i, &records[i])) {
            record_count = i;
            break;
        }
    }
    run->ring_count = record_count;

    /* The silent-loop attribution requires the last bounded span of chunk
     * descriptors, not only the total count: retain the oldest and newest
     * entries in the ring so the receipt shows what the run actually did. */
    run->chunk_count = twx_chunk_capture_count(&chunks);
    run->chunk_overwrites = twx_chunk_capture_overwrites(&chunks);
    if (run->chunk_count > 0u &&
        (!twx_chunk_capture_get(&chunks, 0u, &run->chunk_first) ||
         !twx_chunk_capture_get(&chunks, run->chunk_count - 1u,
                                &run->chunk_last))) {
        free(records);
        twx_machine_destroy(machine);
        return false;
    }

    /* The classification is only admissible for a run that observed no frame
     * boundary. The ring counts are still reported for a syncing run, so the
     * receipt is evidence even when the class is n/a. */
    classification = twx_silent_loop_classify(records, record_count,
                                              run->boundaries, &run->evidence);
    if (run->boundaries > 0u) {
        twx_silent_loop_evidence ring_evidence;

        (void)twx_silent_loop_classify(records, record_count, 0u,
                                       &ring_evidence);
        run->evidence = ring_evidence;
        run->classification = "n/a";
    } else if (classification == TWX_SILENT_LOOP_LOGIC) {
        run->classification = "logic";
    } else if (classification == TWX_SILENT_LOOP_WAIT) {
        run->classification = "wait";
    } else {
        run->classification = "unclassified";
    }

    /* The post-boundary window is a separate field: the legacy classification
     * above keeps its n/a contract for a syncing run. */
    {
        twx_silent_loop_evidence window_evidence;
        const twx_silent_loop_class window =
            twx_silent_loop_classify_window(records, record_count,
                                            &window_evidence);

        if (window == TWX_SILENT_LOOP_LOGIC) {
            run->window_classification = "logic";
        } else if (window == TWX_SILENT_LOOP_WAIT) {
            run->window_classification = "wait";
        } else {
            run->window_classification = "unclassified";
        }
    }

    /* The core already records the first fault; the driver only serializes
     * it. A ring without a fault leaves the zeroed record. */
    {
        twx_diagnostic_first_fault fault;

        memset(&fault, 0, sizeof(fault));
        if (twx_diagnostics_first_fault(&ring, &fault) == TWX_OK) {
            run->fault = fault;
        }
    }

    /* Non-uniformity is measured from the published native code plane, never
     * a raw-frame dump. A run that published no frame records zeros. */
    if (presentation.frames > 0u) {
        bool seen[128] = {false};
        uint32_t distinct = 0u;
        uint32_t non_background = 0u;

        for (i = 0u; i < (size_t)TWX_HOST_WIDTH * (size_t)TWX_HOST_HEIGHT;
             i++) {
            const uint8_t code = presentation.codes[i];

            if (!seen[code]) {
                seen[code] = true;
                distinct++;
            }
            if (code != 0u) {
                non_background++;
            }
        }
        run->distinct_codes = distinct;
        run->non_background = non_background;
    }

    /* The capture must not change default machine behavior: the snapshot is
     * written from the live machine at the same call cap and clock. */
    if (snapshot_path != NULL) {
        uint8_t snapshot[TWX_SNAPSHOT_V5_SIZE];
        size_t written = 0u;
        FILE *file;

        if (twx_machine_save_snapshot(machine, snapshot, sizeof(snapshot),
                                      &written) != TWX_OK ||
            written != (size_t)TWX_SNAPSHOT_V5_SIZE) {
            free(records);
            twx_machine_destroy(machine);
            return false;
        }
        file = fopen(snapshot_path, "wb");
        if (file == NULL) {
            free(records);
            twx_machine_destroy(machine);
            return false;
        }
        if (fwrite(snapshot, 1u, written, file) != written ||
            fclose(file) != 0) {
            (void)remove(snapshot_path);
            free(records);
            twx_machine_destroy(machine);
            return false;
        }
    }

    free(records);
    twx_machine_destroy(machine);
    populate_sweep_evidence(run);
    return true;
}

/* Bounded streaming receipt writer. The whole receipt is capped at
 * TWX_TITLE_RECEIPT_CAPACITY; an over-cap write fails with the existing fixed
 * literal and the caller removes the partial file. */
typedef struct twx_receipt_writer {
    FILE *file;
    size_t total;
    bool overflowed;
    bool failed;
} twx_receipt_writer;

static bool receipt_write_raw(twx_receipt_writer *writer, const char *text,
                              size_t length)
{
    if (writer->failed) {
        return false;
    }
    if (length > TWX_TITLE_RECEIPT_CAPACITY - writer->total) {
        writer->overflowed = true;
        writer->failed = true;
        return false;
    }
    if (fwrite(text, 1u, length, writer->file) != length) {
        writer->failed = true;
        return false;
    }
    writer->total += length;
    return true;
}

static bool receipt_emit(twx_receipt_writer *writer, const char *format, ...)
{
    char line[TWX_TITLE_RECEIPT_LINE];
    va_list args;
    int written;

    if (writer->failed) {
        return false;
    }
    va_start(args, format);
    written = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= sizeof(line)) {
        writer->failed = true;
        return false;
    }
    return receipt_write_raw(writer, line, (size_t)written);
}

static int receipt_fail(const twx_receipt_writer *writer, FILE *file,
                        const char *path)
{
    (void)fclose(file);
    (void)remove(path);
    return fail_literal(writer->overflowed
                            ? "title replay receipt exceeded its bound"
                            : "title replay receipt could not be written");
}

/* The frozen authored table is independent data: the driver only reports the
 * expected row for a matching authored name and never changes it. A title with
 * no row is expected=none. */
static const twx_sweep_expected_rung *find_expected_rung(const char *title)
{
    size_t i;

    if (title == NULL) {
        return NULL;
    }
    for (i = 0u; i < TWX_SWEEP_EXPECTED_RUNG_COUNT; i++) {
        if (strcmp(twx_sweep_expected_rungs[i].name, title) == 0) {
            return &twx_sweep_expected_rungs[i];
        }
    }
    return NULL;
}

static int write_receipt(const char *path, const twx_title_manifest *manifest,
                         const twx_title_run *run,
                         const twx_sweep_evidence *evidence,
                         const twx_sweep_verdict *verdict, bool quiet)
{
    twx_receipt_writer writer;
    char header[TWX_TITLE_RECEIPT_LINE];
    const twx_sweep_expected_rung *expected =
        find_expected_rung(manifest->title);
    int header_length;
    FILE *file;
    size_t i;

    file = fopen(path, "wb");
    if (file == NULL) {
        return fail_literal("title replay receipt could not be opened");
    }
    writer.file = file;
    writer.total = 0u;
    writer.overflowed = false;
    writer.failed = false;

    header_length = snprintf(
        header, sizeof(header),
        "TITLE_REPLAY_RECEIPT: title=%s mapper=%s extent=%llu chunk=%u "
        "calls=%u chunks=%llu boundaries=%llu published=%llu stop=%s "
        "stop_call=%u ring_count=%zu ring_overwrites=%llu distinct_pc=%zu "
        "pc_span=%u writes=%zu reads=%zu classification=%s audio_batches=%llu "
        "diagnostics=%llu first_audio_call=%u last_audio_call=%u "
        "chunk_count=%zu chunk_overwrites=%llu "
        "chunk_first=%u,%llu,%u,%u,%u chunk_last=%u,%llu,%u,%u,%u "
        "capture=%s fault_present=%u fault_domain=%u fault_stage=%u "
        "fault_pc=%u fault_clock=%llu fault_opcode=%u "
        "write_log_count=%zu write_log_truncated=%u write_total=%llu "
        "read_total=%llu vsync_writes=%llu wsync_writes=%llu "
        "epoch_boundary_ordinal=%llu epoch_clock=%llu epoch_boundaries=%llu "
        "epoch_clears=%llu window_classification=%s frames=%llu "
        "distinct_codes=%u non_background=%u\n",
        manifest->title, twx_title_mapper_token(manifest->mapper),
        (unsigned long long)manifest->extent, manifest->chunk, run->calls,
        (unsigned long long)run->chunks,
        (unsigned long long)run->boundaries,
        (unsigned long long)run->published, run->stop, run->stop_call,
        run->ring_count, (unsigned long long)run->ring_overwrites,
        run->evidence.distinct_pc_count, (unsigned)run->evidence.pc_span,
        run->evidence.write_count, run->evidence.read_count,
        run->classification, (unsigned long long)run->audio_batches,
        (unsigned long long)run->diagnostics, run->first_audio_call,
        run->last_audio_call, run->chunk_count,
        (unsigned long long)run->chunk_overwrites, run->chunk_first.index,
        (unsigned long long)run->chunk_first.consumed_color_clocks,
        run->chunk_first.samples_written, run->chunk_first.stop_reason,
        (unsigned)run->chunk_first.refused, run->chunk_last.index,
        (unsigned long long)run->chunk_last.consumed_color_clocks,
        run->chunk_last.samples_written, run->chunk_last.stop_reason,
        (unsigned)run->chunk_last.refused, run->capture_enabled ? "on" : "off",
        (unsigned)run->fault.present, (unsigned)run->fault.domain,
        (unsigned)run->fault.stage, run->fault.pc,
        (unsigned long long)run->fault.guest_color_clock,
        (unsigned)run->fault.opcode,
        twx_sweep_capture_write_log_count(&run->capture),
        (unsigned)twx_sweep_capture_write_log_truncated(&run->capture),
        (unsigned long long)twx_sweep_capture_write_total(&run->capture),
        (unsigned long long)twx_sweep_capture_read_total(&run->capture),
        (unsigned long long)twx_sweep_capture_vsync_writes(&run->capture),
        (unsigned long long)twx_sweep_capture_wsync_writes(&run->capture),
        (unsigned long long)run->epoch_boundary_ordinal,
        (unsigned long long)run->epoch_clock,
        (unsigned long long)run->epoch_boundaries,
        (unsigned long long)run->epoch_clears, run->window_classification,
        (unsigned long long)run->published, run->distinct_codes,
        run->non_background);
    if (header_length < 0 || (size_t)header_length >= sizeof(header)) {
        (void)fclose(file);
        (void)remove(path);
        return fail_literal("title replay receipt exceeded its bound");
    }
    if (!receipt_write_raw(&writer, header, (size_t)header_length)) {
        return receipt_fail(&writer, file, path);
    }

    /* The ladder verdict is its own line so the legacy header keeps its exact
     * shape. class= and fault= are new fields; classification= above is the
     * unchanged legacy field and window_classification= is the plan 01 field.
     * expected_* reports the frozen authored row when the title matches one,
     * never a value copied from this run. */
    if (!receipt_emit(
            &writer,
            "SWEEP_EVIDENCE: class=%s fault=%s expected=%s expected_class=%s "
            "expected_fault=%s schedule=%s progress_delta=%u "
            "mapper_source=%s identity=%s refused=0 refusal_reason=none "
            "neutral_published=%llu scheduled_published=%llu "
            "neutral_boundaries=%llu scheduled_boundaries=%llu "
            "neutral_distinct_codes=%u scheduled_distinct_codes=%u "
            "neutral_non_background=%u scheduled_non_background=%u\n",
            twx_sweep_class_token(verdict->class), verdict->fault,
            expected != NULL ? "present" : "none",
            expected != NULL
                ? twx_sweep_class_token(expected->class)
                : "none",
            expected != NULL ? expected->fault : "none",
            evidence->schedule_present ? "present" : "absent",
            (unsigned)evidence->progress_delta,
            run->mapper_source != NULL ? run->mapper_source : "declared",
            run->identity != NULL ? run->identity : "digest",
            (unsigned long long)evidence->neutral_published,
            (unsigned long long)evidence->scheduled_published,
            (unsigned long long)evidence->neutral_boundaries,
            (unsigned long long)evidence->scheduled_boundaries,
            evidence->neutral_distinct_codes,
            evidence->scheduled_distinct_codes,
            evidence->neutral_non_background,
            evidence->scheduled_non_background)) {
        return receipt_fail(&writer, file, path);
    }

    for (i = 0u; i < twx_sweep_capture_write_log_count(&run->capture); i++) {
        twx_sweep_write_event event;

        if (!twx_sweep_capture_write_log_get(&run->capture, i, &event)) {
            break;
        }
        if (!receipt_emit(&writer,
                          "write_log: clock=%llu pc=%u address=%u value=%u\n",
                          (unsigned long long)event.guest_color_clock,
                          event.pc, event.address, (unsigned)event.value)) {
            break;
        }
    }
    for (i = 0u; i < twx_sweep_capture_register_count(&run->capture); i++) {
        twx_sweep_register entry;

        if (!twx_sweep_capture_register_get(&run->capture, i, &entry)) {
            break;
        }
        if (!receipt_emit(&writer,
                          "register: address=%u count=%llu first_clock=%llu "
                          "last_clock=%llu last_value=%u\n",
                          entry.address, (unsigned long long)entry.count,
                          (unsigned long long)entry.first_clock,
                          (unsigned long long)entry.last_clock,
                          (unsigned)entry.last_value)) {
            break;
        }
    }
    for (i = 0u; i < twx_sweep_capture_read_count(&run->capture); i++) {
        twx_sweep_read_entry entry;

        if (!twx_sweep_capture_read_get(&run->capture, i, &entry)) {
            break;
        }
        if (!receipt_emit(&writer,
                          "read_top: address=%u count=%llu value_count=%zu "
                          "value_min=%u value_max=%u\n",
                          entry.address, (unsigned long long)entry.count,
                          entry.value_count, (unsigned)entry.value_min,
                          (unsigned)entry.value_max)) {
            break;
        }
    }

    if (writer.failed) {
        return receipt_fail(&writer, file, path);
    }
    if (fclose(file) != 0) {
        (void)remove(path);
        return fail_literal("title replay receipt could not be written");
    }
    /* The existing contract prints the receipt header to stdout; a sweep child
     * runs quiet so its output cannot carry a title or path. */
    if (!quiet) {
        (void)fputs(header, stdout);
    }
    return 0;
}

/* A sweep-mode refusal is a first-class outcome, not a harness failure: the
 * driver writes a minimal path-free receipt with the canonical `refused` class
 * and the reason-bearing refusal token as the fault, and exits 0, so the sweep
 * can rank it as the lowest rung. When the refused title matches a frozen
 * authored row, the row's expected class and fault are carried so the strict
 * comparison still applies: an authored program that fails admission is a
 * ranked drop (or an equal-rank mismatch), never a harness failure or a
 * silently counted refusal. */
static int write_refusal_receipt(const char *path, const char *title,
                                 const char *fault_token, const char *reason)
{
    const twx_sweep_expected_rung *expected = find_expected_rung(title);
    FILE *file = fopen(path, "wb");

    if (file == NULL) {
        return fail_literal("title replay receipt could not be opened");
    }
    if (fprintf(file,
                "SWEEP_EVIDENCE: class=%s fault=%s expected=%s "
                "expected_class=%s expected_fault=%s schedule=absent "
                "progress_delta=0 mapper_source=none identity=none "
                "refused=1 refusal_reason=%s\n",
                twx_sweep_class_token(TWX_SWEEP_CLASS_REFUSED), fault_token,
                expected != NULL ? "present" : "none",
                expected != NULL
                    ? twx_sweep_class_token(expected->class)
                    : "none",
                expected != NULL ? expected->fault : "none",
                reason) < 0 ||
        fclose(file) != 0) {
        (void)remove(path);
        return fail_literal("title replay receipt could not be written");
    }
    return 0;
}

/* One process per program: the neutral pass ignores the manifest schedule and
 * the scheduled pass uses it. Video, non-uniform and audio evidence come from
 * the neutral pass; the scheduled pass exists only to define the progress
 * delta. A program with no schedule keeps its neutral rung and the responds
 * rung stays unreachable. */
static int execute_program(const twx_title_manifest *manifest,
                           const uint8_t *image, size_t image_size,
                           bool capture_enabled,
                           twx_schedule_mode schedule_mode,
                           const twx_input *hold, bool hold_set,
                           const char *snapshot_path,
                           const char *receipt_path, bool quiet,
                           const char *mapper_source, const char *identity)
{
    twx_title_run neutral_run;
    twx_title_run scheduled_run;
    const twx_title_run *primary = NULL;
    twx_sweep_evidence evidence;
    twx_sweep_verdict verdict;
    bool have_neutral = false;
    bool have_scheduled = false;
    const bool schedule_present = manifest->input_count > 0u;

    if (schedule_mode != TWX_SCHEDULE_SCHEDULED || !schedule_present) {
        if (!run_machine(manifest, image, image_size,
                         hold_set ? hold : NULL, false, capture_enabled,
                         snapshot_path, &neutral_run)) {
            return fail_literal("title replay did not run");
        }
        neutral_run.mapper_source = mapper_source;
        neutral_run.identity = identity;
        have_neutral = true;
        primary = &neutral_run;
    }
    if (schedule_mode != TWX_SCHEDULE_NEUTRAL && schedule_present) {
        if (!run_machine(manifest, image, image_size,
                         hold_set ? hold : NULL, true, capture_enabled,
                         have_neutral ? NULL : snapshot_path, &scheduled_run)) {
            return fail_literal("title replay did not run");
        }
        scheduled_run.mapper_source = mapper_source;
        scheduled_run.identity = identity;
        have_scheduled = true;
        if (primary == NULL) {
            primary = &scheduled_run;
        }
    }
    if (primary == NULL) {
        return fail_literal("title replay did not run");
    }

    evidence = primary->sweep;
    evidence.schedule_present = schedule_present;
    evidence.progress_delta = false;
    if (have_neutral) {
        evidence.neutral_published = neutral_run.published;
        evidence.neutral_boundaries = neutral_run.boundaries;
        evidence.neutral_distinct_codes = neutral_run.distinct_codes;
        evidence.neutral_non_background = neutral_run.non_background;
    }
    if (have_scheduled) {
        evidence.scheduled_published = scheduled_run.published;
        evidence.scheduled_boundaries = scheduled_run.boundaries;
        evidence.scheduled_distinct_codes = scheduled_run.distinct_codes;
        evidence.scheduled_non_background = scheduled_run.non_background;
    }
    if (have_neutral && have_scheduled) {
        evidence.progress_delta = twx_sweep_progress_delta(&neutral_run.sweep,
                                                           &scheduled_run.sweep);
    }

    twx_sweep_classify(&evidence, &verdict);
    return write_receipt(receipt_path, manifest, primary, &evidence, &verdict,
                         quiet);
}

static const char *path_basename(const char *path)
{
    const char *slash = strrchr(path, '/');

    return slash != NULL ? slash + 1 : path;
}

/* The inferred title obeys the same charset as a declared manifest title:
 * letters, digits, '.', '\'' and '-'. The title is written into the
 * line-oriented receipt, and the sweep reads class= and fault= out of that
 * receipt, so a legal-but-hostile filename (for example one carrying a newline
 * and " class=playable") is refused instead of being echoed. */
static bool sweep_title_is_safe(const char *title)
{
    size_t index;

    if (title == NULL || title[0] == '\0' || strlen(title) > 32u) {
        return false;
    }
    for (index = 0u; title[index] != '\0'; index++) {
        const unsigned char character = (unsigned char)title[index];

        if (!((character >= 'A' && character <= 'Z') ||
              (character >= 'a' && character <= 'z') ||
              (character >= '0' && character <= '9') ||
              character == '.' || character == '\'' || character == '-')) {
            return false;
        }
    }
    return true;
}

/* Sweep mode derives the title from the image basename without a known image
 * suffix (.a26 or .bin). The manifest contract is <title>.manifest; the image
 * extension is not part of the title. A name that cannot be derived or is not a
 * safe title is refused rather than guessed. */
static bool sweep_title_from_image(const char *image_path, char *title,
                                   size_t capacity)
{
    const char *base = path_basename(image_path);
    const size_t length = strlen(base);

    if (length == 0u || length >= capacity) {
        return false;
    }
    memcpy(title, base, length + 1u);
    if (length > 4u && strcmp(title + length - 4u, ".a26") == 0) {
        title[length - 4u] = '\0';
    } else if (length > 4u && strcmp(title + length - 4u, ".bin") == 0) {
        title[length - 4u] = '\0';
    }
    return sweep_title_is_safe(title);
}

static bool parse_u32(const char *text, uint32_t *out)
{
    uint64_t value = 0u;
    size_t i;

    if (text == NULL || out == NULL || text[0] == '\0') {
        return false;
    }
    for (i = 0u; text[i] != '\0'; i++) {
        uint64_t digit;

        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        digit = (uint64_t)(text[i] - '0');
        if (value > (UINT64_MAX - digit) / 10u) {
            return false;
        }
        value = value * 10u + digit;
    }
    if (value < 1u || value > 100000u) {
        return false;
    }
    *out = (uint32_t)value;
    return true;
}

/* A sweep-mode program selects `<basename>.manifest` when it exists and is a
 * real regular file; the manifest is authoritative. Without one, task 2 adds
 * exact-extent inference. A malformed or mismatched manifest writes a refusal
 * receipt and exits 0 so it cannot poison another program. */
static int run_sweep_program(const char *fixture_dir, const char *image_path,
                             const char *receipt_path, uint32_t call_cap,
                             bool quiet)
{
    twx_title_manifest manifest;
    uint8_t *image = NULL;
    size_t image_size = 0u;
    char title[64];
    char manifest_path[TWX_TITLE_PATH_CAPACITY];
    const char *base = path_basename(image_path);
    struct stat info;
    int path_length;
    int result;

    if (!sweep_title_from_image(image_path, title, sizeof(title))) {
        return write_refusal_receipt(receipt_path, NULL, "refused:unsafe_path",
                                     "unsafe_path");
    }
    path_length = snprintf(manifest_path, sizeof(manifest_path), "%s/%s.manifest",
                           fixture_dir, title);
    if (path_length < 0 || (size_t)path_length >= sizeof(manifest_path)) {
        return write_refusal_receipt(receipt_path, title, "refused:unsafe_path",
                                     "unsafe_path");
    }
    memset(&manifest, 0, sizeof(manifest));
    if (twx_stat_nofollow(manifest_path, &info) == 0) {
        uint8_t buffer[TWX_TITLE_MANIFEST_MAX + 1u];
        size_t size = 0u;

        if (!twx_stat_is_regular_file(&info) ||
            !read_manifest_file(manifest_path, buffer, sizeof(buffer), &size) ||
            twx_title_manifest_parse(buffer, size, &manifest) != TWX_OK ||
            strcmp(manifest.image, base) != 0 ||
            manifest.chunk != TWX_LIBRETRO_CHUNK) {
            return write_refusal_receipt(receipt_path, title,
                                         "refused:malformed_manifest",
                                         "malformed_manifest");
        }
        if (call_cap != 0u) {
            manifest.call_cap = call_cap;
        }
        if (twx_title_admit_image(fixture_dir, &manifest, &image, &image_size) !=
            TWX_OK) {
            return write_refusal_receipt(receipt_path, manifest.title,
                                         "refused:digest", "digest");
        }
        result = execute_program(&manifest, image, image_size, true,
                                 TWX_SCHEDULE_BOTH, NULL, false, NULL,
                                 receipt_path, quiet, "declared", "digest");
        twx_title_release_image(image);
        return result;
    }
    /* Without a manifest, admit only a regular non-symlink file whose exact
     * extent is one of the five supported board sizes. The board is labeled
     * inferred-by-extent and the identity is none; the mapper is provisional,
     * never a verdict. */
    if (twx_stat_nofollow(image_path, &info) != 0 ||
        !twx_stat_is_regular_file(&info) || info.st_size <= 0) {
        return write_refusal_receipt(receipt_path, title, "refused:unsafe_path",
                                     "unsafe_path");
    }
    {
        const uint64_t extent = (uint64_t)info.st_size;
        twx_cartridge_id mapper;

        if (!twx_title_infer_mapper(extent, &mapper)) {
            return write_refusal_receipt(receipt_path, title, "refused:extent",
                                         "extent");
        }
        if (strlen(title) > 32u || strlen(base) >= 64u) {
            return write_refusal_receipt(receipt_path, title,
                                         "refused:unsafe_path", "unsafe_path");
        }
        memset(&manifest, 0, sizeof(manifest));
        (void)snprintf(manifest.title, sizeof(manifest.title), "%s", title);
        manifest.mapper = mapper;
        (void)snprintf(manifest.image, sizeof(manifest.image), "%s", base);
        manifest.extent = extent;
        manifest.chunk = TWX_LIBRETRO_CHUNK;
        manifest.call_cap = call_cap != 0u ? call_cap : 400u;
        if (twx_title_admit_image_unpinned(fixture_dir, base, extent, &image,
                                           &image_size) != TWX_OK) {
            return write_refusal_receipt(receipt_path, title, "refused:extent",
                                         "extent");
        }
        result = execute_program(&manifest, image, image_size, true,
                                 TWX_SCHEDULE_BOTH, NULL, false, NULL,
                                 receipt_path, quiet, "inferred-by-extent",
                                 "none");
        twx_title_release_image(image);
        return result;
    }
}

int main(int argc, char **argv)
{
    twx_run_mode mode = TWX_RUN_MODE_TITLE;
    const char *fixture_dir = NULL;
    const char *title = NULL;
    const char *receipt_path = NULL;
    const char *snapshot_path = NULL;
    const char *image_path = NULL;
    bool capture_enabled = true;
    bool quiet = false;
    uint32_t call_cap_override = 0u;
    twx_schedule_mode schedule_mode = TWX_SCHEDULE_BOTH;
    twx_input hold;
    bool hold_set = false;
    twx_title_manifest manifest;
    twx_manifest_scan scan;
    uint8_t *image = NULL;
    size_t image_size = 0u;
    struct stat info;
    int index;

    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--mode") == 0 && index + 1 < argc) {
            const char *value = argv[++index];

            if (strcmp(value, "title") == 0) {
                mode = TWX_RUN_MODE_TITLE;
            } else if (strcmp(value, "sweep") == 0) {
                mode = TWX_RUN_MODE_SWEEP;
            } else {
                return fail_literal("invalid --mode value");
            }
        } else if (strcmp(argv[index], "--image") == 0 && index + 1 < argc) {
            image_path = argv[++index];
        } else if (strcmp(argv[index], "--quiet") == 0) {
            quiet = true;
        } else if (strcmp(argv[index], "--call-cap") == 0 &&
                   index + 1 < argc) {
            if (!parse_u32(argv[++index], &call_cap_override)) {
                return fail_literal("invalid --call-cap value");
            }
        } else if (strcmp(argv[index], "--fixture-dir") == 0 && index + 1 < argc) {
            fixture_dir = argv[++index];
        } else if (strcmp(argv[index], "--title") == 0 && index + 1 < argc) {
            title = argv[++index];
        } else if (strcmp(argv[index], "--receipt") == 0 && index + 1 < argc) {
            receipt_path = argv[++index];
        } else if (strcmp(argv[index], "--capture") == 0 && index + 1 < argc) {
            const char *value = argv[++index];

            if (strcmp(value, "on") == 0) {
                capture_enabled = true;
            } else if (strcmp(value, "off") == 0) {
                capture_enabled = false;
            } else {
                return fail_literal("invalid --capture value");
            }
        } else if (strcmp(argv[index], "--snapshot") == 0 &&
                   index + 1 < argc) {
            snapshot_path = argv[++index];
        } else if (strcmp(argv[index], "--hold") == 0 && index + 1 < argc) {
            if (!parse_hold(argv[++index], &hold)) {
                return fail_literal("invalid --hold token set");
            }
            hold_set = true;
        } else if (strcmp(argv[index], "--schedule") == 0 &&
                   index + 1 < argc) {
            const char *value = argv[++index];

            if (strcmp(value, "both") == 0) {
                schedule_mode = TWX_SCHEDULE_BOTH;
            } else if (strcmp(value, "neutral") == 0) {
                schedule_mode = TWX_SCHEDULE_NEUTRAL;
            } else if (strcmp(value, "scheduled") == 0) {
                schedule_mode = TWX_SCHEDULE_SCHEDULED;
            } else {
                return fail_literal("invalid --schedule value");
            }
        } else {
            return fail_literal("unrecognized title replay argument");
        }
    }
    if (fixture_dir == NULL || fixture_dir[0] == '\0') {
        fixture_dir = getenv("TWX_TITLE_FIXTURE_DIR");
    }
    if (fixture_dir == NULL || fixture_dir[0] == '\0') {
        return fail_literal("TWX_TITLE_FIXTURE_DIR is required");
    }
    if (receipt_path == NULL || receipt_path[0] == '\0') {
        return fail_literal("--receipt is required");
    }
    if (strlen(receipt_path) >= TWX_TITLE_PATH_CAPACITY) {
        return fail_literal("title replay receipt path is too long");
    }

    /* Sweep mode is one program per process: the caller names the image and
     * the receipt, and the driver derives the title and selects the per-image
     * manifest. A refusal is a receipt with exit 0; only a true harness
     * failure exits nonzero. */
    if (mode == TWX_RUN_MODE_SWEEP) {
        if (image_path == NULL || image_path[0] == '\0') {
            return fail_literal("--image is required in sweep mode");
        }
        if (strlen(image_path) >= TWX_TITLE_PATH_CAPACITY) {
            return fail_literal("title replay image path is too long");
        }
        if (twx_stat_nofollow(fixture_dir, &info) != 0 ||
            !twx_stat_is_directory(&info)) {
            return fail_literal("fixture directory is missing or unsafe");
        }
        return run_sweep_program(fixture_dir, image_path, receipt_path,
                                 call_cap_override, quiet);
    }

    if (title == NULL || title[0] == '\0') {
        return fail_literal("--title is required");
    }
    if (snapshot_path != NULL &&
        strlen(snapshot_path) >= TWX_TITLE_PATH_CAPACITY) {
        return fail_literal("title replay snapshot path is too long");
    }
    if (twx_stat_nofollow(fixture_dir, &info) != 0 ||
        !twx_stat_is_directory(&info)) {
        return fail_literal("fixture directory is missing or unsafe");
    }

    scan = find_manifest(fixture_dir, title, &manifest);
    if (scan == TWX_MANIFEST_SCAN_MISSING) {
        return fail_literal("title manifest not found");
    }
    if (scan == TWX_MANIFEST_SCAN_AMBIGUOUS) {
        return fail_literal("title manifest is ambiguous");
    }
    if (scan != TWX_MANIFEST_SCAN_OK) {
        return fail_literal("a title manifest was refused");
    }
    if (manifest.chunk != TWX_LIBRETRO_CHUNK) {
        return fail_literal("title manifest chunk is not the adapter chunk");
    }
    if (twx_title_admit_image(fixture_dir, &manifest, &image, &image_size) !=
        TWX_OK) {
        return fail_literal("title image was refused");
    }
    if (call_cap_override != 0u) {
        manifest.call_cap = call_cap_override;
    }

    {
        const int result = execute_program(
            &manifest, image, image_size, capture_enabled, schedule_mode,
            hold_set ? &hold : NULL, hold_set, snapshot_path, receipt_path,
            quiet, "declared", "digest");

        twx_title_release_image(image);
        return result;
    }
}
