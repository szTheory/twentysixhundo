#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

/* Fixture admission: every byte below is a project-authored recipe built in
 * test memory. Local use is based on authorship; redistribution is reserved.
 *
 * Derivation sources (cited beside each vector):
 *   [MOS]   MOS Technology, MCS6500 Microcomputer Family Programming Manual
 *           (January 1976): instruction semantics, flag effects, cycle counts.
 *   [FSM]   Atari Domestic VCS Field Service Manual: motherboard schematic and
 *           address decoding. A13 to A15 are not connected (13-bit bus),
 *           cartridge select is A12, TIA is selected when A12 and A7 are low,
 *           RIOT RAM when A12 is low, A7 high and A9 low.
 *   [HW]    docs/hardware-timing.md: decoder predicates and trace-record
 *           meaning.
 *
 * Rule: every expected value is authored from those documents and is NOT
 * copied from emulator output. A disagreement is resolved by re-reading the
 * documents, never by editing an expectation to match the machine. The NMOS
 * rewrite of the unmodified value during read-modify-write and the JMP ($xxFF)
 * same-page high-byte read are NMOS behaviors; the committed SingleStepTests
 * vectors for ee, fe, ce and 6c corroborate them as differential evidence only.
 *
 * Reset-vector reads at $1FFC and $1FFD are covered by cpu_bus_oracle and are
 * not duplicated here.
 *
 * Setup: diagnostic NTSC profile, 4096-byte cartridge filled with 0xEA, reset
 * vector to the stated entry. 21 color clocks run the seven reset cycles, then
 * 3 color clocks per setup cycle, then the trace is cleared and 3 color clocks
 * per traced cycle run. The first traced cycle after n elapsed cycles is n + 1.
 * Trace addresses are folded physical addresses (masked with 0x1FFF).
 * Rebuild command: the CTest lane `cpu_edge_vectors`; the exact source SHA-256
 * is printed in the test log. */

#define ROM_SIZE 4096u
#define MAX_PATCHES 4u
#define MAX_TRACE 12u
#define MAX_RAM_CHECKS 3u
#define UNCHECKED (-1)

typedef struct {
    uint64_t cycle;
    uint16_t address;
    uint8_t value;
    twx_bus_device device;
    bool write;
} expected_access;

typedef struct {
    uint16_t offset;
    uint8_t length;
    uint8_t bytes[16];
} patch;

typedef struct {
    uint8_t offset;
    uint8_t value;
} ram_check;

typedef struct {
    const char *name;
    uint16_t entry;
    patch patches[MAX_PATCHES];
    size_t patch_count;
    uint32_t setup_cycles;   /* cycles after the 7 reset cycles, untraced */
    size_t trace_count;      /* traced cycles, one access each */
    expected_access trace[MAX_TRACE];
    int stack_pointer;       /* UNCHECKED or expected S */
    int program_counter;     /* UNCHECKED or expected PC */
    int status;              /* UNCHECKED or expected P */
    int accumulator;         /* UNCHECKED or expected A */
    ram_check ram[MAX_RAM_CHECKS];
    size_t ram_count;
} vector;

#define CART TWX_BUS_CARTRIDGE
#define RAM TWX_BUS_RIOT_RAM

