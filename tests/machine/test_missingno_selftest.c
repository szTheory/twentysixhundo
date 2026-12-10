/* Differential runner for the admitted missingno Atari 2600 self-tests.
 *
 * The admission stage (scripts/missingno-admission.cmake) assembles the
 * committed RAM-verdict self-tests into exactly 4096-byte images and writes a
 * runtime manifest. This runner reads that manifest, verifies each image
 * digest, loads the image as an unbanked 4 KiB cartridge into a fresh NTSC
 * Color machine, resets, and advances bounded guest time with a fixed
 * all-released input. Each self-test computes its own verdict in RIOT RAM:
 * offset 0 ($80) is $A5 pass or $5A fail; on fail $81/$82/$83 carry the
 * sub-check code and the observed/expected bytes.
 *
 * The ROM is the oracle. This runner never tunes an expectation and never
 * treats a screenshot, timeout or budget exhaustion as a pass.
 *
 * A closed `--control NAME` selector drives the named negative controls:
 *   wrong-verdict     one image must fail its own $A5 verdict
 *   missing-image     one manifest entry names an absent image
 *   bad-digest        one manifest digest is perturbed
 *   no-progress       one image entry loops without writing a verdict
 *   unsupported-stop  one image entry starts with a refused opcode
 */
#include <twentysixhundo/twentysixhundo.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Provided by the linked core archive; declared locally because the native
 * public header intentionally does not expose the digest helper. */
void twx_sha256(const uint8_t *bytes, size_t size, uint8_t digest[32]);

#define MISSINGNO_IMAGE_SIZE 4096u
#define MISSINGNO_CHUNK_CLOCKS 8192u
#define MISSINGNO_MAX_CHUNKS 192u
#define MISSINGNO_MAX_TESTS 64u
#define MISSINGNO_NAME_CAPACITY 128u
#define MISSINGNO_DIGEST_CAPACITY 65u
#define MISSINGNO_PATH_CAPACITY 4096u
#define MISSINGNO_LINE_CAPACITY 8192u

typedef struct missingno_test {
    char name[MISSINGNO_NAME_CAPACITY];
    char digest[MISSINGNO_DIGEST_CAPACITY];
    char path[MISSINGNO_PATH_CAPACITY];
} missingno_test;

static int fail(const char *message)
{
    (void)fprintf(stderr, "%s\n", message);
    return 1;
}

static int read_image(const char *path, uint8_t image[MISSINGNO_IMAGE_SIZE])
{
    FILE *file;
    size_t count;
    int trailing;

    file = fopen(path, "rb");
    if (file == NULL) {
        return 0;
    }
    count = fread(image, 1u, MISSINGNO_IMAGE_SIZE, file);
    trailing = fgetc(file);
    if (fclose(file) != 0) {
        return 0;
    }
    return count == MISSINGNO_IMAGE_SIZE && trailing == EOF;
}

static void format_digest(const uint8_t digest[32],
                          char hex[MISSINGNO_DIGEST_CAPACITY])
{
    static const char digits[] = "0123456789abcdef";
    size_t index;

    for (index = 0u; index < 32u; index++) {
        hex[index * 2u] = digits[(digest[index] >> 4u) & 0x0fu];
        hex[index * 2u + 1u] = digits[digest[index] & 0x0fu];
    }
    hex[64] = '\0';
}

