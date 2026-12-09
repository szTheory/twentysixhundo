#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/edge_guest_expectations.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(TWX_CONSUMER_PATHS_RELOCATED) || \
    TWX_CONSUMER_PATHS_RELOCATED != 1
#error "the edge-guest consumer must build outside the project source/build tree"
#endif

_Static_assert(TWX_API_VERSION == 1u, "native API version must remain 1");

#define IMAGE_SIZE 4096u
#define RAM_SIZE 128u
#define CHUNK_COLOR_CLOCKS 300u
#define MAX_CHUNKS 40u

static int fail(const char *message)
{
    (void)fprintf(stderr, "%s\n", message);
    return 1;
}

static int read_image(const char *path, uint8_t image[IMAGE_SIZE])
{
    FILE *file = fopen(path, "rb");
    size_t count;
    int trailing;

    if (file == NULL) {
        return 0;
    }
    count = fread(image, 1u, IMAGE_SIZE, file);
    trailing = fgetc(file);
    if (fclose(file) != 0 || count != IMAGE_SIZE || trailing != EOF) {
        return 0;
    }
    return 1;
}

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
    if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
        return 3;
    }
    return 0;
}

/* Runs the guest to its marker, one more chunk, then compares all RAM. */
static int run_and_compare(twx_machine *machine,
                           const twx_edge_guest_cell *cells,
                           size_t cell_count)
{
    uint8_t ram[RAM_SIZE];
    uint8_t expected[RAM_SIZE];
    unsigned chunk;
    size_t index;
    int rc;

    for (chunk = 0u; chunk < MAX_CHUNKS; chunk++) {
        rc = advance_chunk(machine);
        if (rc == 3) {
            return fail("ORACLE_MISMATCH: unsupported stop");
        }
        if (rc != 0) {
            return 1;
        }
        if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
            return fail("HARNESS_FAILURE: RIOT RAM read refused");
        }
        if (ram[TWX_EDGE_GUEST_MARKER_OFFSET] ==
            TWX_EDGE_GUEST_MARKER_VALUE) {
            break;
        }
    }
    if (chunk == MAX_CHUNKS) {
        return fail("ORACLE_MISMATCH: no progress");
    }
    rc = advance_chunk(machine);
    if (rc == 3) {
        return fail("ORACLE_MISMATCH: unsupported stop");
    }
    if (rc != 0) {
        return 1;
    }
    if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
        return fail("HARNESS_FAILURE: RIOT RAM read refused");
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

int main(int argc, char **argv)
{
    uint8_t image[IMAGE_SIZE];
    twx_edge_guest_cell cells[sizeof(twx_edge_guest_cells) /
                               sizeof(twx_edge_guest_cells[0])];
    twx_machine *machine = NULL;
    const char *control = NULL;
    int rc;

    if (argc == 4 && strcmp(argv[2], "--control") == 0) {
        control = argv[3];
    } else if (argc != 2) {
        return fail("usage: twx_cpu_edge_consumer <image> [--control NAME]");
    }
    memcpy(cells, twx_edge_guest_cells, sizeof(cells));
    for (size_t order = 1u; order < sizeof(cells) / sizeof(cells[0]);
         order++) {
        if (cells[order].offset <= cells[order - 1u].offset) {
            return fail("HARNESS_FAILURE: expectation offsets not strictly increasing");
        }
    }
    if (!read_image(argv[1], image)) {
        return fail("CONTENT_INPUT_FAILURE: image must be exactly 4096 bytes");
    }
    if (control != NULL) {
        if (strcmp(control, "wrong-expectation") == 0) {
            cells[0].value ^= 0x01u;
        } else if (strcmp(control, "no-progress") == 0) {
            /* JMP $F000 at the entry point: the marker is never written. */
            image[0] = 0x4cu;
            image[1] = 0x00u;
            image[2] = 0xf0u;
        } else if (strcmp(control, "unsupported-stop") == 0) {
            /* $02 is refused by the CPU. */
            image[0] = 0x02u;
        } else {
            return fail("usage: unknown control");
        }
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   IMAGE_SIZE) != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("HARNESS_FAILURE: machine setup failed");
    }
    rc = run_and_compare(machine, cells, sizeof(cells) / sizeof(cells[0]));
    if (rc == 0) {
        if (twx_machine_reset(machine) != TWX_OK) {
            rc = fail("HARNESS_FAILURE: reset refused");
        } else {
            rc = run_and_compare(machine, cells,
                                 sizeof(cells) / sizeof(cells[0]));
        }
    }
    twx_machine_destroy(machine);
    if (rc != 0) {
        return 1;
    }
    (void)printf("CPU_EDGE_PASS\n");
    return 0;
}
