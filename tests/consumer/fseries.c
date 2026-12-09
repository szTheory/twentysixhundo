#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/fseries_guest_expectations.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if !defined(TWX_CONSUMER_PATHS_RELOCATED) || \
    TWX_CONSUMER_PATHS_RELOCATED != 1
#error "the F-series consumer must build outside the project source/build tree"
#endif

_Static_assert(TWX_API_VERSION == 1u, "native API version must remain 1");

#define RAM_SIZE 128u
#define CHUNK_COLOR_CLOCKS 300u
#define MAX_CHUNKS 120u
#define BANK_SIZE 4096u
#define BUFFER_SIZE 32769u /* the largest board plus one trailing byte */

typedef struct board_map {
    const char *command_name;
    twx_cartridge_id id;
} board_map;

static const board_map boards[] = {{"f8", TWX_CART_BANKED_F8_8K},
                                   {"f6", TWX_CART_BANKED_F6_16K},
                                   {"f4", TWX_CART_BANKED_F4_32K}};

static uint8_t image[BUFFER_SIZE];
static uint8_t pristine[BUFFER_SIZE];

static int fail(const char *message)
{
    (void)fprintf(stderr, "%s\n", message);
    return 1;
}

/* Exact-length read with a trailing-byte check, using the size the library
 * reported for the board. */
static int read_image(const char *path, uint8_t *out, size_t size)
{
    int fd = open(path, O_RDONLY);
    size_t done = 0u;
    uint8_t extra;
    ssize_t got;

    if (fd < 0) {
        return 0;
    }
    while (done < size) {
        got = read(fd, out + done, size - done);
        if (got <= 0) {
            (void)close(fd);
            return 0;
        }
        done += (size_t)got;
    }
    got = read(fd, &extra, 1u);
    if (close(fd) != 0 || got != 0) {
        return 0;
    }
    return 1;
}

/* Returns 0 on a budget stop, 2 on a refused advance, 3 on any other stop. */
static int advance_chunk(twx_machine *machine)
{
    const twx_input input = {false, false, false, false, false, false, false};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_advance_result result;
    twx_status status;

    memset(&result, 0, sizeof(result));
    status = twx_machine_advance(machine, &input, CHUNK_COLOR_CLOCKS,
                                 &output, &result);
    if (status != TWX_OK) {
        (void)fprintf(stderr, "HARNESS_FAILURE: advance status %d\n",
                      (int)status);
        return 2;
    }
    return result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED ? 0 : 3;
}

static int step(twx_machine *machine)
{
    int rc = advance_chunk(machine);

    if (rc == 3) {
        return fail("ORACLE_MISMATCH: unsupported stop");
    }
    return rc != 0 ? 1 : 0;
}

static int read_ram(twx_machine *machine, uint8_t ram[RAM_SIZE])
{
    if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
        return fail("HARNESS_FAILURE: RIOT RAM read refused");
    }
    return 0;
}

/* Runs until the marker cell is nonzero, then one more chunk. */
static int run_to_marker(twx_machine *machine)
{
    uint8_t ram[RAM_SIZE];
    unsigned chunk;

    for (chunk = 0u; chunk < MAX_CHUNKS; chunk++) {
        if (step(machine) != 0) {
            return 1;
        }
        if (read_ram(machine, ram) != 0) {
            return 1;
        }
        if (ram[TWX_FSERIES_MARKER_OFFSET] != 0u) {
            break;
        }
    }
    if (chunk == MAX_CHUNKS) {
        return fail("ORACLE_MISMATCH: no progress");
    }
    return step(machine);
}

/* Compares all RAM with the zero-filled expectation overlaid by the cells.
 * The marker cell is checked first so that a guest entered through the wrong
 * bank's reset vector (which leaves the trap value) is reported as such. */
static int compare_ram(twx_machine *machine, const twx_fseries_cell *cells,
                       size_t cell_count)
{
    uint8_t ram[RAM_SIZE];
    uint8_t expected[RAM_SIZE];
    size_t index;

    if (read_ram(machine, ram) != 0) {
        return 1;
    }
    if (ram[TWX_FSERIES_MARKER_OFFSET] != TWX_FSERIES_MARKER_VALUE) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: starting bank marker expected 0x%02x actual 0x%02x\n",
                      (unsigned)TWX_FSERIES_MARKER_VALUE,
                      (unsigned)ram[TWX_FSERIES_MARKER_OFFSET]);
        return 1;
    }
    memset(expected, 0, sizeof(expected));
    for (index = 0u; index < cell_count; index++) {
        expected[cells[index].offset] = cells[index].value;
    }
    for (index = 0u; index < RAM_SIZE; index++) {
        if (ram[index] != expected[index]) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: RAM offset 0x%02zx expected 0x%02x actual 0x%02x\n",
                          index, (unsigned)expected[index],
                          (unsigned)ram[index]);
            return 1;
        }
    }
    return 0;
}