static int parse_manifest(const char *path,
                          missingno_test tests[MISSINGNO_MAX_TESTS],
                          size_t *out_count,
                          size_t *out_selected)
{
    char line[MISSINGNO_LINE_CAPACITY];
    FILE *file;
    size_t count = 0u;
    size_t selected = 0u;

    file = fopen(path, "r");
    if (file == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char name[MISSINGNO_NAME_CAPACITY];
        char digest[MISSINGNO_DIGEST_CAPACITY];
        char image_path[MISSINGNO_PATH_CAPACITY];
        unsigned declared = 0u;

        /* The image path is the final field and is read to end of line, so a
         * build or work directory containing spaces survives unchanged. */
        if (sscanf(line, "selected %u", &declared) == 1) {
            selected = (size_t)declared;
        } else if (sscanf(line, "test %127s %64s %4095[^\n]", name, digest,
                          image_path) == 3) {
            if (count >= MISSINGNO_MAX_TESTS) {
                (void)fclose(file);
                return 0;
            }
            (void)snprintf(tests[count].name, sizeof(tests[count].name), "%s",
                           name);
            (void)snprintf(tests[count].digest, sizeof(tests[count].digest),
                           "%s", digest);
            (void)snprintf(tests[count].path, sizeof(tests[count].path), "%s",
                           image_path);
            count++;
        }
    }
    if (fclose(file) != 0) {
        return 0;
    }
    *out_count = count;
    *out_selected = selected;
    return count > 0u && count == selected;
}

static int run_test(const missingno_test *test, int wrong_verdict,
                    const uint8_t *preloaded)
{
    uint8_t image[MISSINGNO_IMAGE_SIZE];
    uint8_t ram[128];
    uint8_t digest[32];
    char actual_hex[MISSINGNO_DIGEST_CAPACITY];
    const twx_input input = {false, false, false, false, false, false, false};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_machine *machine = NULL;
    uint8_t expected_magic = 0xa5u;
    size_t chunk;

    if (preloaded != NULL) {
        (void)memcpy(image, preloaded, MISSINGNO_IMAGE_SIZE);
    } else if (!read_image(test->path, image)) {
        return fail("CONTENT_INPUT_FAILURE: missingno image missing");
    }
    twx_sha256(image, MISSINGNO_IMAGE_SIZE, digest);
    format_digest(digest, actual_hex);
    if (strcmp(actual_hex, test->digest) != 0) {
        return fail("CONTENT_INPUT_FAILURE: missingno image digest");
    }

    if (wrong_verdict) {
        expected_magic = 0x5au;
    }

    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK ||
        machine == NULL) {
        twx_machine_destroy(machine);
        return fail("HARNESS_FAILURE: missingno machine creation failed");
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   MISSINGNO_IMAGE_SIZE) != TWX_OK ||
        twx_machine_reset(machine) != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("HARNESS_FAILURE: missingno load/reset failed");
    }

    for (chunk = 0u; chunk < MISSINGNO_MAX_CHUNKS; chunk++) {
        twx_advance_result result;

        if (twx_machine_advance(machine, &input, MISSINGNO_CHUNK_CLOCKS,
                                &output, &result) != TWX_OK) {
            twx_machine_destroy(machine);
            return fail("HARNESS_FAILURE: missingno advance refused");
        }
        if (result.stop_reason == TWX_STOP_UNSUPPORTED_EXECUTION) {
            twx_machine_destroy(machine);
            return fail("ORACLE_MISMATCH: unsupported stop");
        }
        if (result.stop_reason == TWX_STOP_GUEST_FAULT) {
            twx_machine_destroy(machine);
            return fail("ORACLE_MISMATCH: guest fault");
        }
        if (result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
            twx_machine_destroy(machine);
            return fail("ORACLE_MISMATCH: unsupported stop");
        }
        if (twx_machine_read_riot_ram(machine, 0u, ram, sizeof(ram)) != TWX_OK) {
            twx_machine_destroy(machine);
            return fail("HARNESS_FAILURE: missingno RAM read refused");
        }
        if (ram[0] == expected_magic) {
            twx_machine_destroy(machine);
            return 0;
        }
        if (ram[0] == 0x5au) {
            (void)fprintf(stderr,
                          "MISSINGNO_ROM_FAIL %s code=%02x observed=%02x expected=%02x\n",
                          test->name, (unsigned)ram[1], (unsigned)ram[2],
                          (unsigned)ram[3]);
            twx_machine_destroy(machine);
            return 1;
        }
        if (ram[0] == 0xa5u && expected_magic != 0xa5u) {
            twx_machine_destroy(machine);
            return fail("ORACLE_MISMATCH: missingno verdict");
        }
    }
    twx_machine_destroy(machine);
    return fail("ORACLE_MISMATCH: no progress");
}