/* ------------------------------------------------------------------------ *
 * brk_vector_fold. [MOS] BRK: 7 cycles; fetch opcode, read and discard the
 * next byte, push PCH, PCL, then P with bits 4 and 5 set, set I, read the
 * vector low byte at $FFFE and high byte at $FFFF. TXS is a 2-cycle implied
 * instruction whose second cycle is a dummy read at the unincremented PC.
 * [FSM] A13 to A15 are not connected, so $FFFE and $FFFF fold to $1FFE and
 * $1FFF, cartridge offsets 0xFFE and 0xFFF, which hold 00 F2.
 *
 * Program at $F000: LDX #$FF (A2 FF), TXS (9A), BRK (00), next byte 0xEA.
 * LDX #$FF loads $FF, setting N; the reset status has I and bit 5 set, so
 * P = $A4. BRK pushes PC + 2 = $F005 (high F0 at $01FF, low 05 at $01FE) and
 * P | $10 = $B4 at $01FD, with S = $FF - 3 = $FC afterwards. The vector gives
 * PC = $F200. Stack addresses $01FF, $01FE and $01FD have A12 low, A7 high and
 * A9 low, so they are RIOT RAM offsets 0x7F, 0x7E and 0x7D.
 * After 7 reset cycles: c8 A2, c9 FF, c10 9A, c11 dummy read of $1003 (00,
 * the BRK opcode byte), c12 BRK fetch at $1003, c13 read of $1004 (EA), c14
 * to c16 pushes, c17 and c18 vector reads.
 * ------------------------------------------------------------------------ */
