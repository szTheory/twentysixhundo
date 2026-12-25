#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL_scancode.h>

#include "host.h"

/* The lane opens a project-authored 4K image whose first fetch is the
 * unsupported 0x02 opcode. It captures the line the production stop path
 * writes to stderr, then proves a clock failure does not reprint a stale
 * fault, F5 clears the record, and a replacement clears a fresh fault. */
#define FIRST_FAULT_ROM_SIZE 4096u
#define FIRST_FAULT_ADVANCE_LIMIT 8u
#define FIRST_FAULT_LINE_LIMIT 160u
#define FIRST_FAULT_CAPTURE_SIZE 4096u

typedef struct first_fault_lane {
    twx_host host;
    int rom_fd, capture_fd, saved_stderr;
    char rom_path[512];
    char capture_path[512];
    char save_dir[512];
    bool host_open, capture_active;
} first_fault_lane;

static int fail(const char *message)
{
    (void)printf("FIRST_FAULT_LANE_FAILURE: %s\n", message);
    return 1;
}

static void build_fault_image(uint8_t image[FIRST_FAULT_ROM_SIZE])
{
    memset(image, 0xea, FIRST_FAULT_ROM_SIZE);
    image[0] = 0x02u; /* Project-authored unsupported 6507 opcode. */
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static int write_all(int fd, const uint8_t *bytes, size_t count)
{
    size_t offset = 0;

    while (offset < count) {
        ssize_t written = write(fd, bytes + offset, count - offset);
        if (written <= 0) return -1;
        offset += (size_t)written;
    }
    return 0;
}

static int capture_read(int fd, char *out, size_t capacity)
{
    size_t total = 0;

    if (lseek(fd, 0, SEEK_SET) < 0) return -1;
    while (total + 1u < capacity) {
        ssize_t got = read(fd, out + total, capacity - 1u - total);
        if (got < 0) return -1;
        if (got == 0) break;
        total += (size_t)got;
    }
    out[total] = '\0';
    return 0;
}

/* The fixed cross-region resume line. It names no path and no caller value. */
static const char region_refusal[] =
    "twentysixhundo: resume refused; the saved state is for a different television region. The game is unchanged.";

static size_t count_substring(const char *text, const char *needle)
{
    size_t count = 0;
    size_t length = strlen(needle);
    const char *cursor = text;

    if (length == 0) return 0;
    while ((cursor = strstr(cursor, needle)) != NULL) {
        ++count;
        cursor += length;
    }
    return count;
}

static size_t count_first_fault_lines(const char *text)
{
    const char *cursor = text;
    size_t count = 0;

    while (*cursor != '\0') {
        const char *newline = strchr(cursor, '\n');
        size_t length = newline != NULL ? (size_t)(newline - cursor)
                                        : strlen(cursor);
        if (length >= 12u && memcmp(cursor, "FIRST_FAULT:", 12u) == 0) {
            ++count;
        }
        if (newline == NULL) break;
        cursor = newline + 1;
    }
    return count;
}

static int extract_first_fault_line(const char *text, char *out, size_t capacity)
{
    const char *cursor = text;

    while (*cursor != '\0') {
        const char *newline = strchr(cursor, '\n');
        size_t length = newline != NULL ? (size_t)(newline - cursor)
                                        : strlen(cursor);
        if (length >= 12u && memcmp(cursor, "FIRST_FAULT:", 12u) == 0) {
            if (length + 1u > capacity) return -1;
            memcpy(out, cursor, length);
            out[length] = '\0';
            return 0;
        }
        if (newline == NULL) break;
        cursor = newline + 1;
    }
    return -1;
}

static int start_capture(first_fault_lane *lane)
{
    const char *tmp = getenv("TMPDIR");
    int length;

    if (tmp == NULL || *tmp == '\0') tmp = "/tmp";
    length = snprintf(lane->capture_path, sizeof lane->capture_path,
                      "%s/twx-first-fault-err-XXXXXX", tmp);
    if (length < 0 || (size_t)length >= sizeof lane->capture_path) return -1;
    lane->capture_fd = mkstemp(lane->capture_path);
    if (lane->capture_fd < 0) return -1;
    lane->saved_stderr = dup(STDERR_FILENO);
    if (lane->saved_stderr < 0) return -1;
    if (dup2(lane->capture_fd, STDERR_FILENO) < 0) {
        (void)close(lane->saved_stderr);
        lane->saved_stderr = -1;
        return -1;
    }
    lane->capture_active = true;
    return 0;
}

static void stop_capture(first_fault_lane *lane)
{
    if (lane->capture_active) {
        (void)fflush(stderr);
        (void)dup2(lane->saved_stderr, STDERR_FILENO);
        (void)close(lane->saved_stderr);
        lane->saved_stderr = -1;
        lane->capture_active = false;
    }
}

static void close_lane(first_fault_lane *lane)
{
    stop_capture(lane);
    if (lane->capture_fd >= 0) {
        (void)close(lane->capture_fd);
        lane->capture_fd = -1;
    }
    if (lane->rom_fd >= 0) {
        (void)close(lane->rom_fd);
        lane->rom_fd = -1;
    }
    if (lane->host_open) {
        twx_host_close(&lane->host);
        lane->host_open = false;
    }
    if (lane->rom_path[0] != '\0') {
        (void)unlink(lane->rom_path);
        lane->rom_path[0] = '\0';
    }
    if (lane->capture_path[0] != '\0') {
        (void)unlink(lane->capture_path);
        lane->capture_path[0] = '\0';
    }
    if (lane->save_dir[0] != '\0') {
        char state_path[640];
        int length = snprintf(state_path, sizeof state_path, "%s/continue.tws",
                              lane->save_dir);
        if (length > 0 && (size_t)length < sizeof state_path) {
            (void)unlink(state_path);
        }
        (void)rmdir(lane->save_dir);
        lane->save_dir[0] = '\0';
    }
}

static int advance_until_stopped(first_fault_lane *lane)
{
    unsigned iterations = 0;

    while (!lane->host.stopped && iterations < FIRST_FAULT_ADVANCE_LIMIT) {
        (void)twx_host_advance(&lane->host, TWX_HOST_CHUNK);
        ++iterations;
    }
    return lane->host.stopped ? 0 : -1;
}

static int read_capture_text(first_fault_lane *lane, char *capture)
{
    (void)fflush(stderr);
    return capture_read(lane->capture_fd, capture, FIRST_FAULT_CAPTURE_SIZE);
}

static int check_line_fields(const char *line)
{
    static const char prefix[] =
        "FIRST_FAULT: pc=f000 opcode=02 stage=fetch clock=";
    static const char suffix[] =
        " reason=unsupported domain=cpu seq=0";
    size_t length = strlen(line);
    size_t suffix_length = strlen(suffix);

    if (strncmp(line, prefix, strlen(prefix)) != 0) {
        return fail("first-fault prefix or field values differ");
    }
    if (length < suffix_length ||
        strcmp(line + length - suffix_length, suffix) != 0) {
        return fail("first-fault reason, domain or sequence differ");
    }
    if (length >= FIRST_FAULT_LINE_LIMIT) {
        return fail("first-fault line exceeds the 159-byte bound");
    }
    if (strchr(line, '/') != NULL) {
        return fail("first-fault line contains a path separator");
    }
    return 0;
}

/* Prove refusal against both the same host's pre-call snapshot and a separate
 * freshly opened machine, then compare their next native color clock. */
static int check_region_refusal(first_fault_lane *lane,
                                twx_presentation_region region,
                                const char *reference_path,
                                twx_status expected_status, bool expect_line)
{
    uint8_t before[TWX_HOST_STATE_SIZE_MAX], after[TWX_HOST_STATE_SIZE_MAX];
    uint8_t reference[TWX_HOST_STATE_SIZE_MAX];
    size_t before_size = 0, after_size = 0, reference_size = 0;
    twx_host fresh = {0};
    twx_input input = {0};
    twx_av_sample sample = {0}, reference_sample = {0};
    twx_output_buffers output = {&sample, 1u, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_output_buffers reference_output = {&reference_sample, 1u, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO};
    twx_advance_result result = {0}, reference_result = {0};
    char capture[FIRST_FAULT_CAPTURE_SIZE];
    char expected[sizeof region_refusal + 1u];
    size_t capture_size;
    uint8_t file_before[TWX_HOST_STATE_SIZE_MAX + 1u], file_after[sizeof file_before];
    size_t file_size, file_after_size;
    char state_path[640];
    FILE *file;
    bool file_ok;
    int path_length;
    twx_input before_input = lane->host.input;
    int rc = -1;

    path_length = snprintf(state_path, sizeof state_path, "%s/continue.tws", lane->save_dir);
    if (path_length < 0 || (size_t)path_length >= sizeof state_path ||
        (file = fopen(state_path, "rb")) == NULL) return fail("cannot read offered state");
    file_size = fread(file_before, 1, sizeof file_before, file);
    file_ok = !ferror(file) && feof(file);
    if (fclose(file) != 0) file_ok = false;
    if (!file_ok)
        return fail("cannot read bounded offered state");
    if (twx_machine_save_snapshot(lane->host.machine, before, sizeof before,
                                  &before_size) != TWX_OK ||
        !twx_host_open_region(&fresh, reference_path, TWX_CART_UNBANKED_4K, region) ||
        twx_machine_save_snapshot(fresh.machine, reference, sizeof reference,
                                  &reference_size) != TWX_OK ||
        before_size != reference_size || memcmp(before, reference, before_size) != 0 ||
        read_capture_text(lane, capture) != 0) {
        (void)fail("region refusal setup did not match the independent reference");
        goto done;
    }
    capture_size = strlen(capture);
    if (twx_machine_restore_snapshot(lane->host.machine, file_before, file_size) != expected_status) {
        (void)fail("native restore returned the wrong refusal status");
        goto done;
    }
    if (!twx_host_key(&lane->host, SDL_SCANCODE_F7, true, false, 0u) ||
        lane->host.state_action != TWX_HOST_STATE_RESUME_FAILED || lane->host.stopped ||
        read_capture_text(lane, capture) != 0) {
        (void)fail("cross-region F7 did not refuse on a running host");
        goto done;
    }
    (void)snprintf(expected, sizeof expected, "%s\n", region_refusal);
    if (strlen(capture) < capture_size ||
        strcmp(capture + capture_size, expect_line ? expected : "") != 0) {
        (void)fail("cross-region F7 did not emit exactly the fixed path-free line");
        goto done;
    }
    if (twx_machine_save_snapshot(lane->host.machine, after, sizeof after,
                                  &after_size) != TWX_OK ||
        after_size != before_size || memcmp(before, after, before_size) != 0 ||
        memcmp(&before_input, &lane->host.input, sizeof before_input) != 0) {
        (void)fail("cross-region refusal changed the native snapshot");
        goto done;
    }
    file = fopen(state_path, "rb");
    if (!file) { (void)fail("cannot reopen offered state"); goto done; }
    file_after_size = fread(file_after, 1, sizeof file_after, file);
    file_ok = !ferror(file) && feof(file);
    if (fclose(file) != 0) file_ok = false;
    if (!file_ok ||
        file_after_size != file_size || memcmp(file_before, file_after, file_size) != 0) {
        (void)fail("refusal changed state file bytes"); goto done;
    }
    if (twx_machine_advance(lane->host.machine, &input, 1u, &output, &result) != TWX_OK ||
        twx_machine_advance(fresh.machine, &input, 1u, &reference_output, &reference_result) != TWX_OK ||
        result.requested_color_clocks != reference_result.requested_color_clocks ||
        result.consumed_color_clocks != reference_result.consumed_color_clocks ||
        result.guest_color_clock_after != reference_result.guest_color_clock_after ||
        result.stop_reason != reference_result.stop_reason ||
        result.valid_channels != reference_result.valid_channels ||
        result.samples_written != reference_result.samples_written ||
        result.observed_frame_boundaries != reference_result.observed_frame_boundaries ||
        memcmp(&sample, &reference_sample, sizeof sample) != 0 ||
        twx_machine_save_snapshot(lane->host.machine, after, sizeof after, &after_size) != TWX_OK ||
        twx_machine_save_snapshot(fresh.machine, reference, sizeof reference, &reference_size) != TWX_OK ||
        after_size != reference_size || memcmp(after, reference, after_size) != 0) {
        (void)fail("cross-region continuation differed from the independent reference");
        goto done;
    }
    rc = 0;
done:
    if (fresh.machine != NULL) twx_host_close(&fresh);
    return rc;
}

static int reopen_lane(first_fault_lane *lane, const char *path,
                       twx_presentation_region region)
{
    if (lane->host_open) twx_host_close(&lane->host);
    lane->host_open = false;
    if (!twx_host_open_region(&lane->host, path, TWX_CART_UNBANKED_4K, region))
        return -1;
    lane->host_open = true;
    lane->host.state_directory = lane->save_dir;
    return 0;
}

static int write_state_file(const char *path, const uint8_t *bytes, size_t size)
{
    FILE *file = fopen(path, "wb");
    bool ok;
    if (!file) return -1;
    ok = fwrite(bytes, 1, size, file) == size;
    return fclose(file) == 0 && ok ? 0 : -1;
}

/* Each offered version comes from a real F6 file. A historical row is the
 * documented 562-byte projection with its own version and payload header. */
static int check_wire_domains(first_fault_lane *lane,
                              const uint8_t image[FIRST_FAULT_ROM_SIZE])
{
    const twx_presentation_region regions[] = {TWX_PRESENTATION_NTSC, TWX_PRESENTATION_PAL};
    uint8_t current[692], offered[692], other_image[FIRST_FAULT_ROM_SIZE];
    char path[640], other_path[640], capture[FIRST_FAULT_CAPTURE_SIZE];
    FILE *file;
    int rc = -1;
    if (snprintf(path, sizeof path, "%s/continue.tws", lane->save_dir) >= (int)sizeof path ||
        snprintf(other_path, sizeof other_path, "%s/other.rom", lane->save_dir) >= (int)sizeof other_path)
        return fail("state test path too long");
    memcpy(other_image, image, sizeof other_image);
    other_image[100] ^= 1u;
    if (write_state_file(other_path, other_image, sizeof other_image) != 0)
        return fail("different cartridge fixture could not be written");

    for (size_t source = 0; source < 2; ++source) {
        if (reopen_lane(lane, lane->rom_path, regions[source]) != 0 ||
            !twx_host_key(&lane->host, SDL_SCANCODE_F6, true, false, 0u) ||
            lane->host.state_action != TWX_HOST_STATE_SAVED ||
            (file = fopen(path, "rb")) == NULL) goto done;
        size_t count = fread(current, 1, sizeof current, file);
        int extra = fgetc(file);
        bool file_ok = !ferror(file);
        if (fclose(file) != 0) file_ok = false;
        if (!file_ok || count != sizeof current || extra != EOF ||
            current[8] != (source == 0 ? 8u : 9u)) goto done;
        for (size_t legacy = 0; legacy < 2; ++legacy) {
            size_t size = legacy ? 562u : sizeof current;
            memcpy(offered, current, size);
            if (legacy) {
                offered[8] = source == 0 ? 6u : 7u;
                offered[9] = 0u;
                offered[28] = 0xf2u; offered[29] = 1u;
                offered[30] = offered[31] = 0u;
            }
            if (write_state_file(path, offered, size) != 0 ||
                reopen_lane(lane, lane->rom_path, regions[source]) != 0 ||
                read_capture_text(lane, capture) != 0) goto done;
            size_t capture_size = strlen(capture);
            if (!twx_host_key(&lane->host, SDL_SCANCODE_F7, true, false, 0u) ||
                lane->host.state_action != TWX_HOST_STATE_RESUMED ||
                read_capture_text(lane, capture) != 0 || strlen(capture) != capture_size)
                goto done;
            if (reopen_lane(lane, lane->rom_path, regions[1u-source]) != 0 ||
                check_region_refusal(lane, regions[1u-source], lane->rom_path,
                                     TWX_SNAPSHOT_MISMATCH, true) != 0) goto done;
            if (reopen_lane(lane, other_path, regions[source]) != 0 ||
                check_region_refusal(lane, regions[source], other_path,
                                     TWX_SNAPSHOT_MISMATCH, false) != 0) goto done;
            /* A domain-inconsistent profile is invalid before identity, and
             * must not be mislabeled as a cross-region mismatch. */
            offered[16] = source == 0 ? 2u : 1u;
            if (write_state_file(path, offered, size) != 0 ||
                reopen_lane(lane, lane->rom_path, regions[1u-source]) != 0 ||
                check_region_refusal(lane, regions[1u-source], lane->rom_path,
                                     TWX_INVALID_SNAPSHOT, false) != 0) goto done;
        }
    }
    rc = 0;
done:
    (void)unlink(other_path);
    if (rc != 0) (void)fail("wire domain matrix failed");
    return rc;
}

int main(void)
{
    first_fault_lane lane;
    uint8_t image[FIRST_FAULT_ROM_SIZE];
    char capture[FIRST_FAULT_CAPTURE_SIZE];
    char line[256];
    char formatted[256];
    char receipt[256];
    const char *tmp;
    int length;
    int rc = 1;

    memset(&lane, 0, sizeof lane);
    lane.rom_fd = -1;
    lane.capture_fd = -1;
    lane.saved_stderr = -1;

    if (SDL_setenv_unsafe("SDL_VIDEO_DRIVER", "dummy", 1) != 0 ||
        SDL_setenv_unsafe("SDL_AUDIO_DRIVER", "dummy", 1) != 0) {
        (void)fail("dummy driver selection failed");
        goto cleanup;
    }

    build_fault_image(image);
    tmp = getenv("TMPDIR");
    if (tmp == NULL || *tmp == '\0') tmp = "/tmp";
    length = snprintf(lane.rom_path, sizeof lane.rom_path,
                      "%s/twx-first-fault-rom-XXXXXX", tmp);
    if (length < 0 || (size_t)length >= sizeof lane.rom_path) {
        (void)fail("temporary ROM path was refused");
        goto cleanup;
    }
    lane.rom_fd = mkstemp(lane.rom_path);
    if (lane.rom_fd < 0 || write_all(lane.rom_fd, image, sizeof image) != 0) {
        (void)fail("faulting image could not be written");
        goto cleanup;
    }
    if (close(lane.rom_fd) != 0) {
        lane.rom_fd = -1;
        (void)fail("faulting image descriptor did not close");
        goto cleanup;
    }
    lane.rom_fd = -1;

    if (!twx_host_open(&lane.host, lane.rom_path, TWX_CART_UNBANKED_4K)) {
        (void)fail("host refused the faulting 4K image");
        goto cleanup;
    }
    lane.host_open = true;

    {
        const char *save_tmp = getenv("TMPDIR");
        int save_length;
        if (save_tmp == NULL || *save_tmp == '\0') save_tmp = "/tmp";
        save_length = snprintf(lane.save_dir, sizeof lane.save_dir,
                               "%s/twx-first-fault-state-XXXXXX", save_tmp);
        if (save_length < 0 ||
            (size_t)save_length >= sizeof lane.save_dir ||
            mkdtemp(lane.save_dir) == NULL) {
            (void)fail("state directory could not be created");
            goto cleanup;
        }
        lane.host.state_directory = lane.save_dir;
    }

    if (start_capture(&lane) != 0) {
        (void)fail("stderr capture could not be installed");
        goto cleanup;
    }
    if (advance_until_stopped(&lane) != 0) {
        (void)fail("bounded advance did not reach a stop");
        goto cleanup;
    }
    if (lane.host.error != TWX_HOST_UNSUPPORTED) {
        (void)fail("unsupported stop did not map to TWX_HOST_UNSUPPORTED");
        goto cleanup;
    }
    if (!lane.host.diagnostics.first_fault.present) {
        (void)fail("no first fault was recorded on the stop");
        goto cleanup;
    }

    if (read_capture_text(&lane, capture) != 0) {
        (void)fail("captured stderr could not be read");
        goto cleanup;
    }
    if (count_first_fault_lines(capture) != 1u) {
        (void)fail("unsupported stop did not write exactly one FIRST_FAULT line");
        goto cleanup;
    }
    if (extract_first_fault_line(capture, line, sizeof line) != 0) {
        (void)fail("captured FIRST_FAULT line could not be extracted");
        goto cleanup;
    }
    if (check_line_fields(line) != 0) goto cleanup;

    if (!twx_host_first_fault_message(&lane.host, formatted, sizeof formatted)) {
        (void)fail("formatter refused a present first fault");
        goto cleanup;
    }
    if (strlen(formatted) >= FIRST_FAULT_LINE_LIMIT) {
        (void)fail("formatted line exceeds the 159-byte bound");
        goto cleanup;
    }
    if (strchr(formatted, '/') != NULL) {
        (void)fail("formatted line contains a path separator");
        goto cleanup;
    }
    if (strcmp(formatted, line) != 0) {
        (void)fail("stop path and formatter disagree");
        goto cleanup;
    }
    if (twx_host_first_fault_message(NULL, formatted, sizeof formatted) ||
        twx_host_first_fault_message(&lane.host, NULL, 0) ||
        twx_host_first_fault_message(&lane.host, formatted, 0)) {
        (void)fail("formatter accepted invalid arguments");
        goto cleanup;
    }
    memcpy(receipt, formatted, strlen(formatted) + 1u);

    twx_host_rebase(&lane.host, 1000u);
    if (twx_host_clock(&lane.host, 999u)) {
        (void)fail("reversed clock did not stop the host");
        goto cleanup;
    }
    if (lane.host.error != TWX_HOST_CLOCK_FAILURE) {
        (void)fail("reversed clock did not map to TWX_HOST_CLOCK_FAILURE");
        goto cleanup;
    }
    if (!lane.host.diagnostics.first_fault.present) {
        (void)fail("clock failure unexpectedly cleared the first fault");
        goto cleanup;
    }
    if (read_capture_text(&lane, capture) != 0) {
        (void)fail("captured stderr could not be re-read after the clock stop");
        goto cleanup;
    }
    if (count_first_fault_lines(capture) != 1u) {
        (void)fail("clock failure printed a stale FIRST_FAULT line");
        goto cleanup;
    }

    if (!twx_host_key(&lane.host, SDL_SCANCODE_F5, true, false, 0u)) {
        (void)fail("F5 reset was refused");
        goto cleanup;
    }
    if (lane.host.diagnostics.first_fault.present) {
        (void)fail("F5 reset left a present first fault");
        goto cleanup;
    }
    if (twx_host_first_fault_message(&lane.host, formatted, sizeof formatted)) {
        (void)fail("formatter presented a first fault cleared by F5");
        goto cleanup;
    }
    if (read_capture_text(&lane, capture) != 0) {
        (void)fail("captured stderr could not be re-read after F5");
        goto cleanup;
    }
    if (count_first_fault_lines(capture) != 1u) {
        (void)fail("F5 reset wrote an additional FIRST_FAULT line");
        goto cleanup;
    }

    /* A second reset and fault proves the replacement re-init is the only
     * thing that can clear the fresh record. */
    if (!twx_host_key(&lane.host, SDL_SCANCODE_F5, true, false, 0u)) {
        (void)fail("second F5 reset was refused");
        goto cleanup;
    }
    if (advance_until_stopped(&lane) != 0) {
        (void)fail("second bounded advance did not reach a stop");
        goto cleanup;
    }
    if (!lane.host.diagnostics.first_fault.present) {
        (void)fail("second fault was not recorded");
        goto cleanup;
    }
    if (!twx_host_replace(&lane.host, lane.rom_path)) {
        (void)fail("replacement of the same faulting image was refused");
        goto cleanup;
    }
    if (lane.host.diagnostics.first_fault.present) {
        (void)fail("replacement left a stale first fault");
        goto cleanup;
    }
    if (twx_host_first_fault_message(&lane.host, formatted, sizeof formatted)) {
        (void)fail("formatter presented a first fault cleared by replacement");
        goto cleanup;
    }

    /* F7 resume of a clean saved state must re-initialize the host ring: a
     * fault captured before the resume cannot survive into the restored
     * session and be printed stale by a later stop. */
    if (!twx_host_key(&lane.host, SDL_SCANCODE_F6, true, false, 0u) ||
        lane.host.state_action != TWX_HOST_STATE_SAVED) {
        (void)fail("F6 did not save the clean post-replacement state");
        goto cleanup;
    }
    if (advance_until_stopped(&lane) != 0 ||
        !lane.host.diagnostics.first_fault.present) {
        (void)fail("advance did not record a fault before F7 resume");
        goto cleanup;
    }
    if (!twx_host_key(&lane.host, SDL_SCANCODE_F7, true, false, 0u) ||
        lane.host.state_action != TWX_HOST_STATE_RESUMED ||
        lane.host.stopped) {
        (void)fail("F7 did not resume the saved clean state");
        goto cleanup;
    }
    if (lane.host.diagnostics.first_fault.present ||
        twx_diagnostics_count(&lane.host.diagnostics) != 0u ||
        twx_host_first_fault_message(&lane.host, formatted, sizeof formatted)) {
        (void)fail("F7 resume did not clear the stale first fault");
        goto cleanup;
    }

    /* A cross-region resume is refused with one fixed path-free line and no
     * state change. Save the NTSC state, reopen the same ROM and directory as
     * a PAL host, then require the refusal and a machine byte-identical to a
     * freshly created PAL machine. */
    if (!twx_host_key(&lane.host, SDL_SCANCODE_F6, true, false, 0u) ||
        lane.host.state_action != TWX_HOST_STATE_SAVED) {
        (void)fail("F6 did not save the NTSC state before the cross-region resume");
        goto cleanup;
    }
    twx_host_close(&lane.host);
    lane.host_open = false;
    if (!twx_host_open_region(&lane.host, lane.rom_path, TWX_CART_UNBANKED_4K,
                              TWX_PRESENTATION_PAL)) {
        (void)fail("PAL host refused the same faulting image");
        goto cleanup;
    }
    lane.host_open = true;
    lane.host.state_directory = lane.save_dir;
    if (check_region_refusal(&lane, TWX_PRESENTATION_PAL, lane.rom_path,
                             TWX_SNAPSHOT_MISMATCH, true) != 0 ||
        !twx_host_key(&lane.host, SDL_SCANCODE_F5, true, false, 0u)) {
        (void)fail("NTSC-to-PAL refusal or subsequent reset failed");
        goto cleanup;
    }

    /* The PAL state extent is the profile-invariant 692-byte wire, and a
     * same-region F6/F7 round-trip resumes with no cross-region line. */
    if (!twx_host_key(&lane.host, SDL_SCANCODE_F6, true, false, 0u) ||
        lane.host.state_action != TWX_HOST_STATE_SAVED) {
        (void)fail("F6 did not save the PAL state");
        goto cleanup;
    }
    {
        char state_path[640];
        struct stat info;
        int state_length = snprintf(state_path, sizeof state_path, "%s/continue.tws",
                                    lane.save_dir);
        if (state_length < 0 || (size_t)state_length >= sizeof state_path ||
            stat(state_path, &info) != 0 ||
            info.st_size != (off_t)692) {
            (void)fail("PAL state file is not the 692-byte extent");
            goto cleanup;
        }
    }
    twx_host_close(&lane.host);
    lane.host_open = false;
    if (!twx_host_open_region(&lane.host, lane.rom_path, TWX_CART_UNBANKED_4K,
                              TWX_PRESENTATION_PAL)) {
        (void)fail("PAL host refused the same faulting image on reopen");
        goto cleanup;
    }
    lane.host_open = true;
    lane.host.state_directory = lane.save_dir;
    if (read_capture_text(&lane, capture) != 0) {
        (void)fail("captured stderr could not be read before the PAL same-region resume");
        goto cleanup;
    }
    {
        const size_t refusals_before = count_substring(capture, region_refusal);
        if (!twx_host_key(&lane.host, SDL_SCANCODE_F7, true, false, 0u) ||
            lane.host.state_action != TWX_HOST_STATE_RESUMED ||
            lane.host.stopped) {
            (void)fail("PAL same-region F7 did not resume the saved state");
            goto cleanup;
        }
        if (read_capture_text(&lane, capture) != 0) {
            (void)fail("captured stderr could not be read after the PAL same-region resume");
            goto cleanup;
        }
        if (count_substring(capture, region_refusal) != refusals_before) {
            (void)fail("PAL same-region resume printed the cross-region line");
            goto cleanup;
        }
    }

    /* Save PAL after the positive round trip, then reject it on fresh NTSC. */
    if (!twx_host_key(&lane.host, SDL_SCANCODE_F6, true, false, 0u) ||
        lane.host.state_action != TWX_HOST_STATE_SAVED) {
        (void)fail("F6 did not save PAL state for reverse-region refusal");
        goto cleanup;
    }
    twx_host_close(&lane.host);
    lane.host_open = false;
    if (!twx_host_open_region(&lane.host, lane.rom_path, TWX_CART_UNBANKED_4K,
                              TWX_PRESENTATION_NTSC)) {
        (void)fail("NTSC host refused the same image on reverse-region reopen");
        goto cleanup;
    }
    lane.host_open = true;
    lane.host.state_directory = lane.save_dir;
    if (check_region_refusal(&lane, TWX_PRESENTATION_NTSC, lane.rom_path,
                             TWX_SNAPSHOT_MISMATCH, true) != 0 ||
        check_wire_domains(&lane, image) != 0) {
        (void)fail("PAL-to-NTSC refusal failed");
        goto cleanup;
    }

    stop_capture(&lane);
    twx_host_close(&lane.host);
    lane.host_open = false;
    if (lane.host.machine != NULL) {
        (void)fail("host close left a non-null machine pointer");
        goto cleanup;
    }
    (void)unlink(lane.rom_path);
    lane.rom_path[0] = '\0';
    (void)unlink(lane.capture_path);
    lane.capture_path[0] = '\0';
    if (lane.capture_fd >= 0) {
        (void)close(lane.capture_fd);
        lane.capture_fd = -1;
    }
    (void)printf("SDL3_FIRST_FAULT_PASS: %s SDL3_PAL_TO_NTSC_REFUSAL_PASS\n", receipt);
    (void)puts("SDL3_WIRE_DOMAINS_PASS versions=6,7,8,9 directions=2 silent=1");
    rc = 0;

cleanup:
    close_lane(&lane);
    return rc;
}