static int run_and_compare(twx_machine *machine, const twx_fseries_cell *cells,
                           size_t cell_count)
{
    if (run_to_marker(machine) != 0) {
        return 1;
    }
    return compare_ram(machine, cells, cell_count);
}

static int expect_refusal(twx_machine *machine, twx_cartridge_id id,
                          const uint8_t *bytes, size_t size,
                          twx_status expected)
{
    twx_status status = twx_machine_load_cartridge(machine, id, bytes, size);

    if (status != expected) {
        (void)fprintf(stderr,
                      "ORACLE_MISMATCH: refusal status expected %d actual %d\n",
                      (int)expected, (int)status);
        return 1;
    }
    return 0;
}

/* Public API paths and refused loads between two advances. None of them may
 * move the bank or restart the guest. */
static int exercise_api_paths(twx_machine *machine, twx_cartridge_id id,
                              size_t size)
{
    static const struct {
        twx_cartridge_id id;
        size_t size;
    } known[] = {{TWX_CART_UNBANKED_4K, 4096u},
                 {TWX_CART_UNBANKED_2K, 2048u},
                 {TWX_CART_BANKED_F8_8K, 8192u},
                 {TWX_CART_BANKED_F6_16K, 16384u},
                 {TWX_CART_BANKED_F4_32K, 32768u}};
    static const size_t ranges[][2] = {{0u, 128u}, {0u, 16u}, {100u, 28u},
                                       {127u, 1u}, {64u, 0u}, {128u, 0u}};
    uint8_t scratch[RAM_SIZE];
    twx_cartridge_info info;
    twx_profile_info profile;
    size_t index;

    for (index = 0u; index < sizeof(ranges) / sizeof(ranges[0]); index++) {
        if (twx_machine_read_riot_ram(machine, ranges[index][0], scratch,
                                      ranges[index][1]) != TWX_OK) {
            return fail("HARNESS_FAILURE: RIOT RAM range read refused");
        }
    }
    for (index = 0u; index < sizeof(known) / sizeof(known[0]); index++) {
        memset(&info, 0, sizeof(info));
        if (twx_cartridge_get_info(known[index].id, &info) != TWX_OK ||
            info.id != known[index].id ||
            info.image_size != known[index].size) {
            return fail("ORACLE_MISMATCH: board info");
        }
    }
    if (twx_profile_get(TWX_PROFILE_NTSC_DIAGNOSTIC, &profile) != TWX_OK) {
        return fail("HARNESS_FAILURE: profile query refused");
    }
    if (expect_refusal(machine, id, image, size - 1u,
                       TWX_INVALID_IMAGE_SIZE) != 0 ||
        expect_refusal(machine, id, image, size + 1u,
                       TWX_INVALID_IMAGE_SIZE) != 0 ||
        expect_refusal(machine, id, image, 4096u,
                       TWX_INVALID_IMAGE_SIZE) != 0 ||
        expect_refusal(machine, TWX_CART_UNBANKED_4K, image, 8192u,
                       TWX_INVALID_IMAGE_SIZE) != 0 ||
        expect_refusal(machine, TWX_CART_UNBANKED_2K, image, size,
                       TWX_INVALID_IMAGE_SIZE) != 0 ||
        expect_refusal(machine, (twx_cartridge_id)99, image, size,
                       TWX_UNSUPPORTED_CARTRIDGE) != 0 ||
        expect_refusal(machine, id, NULL, size, TWX_INVALID_ARGUMENT) != 0) {
        return 1;
    }
    return 0;
}

static const twx_fseries_board_expectation *find_board(const char *name)
{
    size_t index;

    for (index = 0u;
         index < sizeof(twx_fseries_boards) / sizeof(twx_fseries_boards[0]);
         index++) {
        if (strcmp(twx_fseries_boards[index].command_name, name) == 0) {
            return &twx_fseries_boards[index];
        }
    }
    return NULL;
}

static twx_cartridge_id find_id(const char *name)
{
    size_t index;

    for (index = 0u; index < sizeof(boards) / sizeof(boards[0]); index++) {
        if (strcmp(boards[index].command_name, name) == 0) {
            return boards[index].id;
        }
    }
    return TWX_CART_UNBANKED_4K;
}

