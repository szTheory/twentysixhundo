/*
 * Test-only SingleStepTests oracle runner. Runs src/cpu6507.c against a flat
 * 64 KiB bus (sst_bus.c) and compares every vector cycle by cycle.
 * The vectors are differential evidence from one conforming implementation,
 * not original-hardware proof.
 */

#include "sst_bus.h"
#include "sst_expected_opcodes.h"
#include "sst_json.h"

#include "internal/twx_internal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LIST 300u
#define MAX_TICKS 64u

static twx_machine machine;

typedef struct run_options {
    const char *vectors;
    unsigned expect_per_opcode;
    int have_expect;
    int control; /* 0 none */
} run_options;

enum {
    CONTROL_NONE = 0,
    CONTROL_WRONG_EXPECTATION,
    CONTROL_WRONG_CYCLE,
    CONTROL_WRONG_RAM,
    CONTROL_UNEXPECTED_REFUSAL,
    CONTROL_UNEXPECTED_EXECUTION,
    CONTROL_WRONG_PC,
    CONTROL_WRONG_S,
    CONTROL_WRONG_X,
    CONTROL_WRONG_Y,
    CONTROL_WRONG_P,
    CONTROL_WRONG_CYCLE_VALUE,
    CONTROL_WRONG_CYCLE_KIND,
    CONTROL_WRONG_TICK_COUNT,
    CONTROL_WRONG_DUMMY_WRITE,
    CONTROL_JAM_LISTED
};

static sst_expected_opcode list[MAX_LIST];
static size_t list_count;

static void fail(void)
{
    exit(1);
}

static void load_state(const sst_state *state)
{
    size_t i;
    memset(&machine, 0, sizeof(machine));
    for (i = 0; i < state->ram_count; i++) {
        sst_bus_poke(state->ram[i].address, state->ram[i].value);
    }
    machine.accumulator = state->a;
    machine.x_register = state->x;
    machine.y_register = state->y;
    machine.status = state->p;
    machine.stack_pointer = state->s;
    machine.program_counter = state->pc;
    machine.cpu_stage = TWX_CPU_FETCH;
    machine.micro_op = 0u;
    machine.tia_wsync_wait = false;
    machine.unsupported_execution = false;
    sst_bus_clear_log();
}

static void restore_ram(const sst_test *test)
{
    size_t i;
    for (i = 0; i < test->initial.ram_count; i++) {
        sst_bus_poke(test->initial.ram[i].address, 0u);
    }
    for (i = 0; i < test->final_state.ram_count; i++) {
        sst_bus_poke(test->final_state.ram[i].address, 0u);
    }
    for (i = 0; i < sst_bus_log_count(); i++) {
        sst_bus_poke(sst_bus_log_entry(i).address, 0u);
    }
}

static int address_in_union(const sst_test *test, uint16_t address)
{
    size_t i;
    for (i = 0; i < test->initial.ram_count; i++) {
        if (test->initial.ram[i].address == address) {
            return 1;
        }
    }
    for (i = 0; i < test->final_state.ram_count; i++) {
        if (test->final_state.ram[i].address == address) {
            return 1;
        }
    }
    return 0;
}

static void mismatch(unsigned opcode, unsigned index, const char *field,
                     unsigned expected, unsigned actual)
{
    printf("ORACLE_MISMATCH: opcode=%02x test=%u field=%s expected=%u actual=%u\n",
           opcode, index, field, expected, actual);
    fail();
}

static void refusal_mismatch(unsigned opcode, unsigned index)
{
    printf("ORACLE_MISMATCH: unexpected refusal opcode=%02x test=%u\n", opcode,
           index);
    fail();
}

