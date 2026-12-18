/* EFF-02: deterministic work counters under a dated per-workload ratchet.
 *
 * The probe builds the authored frame-probe guest, creates the NTSC color
 * machine and runs exactly 600 frames of 262 lines by 228 color clocks with no
 * capture. The three counters come from twx_test_work_query, which reads only
 * existing deterministic machine state: the consumed color clock, the CPU
 * cycle count and the test-only bus-access counter. No host clock, wall time
 * or allocation participates.
 *
 * Modes:
 *   <baseline>                     positive lane: run, parse the tracked
 *                                  baseline, require current <= baseline for
 *                                  every counter, print WORK_RATCHET_PASS.
 *   --observe                      bootstrap: run and print the measured
 *                                  counters without opening any baseline.
 *   --control raise <baseline>     run and parse, then raise the recorded bus
 *                                  count by one in memory and require the same
 *                                  comparison to reject it.
 *   --control refuse               require the strict parser and the file
 *                                  loader to refuse every malformed baseline
 *                                  with its named diagnostic.
 *
 * Missing private instrumentation is an assertion failure, not a build or
 * unresolved-symbol failure: no fake counter values are ever reported. The
 * machine is destroyed on every pass and failure path. */

#include "internal/twx_internal.h"
#include "diagnostic_recipe_internal.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TWX_TEST_WORK_COUNTERS
#define TWX_RATCHET_FRAMES 600u
#define TWX_RATCHET_LINES 262u
#define TWX_RATCHET_LINE_CLOCKS 228u
#define TWX_RATCHET_COLOR_CLOCKS UINT64_C(35841600)
#define TWX_RATCHET_CPU_CYCLES UINT64_C(11947200)
#define TWX_RATCHET_LINE_MAX 256u
#define TWX_RATCHET_READ_MAX 8192u

static const char *detail;

typedef struct twx_ratchet_row {
    uint64_t color_clocks;
    uint64_t cpu_cycles;
    uint64_t bus_accesses;
} twx_ratchet_row;

static const char diagnostic_absent_text[] =
    "WORK_RATCHET_FAIL: baseline text is absent";
static const char diagnostic_line_too_long[] =
    "WORK_RATCHET_FAIL: baseline line exceeds 256 bytes";
static const char diagnostic_field_count[] =
    "WORK_RATCHET_FAIL: baseline row has the wrong field count";
static const char diagnostic_non_numeric[] =
    "WORK_RATCHET_FAIL: baseline value is not numeric";
static const char diagnostic_duplicate[] =
    "WORK_RATCHET_FAIL: duplicate workload row frame_probe_600";
static const char diagnostic_unknown_workload[] =
    "WORK_RATCHET_FAIL: unknown workload row";
static const char diagnostic_missing_row[] =
    "WORK_RATCHET_FAIL: missing frame_probe_600 row";
static const char diagnostic_missing_file[] =
    "WORK_RATCHET_FAIL: baseline file is missing";
static const char diagnostic_unreadable[] =
    "WORK_RATCHET_FAIL: baseline file cannot be read";
static const char diagnostic_too_large[] =
    "WORK_RATCHET_FAIL: baseline file exceeds the read buffer";

/* Digits only, with an overflow check. An empty field is not numeric. */
static bool parse_ratchet_value(const char *text, size_t length,
                                uint64_t *value)
{
    uint64_t result = 0u;
    size_t index;

    if (text == NULL || value == NULL || length == 0u) {
        return false;
    }
    for (index = 0u; index < length; ++index) {
        unsigned digit;

        if (text[index] < '0' || text[index] > '9') {
            return false;
        }
        digit = (unsigned)(text[index] - '0');
        if (result > (UINT64_MAX - (uint64_t)digit) / 10u) {
            return false;
        }
        result = result * 10u + (uint64_t)digit;
    }
    *value = result;
    return true;
}

/* Strict parser over untrusted repository text. Comment lines start with '#';
 * blank lines are skipped. Every other line must carry exactly four
 * tab-separated fields, name the frame_probe_600 workload once, and hold
 * digits-only values. Returns NULL on success, otherwise a fixed named
 * diagnostic literal. The input is never echoed in a diagnostic. */