static const vector vectors[] = {
    {
        "brk_vector_fold", 0xf000u,
        {
            {0x000u, 4u, {0xa2u, 0xffu, 0x9au, 0x00u}},
            {0xffeu, 2u, {0x00u, 0xf2u}},
        },
        2u, 0u, 11u,
        {
            {8u, 0x1000u, 0xa2u, CART, false},
            {9u, 0x1001u, 0xffu, CART, false},
            {10u, 0x1002u, 0x9au, CART, false},
            {11u, 0x1003u, 0x00u, CART, false},
            {12u, 0x1003u, 0x00u, CART, false},
            {13u, 0x1004u, 0xeau, CART, false},
            {14u, 0x01ffu, 0xf0u, RAM, true},
            {15u, 0x01feu, 0x05u, RAM, true},
            {16u, 0x01fdu, 0xb4u, RAM, true},
            {17u, 0x1ffeu, 0x00u, CART, false},
            {18u, 0x1fffu, 0xf2u, CART, false},
        },
        0xfc, 0xf200, 0xa4, UNCHECKED,
        {{0x7fu, 0xf0u}, {0x7eu, 0x05u}, {0x7du, 0xb4u}}, 3u
    },
    /* -------------------------------------------------------------------- *
     * jmp_indirect_wrap_fold. [MOS] JMP (addr) is 5 cycles: opcode, low and
     * high operand, then the target low byte at addr and the target high byte
     * at addr + 1. NMOS does not carry into the pointer high byte, so for
     * addr = $xxFF the high byte comes from $xx00 of the same page.
     * [FSM] A13 to A15 are not connected: operand $30FF folds to $10FF
     * (cartridge offset 0xFF) and the same-page high-byte read at $3000 folds
     * to $1000 (offset 0x000). Offset 0xFF = 40 and offset 0x000 = F2 give
     * target $F240. A non-wrapping read would use $3100, folded $1100
     * (decoy offset 0x100 = F3), giving $F340, so the decoy tells the two apart.
     * Entry $F010: 6C FF 30. After 7 cycles: c8 to c10 fetch at $1010 to
     * $1012, c11 read $10FF = 40, c12 read $1000 = F2, c13 fetch of the
     * target at $F240, folded $1240 (EA).
     * -------------------------------------------------------------------- */
    {
        "jmp_indirect_wrap_fold", 0xf010u,
        {
            {0x010u, 3u, {0x6cu, 0xffu, 0x30u}},
            {0x0ffu, 1u, {0x40u}},
            {0x000u, 1u, {0xf2u}},
            {0x100u, 1u, {0xf3u}},
        },
        4u, 0u, 6u,
        {
            {8u, 0x1010u, 0x6cu, CART, false},
            {9u, 0x1011u, 0xffu, CART, false},
            {10u, 0x1012u, 0x30u, CART, false},
            {11u, 0x10ffu, 0x40u, CART, false},
            {12u, 0x1000u, 0xf2u, CART, false},
            {13u, 0x1240u, 0xeau, CART, false},
        },
        UNCHECKED, UNCHECKED, UNCHECKED, UNCHECKED, {{0u, 0u}}, 0u
    },
    /* -------------------------------------------------------------------- *
     * izx_wrap_and_fold. [MOS] (zp,X) is 6 cycles: opcode, zp operand, dummy
     * read of the unindexed zp byte, pointer low at (zp + X) & $FF, pointer
     * high at (zp + X + 1) & $FF, then the data read. Zero-page indexing wraps
     * within page zero: $81 + $FF = $180, wrapped to $80, so the pointer low is
     * at $80 and the pointer high at $81.
     * Program: LDA #$80, STA $80, LDA #$32, STA $81, LDX #$FF (12 cycles),
     * then LDA ($81,X) at offset 0x0A. Pointer = $3280. [FSM] The 13-bit bus
     * folds $3280 to $1280, cartridge offset 0x280 = A7, so A = $A7, N set.
     * $0080 and $0081 have A12 low, A7 high and A9 low, so they are RIOT RAM.
     * After 19 cycles:
     * c20 and c21 fetch, c22 dummy read of $0081 (32), c23 $0080 (80),
     * c24 $0081 (32), c25 data read at folded $1280.
     * -------------------------------------------------------------------- */
    {
        "izx_wrap_and_fold", 0xf000u,
        {
            {0x000u, 12u, {0xa9u, 0x80u, 0x85u, 0x80u, 0xa9u, 0x32u,
                           0x85u, 0x81u, 0xa2u, 0xffu, 0xa1u, 0x81u}},
            {0x280u, 1u, {0xa7u}},
        },
        2u, 12u, 6u,
        {
            {20u, 0x100au, 0xa1u, CART, false},
            {21u, 0x100bu, 0x81u, CART, false},
            {22u, 0x0081u, 0x32u, RAM, false},
            {23u, 0x0080u, 0x80u, RAM, false},
            {24u, 0x0081u, 0x32u, RAM, false},
            {25u, 0x1280u, 0xa7u, CART, false},
        },
        UNCHECKED, UNCHECKED, UNCHECKED, 0xa7, {{0u, 0u}}, 0u
    },
    /* -------------------------------------------------------------------- *
     * stack_fold_pha. [MOS] PHA is 3 cycles: opcode fetch, dummy read of the
     * next byte, then the write at $0100 OR S with S decremented afterwards.
     * [FSM] With S = $80 the push address is $0180: A12 low, A7 high, A9 low
     * select RIOT RAM, offset 0. Program: LDX #$80, TXS, LDA #$5A, PHA
     * (6 cycles). After 13 cycles: c14 fetch of PHA at $1005, c15 dummy read
     * $1006 (EA), c16 write $0180 = 5A. S = $7F afterwards. Only the three
     * PHA cycles are asserted and no pull is run, because a stack address
     * below $80 would decode as TIA and its read value is emulator policy.
     * -------------------------------------------------------------------- */
    {
        "stack_fold_pha", 0xf000u,
        {
            {0x000u, 6u, {0xa2u, 0x80u, 0x9au, 0xa9u, 0x5au, 0x48u}},
        },
        1u, 6u, 3u,
        {
            {14u, 0x1005u, 0x48u, CART, false},
            {15u, 0x1006u, 0xeau, CART, false},
            {16u, 0x0180u, 0x5au, RAM, true},
        },
        0x7f, UNCHECKED, UNCHECKED, UNCHECKED, {{0x00u, 0x5au}}, 1u
    },
    /* -------------------------------------------------------------------- *
     * rmw_abs_hotspot_order. [MOS] INC abs is 6 cycles: opcode, two operand
     * bytes, read the old value, write the old value back unmodified (NMOS),
     * write the new value. [FSM] Operand $3FF8 folds to $1FF8, cartridge
     * offset 0xFF8 = 41. Cartridge space ignores writes, so the read, the
     * old-value write and the new-value write are individually observable only
     * in the trace; this is the access order future bank-switch hotspot handling
     * will see. NMOS old-value rewrite: differential evidence from the committed
     * ee, fe and ce oracle vectors. Entry $F000: EE F8 3F. After 7 cycles:
     * c8 to c10 fetch, c11 read 41, c12 write 41, c13 write 42. 41 + 1 = 42
     * leaves N and Z clear.
     * -------------------------------------------------------------------- */
    {
        "rmw_abs_hotspot_order", 0xf000u,
        {
            {0x000u, 3u, {0xeeu, 0xf8u, 0x3fu}},
            {0xff8u, 1u, {0x41u}},
        },
        2u, 0u, 6u,
        {
            {8u, 0x1000u, 0xeeu, CART, false},
            {9u, 0x1001u, 0xf8u, CART, false},
            {10u, 0x1002u, 0x3fu, CART, false},
            {11u, 0x1ff8u, 0x41u, CART, false},
            {12u, 0x1ff8u, 0x41u, CART, true},
            {13u, 0x1ff8u, 0x42u, CART, true},
        },
        UNCHECKED, UNCHECKED, 0x24, UNCHECKED, {{0u, 0u}}, 0u
    },
    /* -------------------------------------------------------------------- *
     * rmw_absx_page_cross. [MOS] INC abs,X is 7 cycles: opcode, two operand
     * bytes, a read at the uncorrected address (low byte of base + X, base
     * high byte, before the carry is applied), then the data read, the
     * old-value write and the new-value write at the corrected address. The
     * RMW indexed form always performs the extra read, crossing or not.
     * Program: LDX #$08 (2 cycles), INC $10FA,X. $10FA + 8 = $1102 crosses a
     * page, so the dummy read is at $1002, cartridge offset 2, which holds the
     * FE opcode byte. Offset 0x102 = 7F; 7F + 1 = 80 sets N, so P = $A4
     * (reset P = $24). The old-value rewrite is NMOS behavior, corroborated as
     * differential evidence by the committed fe oracle vectors.
     * After 9 cycles: c10 to c12 fetch, c13 dummy read, c14 read 7F,
     * c15 write 7F, c16 write 80.
     * -------------------------------------------------------------------- */
    {
        "rmw_absx_page_cross", 0xf000u,
        {
            {0x000u, 5u, {0xa2u, 0x08u, 0xfeu, 0xfau, 0x10u}},
            {0x102u, 1u, {0x7fu}},
        },
        2u, 2u, 7u,
        {
            {10u, 0x1002u, 0xfeu, CART, false},
            {11u, 0x1003u, 0xfau, CART, false},
            {12u, 0x1004u, 0x10u, CART, false},
            {13u, 0x1002u, 0xfeu, CART, false},
            {14u, 0x1102u, 0x7fu, CART, false},
            {15u, 0x1102u, 0x7fu, CART, true},
            {16u, 0x1102u, 0x80u, CART, true},
        },
        UNCHECKED, UNCHECKED, 0xa4, UNCHECKED, {{0u, 0u}}, 0u
    },
    /* -------------------------------------------------------------------- *
     * rmw_ram_mirror. [MOS] DEC abs is 6 cycles: opcode, two operand bytes,
     * read, write of the old value, write of the new value. [FSM] $0180 has
     * A12 low, A7 high and A9 low, so it is RIOT RAM offset 0, the same cell
     * that STA $80 wrote. Program: LDA #$01, STA $80 (5 cycles), DEC $0180.
     * 01 - 1 = 00 sets Z and clears N; P = $24 | $02 = $26. After 12 cycles:
     * c13 to c15 fetch at $1004 to $1006, c16 read 01, c17 write 01,
     * c18 write 00. RIOT RAM offset 0 ends at 00.
     * -------------------------------------------------------------------- */
    {
        "rmw_ram_mirror", 0xf000u,
        {
            {0x000u, 7u, {0xa9u, 0x01u, 0x85u, 0x80u, 0xceu, 0x80u, 0x01u}},
        },
        1u, 5u, 6u,
        {
            {13u, 0x1004u, 0xceu, CART, false},
            {14u, 0x1005u, 0x80u, CART, false},
            {15u, 0x1006u, 0x01u, CART, false},
            {16u, 0x0180u, 0x01u, RAM, false},
            {17u, 0x0180u, 0x01u, RAM, true},
            {18u, 0x0180u, 0x00u, RAM, true},
        },
        UNCHECKED, UNCHECKED, 0x26, UNCHECKED, {{0x00u, 0x00u}}, 1u
    },
};