static void compare_final(unsigned opcode, unsigned index, const sst_test *test)
{
    size_t i;
    if (machine.program_counter != test->final_state.pc) {
        mismatch(opcode, index, "final pc", test->final_state.pc,
                 machine.program_counter);
    }
    if (machine.stack_pointer != test->final_state.s) {
        mismatch(opcode, index, "final s", test->final_state.s,
                 machine.stack_pointer);
    }
    if (machine.accumulator != test->final_state.a) {
        mismatch(opcode, index, "final a", test->final_state.a,
                 machine.accumulator);
    }
    if (machine.x_register != test->final_state.x) {
        mismatch(opcode, index, "final x", test->final_state.x,
                 machine.x_register);
    }
    if (machine.y_register != test->final_state.y) {
        mismatch(opcode, index, "final y", test->final_state.y,
                 machine.y_register);
    }
    if (machine.status != test->final_state.p) {
        mismatch(opcode, index, "final p", test->final_state.p, machine.status);
    }
    for (i = 0; i < test->final_state.ram_count; i++) {
        const uint8_t actual = sst_bus_peek(test->final_state.ram[i].address);
        if (actual != test->final_state.ram[i].value) {
            mismatch(opcode, index, "final ram", test->final_state.ram[i].value,
                     actual);
        }
    }
}

/* Returns the number of ticks used. */
static unsigned run_one(unsigned opcode, unsigned index, const sst_test *test)
{
    unsigned ticks = 0u;
    size_t k;

    load_state(&test->initial);
    do {
        const size_t before = sst_bus_log_count();
        twx_cpu_tick(&machine);
        ticks++;
        if (machine.cpu_stage == TWX_CPU_STOPPED && machine.unsupported_execution) {
            refusal_mismatch(opcode, index);
        }
        if (sst_bus_log_count() != before + 1u || sst_bus_log_overflowed()) {
            mismatch(opcode, index, "tick bus operations", 1u,
                     (unsigned)(sst_bus_log_count() - before));
        }
        if (ticks > MAX_TICKS || ticks > test->cycle_count) {
            mismatch(opcode, index, "tick count", test->cycle_count, ticks);
        }
    } while (machine.cpu_stage != TWX_CPU_FETCH &&
             machine.cpu_stage != TWX_CPU_STOPPED);

    if (ticks != test->cycle_count) {
        mismatch(opcode, index, "tick count", test->cycle_count, ticks);
    }
    for (k = 0; k < ticks; k++) {
        const sst_bus_entry entry = sst_bus_log_entry(k);
        char field[48];
        if (entry.address != test->cycles[k].address) {
            (void)snprintf(field, sizeof(field), "cycle %u address", (unsigned)k);
            mismatch(opcode, index, field, test->cycles[k].address, entry.address);
        }
        if (entry.value != test->cycles[k].value) {
            (void)snprintf(field, sizeof(field), "cycle %u value", (unsigned)k);
            mismatch(opcode, index, field, test->cycles[k].value, entry.value);
        }
        if (entry.is_write != test->cycles[k].is_write) {
            (void)snprintf(field, sizeof(field), "cycle %u kind", (unsigned)k);
            mismatch(opcode, index, field, test->cycles[k].is_write, entry.is_write);
        }
        if (!address_in_union(test, entry.address)) {
            mismatch(opcode, index, "unlisted access", 0u, entry.address);
        }
    }
    compare_final(opcode, index, test);
    return ticks;
}

static FILE *open_vector(const char *dir, unsigned opcode)
{
    char path[1024];
    FILE *file;
    const int written = snprintf(path, sizeof(path), "%s/%02x.json", dir, opcode);
    if (written < 0 || (size_t)written >= sizeof(path)) {
        printf("ORACLE_VECTOR_MISSING: opcode=%02x\n", opcode);
        fail();
    }
    file = fopen(path, "rb");
    if (file == NULL) {
        printf("ORACLE_VECTOR_MISSING: opcode=%02x\n", opcode);
        fail();
    }
    return file;
}

