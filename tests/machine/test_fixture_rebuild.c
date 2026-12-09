#include <twentysixhundo/twentysixhundo.h>

#include "../fixtures/diagnostic_expectations.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PATH_CAPACITY 4096u

enum oracle_result {
    ORACLE_OK = 0,
    ORACLE_INPUT_INVALID = 2,
    ORACLE_MISMATCH = 3
};

static int path(char output[PATH_CAPACITY], const char *dir, const char *name)
{
    int n = snprintf(output, PATH_CAPACITY, "%s/%s", dir, name);
    return n >= 0 && (size_t)n < PATH_CAPACITY;
}

static int read_image(const char *name,
                      uint8_t image[TWX_DIAG_FIXTURE_SIZE])
{
    FILE *file = fopen(name, "rb");
    size_t count;
    int trailing;
    if (file == NULL) return 0;
    count = fread(image, 1u, TWX_DIAG_FIXTURE_SIZE, file);
    trailing = fgetc(file);
    (void)fclose(file);
    return count == TWX_DIAG_FIXTURE_SIZE && trailing == EOF;
}

static enum oracle_result oracle(const char *fixture,
                                 size_t offset,
                                 uint8_t marker,
                                 uint8_t color,
                                 int report_result)
{
    uint8_t image[TWX_DIAG_FIXTURE_SIZE];
    uint8_t actual_marker = 0u;
    twx_av_sample samples[TWX_DIAG_CAPTURE_CLOCKS];
    twx_advance_result result;
    twx_output_buffers output = {
        samples, TWX_DIAG_CAPTURE_CLOCKS, TWX_CAPTURE_VIDEO
    };
    const twx_input input = {false, false, false, false, false, false, false};
    twx_machine *machine = NULL;
    twx_status status;

    if (!read_image(fixture, image)) {
        if (report_result) (void)printf("# ORACLE_INPUT_INVALID: fixture size\n");
        return ORACLE_INPUT_INVALID;
    }
    status = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine);
    if (status != TWX_OK || machine == NULL) goto mismatch;
    status = twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                        image, sizeof(image));
    if (status != TWX_OK || twx_machine_reset(machine) != TWX_OK) goto mismatch;
    status = twx_machine_advance(machine, &input, TWX_DIAG_CAPTURE_CLOCKS,
                                 &output, &result);
    if (status != TWX_OK ||
        result.requested_color_clocks != TWX_DIAG_CAPTURE_CLOCKS ||
        result.consumed_color_clocks != TWX_DIAG_CAPTURE_CLOCKS ||
        result.guest_color_clock_after != TWX_DIAG_CAPTURE_CLOCKS ||
        result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED ||
        result.valid_channels != TWX_CAPTURE_VIDEO ||
        result.samples_written != TWX_DIAG_CAPTURE_CLOCKS ||
        twx_machine_read_riot_ram(machine, offset, &actual_marker, 1u) != TWX_OK) {
        goto mismatch;
    }
    twx_machine_destroy(machine);
    if (actual_marker != marker ||
        samples[TWX_DIAG_RAW_COLOR_SAMPLE].color_code != color ||
        (samples[0u].video_flags & TWX_VIDEO_HBLANK) == 0u ||
        (samples[TWX_DIAG_RAW_COLOR_SAMPLE].video_flags & TWX_VIDEO_HBLANK) != 0u) {
        if (report_result) (void)printf("# ORACLE_MISMATCH: RAM or raw color\n");
        return ORACLE_MISMATCH;
    }
    if (report_result) (void)printf("# ORACLE_OK: RAM and raw color\n");
    return ORACLE_OK;

mismatch:
    if (machine != NULL) twx_machine_destroy(machine);
    if (report_result) (void)printf("# ORACLE_MISMATCH: reset execution\n");
    return ORACLE_MISMATCH;
}

static int write_copy(const char *name, const uint8_t *bytes, size_t size)
{
    FILE *file = fopen(name, "wb");
    size_t count;
    int closed;
    if (file == NULL) return 0;
    count = fwrite(bytes, 1u, size, file);
    closed = fclose(file);
    return count == size && closed == 0;
}