static const char *parse_ratchet_text(const char *text, size_t length,
                                      twx_ratchet_row *row)
{
    static const char workload[] = "frame_probe_600";
    const size_t workload_length = sizeof workload - 1u;
    size_t offset = 0u;
    bool found = false;

    if (text == NULL || row == NULL) {
        return diagnostic_absent_text;
    }
    while (offset < length) {
        size_t end = offset;
        size_t line_length;
        size_t field_start = 0u;
        size_t field_count = 0u;
        const char *fields[4];
        size_t field_lengths[4];
        size_t index;

        while (end < length && text[end] != '\n') {
            end++;
        }
        line_length = end - offset;
        if (line_length > 0u && text[offset + line_length - 1u] == '\r') {
            line_length--;
        }
        if (line_length > (size_t)TWX_RATCHET_LINE_MAX) {
            return diagnostic_line_too_long;
        }
        if (line_length > 0u && text[offset] != '#') {
            for (index = 0u; index <= line_length; ++index) {
                if (index == line_length || text[offset + index] == '\t') {
                    if (field_count == 4u) {
                        return diagnostic_field_count;
                    }
                    fields[field_count] = text + offset + field_start;
                    field_lengths[field_count] = index - field_start;
                    field_count++;
                    field_start = index + 1u;
                }
            }
            if (field_count != 4u) {
                return diagnostic_field_count;
            }
            if (field_lengths[0] != workload_length ||
                memcmp(fields[0], workload, workload_length) != 0) {
                return diagnostic_unknown_workload;
            }
            {
                twx_ratchet_row parsed;

                if (!parse_ratchet_value(fields[1], field_lengths[1],
                                         &parsed.color_clocks) ||
                    !parse_ratchet_value(fields[2], field_lengths[2],
                                         &parsed.cpu_cycles) ||
                    !parse_ratchet_value(fields[3], field_lengths[3],
                                         &parsed.bus_accesses)) {
                    return diagnostic_non_numeric;
                }
                if (found) {
                    return diagnostic_duplicate;
                }
                *row = parsed;
                found = true;
            }
        }
        offset = end + 1u;
    }
    if (!found) {
        return diagnostic_missing_row;
    }
    return NULL;
}

/* Reads the whole baseline into a bounded buffer and parses it. A missing,
 * unreadable or oversized file is refused with its named diagnostic. */
static const char *load_ratchet_file(const char *path, twx_ratchet_row *row)
{
    char buffer[TWX_RATCHET_READ_MAX];
    FILE *file;
    size_t count;

    if (path == NULL) {
        return diagnostic_missing_file;
    }
    file = fopen(path, "rb");
    if (file == NULL) {
        return diagnostic_missing_file;
    }
    count = fread(buffer, 1u, sizeof buffer, file);
    if (ferror(file)) {
        (void)fclose(file);
        return diagnostic_unreadable;
    }
    if (count == sizeof buffer && fgetc(file) != EOF) {
        (void)fclose(file);
        return diagnostic_too_large;
    }
    if (fclose(file) != 0) {
        return diagnostic_unreadable;
    }
    return parse_ratchet_text(buffer, count, row);
}

/* One fixed workload: 600 frames of 262 lines by 228 color clocks, no capture,
 * fixed neutral inputs. The machine is destroyed on every path. */
static bool run_workload(twx_test_work_stats *stats)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    twx_machine *machine = NULL;
    twx_input input;
    unsigned frame;
    unsigned line;
    bool ok = false;

    if (twx_fixture_build_frame_probe(image, sizeof image) != sizeof image) {
        detail = "frame-probe fixture build";
        goto cleanup;
    }
    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        detail = "machine create";
        goto cleanup;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof image) != TWX_OK) {
        detail = "cartridge load";
        goto cleanup;
    }
    memset(&input, 0, sizeof input);
    for (frame = 0u; frame < TWX_RATCHET_FRAMES; ++frame) {
        for (line = 0u; line < TWX_RATCHET_LINES; ++line) {
            twx_output_buffers output;
            twx_advance_result result;

            memset(&output, 0, sizeof output);
            if (twx_machine_advance(machine, &input,
                                    (uint64_t)TWX_RATCHET_LINE_CLOCKS,
                                    &output, &result) != TWX_OK ||
                result.stop_reason != TWX_STOP_BUDGET_EXHAUSTED) {
                detail = "600-frame advance window";
                goto cleanup;
            }
        }
    }
    *stats = twx_test_work_query(machine);
    ok = true;
cleanup:
    twx_machine_destroy(machine);
    return ok;
}

/* The ratchet comparison: current <= baseline for every counter, so an
 * improvement passes and any growth fails with a named diagnostic. */