static int read_next_test(FILE *file, unsigned opcode, sst_test *test)
{
    static char line[SST_MAX_LINE + 2u];
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        size_t length = strlen(line);
        sst_parse_status status;
        if (line[0] != '{') {
            continue;
        }
        while (length > 0u && (line[length - 1u] == '\n' || line[length - 1u] == '\r')) {
            length--;
        }
        status = sst_parse_test_line(line, length, test);
        if (status != SST_PARSE_OK) {
            printf("ORACLE_VECTOR_FORMAT: opcode=%02x status=%s\n", opcode,
                   sst_parse_status_name(status));
            fail();
        }
        if (test->name_bytes[0] != opcode) {
            printf("ORACLE_VECTOR_FORMAT: opcode=%02x status=NAME_OPCODE\n", opcode);
            fail();
        }
        return 1;
    }
    return 0;
}

static void apply_control(int control, unsigned count, sst_test *test)
{
    if (count != 0u) {
        return;
    }
    if (control == CONTROL_UNEXPECTED_REFUSAL) {
        /* Rewrite the fetched opcode byte to the refused JAM byte 0x02. */
        size_t i;
        for (i = 0; i < test->initial.ram_count; i++) {
            if (test->initial.ram[i].address == test->initial.pc) {
                test->initial.ram[i].value = 0x02u;
            }
        }
    } else if (control == CONTROL_WRONG_EXPECTATION) {
        test->final_state.a = (uint8_t)(test->final_state.a ^ 0x01u);
    } else if (control == CONTROL_WRONG_CYCLE) {
        test->cycles[0].address = (uint16_t)(test->cycles[0].address ^ 0x0001u);
    } else if (control == CONTROL_WRONG_PC) {
        test->final_state.pc = (uint16_t)(test->final_state.pc ^ 0x0001u);
    } else if (control == CONTROL_WRONG_S) {
        test->final_state.s = (uint8_t)(test->final_state.s ^ 0x01u);
    } else if (control == CONTROL_WRONG_X) {
        test->final_state.x = (uint8_t)(test->final_state.x ^ 0x01u);
    } else if (control == CONTROL_WRONG_Y) {
        test->final_state.y = (uint8_t)(test->final_state.y ^ 0x01u);
    } else if (control == CONTROL_WRONG_P) {
        test->final_state.p = (uint8_t)(test->final_state.p ^ 0x01u);
    } else if (control == CONTROL_WRONG_CYCLE_VALUE) {
        test->cycles[0].value = (uint8_t)(test->cycles[0].value ^ 0x01u);
    } else if (control == CONTROL_WRONG_CYCLE_KIND) {
        test->cycles[0].is_write = (uint8_t)(test->cycles[0].is_write ^ 0x01u);
    } else if (control == CONTROL_WRONG_DUMMY_WRITE) {
        /* First write cycle is the NMOS dummy write of the unmodified value. */
        size_t k;
        for (k = 0; k < test->cycle_count; k++) {
            if (test->cycles[k].is_write) {
                test->cycles[k].value = (uint8_t)(test->cycles[k].value ^ 0x01u);
                break;
            }
        }
    } else if (control == CONTROL_WRONG_TICK_COUNT) {
        test->cycle_count = (uint8_t)(test->cycle_count - 1u);
    } else if (control == CONTROL_WRONG_RAM) {
        if (test->final_state.ram_count > 0u) {
            test->final_state.ram[0].value =
                (uint8_t)(test->final_state.ram[0].value ^ 0x01u);
        }
    }
}

static int first_listed_opcode_done;

static void run_group(const char *name, const run_options *options,
                      unsigned long *total_tests, unsigned long *total_cycles)
{
    size_t i;
    for (i = 0; i < list_count; i++) {
        FILE *file = open_vector(options->vectors, list[i].opcode);
        sst_test test;
        unsigned count = 0u;
        while (read_next_test(file, list[i].opcode, &test)) {
            if (!first_listed_opcode_done) {
                apply_control(options->control, count, &test);
            }
            *total_cycles += run_one(list[i].opcode, count, &test);
            restore_ram(&test);
            count++;
            (*total_tests)++;
        }
        fclose(file);
        first_listed_opcode_done = 1;
        if (options->have_expect && count != options->expect_per_opcode) {
            printf("ORACLE_COUNT: opcode=%02x expected=%u actual=%u\n",
                   list[i].opcode, options->expect_per_opcode, count);
            fail();
        }
        if (count == 0u) {
            printf("ORACLE_COUNT: opcode=%02x expected=1 actual=0\n", list[i].opcode);
            fail();
        }
    }
    printf("SST_ORACLE_PASS group=%s opcodes=%u tests=%lu cycles=%lu\n", name,
           (unsigned)list_count, *total_tests, *total_cycles);
}