#define VECTOR_COUNT (sizeof(vectors) / sizeof(vectors[0]))

typedef enum { FIELD_ADDRESS, FIELD_VALUE } control_field;

typedef struct {
    const char *name;
    size_t index;        /* trace index whose expectation is perturbed */
    control_field field; /* the field this vector exists to discriminate */
} control_spec;

/* Each control perturbs the one access the vector exists to prove, so a
 * control cannot pass because some unrelated first fetch moved. */
static const control_spec controls[] = {
    {"brk_vector_fold", 9u, FIELD_ADDRESS},        /* vector low read fold */
    {"jmp_indirect_wrap_fold", 4u, FIELD_ADDRESS}, /* page-wrapped pointer high */
    {"izx_wrap_and_fold", 3u, FIELD_ADDRESS},      /* zero-page pointer wrap */
    {"stack_fold_pha", 2u, FIELD_ADDRESS},         /* folded stack write */
    {"rmw_abs_hotspot_order", 4u, FIELD_VALUE},    /* old-value rewrite */
    {"rmw_absx_page_cross", 3u, FIELD_ADDRESS},    /* uncorrected dummy read */
    {"rmw_ram_mirror", 4u, FIELD_VALUE},           /* old-value rewrite */
};

static const control_spec *find_control(const char *name)
{
    size_t i;
    for (i = 0u; i < sizeof(controls) / sizeof(controls[0]); i++) {
        if (strcmp(controls[i].name, name) == 0) {
            return &controls[i];
        }
    }
    return NULL;
}