/* One cartridge replacement across board sizes on a single machine. Every
 * load must restart the guest from the new board's starting bank, so the main
 * probe's cells must reproduce each time. */
static int run_replace(const char *f8_path, const char *f6_path,
                       const char *f4_path, const char *control)
{
    static const char *const order[] = {"f4", "f8", "f6", "f8"};
    twx_machine *machine = NULL;
    unsigned stage;
    int rc = 0;

    if (control != NULL && strcmp(control, "wrong-expectation") != 0) {
        return fail("usage: unknown control");
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK) {
        return fail("HARNESS_FAILURE: machine setup failed");
    }
    for (stage = 0u; stage < 4u && rc == 0; stage++) {
        const char *name = order[stage];
        const twx_fseries_board_expectation *row = find_board(name);
        const twx_cartridge_id id = find_id(name);
        const char *path = strcmp(name, "f8") == 0
            ? f8_path : (strcmp(name, "f6") == 0 ? f6_path : f4_path);
        twx_fseries_cell cells[RAM_SIZE];
        twx_cartridge_info info;
        size_t index;

        if (row == NULL || id == TWX_CART_UNBANKED_4K ||
            row->main_count > RAM_SIZE) {
            rc = fail("usage: unknown board");
            break;
        }
        memset(&info, 0, sizeof(info));
        if (twx_cartridge_get_info(id, &info) != TWX_OK || info.id != id ||
            info.image_size != row->image_size ||
            info.bank_count != row->bank_count ||
            info.image_size + 1u > BUFFER_SIZE) {
            rc = fail("ORACLE_MISMATCH: board info");
            break;
        }
        if (!read_image(path, image, info.image_size)) {
            rc = fail("CONTENT_INPUT_FAILURE: image size differs from the board size");
            break;
        }
        memcpy(cells, row->main_cells, row->main_count * sizeof(cells[0]));
        for (index = 1u; index < row->main_count; index++) {
            if (cells[index].offset <= cells[index - 1u].offset) {
                rc = fail("HARNESS_FAILURE: expectation offsets not strictly increasing");
                break;
            }
        }
        if (rc != 0) {
            break;
        }
        if (control != NULL && stage == 1u) {
            cells[0].value ^= 0x01u;
        }
        if (twx_machine_load_cartridge(machine, id, image, info.image_size) !=
            TWX_OK) {
            rc = fail("ORACLE_MISMATCH: load status");
            break;
        }
        rc = run_and_compare(machine, cells, row->main_count);
    }
    twx_machine_destroy(machine);
    if (rc != 0) {
        return 1;
    }
    (void)printf("FSERIES_PASS mode=replace\n");
    return 0;
}