/* Load one image for the no-progress and unsupported-stop controls. The
 * caller patches it and rewrites the expected digest so the digest gate is
 * not what fires. */
static int load_control_image(const missingno_test *test, uint8_t *patched)
{
    return read_image(test->path, patched);
}

int main(int argc, char **argv)
{
    missingno_test tests[MISSINGNO_MAX_TESTS];
    const char *control = NULL;
    const char *manifest_path;
    size_t count = 0u;
    size_t selected = 0u;
    size_t index;

    if (argc == 3 && strcmp(argv[1], "--control") == 0) {
        control = argv[2];
        if (strcmp(control, "wrong-verdict") != 0 &&
            strcmp(control, "missing-image") != 0 &&
            strcmp(control, "bad-digest") != 0 &&
            strcmp(control, "no-progress") != 0 &&
            strcmp(control, "unsupported-stop") != 0) {
            return fail("HARNESS_FAILURE: unknown missingno control");
        }
    } else if (argc != 1) {
        return fail("HARNESS_FAILURE: usage: missingno_selftest [--control NAME]");
    }

    manifest_path = getenv("TWX_MISSINGNO_MANIFEST");
    if (manifest_path == NULL || manifest_path[0] == '\0') {
        return fail("HARNESS_FAILURE: TWX_MISSINGNO_MANIFEST is required");
    }
    if (!parse_manifest(manifest_path, tests, &count, &selected)) {
        return fail("CONTENT_INPUT_FAILURE: missingno runtime manifest invalid");
    }

    for (index = 0u; index < count; index++) {
        const uint8_t *preloaded = NULL;
        uint8_t patched[MISSINGNO_IMAGE_SIZE];
        int wrong_verdict = 0;

        if (control != NULL && index == 0u) {
            if (strcmp(control, "missing-image") == 0) {
                (void)snprintf(tests[index].path, sizeof(tests[index].path),
                               "%s.missing", tests[index].path);
            } else if (strcmp(control, "bad-digest") == 0) {
                tests[index].digest[0] =
                    tests[index].digest[0] == '0' ? '1' : '0';
            } else if (strcmp(control, "wrong-verdict") == 0) {
                wrong_verdict = 1;
            } else if (strcmp(control, "no-progress") == 0) {
                if (!load_control_image(&tests[index], patched)) {
                    return fail("CONTENT_INPUT_FAILURE: missingno image missing");
                }
                patched[0] = 0x4cu; /* JMP $F000: the entry loops forever. */
                patched[1] = 0x00u;
                patched[2] = 0xf0u;
                {
                    uint8_t digest[32];
                    twx_sha256(patched, MISSINGNO_IMAGE_SIZE, digest);
                    format_digest(digest, tests[index].digest);
                }
                preloaded = patched;
            } else if (strcmp(control, "unsupported-stop") == 0) {
                if (!load_control_image(&tests[index], patched)) {
                    return fail("CONTENT_INPUT_FAILURE: missingno image missing");
                }
                patched[0] = 0x02u; /* Refused by the CPU at the entry point. */
                {
                    uint8_t digest[32];
                    twx_sha256(patched, MISSINGNO_IMAGE_SIZE, digest);
                    format_digest(digest, tests[index].digest);
                }
                preloaded = patched;
            }
        }
        if (run_test(&tests[index], wrong_verdict, preloaded) != 0) {
            return 1;
        }
    }

    (void)printf("MISSINGNO_SELFTEST_PASS tests=%zu selected=%zu\n", count,
                 selected);
    return 0;
}