static bool run_vector(const vector *v, const control_spec *control,
                       char *field, size_t field_size)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result;
    const twx_input input = {0};
    twx_output_buffers empty = {NULL, 0u, 0u};
    bool ok;
    size_t i;

    memset(image, 0xeau, sizeof(image));
    image[0xffcu] = (uint8_t)(v->entry & 0xffu);
    image[0xffdu] = (uint8_t)(v->entry >> 8);
    for (i = 0u; i < v->patch_count; i++) {
        memcpy(&image[v->patches[i].offset], v->patches[i].bytes,
               v->patches[i].length);
    }
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                    ROM_SIZE) == TWX_OK &&
         twx_machine_advance(machine, &input,
                             21u + 3u * (uint64_t)v->setup_cycles, &empty,
                             &result) == TWX_OK;
    if (!ok) {
        (void)snprintf(field, field_size, "setup");
    }
    if (ok) {
        twx_test_trace_clear(machine);
        ok = twx_machine_advance(machine, &input,
                                 3u * (uint64_t)v->trace_count, &empty,
                                 &result) == TWX_OK &&
             twx_test_trace_count(machine) == v->trace_count;
        if (!ok) {
            (void)snprintf(field, field_size, "trace_count");
        }
    }
    for (i = 0u; ok && i < v->trace_count; i++) {
        twx_bus_trace_record record;
        uint16_t address = v->trace[i].address;
        uint8_t value = v->trace[i].value;
        const char *bad = NULL;
        if (control != NULL && control->index == i) {
            if (control->field == FIELD_ADDRESS) {
                address ^= 0x0001u;
            } else {
                value ^= 0x01u;
            }
        }
        if (!twx_test_trace_get(machine, i, &record)) {
            bad = "record";
        } else if (record.cycle != v->trace[i].cycle) {
            bad = "cycle";
        } else if (record.address != address) {
            bad = "address";
        } else if (record.value != value) {
            bad = "value";
        } else if (record.device != v->trace[i].device) {
            bad = "device";
        } else if (record.write != v->trace[i].write) {
            bad = "write";
        }
        ok = bad == NULL;
        if (!ok) {
            (void)snprintf(field, field_size, "trace[%zu].%s", i, bad);
            (void)printf("# %s trace[%zu] expected c%llu %04X %02X dev=%d %c\n",
                         v->name, i, (unsigned long long)v->trace[i].cycle,
                         address, value, (int)v->trace[i].device,
                         v->trace[i].write ? 'W' : 'R');
            if (twx_test_trace_get(machine, i, &record)) {
                (void)printf("# %s trace[%zu] actual   c%llu %04X %02X dev=%d %c\n",
                             v->name, i, (unsigned long long)record.cycle,
                             record.address, record.value, (int)record.device,
                             record.write ? 'W' : 'R');
            }
        }
    }
    if (ok && v->stack_pointer != UNCHECKED) {
        ok = machine->stack_pointer == (uint8_t)v->stack_pointer;
        if (!ok) {
            (void)snprintf(field, field_size, "stack_pointer");
        }
    }
    if (ok && v->program_counter != UNCHECKED) {
        ok = machine->program_counter == (uint16_t)v->program_counter;
        if (!ok) {
            (void)snprintf(field, field_size, "program_counter");
        }
    }
    if (ok && v->status != UNCHECKED) {
        ok = machine->status == (uint8_t)v->status;
        if (!ok) {
            (void)snprintf(field, field_size, "status");
        }
    }
    if (ok && v->accumulator != UNCHECKED) {
        ok = machine->accumulator == (uint8_t)v->accumulator;
        if (!ok) {
            (void)snprintf(field, field_size, "accumulator");
        }
    }
    for (i = 0u; ok && i < v->ram_count; i++) {
        uint8_t value = 0u;
        ok = twx_machine_read_riot_ram(machine, v->ram[i].offset, &value, 1u) ==
                 TWX_OK &&
             value == v->ram[i].value;
        if (!ok) {
            (void)snprintf(field, field_size, "ram[%zu]", i);
        }
    }
    if (!ok && machine != NULL) {
        (void)printf("# %s state: A=%02X S=%02X P=%02X PC=%04X\n", v->name,
                     machine->accumulator, machine->stack_pointer,
                     machine->status, machine->program_counter);
    }
    twx_machine_destroy(machine);
    return ok;
}