static void build_list(unsigned mask, int control)
{
    size_t i;
    list_count = 0u;
    for (i = 0; i < SST_EXPECTED_COUNT; i++) {
        if ((sst_expected_table[i].group_mask & mask) != 0u) {
            list[list_count++] = sst_expected_table[i];
        }
    }
}

static int list_contains(uint8_t opcode)
{
    size_t i;
    for (i = 0; i < list_count; i++) {
        if (list[i].opcode == opcode) {
            return 1;
        }
    }
    return 0;
}

static void run_refusal(int control)
{
    unsigned opcode;
    unsigned supported = 0u;
    unsigned refused = 0u;
    int jam_refused = 0;

    build_list(0xffu, CONTROL_NONE);
    if (control == CONTROL_JAM_LISTED) {
        list[list_count].opcode = 0x02u;
        list[list_count].group_mask = 0u;
        list[list_count].label = "JAM control";
        list_count++;
    }
    if (control == CONTROL_UNEXPECTED_EXECUTION) {
        size_t i;
        for (i = 0; i < list_count; i++) {
            if (list[i].opcode == 0xeau) {
                list[i] = list[list_count - 1u];
                list_count--;
                break;
            }
        }
    }
    for (opcode = 0u; opcode < 256u; opcode++) {
        const int expected = list_contains((uint8_t)opcode);
        memset(&machine, 0, sizeof(machine));
        sst_bus_clear_log();
        sst_bus_poke(0x1000u, (uint8_t)opcode);
        machine.program_counter = 0x1000u;
        machine.cpu_stage = TWX_CPU_FETCH;
        twx_cpu_tick(&machine);
        if (sst_bus_log_count() != 1u ||
            sst_bus_log_entry(0u).address != 0x1000u ||
            sst_bus_log_entry(0u).is_write != 0u) {
            printf("ORACLE_MISMATCH: opcode=%02x field=refusal bus access\n", opcode);
            fail();
        }
        if (machine.cpu_stage == TWX_CPU_STOPPED && machine.unsupported_execution) {
            if (expected) {
                printf("ORACLE_MISMATCH: unexpected refusal opcode=%02x\n", opcode);
                fail();
            }
            refused++;
            if (opcode == 0x02u) {
                jam_refused = 1;
            }
        } else if (machine.cpu_stage == TWX_CPU_EXECUTE &&
                   !machine.unsupported_execution) {
            if (!expected) {
                printf("ORACLE_MISMATCH: unexpected execution opcode=%02x\n", opcode);
                fail();
            }
            supported++;
        } else {
            printf("ORACLE_MISMATCH: opcode=%02x field=refusal stage\n", opcode);
            fail();
        }
        sst_bus_poke(0x1000u, 0u);
    }
    if (!jam_refused) {
        printf("ORACLE_MISMATCH: opcode=02 field=jam not refused\n");
        fail();
    }
    printf("SST_REFUSAL_PASS supported=%u refused=%u jam=refused\n", supported,
           refused);
}

