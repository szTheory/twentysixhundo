#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L

#include "replay_capture.h"
#include "replay_manifest.h"
#include "presentation.h"
#include "video.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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
#define TWX_TITLE_RECEIPT_CAPACITY 1024u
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
} twx_title_run;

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

            if (lstat(path, &info) != 0 || S_ISLNK(info.st_mode) ||
                !S_ISREG(info.st_mode)) {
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

/* One input snapshot for a call: the schedule entry whose call matches, or an
 * all-false snapshot when no entry matches. A non-null `hold` is OR-ed into
 * the snapshot after the schedule, so the discriminator can hold a button on
 * every call without editing the manifest. */
static void build_input(const twx_title_manifest *manifest, uint32_t call,
                        const twx_input *hold, twx_input *input)
{
    size_t i;

    memset(input, 0, sizeof(*input));
    for (i = 0u; i < manifest->input_count; i++) {
        if (manifest->inputs[i].call == call) {
            *input = manifest->inputs[i].input;
            break;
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

static bool run_machine(const twx_title_manifest *manifest,
                        const uint8_t *image, size_t image_size,
                        const twx_input *hold, twx_title_run *run)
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
    bool stopped = false;

    memset(run, 0, sizeof(*run));
    memset(&presentation, 0, sizeof(presentation));
    memset(&run->evidence, 0, sizeof(run->evidence));
    twx_chunk_capture_clear(&chunks);
    run->stop = "call_cap";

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

            build_input(manifest, call, hold, &input);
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

    free(records);
    twx_machine_destroy(machine);
    return true;
}

static int write_receipt(const char *path, const twx_title_manifest *manifest,
                         const twx_title_run *run)
{
    char receipt[TWX_TITLE_RECEIPT_CAPACITY];
    const int written = snprintf(
        receipt, sizeof(receipt),
        "TITLE_REPLAY_RECEIPT: title=%s mapper=%s extent=%llu chunk=%u "
        "calls=%u chunks=%llu boundaries=%llu published=%llu stop=%s "
        "stop_call=%u ring_count=%zu ring_overwrites=%llu distinct_pc=%zu "
        "pc_span=%u writes=%zu reads=%zu classification=%s audio_batches=%llu "
        "diagnostics=%llu first_audio_call=%u last_audio_call=%u "
        "chunk_count=%zu chunk_overwrites=%llu "
        "chunk_first=%u,%llu,%u,%u,%u chunk_last=%u,%llu,%u,%u,%u",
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
        (unsigned)run->chunk_last.refused);
    FILE *file;
    bool ok;

    if (written < 0 || (size_t)written >= sizeof(receipt)) {
        return fail_literal("title replay receipt exceeded its bound");
    }
    file = fopen(path, "wb");
    if (file == NULL) {
        return fail_literal("title replay receipt could not be opened");
    }
    ok = fwrite(receipt, 1u, (size_t)written, file) == (size_t)written;
    if (ok) {
        ok = fputc('\n', file) != EOF;
    }
    if (fclose(file) != 0) {
        ok = false;
    }
    if (!ok) {
        return fail_literal("title replay receipt could not be written");
    }
    (void)puts(receipt);
    return 0;
}

int main(int argc, char **argv)
{
    const char *fixture_dir = NULL;
    const char *title = NULL;
    const char *receipt_path = NULL;
    twx_input hold;
    bool hold_set = false;
    twx_title_manifest manifest;
    twx_manifest_scan scan;
    uint8_t *image = NULL;
    size_t image_size = 0u;
    twx_title_run run;
    struct stat info;
    int index;

    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--fixture-dir") == 0 && index + 1 < argc) {
            fixture_dir = argv[++index];
        } else if (strcmp(argv[index], "--title") == 0 && index + 1 < argc) {
            title = argv[++index];
        } else if (strcmp(argv[index], "--receipt") == 0 && index + 1 < argc) {
            receipt_path = argv[++index];
        } else if (strcmp(argv[index], "--hold") == 0 && index + 1 < argc) {
            if (!parse_hold(argv[++index], &hold)) {
                return fail_literal("invalid --hold token set");
            }
            hold_set = true;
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
    if (title == NULL || title[0] == '\0') {
        return fail_literal("--title is required");
    }
    if (receipt_path == NULL || receipt_path[0] == '\0') {
        return fail_literal("--receipt is required");
    }
    if (lstat(fixture_dir, &info) != 0 || S_ISLNK(info.st_mode) ||
        !S_ISDIR(info.st_mode)) {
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
    if (!run_machine(&manifest, image, image_size,
                     hold_set ? &hold : NULL, &run)) {
        twx_title_release_image(image);
        return fail_literal("title replay did not run");
    }
    twx_title_release_image(image);
    return write_receipt(receipt_path, &manifest, &run);
}