int main(int argc, char **argv)
{
    const control_spec *control = NULL;
    unsigned int failed = 0u;
    size_t i;

    if (argc == 2 && strncmp(argv[1], "--control=", 10) == 0) {
        control = find_control(argv[1] + 10);
        if (control == NULL) {
            (void)fprintf(stderr, "unknown control vector: %s\n", argv[1] + 10);
            return 2;
        }
    } else if (argc != 1) {
        (void)fprintf(stderr, "usage: cpu_edge_vectors [--control=NAME]\n");
        return 2;
    }
    (void)printf("1..%zu\n", VECTOR_COUNT);
    (void)printf("# recipe-source-sha256: %s\n", TWX_EDGE_SOURCE_SHA256);
    for (i = 0u; i < VECTOR_COUNT; i++) {
        const control_spec *flip =
            control != NULL && strcmp(vectors[i].name, control->name) == 0
                ? control
                : NULL;
        char field[48] = "";
        const bool passed = run_vector(&vectors[i], flip, field, sizeof(field));
        if (passed) {
            (void)printf("ok %zu - %s\n", i + 1u, vectors[i].name);
        } else {
            (void)printf("not ok %zu - %s\n# ORACLE_MISMATCH: %s field=%s\n",
                         i + 1u, vectors[i].name, vectors[i].name, field);
            failed++;
        }
    }
    return failed == 0u ? 0 : 1;
}
