/* Changed board state through the SDL3 host's F6 save and F7 resume.
 *
 * For each of SuperChip and E0: one host runs the authored guest, saves with F6
 * after the guest has changed its board state, then runs on uninterrupted. A
 * second, fresh host resumes with F7 and runs the same spans. Its picture and
 * its 692-byte snapshot must equal the uninterrupted run's.
 *
 * A resume restarts the presentation, so the resumed host only anchors on its
 * first frame boundary and publishes from the second one.
 *
 * --control skip-restore omits only F7 and passes only when both comparisons
 * report a mismatch. */

#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "host.h"
#include "board_state_guest.h"
#include <SDL3/SDL_scancode.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LEAD_FRAMES 10u
#define COMPARED_FRAMES 6u
/* A frame is about 15 chunks, so this is far past every bound below. */
#define CHUNK_LIMIT 2000u
#define PIXELS (TWX_HOST_WIDTH * TWX_HOST_HEIGHT)

typedef struct board_case {
    const char *name;
    twx_cartridge_id board;
    int e0;
} board_case;

static const board_case cases[] = {
    {"f8sc-8k", TWX_CART_BANKED_F8SC_8K, 0},
    {"e0-8k", TWX_CART_BANKED_E0_8K, 1}
};

static char directory[1024], rom_path[1100], state_path[1100];
static twx_host uninterrupted, resumed;
static uint32_t reference_frames[COMPARED_FRAMES][PIXELS];
static uint32_t resumed_frames[COMPARED_FRAMES][PIXELS];

static void remove_files(void)
{
    if (!*directory) return;
    (void)unlink(state_path);
    (void)unlink(rom_path);
    (void)rmdir(directory);
}

static void require(bool condition, const char *board, const char *message)
{
    if (condition) return;
    (void)fprintf(stderr, "SDL3_BOARD_STATE_MISMATCH: %s: %s\n", board,
        message);
    exit(1);
}

static void make_directory(void)
{
    const char *tmp = getenv("TMPDIR");
    int length;

    if (!tmp || !*tmp) tmp = "/tmp";
    length = snprintf(directory, sizeof directory,
        "%s/twx-board-state-XXXXXX", tmp);
    if (length < 0 || (size_t)length >= sizeof directory ||
        !mkdtemp(directory)) {
        directory[0] = 0;
        require(false, "setup", "no private state directory");
    }
    require(atexit(remove_files) == 0, "setup", "no cleanup handler");
    length = snprintf(state_path, sizeof state_path, "%s/continue.tws",
        directory);
    require(length > 0 && (size_t)length < sizeof state_path, "setup",
        "state path too long");
}

static void write_guest(const board_case *which)
{
    static uint8_t image[TWX_BOARD_STATE_SC_SIZE];
    const size_t size = which->e0
        ? board_state_build_e0_guest(image, sizeof image)
        : board_state_build_sc_guest(image, sizeof image);
    const int length = snprintf(rom_path, sizeof rom_path, "%s/%s.bin",
        directory, which->name);
    FILE *file;

    require(size == sizeof image, which->name, "guest build failed");
    require(length > 0 && (size_t)length < sizeof rom_path, which->name,
        "content path too long");
    file = fopen(rom_path, "wb");
    require(file != NULL, which->name, "content could not be created");
    require(fwrite(image, 1, size, file) == size, which->name,
        "content write failed");
    require(fclose(file) == 0, which->name, "content close failed");
}

static void open_host(twx_host *host, const board_case *which)
{
    require(twx_host_open(host, rom_path, which->board), which->name,
        "host open failed");
    host->state_directory = directory;
}

static void snapshot(const twx_host *host, const char *board, uint8_t *out)
{
    size_t written = 0;

    require(twx_machine_save_snapshot(host->machine, out,
            TWX_BOARD_STATE_SNAPSHOT_SIZE, &written) == TWX_OK &&
        written == TWX_BOARD_STATE_SNAPSHOT_SIZE, board, "snapshot failed");
}

/* Advance one host chunk and keep the picture when a new frame appeared. */
static void advance(twx_host *host, const char *board,
    uint32_t frames[COMPARED_FRAMES][PIXELS], unsigned *count)
{
    const uint64_t before = host->presentation.frames;

    require(twx_host_advance(host, TWX_HOST_CHUNK), board, "advance failed");
    if (host->presentation.frames == before) return;
    require(*count < COMPARED_FRAMES, board, "too many frames");
    memcpy(frames[*count], host->presentation.pixels, sizeof frames[0]);
    ++*count;
}

