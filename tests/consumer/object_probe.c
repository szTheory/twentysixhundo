#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/tia_object_probe_expectations.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(TWX_CONSUMER_PATHS_RELOCATED) || \
    TWX_CONSUMER_PATHS_RELOCATED != 1
#error "the object-probe consumer must build outside the project source/build tree"
#endif

_Static_assert(TWX_API_VERSION == 1u, "native API version must remain 1");

#define IMAGE_SIZE 4096u
#define RAM_SIZE 128u
#define CHUNK_COLOR_CLOCKS 300u
#define MAX_CHUNKS 80u
#define CAPTURE_CHANNELS ((uint32_t)TWX_CAPTURE_VIDEO)

/* Every chunk is captured at its absolute guest clock, so an anchor at clock
 * C is captured[C]. The run stops within MAX_CHUNKS, bounding this buffer. */
static twx_av_sample captured[MAX_CHUNKS * CHUNK_COLOR_CLOCKS];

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

/* Runs the guest to its completion marker in bounded, captured chunks, then
 * compares all 128 RIOT RAM bytes and every literal raw A/V anchor. RAM is
 * compared before the anchors so each named control reports only its own
 * diagnostic: a wrong RAM cell is never reported as a raw-sample mismatch. */
static int run_probe(twx_machine *machine,
                     const twx_object_probe_cell *cells,
                     size_t cell_count,
                     const twx_object_probe_av_anchor *anchors,
                     size_t anchor_count)
{
    const twx_input input = {false, false, false, false, false, false, false};
    uint8_t ram[RAM_SIZE];
    uint8_t expected[RAM_SIZE];
    uint64_t now = 0u;
    unsigned chunk;
    size_t index;

    for (chunk = 0u; chunk < MAX_CHUNKS; chunk++) {
        twx_output_buffers output = {&captured[(size_t)now],
                                     CHUNK_COLOR_CLOCKS,
                                     CAPTURE_CHANNELS};
        twx_advance_result result;
        twx_status status;

        memset(&result, 0, sizeof(result));
        status = twx_machine_advance(machine, &input, CHUNK_COLOR_CLOCKS,
                                     &output, &result);
        if (status != TWX_OK) {
            (void)fprintf(stderr, "HARNESS_FAILURE: advance status %d\n",
                          (int)status);
            return 1;
        }
        if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
            return fail("ORACLE_MISMATCH: unsupported stop");
        }
        if (result.requested_color_clocks != CHUNK_COLOR_CLOCKS ||
            result.consumed_color_clocks != CHUNK_COLOR_CLOCKS ||
            result.guest_color_clock_after != now + CHUNK_COLOR_CLOCKS ||
            result.valid_channels != CAPTURE_CHANNELS ||
            result.samples_written != CHUNK_COLOR_CLOCKS) {
            return fail("HARNESS_FAILURE: bounded advance or capture extent differs from the request");
        }
        now += CHUNK_COLOR_CLOCKS;
        if (twx_machine_read_riot_ram(machine, 0u, ram, RAM_SIZE) != TWX_OK) {
            return fail("HARNESS_FAILURE: RIOT RAM read refused");
        }
        if (ram[TWX_OBJECT_PROBE_MARKER_OFFSET] ==
            TWX_OBJECT_PROBE_MARKER_VALUE) {
            break;
        }
    }
    if (chunk == MAX_CHUNKS) {
        return fail("ORACLE_MISMATCH: no progress");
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
    for (index = 0u; index < anchor_count; index++) {
        const twx_av_sample *sample;

        if (anchors[index].guest_clock >= now) {
            return fail("HARNESS_FAILURE: raw A/V anchor lies beyond the observed span");
        }
        sample = &captured[(size_t)anchors[index].guest_clock];
        if (sample->color_code != anchors[index].color_code ||
            sample->video_flags != anchors[index].video_flags) {
            (void)fprintf(stderr,
                          "ORACLE_MISMATCH: raw sample clock=%llu expected color=0x%02x flags=0x%02x actual color=0x%02x flags=0x%02x\n",
                          (unsigned long long)anchors[index].guest_clock,
                          (unsigned)anchors[index].color_code,
                          (unsigned)anchors[index].video_flags,
                          (unsigned)sample->color_code,
                          (unsigned)sample->video_flags);
            return 1;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    uint8_t image[IMAGE_SIZE];
    twx_object_probe_cell cells[sizeof(twx_object_probe_cells) /
                                sizeof(twx_object_probe_cells[0])];
    twx_object_probe_av_anchor anchors[sizeof(twx_object_probe_av_anchors) /
                                       sizeof(twx_object_probe_av_anchors[0])];
    twx_machine *machine = NULL;
    const char *control = NULL;
    int rc;

    if (argc == 4 && strcmp(argv[2], "--control") == 0) {
        control = argv[3];
    } else if (argc != 2) {
        return fail("usage: twx_object_probe_consumer <image> [--control NAME]");
    }
    memcpy(cells, twx_object_probe_cells, sizeof(cells));
    memcpy(anchors, twx_object_probe_av_anchors, sizeof(anchors));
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
        } else if (strcmp(control, "wrong-sample") == 0) {
            /* One expected raw A/V color code is flipped. */
            anchors[0].color_code ^= 0x01u;
        } else {
            return fail("usage: unknown control");
        }
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK ||
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   IMAGE_SIZE) != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("HARNESS_FAILURE: machine setup failed");
    }
    rc = run_probe(machine, cells, sizeof(cells) / sizeof(cells[0]), anchors,
                   sizeof(anchors) / sizeof(anchors[0]));
    if (rc == 0 && TWX_OBJECT_PROBE_RESET_REPEAT) {
        if (twx_machine_reset(machine) != TWX_OK) {
            rc = fail("HARNESS_FAILURE: reset refused");
        } else {
            rc = run_probe(machine, cells, sizeof(cells) / sizeof(cells[0]),
                           anchors, sizeof(anchors) / sizeof(anchors[0]));
        }
    }
    twx_machine_destroy(machine);
    if (rc != 0) {
        return 1;
    }
    (void)printf("OBJECT_PROBE_PASS\n");
    return 0;
}