int main(int argc, char **argv)
{
    char mutated[PATH_CAPACITY];
    char short_image[PATH_CAPACITY];
    uint8_t ba[TWX_DIAG_FIXTURE_SIZE], bb[TWX_DIAG_FIXTURE_SIZE];
    uint8_t va[TWX_DIAG_FIXTURE_SIZE], vb[TWX_DIAG_FIXTURE_SIZE];
    uint8_t aa[TWX_DIAG_FIXTURE_SIZE], ab[TWX_DIAG_FIXTURE_SIZE];
    uint8_t ava[TWX_DIAG_FIXTURE_SIZE], avb[TWX_DIAG_FIXTURE_SIZE];
    uint8_t changed[TWX_DIAG_FIXTURE_SIZE];
    int passed = 0;

    (void)printf("1..1\n");
    if (argc != 10 ||
        !read_image(argv[1], ba) || !read_image(argv[2], bb) ||
        !read_image(argv[3], va) || !read_image(argv[4], vb) ||
        !read_image(argv[5], aa) || !read_image(argv[6], ab) ||
        !read_image(argv[7], ava) || !read_image(argv[8], avb) ||
        !path(mutated, argv[9], "mutated.bin") ||
        !path(short_image, argv[9], "short.bin")) goto done;

    if (memcmp(ba, bb, sizeof(ba)) != 0 || memcmp(va, vb, sizeof(va)) != 0 ||
        memcmp(ba, va, sizeof(ba)) == 0 ||
        memcmp(aa, ab, sizeof(aa)) != 0 ||
        memcmp(ava, avb, sizeof(ava)) != 0 ||
        memcmp(aa, ava, sizeof(aa)) == 0 ||
        memcmp(aa, ba, sizeof(aa)) == 0 ||
        ba[0u] != 0xa9u || ba[1u] != TWX_DIAG_BOOT_MARKER ||
        ba[0xffcu] != 0x00u || ba[0xffdu] != 0xf0u ||
        va[0x040u] != 0xa9u || va[0x041u] != TWX_DIAG_VARIANT_MARKER ||
        va[0xffcu] != 0x40u || va[0xffdu] != 0xf0u ||
        aa[0xffcu] != 0x00u || aa[0xffdu] != 0xf0u ||
        ava[0xffcu] != 0x00u || ava[0xffdu] != 0xf2u ||
        oracle(argv[1], TWX_DIAG_BOOT_RAM_OFFSET, TWX_DIAG_BOOT_MARKER,
               TWX_DIAG_BOOT_RAW_COLOR, 0) != ORACLE_OK ||
        oracle(argv[3], TWX_DIAG_VARIANT_RAM_OFFSET, TWX_DIAG_VARIANT_MARKER,
               TWX_DIAG_VARIANT_RAW_COLOR, 0) != ORACLE_OK) goto done;

    memcpy(changed, ba, sizeof(changed));
    changed[1u] ^= 1u;
    if (!write_copy(mutated, changed, sizeof(changed)) ||
        oracle(mutated, TWX_DIAG_BOOT_RAM_OFFSET, TWX_DIAG_BOOT_MARKER,
               TWX_DIAG_BOOT_RAW_COLOR, 0) != ORACLE_MISMATCH ||
        !write_copy(short_image, ba, 128u) ||
        oracle(short_image, TWX_DIAG_BOOT_RAM_OFFSET, TWX_DIAG_BOOT_MARKER,
               TWX_DIAG_BOOT_RAW_COLOR, 0) != ORACLE_INPUT_INVALID) goto done;
    passed = 1;

done:
    if (passed) {
        (void)printf("ok 1 - fixture_rebuild pins boot and audio variants\n");
        return 0;
    }
    (void)printf("not ok 1 - fixture_rebuild pins boot and audio variants\n");
    (void)printf("# expected deterministic variants, guest behavior, and negative controls\n");
    return 1;
}