static bool compare_workload(const twx_test_work_stats *current,
                             const twx_ratchet_row *baseline)
{
    bool ok = true;

    if (current->color_clocks > baseline->color_clocks) {
        printf("WORK_RATCHET_FAIL: workload=frame_probe_600 "
               "counter=color_clocks current=%llu baseline=%llu\n",
               (unsigned long long)current->color_clocks,
               (unsigned long long)baseline->color_clocks);
        ok = false;
    }
    if (current->cpu_cycles > baseline->cpu_cycles) {
        printf("WORK_RATCHET_FAIL: workload=frame_probe_600 "
               "counter=cpu_cycles current=%llu baseline=%llu\n",
               (unsigned long long)current->cpu_cycles,
               (unsigned long long)baseline->cpu_cycles);
        ok = false;
    }
    if (current->bus_accesses > baseline->bus_accesses) {
        printf("WORK_RATCHET_FAIL: workload=frame_probe_600 "
               "counter=bus_accesses current=%llu baseline=%llu\n",
               (unsigned long long)current->bus_accesses,
               (unsigned long long)baseline->bus_accesses);
        ok = false;
    }
    return ok;
}

static void report_failure(const char *lane, const char *reason)
{
    printf("WORK_RATCHET_FAIL: %s\n", reason);
    printf("not ok 1 - %s\n# %s\n", lane, reason);
}

static int probe_ratchet(const char *path)
{
    twx_test_work_stats stats;
    twx_ratchet_row baseline;
    const char *failure;

    if (!run_workload(&stats)) {
        report_failure("work_ratchet", detail);
        return 1;
    }
    if (stats.color_clocks != TWX_RATCHET_COLOR_CLOCKS) {
        report_failure("work_ratchet", "color clock extent is not 35841600");
        return 1;
    }
    if (stats.cpu_cycles != TWX_RATCHET_CPU_CYCLES) {
        report_failure("work_ratchet", "cpu cycle extent is not 11947200");
        return 1;
    }
    {
        /* The accessor reads only machine state and never dereferences NULL. */
        twx_test_work_stats zero = twx_test_work_query(NULL);

        if (zero.color_clocks != 0u || zero.cpu_cycles != 0u ||
            zero.bus_accesses != 0u) {
            report_failure("work_ratchet", "NULL machine query is not zero");
            return 1;
        }
    }
    failure = load_ratchet_file(path, &baseline);
    if (failure != NULL) {
        report_failure("work_ratchet", failure);
        return 1;
    }
    if (!compare_workload(&stats, &baseline)) {
        report_failure("work_ratchet", "a counter exceeds its recorded ratchet");
        return 1;
    }
    printf("WORK_RATCHET_PASS: workload=frame_probe_600 color_clocks=%llu "
           "cpu_cycles=%llu bus_accesses=%llu\n",
           (unsigned long long)stats.color_clocks,
           (unsigned long long)stats.cpu_cycles,
           (unsigned long long)stats.bus_accesses);
    puts("ok 1 - work_ratchet");
    return 0;
}

static int probe_observe(void)
{
    twx_test_work_stats stats;

    if (!run_workload(&stats)) {
        report_failure("work_ratchet_observe", detail);
        return 1;
    }
    printf("WORK_RATCHET_OBSERVE: workload=frame_probe_600 color_clocks=%llu "
           "cpu_cycles=%llu bus_accesses=%llu\n",
           (unsigned long long)stats.color_clocks,
           (unsigned long long)stats.cpu_cycles,
           (unsigned long long)stats.bus_accesses);
    puts("ok 1 - work_ratchet_observe");
    return 0;
}

static int probe_raise(const char *path)
{
    twx_test_work_stats stats;
    twx_test_work_stats raised;
    twx_ratchet_row baseline;
    const char *failure;

    if (!run_workload(&stats)) {
        report_failure("work_ratchet_raise", detail);
        return 1;
    }
    failure = load_ratchet_file(path, &baseline);
    if (failure != NULL) {
        report_failure("work_ratchet_raise", failure);
        return 1;
    }
    /* The unchanged workload must still pass, so the raise control proves the
     * comparison and not an already-broken baseline. */
    if (!compare_workload(&stats, &baseline)) {
        report_failure("work_ratchet_raise",
                       "the unchanged workload does not pass its ratchet");
        return 1;
    }
    /* Raise the recorded bus count by one in memory. Anchoring the control to
     * the baseline keeps it non-vacuous even after a genuine improvement moves
     * the measured value below the recorded one. */
    raised = stats;
    raised.bus_accesses = baseline.bus_accesses + 1u;
    if (raised.bus_accesses <= baseline.bus_accesses) {
        report_failure("work_ratchet_raise", "the bus count cannot be raised");
        return 1;
    }
    if (compare_workload(&raised, &baseline)) {
        report_failure("work_ratchet_raise", "the raised bus count was accepted");
        return 1;
    }
    puts("WORK_RATCHET_RAISE_PASS");
    puts("ok 1 - work_ratchet_raise");
    return 0;
}