int main(int argc, char **argv)
{
    const twx_fseries_board_expectation *row = NULL;
    const twx_fseries_cell *source;
    size_t source_count;
    twx_fseries_cell cells[RAM_SIZE];
    twx_cartridge_id id = TWX_CART_UNBANKED_4K;
    twx_cartridge_id load_id;
    twx_cartridge_info info;
    twx_machine *machine = NULL;
    const char *control = NULL;
    int main_probe;
    size_t index;
    size_t size;
    size_t count;
    int rc;

    if ((argc == 5 || argc == 7) && strcmp(argv[1], "replace") == 0) {
        if (argc == 7 && strcmp(argv[5], "--control") != 0) {
            return fail("usage: twx_fseries_consumer replace F8 F6 F4 [--control NAME]");
        }
        return run_replace(argv[2], argv[3], argv[4],
                           argc == 7 ? argv[6] : NULL);
    }
    if (argc == 6 && strcmp(argv[4], "--control") == 0) {
        control = argv[5];
    } else if (argc != 4) {
        return fail("usage: twx_fseries_consumer <image> <board> <probe> [--control NAME]");
    }
    for (index = 0u; index < sizeof(boards) / sizeof(boards[0]); index++) {
        if (strcmp(boards[index].command_name, argv[2]) == 0) {
            id = boards[index].id;
        }
    }
    for (index = 0u;
         index < sizeof(twx_fseries_boards) / sizeof(twx_fseries_boards[0]);
         index++) {
        if (strcmp(twx_fseries_boards[index].command_name, argv[2]) == 0) {
            row = &twx_fseries_boards[index];
        }
    }
    if (row == NULL || id == TWX_CART_UNBANKED_4K) {
        return fail("usage: unknown board");
    }
    if (strcmp(argv[3], "reset-any") == 0) {
        main_probe = 0;
        source = row->reset_any_cells;
        source_count = row->reset_any_count;
    } else if (strcmp(argv[3], "main") == 0) {
        main_probe = 1;
        source = row->main_cells;
        source_count = row->main_count;
    } else {
        return fail("usage: unknown probe");
    }

    memset(&info, 0, sizeof(info));
    if (twx_cartridge_get_info(id, &info) != TWX_OK || info.id != id ||
        info.name == NULL || strcmp(info.name, row->info_name) != 0 ||
        info.image_size != row->image_size ||
        info.bank_count != row->bank_count ||
        info.ram_bytes != row->ram_bytes) {
        return fail("ORACLE_MISMATCH: board info");
    }
    size = info.image_size;
    if (size + 1u > BUFFER_SIZE) {
        return fail("HARNESS_FAILURE: image buffer too small");
    }
    if (!read_image(argv[1], image, size)) {
        return fail("CONTENT_INPUT_FAILURE: image size differs from the board size");
    }
    memset(image + size, 0, BUFFER_SIZE - size);

    count = source_count;
    if (count > RAM_SIZE) {
        return fail("HARNESS_FAILURE: too many expectation cells");
    }
    memcpy(cells, source, count * sizeof(cells[0]));
    for (index = 1u; index < count; index++) {
        if (cells[index].offset <= cells[index - 1u].offset) {
            return fail("HARNESS_FAILURE: expectation offsets not strictly increasing");
        }
    }

    load_id = id;
    if (control != NULL) {
        if (strcmp(control, "wrong-expectation") == 0) {
            cells[0].value ^= 0x01u;
        } else if (strcmp(control, "no-progress") == 0) {
            /* JMP $F000 at the first byte of every bank: no marker. */
            for (index = 0u; index < size / BANK_SIZE; index++) {
                image[index * BANK_SIZE] = 0x4cu;
                image[index * BANK_SIZE + 1u] = 0x00u;
                image[index * BANK_SIZE + 2u] = 0xf0u;
            }
        } else if (strcmp(control, "unsupported-stop") == 0) {
            /* $02 is refused by the CPU. */
            for (index = 0u; index < size / BANK_SIZE; index++) {
                image[index * BANK_SIZE] = 0x02u;
            }
        } else if (strcmp(control, "wrong-board") == 0) {
            load_id = TWX_CART_UNBANKED_4K;
        } else if (strcmp(control, "bank0-vector") == 0 && main_probe) {
            /* The last bank resets into the trap and every other bank
             * into the program, so only a start in a non-last bank would
             * reach the program. */
            for (index = 0u; index < size / BANK_SIZE; index++) {
                const int last = index + 1u == size / BANK_SIZE;
                const uint8_t low = last ? 0xf0u : 0x00u;
                const uint8_t high = last ? 0xfeu : 0xf0u;
                uint8_t *vector = image + index * BANK_SIZE + 0xffcu;

                vector[0] = low;
                vector[1] = high;
                vector[2] = low;
                vector[3] = high;
            }
        } else {
            return fail("usage: unknown control");
        }
    }
    memcpy(pristine, image, size);

    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK) {
        return fail("HARNESS_FAILURE: machine setup failed");
    }
    if (twx_machine_load_cartridge(machine, load_id, image, size) != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("ORACLE_MISMATCH: load status");
    }
    rc = run_and_compare(machine, cells, count);
    if (rc == 0 && main_probe) {
        rc = exercise_api_paths(machine, id, size);
        if (rc == 0) {
            rc = step(machine) != 0 || step(machine) != 0 ||
                         compare_ram(machine, cells, count) != 0
                     ? 1
                     : 0;
        }
    }
    if (rc == 0) {
        if (twx_machine_reset(machine) != TWX_OK) {
            rc = fail("HARNESS_FAILURE: reset refused");
        } else {
            rc = run_and_compare(machine, cells, count);
        }
    }
    if (rc == 0 && main_probe) {
        if (twx_machine_load_cartridge(machine, id, pristine, size) !=
            TWX_OK) {
            rc = fail("HARNESS_FAILURE: reload refused");
        } else {
            rc = run_and_compare(machine, cells, count);
        }
    }
    twx_machine_destroy(machine);
    if (rc != 0) {
        return 1;
    }
    (void)printf("FSERIES_PASS board=%s probe=%s\n", argv[2], argv[3]);
    return 0;
}
