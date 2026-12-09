/* Positive and negative cases for the bounded SST line reader. All lines are project-authored. */
#include "sst_json.h"

#include <stdio.h>
#include <string.h>

#define STATE_A "\"pc\": 1000, \"s\": 253, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": 36"
#define STATE_B "\"pc\": 1001, \"s\": 253, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": 36"
#define NAME "\"name\": \"ea 00 00\""
#define CYC2 "\"cycles\": [[1000, 234, \"read\"], [1001, 0, \"read\"]]"

typedef struct reader_case {
    const char *label;
    const char *text;
    sst_parse_status expected;
} reader_case;

static const reader_case cases[] = {
    {"nop-two-cycle", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": [[1000, 234], [1001, 0]]}, \"final\": {" STATE_B ", \"ram\": [[1000, 234]]}, " CYC2 "}", SST_PARSE_OK},
    {"brk-seven-cycle-write",
     "{\"name\": \"00 00 00\", \"initial\": {" STATE_A ", \"ram\": [[1000, 0]]}, \"final\": {" STATE_B ", \"ram\": [[1000, 0]]}, "
     "\"cycles\": [[1000, 0, \"read\"], [1001, 0, \"read\"], [509, 3, \"write\"], [508, 233, \"write\"], [507, 36, \"write\"], [65534, 1, \"read\"], [65535, 2, \"read\"]]}",
     SST_PARSE_OK},
    {"keys-reordered", "{" CYC2 ", \"final\": {\"ram\": [], \"p\": 36, \"y\": 3, \"x\": 2, \"a\": 1, \"s\": 253, \"pc\": 1001}, \"initial\": {\"ram\": [], " STATE_A "}, " NAME "}", SST_PARSE_OK},
    {"trailing-comma", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "},", SST_PARSE_OK},
    {"trailing-comma-newline", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "},  \r\n", SST_PARSE_OK},
    {"final-element-newline", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}\n", SST_PARSE_OK},
    {"control-byte-in-string", "{\"name\": \"ea\t00 00\", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SYNTAX},
    {"high-byte", "{\"name\": \"ea 00 \xc3\xa9\", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SYNTAX},
    {"backslash-escape", "{\"name\": \"ea\\u0020\", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SYNTAX},
    {"pc-65536", "{" NAME ", \"initial\": {\"pc\": 65536, \"s\": 253, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": 36, \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_RANGE},
    {"byte-256", "{" NAME ", \"initial\": {\"pc\": 1000, \"s\": 253, \"a\": 256, \"x\": 2, \"y\": 3, \"p\": 36, \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_RANGE},
    {"negative-number", "{" NAME ", \"initial\": {\"pc\": 1000, \"s\": -1, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": 36, \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SYNTAX},
    {"six-digit-number", "{" NAME ", \"initial\": {\"pc\": 100000, \"s\": 253, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": 36, \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_RANGE},
    {"fraction-number", "{" NAME ", \"initial\": {\"pc\": 1000.5, \"s\": 253, \"a\": 1, \"x\": 2, \"y\": 3, \"p\": 36, \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SYNTAX},
    {"missing-final", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": []}, " CYC2 "}", SST_PARSE_SCHEMA},
    {"missing-state-key", "{" NAME ", \"initial\": {\"pc\": 1000, \"s\": 253, \"a\": 1, \"x\": 2, \"y\": 3, \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SCHEMA},
    {"duplicate-initial", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": []}, \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SCHEMA},
    {"unknown-key", "{" NAME ", \"extra\": 1, \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SCHEMA},
    {"cycle-kind-fetch", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, \"cycles\": [[1000, 234, \"fetch\"]]}", SST_PARSE_SCHEMA},
    {"name-uppercase-hex", "{\"name\": \"EA 00 00\", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SCHEMA},
    {"truncated-line", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": [[1000, 2", SST_PARSE_SYNTAX},
    {"trailing-garbage", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": []}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "} x", SST_PARSE_SYNTAX},
    {"too-deep", "{" NAME ", \"initial\": {" STATE_A ", \"ram\": [[[1]]]}, \"final\": {" STATE_B ", \"ram\": []}, " CYC2 "}", SST_PARSE_SYNTAX},
};

static char big[SST_MAX_LINE + 64u];

static int check(const char *label, sst_parse_status got, sst_parse_status want)
{
    if (got != want) {
        printf("ORACLE_MISMATCH reader case=%s expected=%s actual=%s\n", label,
               sst_parse_status_name(want), sst_parse_status_name(got));
        return 1;
    }
    return 0;
}

static size_t build_counted(size_t ram_entries, size_t cycle_entries)
{
    size_t n = 0;
    size_t i;
    n += (size_t)snprintf(big + n, sizeof big - n, "{" NAME ", \"initial\": {" STATE_A ", \"ram\": [");
    for (i = 0; i < ram_entries; i++) {
        n += (size_t)snprintf(big + n, sizeof big - n, "%s[%zu, 1]", i ? ", " : "", 1000u + i);
    }
    n += (size_t)snprintf(big + n, sizeof big - n, "]}, \"final\": {" STATE_B ", \"ram\": []}, \"cycles\": [");
    for (i = 0; i < cycle_entries; i++) {
        n += (size_t)snprintf(big + n, sizeof big - n, "%s[%zu, 1, \"read\"]", i ? ", " : "", 1000u + i);
    }
    n += (size_t)snprintf(big + n, sizeof big - n, "]}");
    return n;
}

int main(int argc, char **argv)
{
    size_t i;
    unsigned executed = 0;
    int failures = 0;
    sst_test test;
    size_t n;

    if (argc == 2 && strcmp(argv[1], "--wrong-status") == 0) {
        sst_parse_status got = sst_parse_test_line(cases[0].text, strlen(cases[0].text), &test);
        /* Deliberately wrong expectation: a valid line is not a RANGE error. */
        return check("wrong-status-control", got, SST_PARSE_RANGE);
    }

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        failures += check(cases[i].label, sst_parse_test_line(cases[i].text, strlen(cases[i].text), &test), cases[i].expected);
        executed++;
    }

    /* Parsed field values for the BRK-shaped line. */
    if (check("brk-fields", sst_parse_test_line(cases[1].text, strlen(cases[1].text), &test), SST_PARSE_OK) == 0) {
        if (test.name_bytes[0] != 0u || test.cycle_count != 7u || test.cycles[2].is_write != 1u
            || test.cycles[2].address != 509u || test.cycles[6].address != 65535u
            || test.initial.pc != 1000u || test.final_state.pc != 1001u || test.initial.p != 36u
            || test.initial.ram_count != 1u) {
            printf("ORACLE_MISMATCH reader case=brk-fields value\n");
            failures++;
        }
    } else {
        failures++;
    }
    executed++;

    /* Bounds exactly at and one past the limits. */
    n = build_counted(SST_MAX_RAM, SST_MAX_CYCLES);
    failures += check("bounds-at-limit", sst_parse_test_line(big, n, &test), SST_PARSE_OK);
    executed++;
    n = build_counted(SST_MAX_RAM + 1u, 2u);
    failures += check("ram-65", sst_parse_test_line(big, n, &test), SST_PARSE_BOUNDS);
    executed++;
    n = build_counted(0u, SST_MAX_CYCLES + 1u);
    failures += check("cycles-17", sst_parse_test_line(big, n, &test), SST_PARSE_BOUNDS);
    executed++;

    /* Length limit is enforced before any byte is read. */
    memset(big, 'x', SST_MAX_LINE + 1u);
    failures += check("line-too-long", sst_parse_test_line(big, SST_MAX_LINE + 1u, &test), SST_PARSE_TOO_LONG);
    executed++;
    memset(big, 'x', SST_MAX_LINE);
    failures += check("line-at-limit-syntax", sst_parse_test_line(big, SST_MAX_LINE, &test), SST_PARSE_SYNTAX);
    executed++;

    /* Failure leaves a zeroed output. */
    n = strlen(cases[9].text);
    memset(&test, 0xa5, sizeof test);
    failures += check("pc-65536-again", sst_parse_test_line(cases[9].text, n, &test), SST_PARSE_RANGE);
    if (test.cycle_count != 0u || test.initial.pc != 0u) {
        printf("ORACLE_MISMATCH reader case=output-zeroed\n");
        failures++;
    }
    executed++;

    if (failures != 0) {
        return 1;
    }
    printf("SST_JSON_PASS cases=%u\n", executed);
    return 0;
}