static bool expect_refusal(const char *name, const char *text, size_t length,
                           const char *expected, unsigned *checked)
{
    twx_ratchet_row row;
    const char *failure = parse_ratchet_text(text, length, &row);

    if (failure == NULL) {
        printf("not ok 1 - work_ratchet_refuse\n# case %s was accepted\n",
               name);
        return false;
    }
    if (strcmp(failure, expected) != 0) {
        printf("not ok 1 - work_ratchet_refuse\n# case %s reported: %s\n",
               name, failure);
        return false;
    }
    (*checked)++;
    return true;
}

static int probe_refuse(void)
{
    static const char wrong_field_count[] =
        "frame_probe_600\t35841600\t11947200\n";
    static const char non_numeric[] =
        "frame_probe_600\t35841600\t12x\t0\n";
    static const char duplicate[] =
        "frame_probe_600\t35841600\t11947200\t0\n"
        "frame_probe_600\t35841600\t11947200\t0\n";
    static const char unknown_workload[] =
        "other_probe\t35841600\t11947200\t0\n";
    static const char missing_row[] =
        "# work-ratchet v1\n# date: 2026-12-17\n";
    char long_line[TWX_RATCHET_LINE_MAX + 44u];
    unsigned checked = 0u;
    twx_ratchet_row row;
    const char *failure;

    memset(long_line, 'x', sizeof long_line - 1u);
    long_line[sizeof long_line - 1u] = '\0';
    if (!expect_refusal("long_line", long_line, sizeof long_line - 1u,
                        diagnostic_line_too_long, &checked) ||
        !expect_refusal("wrong_field_count", wrong_field_count,
                        sizeof wrong_field_count - 1u, diagnostic_field_count,
                        &checked) ||
        !expect_refusal("non_numeric", non_numeric,
                        sizeof non_numeric - 1u, diagnostic_non_numeric,
                        &checked) ||
        !expect_refusal("duplicate", duplicate, sizeof duplicate - 1u,
                        diagnostic_duplicate, &checked) ||
        !expect_refusal("unknown_workload", unknown_workload,
                        sizeof unknown_workload - 1u,
                        diagnostic_unknown_workload, &checked) ||
        !expect_refusal("missing_row", missing_row,
                        sizeof missing_row - 1u, diagnostic_missing_row,
                        &checked)) {
        return 1;
    }
    /* The loader must refuse a nonexistent path under the build directory with
     * the missing-file diagnostic. */
    failure = load_ratchet_file("work-ratchet-refuse-missing.txt", &row);
    if (failure == NULL || strcmp(failure, diagnostic_missing_file) != 0) {
        printf("not ok 1 - work_ratchet_refuse\n"
               "# missing file reported: %s\n",
               failure == NULL ? "accepted" : failure);
        return 1;
    }
    checked++;
    printf("WORK_RATCHET_REFUSE_PASS: cases=%u\n", checked);
    puts("ok 1 - work_ratchet_refuse");
    return 0;
}
#endif

int main(int argc, char **argv)
{
    puts("TAP version 13\n1..1");
#ifdef TWX_TEST_WORK_COUNTERS
    if (argc == 2 && strcmp(argv[1], "--observe") == 0) {
        return probe_observe();
    }
    if (argc == 2) {
        return probe_ratchet(argv[1]);
    }
    if (argc == 3 && strcmp(argv[1], "--control") == 0 &&
        strcmp(argv[2], "refuse") == 0) {
        return probe_refuse();
    }
    if (argc == 4 && strcmp(argv[1], "--control") == 0 &&
        strcmp(argv[2], "raise") == 0) {
        return probe_raise(argv[3]);
    }
    puts("not ok 1 - work_ratchet\n"
         "# usage: work_ratchet <baseline> | --observe | "
         "--control raise <baseline> | --control refuse");
    return 2;
#else
    (void)argc;
    (void)argv;
    puts("not ok 1 - work_ratchet\n"
         "# missing actual deterministic work counters");
    return 1;
#endif
}