static void run_wsync_phase(const char *dir, int control)
{
    size_t i;
    unsigned long cycles = 0u;

    build_list(0xffu, CONTROL_NONE);
    for (i = 0; i < list_count; i++) {
        FILE *file = open_vector(dir, list[i].opcode);
        sst_test test;
        unsigned k;
        const unsigned opcode = list[i].opcode;
        if (!read_next_test(file, opcode, &test)) {
            printf("ORACLE_COUNT: opcode=%02x expected=1 actual=0\n", opcode);
            fail();
        }
        fclose(file);
        if (i == 0u && control == CONTROL_WRONG_CYCLE_KIND) {
            test.cycles[0].is_write = (uint8_t)(test.cycles[0].is_write ^ 0x01u);
        }
        for (k = 0u; k < test.cycle_count; k++) {
            unsigned j;
            size_t before;
            unsigned remaining;
            load_state(&test.initial);
            for (j = 0u; j < k; j++) {
                twx_cpu_tick(&machine);
            }
            machine.tia_wsync_wait = true;
            before = sst_bus_log_count();
            twx_cpu_tick(&machine);
            if (test.cycles[k].is_write) {
                if (sst_bus_log_count() != before + 1u) {
                    mismatch(opcode, k, "wsync write proceeds", 1u,
                             (unsigned)(sst_bus_log_count() - before));
                }
            } else if (sst_bus_log_count() != before) {
                mismatch(opcode, k, "wsync read stalls", 0u,
                         (unsigned)(sst_bus_log_count() - before));
            }
            machine.tia_wsync_wait = false;
            remaining = test.cycle_count - k - (test.cycles[k].is_write ? 1u : 0u);
            while (remaining-- > 0u) {
                twx_cpu_tick(&machine);
            }
            if (machine.cpu_stage != TWX_CPU_FETCH) {
                mismatch(opcode, k, "wsync completion stage", TWX_CPU_FETCH,
                         machine.cpu_stage);
            }
            compare_final(opcode, 0u, &test);
            restore_ram(&test);
            cycles++;
        }
    }
    printf("SST_WSYNC_PASS opcodes=%u cycles=%lu\n", (unsigned)list_count, cycles);
}

static int parse_control(const char *name)
{
    if (strcmp(name, "wrong-expectation") == 0) {
        return CONTROL_WRONG_EXPECTATION;
    }
    if (strcmp(name, "wrong-cycle") == 0) {
        return CONTROL_WRONG_CYCLE;
    }
    if (strcmp(name, "wrong-ram") == 0) {
        return CONTROL_WRONG_RAM;
    }
    if (strcmp(name, "unexpected-refusal") == 0) {
        return CONTROL_UNEXPECTED_REFUSAL;
    }
    if (strcmp(name, "wrong-pc") == 0) {
        return CONTROL_WRONG_PC;
    }
    if (strcmp(name, "wrong-s") == 0) {
        return CONTROL_WRONG_S;
    }
    if (strcmp(name, "wrong-x") == 0) {
        return CONTROL_WRONG_X;
    }
    if (strcmp(name, "wrong-y") == 0) {
        return CONTROL_WRONG_Y;
    }
    if (strcmp(name, "wrong-p") == 0) {
        return CONTROL_WRONG_P;
    }
    if (strcmp(name, "wrong-cycle-value") == 0) {
        return CONTROL_WRONG_CYCLE_VALUE;
    }
    if (strcmp(name, "wrong-kind") == 0) {
        return CONTROL_WRONG_CYCLE_KIND;
    }
    if (strcmp(name, "wrong-tick-count") == 0) {
        return CONTROL_WRONG_TICK_COUNT;
    }
    if (strcmp(name, "wrong-dummy-write") == 0) {
        return CONTROL_WRONG_DUMMY_WRITE;
    }
    if (strcmp(name, "jam-listed") == 0) {
        return CONTROL_JAM_LISTED;
    }
    if (strcmp(name, "unexpected-execution") == 0) {
        return CONTROL_UNEXPECTED_EXECUTION;
    }
    return -1;
}

static unsigned parse_expect_count(const char *text)
{
    char *end = NULL;
    unsigned long value;

    if (text[0] < '0' || text[0] > '9') {
        printf("ORACLE_USAGE: --expect-per-opcode needs a decimal number\n");
        exit(2);
    }
    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno != 0 || *end != '\0' || value == 0ul || value > 1000000ul) {
        printf("ORACLE_USAGE: --expect-per-opcode needs a decimal number\n");
        exit(2);
    }
    return (unsigned)value;
}