static void run_case(const board_case *which, bool skip_restore)
{
    const char *name = which->name;
    uint8_t boot[TWX_BOARD_STATE_SNAPSHOT_SIZE];
    uint8_t saved[TWX_BOARD_STATE_SNAPSHOT_SIZE];
    uint8_t loaded[TWX_BOARD_STATE_SNAPSHOT_SIZE];
    uint8_t reference_end[TWX_BOARD_STATE_SNAPSHOT_SIZE];
    uint8_t resumed_end[TWX_BOARD_STATE_SNAPSHOT_SIZE];
    unsigned reference_count = 0, resumed_count = 0, chunks = 0, spent = 0;
    unsigned equal = 0, different = 0, i;

    write_guest(which);
    open_host(&uninterrupted, which);
    snapshot(&uninterrupted, name, boot);
    while (uninterrupted.presentation.frames < LEAD_FRAMES) {
        require(++spent < CHUNK_LIMIT, name, "no frames before the save");
        require(twx_host_advance(&uninterrupted, TWX_HOST_CHUNK), name,
            "advance failed");
    }
    require(twx_host_key(&uninterrupted, SDL_SCANCODE_F6, true, false, 0) &&
        uninterrupted.state_action == TWX_HOST_STATE_SAVED, name,
        "F6 did not save");
    snapshot(&uninterrupted, name, saved);
    require(board_state_changed(saved, boot, which->e0), name,
        "saved board state does not differ from boot");

    while (reference_count < COMPARED_FRAMES) {
        require(++chunks < CHUNK_LIMIT, name, "uninterrupted run stalled");
        advance(&uninterrupted, name, reference_frames, &reference_count);
    }
    snapshot(&uninterrupted, name, reference_end);
    for (i = 1; i < COMPARED_FRAMES; ++i)
        require(memcmp(reference_frames[i - 1], reference_frames[i],
                sizeof reference_frames[0]) != 0, name,
            "successive frames do not differ");

    open_host(&resumed, which);
    if (!skip_restore) {
        require(twx_host_key(&resumed, SDL_SCANCODE_F7, true, false, 0) &&
            resumed.state_action == TWX_HOST_STATE_RESUMED, name,
            "F7 did not resume");
        snapshot(&resumed, name, loaded);
        require(memcmp(loaded, saved, sizeof saved) == 0, name,
            "resumed state differs from the saved state");
    }
    for (i = 0; i < chunks; ++i)
        advance(&resumed, name, resumed_frames, &resumed_count);
    snapshot(&resumed, name, resumed_end);

    for (i = 0; i < resumed_count && i + 1 < COMPARED_FRAMES; ++i) {
        if (memcmp(resumed_frames[i], reference_frames[i + 1],
                sizeof resumed_frames[0]) == 0)
            ++equal;
        else
            ++different;
    }
    if (skip_restore) {
        require(different != 0 && equal == 0, name,
            "skipped restore was not detected in the picture");
        require(memcmp(resumed_end, reference_end, sizeof resumed_end) != 0 &&
            board_state_changed(resumed_end, reference_end, which->e0), name,
            "skipped restore was not detected in the state");
    } else {
        require(resumed_count == COMPARED_FRAMES - 1 &&
            equal == COMPARED_FRAMES - 1 && different == 0, name,
            "resumed pictures differ from the uninterrupted run");
        require(memcmp(resumed_end, reference_end, sizeof resumed_end) == 0,
            name, "resumed state differs from the uninterrupted run");
    }
    twx_host_close(&uninterrupted);
    twx_host_close(&resumed);
    require(unlink(state_path) == 0 && unlink(rom_path) == 0, name,
        "test files could not be removed");
}

int main(int argc, char **argv)
{
    bool skip_restore = false;
    size_t i;

    if (argc == 3 && !strcmp(argv[1], "--control") &&
        !strcmp(argv[2], "skip-restore"))
        skip_restore = true;
    else if (argc != 1) {
        (void)fprintf(stderr, "usage: %s [--control skip-restore]\n", argv[0]);
        return 2;
    }
    make_directory();
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        run_case(&cases[i], skip_restore);
    require(rmdir(directory) == 0, "cleanup", "state directory not empty");
    directory[0] = 0;
    if (skip_restore)
        (void)printf("SDL3_BOARD_STATE_SKIPPED_RESTORE_PASS: boards=2 "
            "picture and state mismatches detected\n");
    else
        (void)printf("SDL3_BOARD_STATE_PASS: boards=2 frames=%u state=%u\n",
            COMPARED_FRAMES - 1u, TWX_BOARD_STATE_SNAPSHOT_SIZE);
    return 0;
}