static void usage(void)
{
    fputs("usage: sst_runner --vectors DIR (--group existing|control_flow|indirect|implied|alu|shift|rmw|store|all | --opcodes LIST |"
          " --wsync-phase) [--expect-per-opcode N] | --refusal [--control=NAME]\n",
          stderr);
    exit(2);
}

int main(int argc, char **argv)
{
    run_options options;
    const char *group = NULL;
    const char *opcodes = NULL;
    int refusal = 0;
    int wsync = 0;
    int i;
    unsigned long total_tests = 0u;
    unsigned long total_cycles = 0u;

    memset(&options, 0, sizeof(options));
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--vectors") == 0 && i + 1 < argc) {
            options.vectors = argv[++i];
        } else if (strcmp(argv[i], "--group") == 0 && i + 1 < argc) {
            group = argv[++i];
        } else if (strcmp(argv[i], "--opcodes") == 0 && i + 1 < argc) {
            opcodes = argv[++i];
        } else if (strcmp(argv[i], "--expect-per-opcode") == 0 && i + 1 < argc) {
            options.expect_per_opcode = parse_expect_count(argv[++i]);
            options.have_expect = 1;
        } else if (strcmp(argv[i], "--refusal") == 0) {
            refusal = 1;
        } else if (strcmp(argv[i], "--wsync-phase") == 0) {
            wsync = 1;
        } else if (strncmp(argv[i], "--control=", 10) == 0) {
            options.control = parse_control(argv[i] + 10);
            if (options.control < 0) {
                usage();
            }
        } else {
            usage();
        }
    }

    if (refusal) {
        run_refusal(options.control);
        return 0;
    }
    if (options.vectors == NULL) {
        usage();
    }
    if (wsync) {
        run_wsync_phase(options.vectors, options.control);
        return 0;
    }
    if ((group != NULL || opcodes != NULL) && !options.have_expect) {
        printf("ORACLE_USAGE: --expect-per-opcode is required for vector runs\n");
        exit(2);
    }
    if (group != NULL) {
        if (strcmp(group, "existing") == 0) {
            build_list(SST_GROUP_EXISTING, options.control);
        } else if (strcmp(group, "control_flow") == 0) {
            build_list(SST_GROUP_CONTROL, options.control);
        } else if (strcmp(group, "indirect") == 0) {
            build_list(SST_GROUP_INDIRECT, options.control);
        } else if (strcmp(group, "implied") == 0) {
            build_list(SST_GROUP_IMPLIED, options.control);
        } else if (strcmp(group, "alu") == 0) {
            build_list(SST_GROUP_ALU, options.control);
        } else if (strcmp(group, "shift") == 0) {
            build_list(SST_GROUP_SHIFT, options.control);
        } else if (strcmp(group, "rmw") == 0) {
            build_list(SST_GROUP_RMW, options.control);
        } else if (strcmp(group, "store") == 0) {
            build_list(SST_GROUP_STORE, options.control);
        } else if (strcmp(group, "all") == 0) {
            build_list(0xffu, options.control);
        } else {
            usage();
        }
        run_group(group, &options, &total_tests, &total_cycles);
        return 0;
    }
    if (opcodes != NULL) {
        const char *cursor = opcodes;
        list_count = 0u;
        while (*cursor != '\0') {
            char *end;
            const unsigned long value = strtoul(cursor, &end, 16);
            if (end == cursor || value > 255u || list_count >= MAX_LIST) {
                usage();
            }
            list[list_count].opcode = (uint8_t)value;
            list[list_count].group_mask = 0u;
            list[list_count].label = "";
            list_count++;
            cursor = (*end == ',') ? end + 1 : end;
        }
        run_group("custom", &options, &total_tests, &total_cycles);
        return 0;
    }
    usage();
    return 2;
}
