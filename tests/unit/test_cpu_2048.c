#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#define ROM_SIZE 4096u
#define FLAG_CARRY 0x01u
#define FLAG_ZERO 0x02u
#define FLAG_INTERRUPT 0x04u
#define FLAG_DECIMAL 0x08u
#define FLAG_OVERFLOW 0x40u
#define FLAG_NEGATIVE 0x80u
#define CPU_FLAGS 0xcfu

#ifndef TWX_CPU_2048_SOURCE_SHA256
#define TWX_CPU_2048_SOURCE_SHA256 "unconfigured"
#endif

typedef struct expected_access {
    uint16_t address;
    uint8_t value;
    twx_bus_device device;
    bool write;
} expected_access;

typedef struct cpu_expectation {
    const char *name;
    const uint8_t *program;
    size_t program_size;
    uint64_t cycles;
    uint8_t accumulator;
    uint8_t x_register;
    uint8_t y_register;
    uint8_t stack_pointer;
    uint8_t status;
    uint8_t status_mask;
    int ram_offset;
    uint8_t ram_value;
    const expected_access *accesses;
    size_t access_count;
} cpu_expectation;

typedef struct cpu_floor_case {
    const char *pair;
    uint8_t program[3];
    size_t program_size;
    uint64_t cycles;
    uint8_t initial_a;
    uint8_t initial_x;
    uint8_t initial_y;
    uint8_t initial_status;
    uint8_t accumulator;
    uint8_t x_register;
    uint8_t y_register;
    uint8_t stack_pointer;
    uint8_t status;
    int ram_offset;
    uint8_t ram_value;
    uint8_t ram_80;
    uint8_t ram_81;
    uint8_t ram_b0;
    uint8_t ram_b1;
    expected_access accesses[8];
    size_t access_count;
} cpu_floor_case;

#define CART(offset, byte) \
    {(uint16_t)(0x1000u + (offset)), (byte), TWX_BUS_CARTRIDGE, false}
#define TIA(address, byte) \
    {(address), (byte), TWX_BUS_TIA, false}
#define WRITE_TIA(address, byte) \
    {(address), (byte), TWX_BUS_TIA, true}
#define RIOT(address, byte) \
    {(address), (byte), TWX_BUS_RIOT_RAM, false}
#define RIOT_IO(address, byte) \
    {(address), (byte), TWX_BUS_RIOT_IO, false}
#define WRITE_RIOT(address, byte) \
    {(address), (byte), TWX_BUS_RIOT_RAM, true}
#define WRITE_RIOT_IO(address, byte) \
    {(address), (byte), TWX_BUS_RIOT_IO, true}

#define FLOOR_IMPLIED(pair_id, opcode, a0, x0, y0, p0, a1, x1, y1, p1) \
    {pair_id, {opcode, 0u, 0u}, 1u, 2u, a0, x0, y0, p0, a1, x1, y1, \
     0xfdu, p1, -1, 0u, 0u, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0xeau)}, 2u}
#define FLOOR_IMMEDIATE(pair_id, opcode, operand, a0, x0, y0, p0, \
                        a1, x1, y1, p1) \
    {pair_id, {opcode, operand, 0u}, 2u, 2u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, -1, 0u, 0u, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, operand)}, 2u}
#define FLOOR_ZERO_PAGE_READ(pair_id, opcode, data, a0, x0, y0, p0, \
                             a1, x1, y1, p1) \
    {pair_id, {opcode, 0x80u, 0u}, 2u, 3u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, -1, 0u, data, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), RIOT(0x0080u, data)}, 3u}
#define FLOOR_ABSOLUTE_READ(pair_id, opcode, data, a0, x0, y0, p0, \
                            a1, x1, y1, p1) \
    {pair_id, {opcode, 0x80u, 0x00u}, 3u, 4u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, -1, 0u, data, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), CART(2u, 0x00u), \
      RIOT(0x0080u, data)}, 4u}
#define FLOOR_ZERO_PAGE_X_READ(pair_id, opcode, base, data, a0, x0, \
                               y0, p0, a1, x1, y1, p1) \
    {pair_id, {opcode, 0x80u, 0u}, 2u, 4u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, -1, 0u, base, data, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), RIOT(0x0080u, base), \
      RIOT(0x0081u, data)}, 4u}
#define FLOOR_ABSOLUTE_X_READ(pair_id, opcode, data, a0, x0, y0, p0, \
                              a1, x1, y1, p1) \
    {pair_id, {opcode, 0x80u, 0x00u}, 3u, 4u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, -1, 0u, 0u, data, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), CART(2u, 0x00u), \
      RIOT(0x0081u, data)}, 4u}
#define FLOOR_ABSOLUTE_Y_READ(pair_id, opcode, data, a0, x0, y0, p0, \
                              a1, x1, y1, p1) \
    {pair_id, {opcode, 0x80u, 0x00u}, 3u, 4u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, -1, 0u, 0u, data, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), CART(2u, 0x00u), \
      RIOT(0x0081u, data)}, 4u}
#define FLOOR_INDIRECT_Y_READ(pair_id, data, a0, x0, y0, p0, \
                              a1, x1, y1, p1) \
    {pair_id, {0xb1u, 0xb0u, 0u}, 2u, 5u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, -1, 0u, 0u, data, 0x80u, 0x00u, \
     {CART(0u, 0xb1u), CART(1u, 0xb0u), RIOT(0x00b0u, 0x80u), \
      RIOT(0x00b1u, 0x00u), RIOT(0x0081u, data)}, 5u}
#define FLOOR_BRANCH(pair_id, opcode, p0) \
    {pair_id, {opcode, 0x00u, 0u}, 2u, 3u, 0u, 0u, 0u, p0, \
     0u, 0u, 0u, 0xfdu, p0, -1, 0u, 0u, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x00u), CART(2u, 0xeau)}, 3u}
#define FLOOR_ACCUMULATOR(pair_id, opcode, a0, p0, a1, p1) \
    {pair_id, {opcode, 0u, 0u}, 1u, 2u, a0, 0u, 0u, p0, \
     a1, 0u, 0u, 0xfdu, p1, -1, 0u, 0u, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0xeau)}, 2u}
#define FLOOR_ZERO_PAGE_STORE(pair_id, opcode, value, a0, x0, y0, p0, \
                              a1, x1, y1, p1) \
    {pair_id, {opcode, 0x80u, 0u}, 2u, 3u, a0, x0, y0, p0, \
     a1, x1, y1, 0xfdu, p1, 0, value, 0u, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), WRITE_RIOT(0x0080u, value)}, 3u}
#define FLOOR_ZERO_PAGE_X_STORE(pair_id, value) \
    {pair_id, {0x95u, 0x80u, 0u}, 2u, 4u, value, 1u, 0u, 0x24u, \
     value, 1u, 0u, 0xfdu, 0x24u, 1, value, 0x22u, 0u, 0u, 0u, \
     {CART(0u, 0x95u), CART(1u, 0x80u), RIOT(0x0080u, 0x22u), \
      WRITE_RIOT(0x0081u, value)}, 4u}
#define FLOOR_ABSOLUTE_STORE(pair_id, opcode, value) \
    {pair_id, {opcode, 0x80u, 0x00u}, 3u, 4u, value, 0u, 0u, 0x24u, \
     value, 0u, 0u, 0xfdu, 0x24u, 0, value, 0u, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), CART(2u, 0x00u), \
      WRITE_RIOT(0x0080u, value)}, 4u}
#define FLOOR_ABSOLUTE_Y_STORE(pair_id, value) \
    {pair_id, {0x99u, 0x80u, 0x00u}, 3u, 5u, value, 0u, 1u, 0x24u, \
     value, 0u, 1u, 0xfdu, 0x24u, 1, value, 0u, 0x22u, 0u, 0u, \
     {CART(0u, 0x99u), CART(1u, 0x80u), CART(2u, 0x00u), \
      RIOT(0x0081u, 0x22u), WRITE_RIOT(0x0081u, value)}, 5u}
#define FLOOR_ZERO_PAGE_RMW(pair_id, opcode, old_value, new_value, p1) \
    {pair_id, {opcode, 0x80u, 0u}, 2u, 5u, 0u, 0u, 0u, 0x24u, \
     0u, 0u, 0u, 0xfdu, p1, 0, new_value, old_value, 0u, 0u, 0u, \
     {CART(0u, opcode), CART(1u, 0x80u), RIOT(0x0080u, old_value), \
      WRITE_RIOT(0x0080u, old_value), WRITE_RIOT(0x0080u, new_value)}, 5u}

static const uint8_t adc_immediate_program[] = {
    0xa9u, 0x7fu, 0x18u, 0x69u, 0x01u
};
static const expected_access adc_immediate_accesses[] = {
    CART(0u, 0xa9u), CART(1u, 0x7fu), CART(2u, 0x18u),
    CART(3u, 0x69u), CART(3u, 0x69u), CART(4u, 0x01u)
};
static const cpu_expectation adc_immediate_case = {
    "ADC immediate binary overflow", adc_immediate_program,
    sizeof(adc_immediate_program), 6u, 0x80u, 0u, 0u, 0xfdu,
    (uint8_t)(0xe4u), CPU_FLAGS, -1, 0u, adc_immediate_accesses,
    sizeof(adc_immediate_accesses) / sizeof(adc_immediate_accesses[0])
};

static const uint8_t lda_zp_x_program[] = {
    0xa2u, 0x01u, 0xb5u, 0x90u
};
static const expected_access lda_zp_x_accesses[] = {
    CART(0u, 0xa2u), CART(1u, 0x01u),
    CART(2u, 0xb5u), CART(3u, 0x90u),
    RIOT(0x0090u, 0x00u), RIOT(0x0091u, 0x00u)
};
static const cpu_expectation lda_zp_x_case = {
    "LDA zero-page-X unindexed dummy read", lda_zp_x_program,
    sizeof(lda_zp_x_program), 6u, 0x00u, 0x01u, 0x00u, 0xfdu,
    (uint8_t)0x26u, CPU_FLAGS, -1, 0u, lda_zp_x_accesses,
    sizeof(lda_zp_x_accesses) / sizeof(lda_zp_x_accesses[0])
};

static void image_begin(uint8_t image[ROM_SIZE], const uint8_t *program,
                        size_t program_size)
{
    memset(image, 0xeau, ROM_SIZE);
    if (program_size != 0u) {
        memcpy(image, program, program_size);
    }
    image[0xffcu] = 0x00u;
    image[0xffdu] = 0xf0u;
}

static bool advance_clocks(twx_machine *machine,
                           uint64_t clocks,
                           twx_advance_result *result)
{
    const twx_input input = {0};
    twx_output_buffers output = {NULL, 0u, 0u};
    return twx_machine_advance(machine, &input, clocks, &output, result) ==
           TWX_OK;
}

static bool reset_trace_is_exact_at(twx_machine *machine, uint16_t reset_pc)
{
    static const uint16_t addresses[] = {
        0x0000u, 0x0000u, 0x0100u, 0x01ffu, 0x01feu, 0x1ffcu, 0x1ffdu
    };
    size_t i;

    if (twx_test_trace_count(machine) != 7u || machine->test_trace_overflow) {
        return false;
    }
    for (i = 0u; i < 7u; i++) {
        twx_bus_trace_record actual;
        /* The first three reset reads fold to CXM0P (A0-A3 = 0). The
         * 0xFF seed leaves the undriven low six bits set, and the driven
         * collision bits are clear, so each read returns (0 & 0xC0) |
         * (0xFF & 0x3F) = 0x3F. Reads 4-7 are RIOT RAM and cartridge. */
        const uint8_t value = i == 5u ? (uint8_t)reset_pc :
                              (i == 6u ? (uint8_t)(reset_pc >> 8) :
                               (i >= 3u ? 0x00u : 0x3fu));
        const twx_bus_device device = i >= 5u ? TWX_BUS_CARTRIDGE :
                                      (i >= 3u ? TWX_BUS_RIOT_RAM :
                                                TWX_BUS_TIA);
        if (!twx_test_trace_get(machine, i, &actual) ||
            actual.cycle != i + 1u || actual.address != addresses[i] ||
            actual.value != value || actual.device != device || actual.write) {
            return false;
        }
    }
    return true;
}

static bool reset_trace_is_exact(twx_machine *machine)
{
    return reset_trace_is_exact_at(machine, 0xf000u);
}

static bool run_case(const cpu_expectation *expected)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    bool setup_ok;
    bool timing_ok = false;
    bool result_ok = false;
    bool access_ok = false;
    bool ok;
    size_t i;

    image_begin(image, expected->program, expected->program_size);
    setup_ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) ==
                   TWX_OK &&
               machine != NULL &&
               twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                          image, ROM_SIZE) == TWX_OK &&
               advance_clocks(machine, 21u, &result) &&
               result.consumed_color_clocks == 21u &&
               reset_trace_is_exact(machine);
    if (setup_ok) {
        twx_test_trace_clear(machine);
        setup_ok = advance_clocks(machine, expected->cycles * 3u, &result);
    }
    if (setup_ok) {
        timing_ok = result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
                    result.consumed_color_clocks == expected->cycles * 3u &&
                    machine->cpu_cycle_count == expected->cycles + 7u &&
                    expected->access_count == expected->cycles;
        result_ok = machine->program_counter ==
                        (uint16_t)(0xf000u + expected->program_size) &&
                    machine->accumulator == expected->accumulator &&
                    machine->x_register == expected->x_register &&
                    machine->y_register == expected->y_register &&
                    machine->stack_pointer == expected->stack_pointer &&
                    (machine->status & expected->status_mask) ==
                        (expected->status & expected->status_mask);
        if (expected->ram_offset >= 0) {
            result_ok = result_ok &&
                        expected->ram_offset < TWX_RIOT_RAM_SIZE &&
                        machine->riot_ram[(size_t)expected->ram_offset] ==
                            expected->ram_value;
        }
        access_ok = twx_test_trace_count(machine) == expected->access_count &&
                    !machine->test_trace_overflow;
    }
    for (i = 0u; access_ok && i < expected->access_count; i++) {
        twx_bus_trace_record actual;
        const expected_access *want = &expected->accesses[i];
        access_ok = twx_test_trace_get(machine, i, &actual) &&
                    actual.cycle == i + 8u &&
                    actual.address == want->address &&
                    actual.value == want->value &&
                    actual.device == want->device &&
                    actual.write == want->write;
    }
    ok = setup_ok && timing_ok && result_ok && access_ok;
    if (!ok) {
        const char *dimension = !setup_ok
                                    ? "setup"
                                    : (!timing_ok ? "cycle"
                                                  : (!result_ok ? "result"
                                                                : "access"));

        (void)printf("ORACLE_MISMATCH: %s dimension=%s", expected->name,
                     dimension);
        if (machine != NULL) {
            (void)printf(" stop=%d clocks=%llu trace=%zu/%zu A=%02X X=%02X Y=%02X SP=%02X P=%02X PC=%04X\n",
                         (int)result.stop_reason,
                         (unsigned long long)result.consumed_color_clocks,
                         twx_test_trace_count(machine), expected->access_count,
                         machine->accumulator, machine->x_register,
                         machine->y_register, machine->stack_pointer,
                         machine->status, machine->program_counter);
            for (i = 0u; i < twx_test_trace_count(machine); i++) {
                twx_bus_trace_record actual;
                if (twx_test_trace_get(machine, i, &actual)) {
                    (void)printf("  actual[%zu] cycle=%llu address=%04X value=%02X %c device=%d\n",
                                 i, (unsigned long long)actual.cycle,
                                 actual.address, actual.value,
                                 actual.write ? 'W' : 'R',
                                 (int)actual.device);
                }
            }
        } else {
            (void)printf(" setup failed\n");
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool trace_record_matches(const twx_machine *machine,
                                 size_t index,
                                 uint64_t cycle,
                                 const expected_access *expected);

static bool run_floor_case(const cpu_floor_case *expected)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    bool timing_ok;
    bool result_ok;
    bool access_ok;
    size_t i;
    bool ok;

    image_begin(image, expected->program, expected->program_size);
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result) &&
         result.consumed_color_clocks == 21u &&
         reset_trace_is_exact(machine);
    if (ok) {
        twx_test_trace_clear(machine);
        machine->accumulator = expected->initial_a;
        machine->x_register = expected->initial_x;
        machine->y_register = expected->initial_y;
        machine->status = expected->initial_status;
        machine->riot_ram[0u] = expected->ram_80;
        machine->riot_ram[1u] = expected->ram_81;
        machine->riot_ram[0x30u] = expected->ram_b0;
        machine->riot_ram[0x31u] = expected->ram_b1;
        ok = advance_clocks(machine, expected->cycles * 3u, &result);
    }
    timing_ok = ok && result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
                result.consumed_color_clocks == expected->cycles * 3u &&
                machine->cpu_cycle_count == expected->cycles + 7u;
    result_ok = ok && machine->program_counter ==
                          (uint16_t)(0xf000u + expected->program_size) &&
                machine->accumulator == expected->accumulator &&
                machine->x_register == expected->x_register &&
                machine->y_register == expected->y_register &&
                machine->stack_pointer == expected->stack_pointer &&
                (machine->status & CPU_FLAGS) ==
                    (expected->status & CPU_FLAGS) &&
                (expected->ram_offset < 0 ||
                 (expected->ram_offset < TWX_RIOT_RAM_SIZE &&
                  machine->riot_ram[(size_t)expected->ram_offset] ==
                      expected->ram_value));
    access_ok = ok && twx_test_trace_count(machine) ==
                         expected->access_count &&
                expected->access_count == expected->cycles &&
                !machine->test_trace_overflow;
    for (i = 0u; access_ok && i < expected->access_count; i++) {
        access_ok = trace_record_matches(machine, i, i + 8u,
                                         &expected->accesses[i]);
    }
    ok = timing_ok && result_ok && access_ok;
    if (!ok) {
        const char *dimension = !timing_ok && !result_ok && !access_ok
                                    ? "multiple"
                                    : (!timing_ok ? "cycle"
                                                  : (!result_ok ? "result"
                                                                 : "access"));
        (void)printf("ORACLE_MISMATCH: CPU floor pair %s dimension=%s "
                     "stop=%d clocks=%llu trace=%zu/%zu PC=%04X A=%02X "
                     "X=%02X Y=%02X SP=%02X P=%02X\n",
                     expected->pair, dimension,
                     machine == NULL ? -1 : (int)result.stop_reason,
                     (unsigned long long)result.consumed_color_clocks,
                     machine == NULL ? 0u : twx_test_trace_count(machine),
                     expected->access_count,
                     machine == NULL ? 0u : machine->program_counter,
                     machine == NULL ? 0u : machine->accumulator,
                     machine == NULL ? 0u : machine->x_register,
                     machine == NULL ? 0u : machine->y_register,
                     machine == NULL ? 0u : machine->stack_pointer,
                     machine == NULL ? 0u : machine->status);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_riot_power_on_case(void);

static bool run_cpu_floor(void)
{
    static const cpu_floor_case cases[] = {
        FLOOR_IMPLIED("78:impl", 0x78u, 0u, 0u, 0u, 0x20u,
                      0u, 0u, 0u, 0x24u),
        FLOOR_IMPLIED("D8:impl", 0xd8u, 0u, 0u, 0u, 0x2cu,
                      0u, 0u, 0u, 0x24u),
        FLOOR_IMMEDIATE("69:imm", 0x69u, 0x01u, 0x7fu, 0u, 0u, 0x24u,
                        0x80u, 0u, 0u, 0xe4u),
        FLOOR_ZERO_PAGE_READ("65:zp", 0x65u, 0x01u, 0xffu, 0u, 0u,
                             0x24u, 0x00u, 0u, 0u, 0x27u),
        FLOOR_IMMEDIATE("29:imm", 0x29u, 0x0fu, 0xffu, 0u, 0u, 0x24u,
                        0x0fu, 0u, 0u, 0x24u),
        FLOOR_ACCUMULATOR("0A:acc", 0x0au, 0x81u, 0x24u,
                          0x02u, 0x25u),
        FLOOR_BRANCH("90:rel", 0x90u, 0x24u),
        FLOOR_BRANCH("B0:rel", 0xb0u, 0x25u),
        FLOOR_BRANCH("F0:rel", 0xf0u, 0x26u),
        FLOOR_ZERO_PAGE_READ("24:zp", 0x24u, 0xc0u, 0x40u, 0u, 0u,
                             0x24u, 0x40u, 0u, 0u, 0xe4u),
        FLOOR_ABSOLUTE_READ("2C:abs", 0x2cu, 0xc0u, 0x40u, 0u, 0u,
                            0x24u, 0x40u, 0u, 0u, 0xe4u),
        FLOOR_BRANCH("30:rel", 0x30u, 0xa4u),
        FLOOR_BRANCH("D0:rel", 0xd0u, 0x24u),
        FLOOR_BRANCH("10:rel", 0x10u, 0x24u),
        FLOOR_IMPLIED("18:impl", 0x18u, 0u, 0u, 0u, 0x25u,
                      0u, 0u, 0u, 0x24u),
        FLOOR_IMPLIED("38:impl", 0x38u, 0u, 0u, 0u, 0x24u,
                      0u, 0u, 0u, 0x25u),
        FLOOR_IMMEDIATE("C9:imm", 0xc9u, 0x7fu, 0x7fu, 0u, 0u, 0x24u,
                        0x7fu, 0u, 0u, 0x27u),
        FLOOR_ZERO_PAGE_READ("C5:zp", 0xc5u, 0x81u, 0x80u, 0u, 0u,
                             0x24u, 0x80u, 0u, 0u, 0xa4u),
        FLOOR_ZERO_PAGE_X_READ("D5:zp-X", 0xd5u, 0x11u, 0x80u,
                               0x80u, 0x01u, 0u, 0x24u,
                               0x80u, 0x01u, 0u, 0x27u),
        FLOOR_IMMEDIATE("E0:imm", 0xe0u, 0x7fu, 0u, 0x80u, 0u, 0x24u,
                        0u, 0x80u, 0u, 0x25u),
        FLOOR_ZERO_PAGE_READ("E4:zp", 0xe4u, 0x01u, 0u, 0u, 0u,
                             0x24u, 0u, 0u, 0u, 0xa4u),
        FLOOR_IMMEDIATE("C0:imm", 0xc0u, 0x05u, 0u, 0u, 0x05u, 0x24u,
                        0u, 0u, 0x05u, 0x27u),
        FLOOR_ZERO_PAGE_RMW("C6:zp", 0xc6u, 0x80u, 0x7fu, 0x24u),
        FLOOR_IMPLIED("CA:impl", 0xcau, 0u, 0u, 0u, 0x24u,
                      0u, 0xffu, 0u, 0xa4u),
        FLOOR_IMPLIED("88:impl", 0x88u, 0u, 0u, 0u, 0x24u,
                      0u, 0u, 0xffu, 0xa4u),
        FLOOR_IMMEDIATE("49:imm", 0x49u, 0xffu, 0x55u, 0u, 0u, 0x24u,
                        0xaau, 0u, 0u, 0xa4u),
        FLOOR_ZERO_PAGE_RMW("E6:zp", 0xe6u, 0x7fu, 0x80u, 0xa4u),
        FLOOR_IMPLIED("E8:impl", 0xe8u, 0u, 0xffu, 0u, 0x24u,
                      0u, 0u, 0u, 0x26u),
        FLOOR_IMPLIED("C8:impl", 0xc8u, 0u, 0u, 0xffu, 0x24u,
                      0u, 0u, 0u, 0x26u),
        {"4C:abs", {0x4cu, 0x03u, 0xf0u}, 3u, 3u,
         0u, 0u, 0u, 0x24u, 0u, 0u, 0u, 0xfdu, 0x24u,
         -1, 0u, 0u, 0u, 0u, 0u,
         {CART(0u, 0x4cu), CART(1u, 0x03u), CART(2u, 0xf0u)}, 3u},
        FLOOR_IMMEDIATE("A9:imm", 0xa9u, 0x80u, 0u, 0u, 0u, 0x24u,
                        0x80u, 0u, 0u, 0xa4u),
        FLOOR_ZERO_PAGE_READ("A5:zp", 0xa5u, 0x80u, 0u, 0u, 0u,
                             0x24u, 0x80u, 0u, 0u, 0xa4u),
        FLOOR_ZERO_PAGE_X_READ("B5:zp-X", 0xb5u, 0u, 0x80u,
                               0u, 0x01u, 0u, 0x24u,
                               0x80u, 0x01u, 0u, 0xa4u),
        FLOOR_ABSOLUTE_READ("AD:abs", 0xadu, 0x80u, 0u, 0u, 0u,
                            0x24u, 0x80u, 0u, 0u, 0xa4u),
        FLOOR_ABSOLUTE_X_READ("BD:abs-X", 0xbdu, 0x80u,
                              0u, 0x01u, 0u, 0x24u,
                              0x80u, 0x01u, 0u, 0xa4u),
        FLOOR_ABSOLUTE_Y_READ("B9:abs-Y", 0xb9u, 0x80u,
                              0u, 0u, 0x01u, 0x24u,
                              0x80u, 0u, 0x01u, 0xa4u),
        FLOOR_INDIRECT_Y_READ("B1:(zp),Y", 0x80u,
                              0u, 0u, 0x01u, 0x24u,
                              0x80u, 0u, 0x01u, 0xa4u),
        FLOOR_IMMEDIATE("A2:imm", 0xa2u, 0x80u, 0u, 0u, 0u, 0x24u,
                        0u, 0x80u, 0u, 0xa4u),
        FLOOR_ZERO_PAGE_READ("A6:zp", 0xa6u, 0x80u, 0u, 0u, 0u,
                             0x24u, 0u, 0x80u, 0u, 0xa4u),
        FLOOR_IMMEDIATE("A0:imm", 0xa0u, 0x80u, 0u, 0u, 0u, 0x24u,
                        0u, 0u, 0x80u, 0xa4u),
        FLOOR_ZERO_PAGE_READ("A4:zp", 0xa4u, 0x80u, 0u, 0u, 0u,
                             0x24u, 0u, 0u, 0x80u, 0xa4u),
        FLOOR_ACCUMULATOR("4A:acc", 0x4au, 0x01u, 0x24u,
                          0x00u, 0x27u),
        FLOOR_IMPLIED("EA:impl", 0xeau, 0u, 0u, 0u, 0x24u,
                      0u, 0u, 0u, 0x24u),
        FLOOR_ZERO_PAGE_READ("05:zp", 0x05u, 0xf0u, 0x0fu, 0u, 0u,
                             0x24u, 0xffu, 0u, 0u, 0xa4u),
        FLOOR_ZERO_PAGE_READ("E5:zp", 0xe5u, 0x29u, 0x44u, 0u, 0u,
                             0x25u, 0x1bu, 0u, 0u, 0x25u),
        FLOOR_IMPLIED("F8:impl", 0xf8u, 0u, 0u, 0u, 0x24u,
                      0u, 0u, 0u, 0x2cu),
        FLOOR_ZERO_PAGE_STORE("85:zp", 0x85u, 0x5au, 0x5au, 0u, 0u,
                              0x24u, 0x5au, 0u, 0u, 0x24u),
        FLOOR_ZERO_PAGE_X_STORE("95:zp-X", 0x5au),
        FLOOR_ABSOLUTE_STORE("8D:abs", 0x8du, 0x5au),
        FLOOR_ABSOLUTE_Y_STORE("99:abs-Y", 0x5au),
        FLOOR_ZERO_PAGE_STORE("86:zp", 0x86u, 0x91u, 0u, 0x91u, 0u,
                              0x24u, 0u, 0x91u, 0u, 0x24u),
        FLOOR_ZERO_PAGE_STORE("84:zp", 0x84u, 0x42u, 0u, 0u, 0x42u,
                              0x24u, 0u, 0u, 0x42u, 0x24u),
        FLOOR_IMPLIED("AA:impl", 0xaau, 0x80u, 0u, 0u, 0x24u,
                      0x80u, 0x80u, 0u, 0xa4u),
        FLOOR_IMPLIED("A8:impl", 0xa8u, 0x80u, 0u, 0u, 0x24u,
                      0x80u, 0u, 0x80u, 0xa4u),
        FLOOR_IMPLIED("BA:impl", 0xbau, 0u, 0u, 0u, 0x24u,
                      0u, 0xfdu, 0u, 0xa4u),
        FLOOR_IMPLIED("8A:impl", 0x8au, 0u, 0x80u, 0u, 0x24u,
                      0x80u, 0x80u, 0u, 0xa4u),
        {"9A:impl", {0x9au, 0u, 0u}, 1u, 2u,
         0u, 0x80u, 0u, 0x24u, 0u, 0x80u, 0u, 0x80u, 0x24u,
         -1, 0u, 0u, 0u, 0u, 0u,
         {CART(0u, 0x9au), CART(1u, 0xeau)}, 2u}
    };
    const size_t case_count = sizeof(cases) / sizeof(cases[0]);
    size_t i;

    if (case_count != 57u) {
        (void)printf("ORACLE_MISMATCH: CPU floor has %zu cases, expected 57\n",
                     case_count);
        return false;
    }
    for (i = 0u; i < case_count; i++) {
        (void)printf("FLOOR_PAIR:%s\n", cases[i].pair);
        if (!run_floor_case(&cases[i])) {
            return false;
        }
    }
    if (!run_riot_power_on_case()) {
        return false;
    }
    (void)puts("PASS: cpu_2048 floor results, cycles, bus accesses (57 pairs)");
    return true;
}

static bool trace_record_matches(const twx_machine *machine,
                                 size_t index,
                                 uint64_t cycle,
                                 const expected_access *expected)
{
    twx_bus_trace_record actual;

    return twx_test_trace_get(machine, index, &actual) &&
           actual.cycle == cycle && actual.address == expected->address &&
           actual.value == expected->value &&
           actual.device == expected->device &&
           actual.write == expected->write;
}

static bool machine_state_and_trace_equal(const twx_machine *left,
                                          const twx_machine *right)
{
    size_t i;

    if (left->guest_color_clock != right->guest_color_clock ||
        left->cpu_cycle_count != right->cpu_cycle_count ||
        left->cpu_divider_phase != right->cpu_divider_phase ||
        left->cpu_stage != right->cpu_stage ||
        left->micro_op != right->micro_op ||
        left->program_counter != right->program_counter ||
        left->accumulator != right->accumulator ||
        left->x_register != right->x_register ||
        left->y_register != right->y_register ||
        left->status != right->status ||
        left->riot_timer_value != right->riot_timer_value ||
        left->riot_timer_phase != right->riot_timer_phase ||
        left->riot_timer_interrupt_flag != right->riot_timer_interrupt_flag ||
        left->horizontal_clock != right->horizontal_clock ||
        twx_test_trace_count(left) != twx_test_trace_count(right) ||
        left->test_trace_overflow || right->test_trace_overflow) {
        return false;
    }
    for (i = 0u; i < twx_test_trace_count(left); i++) {
        twx_bus_trace_record left_record;
        twx_bus_trace_record right_record;

        if (!twx_test_trace_get(left, i, &left_record) ||
            !twx_test_trace_get(right, i, &right_record) ||
            left_record.cycle != right_record.cycle ||
            left_record.address != right_record.address ||
            left_record.value != right_record.value ||
            left_record.device != right_record.device ||
            left_record.write != right_record.write) {
            return false;
        }
    }
    return true;
}

static bool run_split_budget_case(const cpu_expectation *expected)
{
    uint8_t image[ROM_SIZE];
    twx_machine *continuous = NULL;
    twx_machine *split = NULL;
    twx_advance_result result = {0};
    uint64_t cycle;
    bool ok;

    image_begin(image, expected->program, expected->program_size);
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &continuous) ==
             TWX_OK &&
         twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &split) == TWX_OK &&
         continuous != NULL && split != NULL &&
         twx_machine_load_cartridge(continuous, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         twx_machine_load_cartridge(split, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(continuous, 21u, &result) &&
         advance_clocks(split, 21u, &result);
    if (ok) {
        twx_test_trace_clear(continuous);
        twx_test_trace_clear(split);
    }
    for (cycle = 0u; ok && cycle < expected->cycles; cycle++) {
        ok = advance_clocks(continuous, 3u, &result) &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             advance_clocks(split, 1u, &result) &&
             advance_clocks(split, 2u, &result) &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             machine_state_and_trace_equal(continuous, split);
    }
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: split budget indexed case %s\n",
                     expected->name);
    }
    twx_machine_destroy(continuous);
    twx_machine_destroy(split);
    return ok;
}

static bool run_indexed_wsync_store(void)
{
    static const uint8_t program[] = {
        0xa9u, 0x5au, 0xa2u, 0x00u, 0x95u, 0x02u
    };
    static const expected_access accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x5au),
        CART(2u, 0xa2u), CART(3u, 0x00u),
        CART(4u, 0x95u), CART(5u, 0x02u),
        TIA(0x0002u, 0x02u), WRITE_TIA(0x0002u, 0x5au)
    };
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    uint8_t timer_before_wait = 0u;
    uint16_t horizontal_before_wait = 0u;
    size_t i;
    bool wait_started = false;
    bool ok;

    image_begin(image, program, sizeof(program));
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result);
    if (ok) {
        twx_test_trace_clear(machine);
        machine->riot_timer_value = 0x40u;
        machine->riot_timer_prescale = 1u;
        machine->riot_timer_phase = 1u;
        machine->riot_timer_running = true;
        ok = advance_clocks(machine, 21u, &result) &&
             result.consumed_color_clocks == 21u &&
             twx_test_trace_count(machine) == 7u &&
             machine->cpu_stage == TWX_CPU_EXECUTE &&
             machine->micro_op == 2u;
        if (ok) {
            /* RDY is already asserted on the final indexed write cycle. */
            machine->tia_wsync_wait = true;
        }
    }
    if (ok) {
        ok = advance_clocks(machine, 3u, &result) &&
             result.consumed_color_clocks == 3u &&
             machine->tia_wsync_wait &&
             machine->cpu_stage == TWX_CPU_FETCH &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses) / sizeof(accesses[0]);
    }
    for (i = 0u; ok && i < sizeof(accesses) / sizeof(accesses[0]); i++) {
        ok = trace_record_matches(machine, i, i + 8u, &accesses[i]);
    }
    if (ok) {
        const uint16_t expected_horizontal =
            (uint16_t)((machine->horizontal_clock + 6u) %
                       TWX_COLOR_CLOCKS_PER_LINE);
        const uint64_t cycles_before_wait = machine->cpu_cycle_count;

        timer_before_wait = machine->riot_timer_value;
        horizontal_before_wait = expected_horizontal;
        wait_started = true;
        ok = advance_clocks(machine, 6u, &result) &&
             result.consumed_color_clocks == 6u &&
             machine->cpu_cycle_count == cycles_before_wait + 2u &&
             machine->riot_timer_value == (uint8_t)(timer_before_wait - 2u) &&
             machine->horizontal_clock == horizontal_before_wait &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses) / sizeof(accesses[0]) &&
             !machine->test_trace_overflow;
    }
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: indexed STA WSYNC write and held fetch "
                     "trace=%zu cpu=%llu stage=%d op=%u wait=%u timer=%u "
                     "hclock=%u timer_before=%u hclock_expected=%u\n",
                     machine == NULL ? 0u : twx_test_trace_count(machine),
                     (unsigned long long)(machine == NULL
                                              ? 0u
                                              : machine->cpu_cycle_count),
                     machine == NULL ? -1 : (int)machine->cpu_stage,
                     machine == NULL ? 0u : (unsigned int)machine->micro_op,
                     machine == NULL ? 0u :
                         (unsigned int)machine->tia_wsync_wait,
                     machine == NULL ? 0u :
                         (unsigned int)machine->riot_timer_value,
                     machine == NULL ? 0u :
                         (unsigned int)machine->horizontal_clock,
                     wait_started ? (unsigned int)timer_before_wait : 0u,
                     wait_started ? (unsigned int)horizontal_before_wait :
                                    0u);
        if (machine != NULL) {
            for (i = 0u; i < twx_test_trace_count(machine); i++) {
                twx_bus_trace_record actual;

                if (twx_test_trace_get(machine, i, &actual)) {
                    (void)printf("  actual[%zu] cycle=%llu address=%04X "
                                 "value=%02X %c device=%d\n",
                                 i, (unsigned long long)actual.cycle,
                                 actual.address, actual.value,
                                 actual.write ? 'W' : 'R',
                                 (int)actual.device);
                }
            }
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_indexed_wsync_read_stall(void)
{
    static const uint8_t program[] = {
        0xa2u, 0x01u, 0xb5u, 0x90u
    };
    static const expected_access operand_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x01u),
        CART(2u, 0xb5u), CART(3u, 0x90u)
    };
    static const expected_access indexed_accesses[] = {
        RIOT(0x0090u, 0x00u), RIOT(0x0091u, 0x00u)
    };
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    uint8_t timer_before_wait;
    uint16_t horizontal_before_wait;
    size_t i;
    bool ok;

    image_begin(image, program, sizeof(program));
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result);
    if (ok) {
        twx_test_trace_clear(machine);
        machine->riot_timer_value = 0x40u;
        machine->riot_timer_prescale = 1u;
        machine->riot_timer_phase = 1u;
        machine->riot_timer_running = true;
        ok = advance_clocks(machine, 12u, &result) &&
             twx_test_trace_count(machine) ==
                 sizeof(operand_accesses) / sizeof(operand_accesses[0]) &&
             machine->cpu_stage == TWX_CPU_EXECUTE &&
             machine->micro_op == 1u;
    }
    for (i = 0u; ok && i < sizeof(operand_accesses) /
                              sizeof(operand_accesses[0]); i++) {
        ok = trace_record_matches(machine, i, i + 8u, &operand_accesses[i]);
    }
    if (ok) {
        const uint64_t cycles_before_wait = machine->cpu_cycle_count;

        timer_before_wait = machine->riot_timer_value;
        horizontal_before_wait = (uint16_t)(
            (machine->horizontal_clock + 6u) % TWX_COLOR_CLOCKS_PER_LINE);
        machine->tia_wsync_wait = true;
        ok = advance_clocks(machine, 6u, &result) &&
             result.consumed_color_clocks == 6u &&
             machine->cpu_cycle_count == cycles_before_wait + 2u &&
             machine->riot_timer_value == (uint8_t)(timer_before_wait - 2u) &&
             machine->horizontal_clock == horizontal_before_wait &&
             machine->micro_op == 1u &&
             twx_test_trace_count(machine) ==
                 sizeof(operand_accesses) / sizeof(operand_accesses[0]);
    }
    if (ok) {
        machine->tia_wsync_wait = false;
        ok = advance_clocks(machine, 6u, &result) &&
             machine->accumulator == 0u && machine->x_register == 1u &&
             machine->status == 0x26u && machine->program_counter == 0xf004u &&
             machine->cpu_cycle_count == 15u &&
             twx_test_trace_count(machine) == 6u &&
             !machine->test_trace_overflow;
    }
    for (i = 0u; ok && i < sizeof(indexed_accesses) /
                              sizeof(indexed_accesses[0]); i++) {
        ok = trace_record_matches(machine, i + 4u, i + 14u,
                                  &indexed_accesses[i]);
    }
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: indexed read stall repeats or loses a bus phase "
                     "trace=%zu cpu=%llu stage=%d op=%u wait=%u A=%02X X=%02X "
                     "P=%02X PC=%04X timer=%u timer_before=%u hclock=%u "
                     "hclock_expected=%u\n",
                     machine == NULL ? 0u : twx_test_trace_count(machine),
                     (unsigned long long)(machine == NULL
                                              ? 0u
                                              : machine->cpu_cycle_count),
                     machine == NULL ? -1 : (int)machine->cpu_stage,
                     machine == NULL ? 0u : (unsigned int)machine->micro_op,
                     machine == NULL ? 0u :
                         (unsigned int)machine->tia_wsync_wait,
                     machine == NULL ? 0u :
                         (unsigned int)machine->accumulator,
                     machine == NULL ? 0u :
                         (unsigned int)machine->x_register,
                     machine == NULL ? 0u : (unsigned int)machine->status,
                     machine == NULL ? 0u :
                         (unsigned int)machine->program_counter,
                     machine == NULL ? 0u :
                         (unsigned int)machine->riot_timer_value,
                     (unsigned int)timer_before_wait,
                     machine == NULL ? 0u :
                         (unsigned int)machine->horizontal_clock,
                     (unsigned int)horizontal_before_wait);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_interleaved_indexed_cases(void)
{
    static const uint8_t program[] = {0xb5u, 0x90u};
    static const expected_access left_accesses[] = {
        CART(0u, 0xb5u), CART(1u, 0x90u),
        RIOT(0x0090u, 0x00u), RIOT(0x0091u, 0x5au)
    };
    static const expected_access right_accesses[] = {
        CART(0u, 0xb5u), CART(1u, 0x90u),
        RIOT(0x0090u, 0xa5u), RIOT(0x0090u, 0xa5u)
    };
    uint8_t image[ROM_SIZE];
    twx_machine *left = NULL;
    twx_machine *right = NULL;
    twx_advance_result result = {0};
    size_t cycle;
    bool ok;

    image_begin(image, program, sizeof(program));
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &left) == TWX_OK &&
         twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &right) == TWX_OK &&
         left != NULL && right != NULL &&
         twx_machine_load_cartridge(left, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         twx_machine_load_cartridge(right, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(left, 21u, &result) &&
         advance_clocks(right, 21u, &result);
    if (ok) {
        left->x_register = 1u;
        left->riot_ram[0x10u] = 0u;
        left->riot_ram[0x11u] = 0x5au;
        right->x_register = 0u;
        right->riot_ram[0x10u] = 0xa5u;
        right->riot_ram[0x11u] = 0u;
        twx_test_trace_clear(left);
        twx_test_trace_clear(right);
    }
    for (cycle = 0u; ok && cycle < 4u; cycle++) {
        ok = advance_clocks(left, 3u, &result) &&
             advance_clocks(right, 3u, &result) &&
             left->cpu_cycle_count == right->cpu_cycle_count &&
             twx_test_trace_count(left) == cycle + 1u &&
             twx_test_trace_count(right) == cycle + 1u;
    }
    for (cycle = 0u; ok && cycle < 4u; cycle++) {
        ok = trace_record_matches(left, cycle, cycle + 8u,
                                  &left_accesses[cycle]) &&
             trace_record_matches(right, cycle, cycle + 8u,
                                  &right_accesses[cycle]);
    }
    ok = ok && left->accumulator == 0x5au && left->x_register == 1u &&
         left->status == 0x24u && left->program_counter == 0xf002u &&
         right->accumulator == 0xa5u && right->x_register == 0u &&
         right->status == 0xa4u && right->program_counter == 0xf002u &&
         !left->test_trace_overflow && !right->test_trace_overflow;
    if (!ok) {
        (void)puts("ORACLE_MISMATCH: interleaved indexed machines share state");
    }
    twx_machine_destroy(left);
    twx_machine_destroy(right);
    return ok;
}

static bool run_indexed_cases(void)
{
    static const uint8_t lda_zp_x_wrap_program[] = {
        0xa2u, 0x01u, 0xb5u, 0xffu
    };
    static const expected_access lda_zp_x_wrap_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x01u),
        CART(2u, 0xb5u), CART(3u, 0xffu),
        RIOT(0x00ffu, 0x00u), TIA(0x0000u, 0x00u)
    };
    static const cpu_expectation lda_zp_x_wrap_case = {
        "LDA zero-page-X wraps through zero", lda_zp_x_wrap_program,
        sizeof(lda_zp_x_wrap_program), 6u, 0x00u, 0x01u, 0u, 0xfdu,
        0x26u, CPU_FLAGS, -1, 0u, lda_zp_x_wrap_accesses,
        sizeof(lda_zp_x_wrap_accesses) /
            sizeof(lda_zp_x_wrap_accesses[0])
    };

    static const uint8_t lda_abs_x_program[] = {
        0xa9u, 0x5au, 0x8du, 0x91u, 0x00u,
        0xa2u, 0x01u, 0xbdu, 0x90u, 0x00u
    };
    static const expected_access lda_abs_x_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x5au),
        CART(2u, 0x8du), CART(3u, 0x91u), CART(4u, 0x00u),
        WRITE_RIOT(0x0091u, 0x5au),
        CART(5u, 0xa2u), CART(6u, 0x01u),
        CART(7u, 0xbdu), CART(8u, 0x90u), CART(9u, 0x00u),
        RIOT(0x0091u, 0x5au)
    };
    static const cpu_expectation lda_abs_x_case = {
        "LDA absolute-X without page crossing", lda_abs_x_program,
        sizeof(lda_abs_x_program), 12u, 0x5au, 0x01u, 0u, 0xfdu,
        0x24u, CPU_FLAGS, 0x11, 0x5au, lda_abs_x_accesses,
        sizeof(lda_abs_x_accesses) / sizeof(lda_abs_x_accesses[0])
    };

    static const uint8_t lda_abs_x_cross_program[] = {
        0xa2u, 0x01u, 0xbdu, 0xffu, 0x00u
    };
    static const expected_access lda_abs_x_cross_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x01u),
        CART(2u, 0xbdu), CART(3u, 0xffu), CART(4u, 0x00u),
        TIA(0x0000u, 0x00u), TIA(0x0100u, 0x00u)
    };
    static const cpu_expectation lda_abs_x_cross_case = {
        "LDA absolute-X crosses through provisional page",
        lda_abs_x_cross_program, sizeof(lda_abs_x_cross_program), 7u,
        0x00u, 0x01u, 0u, 0xfdu, 0x26u, CPU_FLAGS, -1, 0u,
        lda_abs_x_cross_accesses,
        sizeof(lda_abs_x_cross_accesses) /
            sizeof(lda_abs_x_cross_accesses[0])
    };

    static const uint8_t lda_abs_y_program[] = {
        0xa9u, 0x5au, 0x8du, 0x91u, 0x00u,
        0xa0u, 0x01u, 0xb9u, 0x90u, 0x00u
    };
    static const expected_access lda_abs_y_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x5au),
        CART(2u, 0x8du), CART(3u, 0x91u), CART(4u, 0x00u),
        WRITE_RIOT(0x0091u, 0x5au),
        CART(5u, 0xa0u), CART(6u, 0x01u),
        CART(7u, 0xb9u), CART(8u, 0x90u), CART(9u, 0x00u),
        RIOT(0x0091u, 0x5au)
    };
    static const cpu_expectation lda_abs_y_case = {
        "LDA absolute-Y without page crossing", lda_abs_y_program,
        sizeof(lda_abs_y_program), 12u, 0x5au, 0u, 0x01u, 0xfdu,
        0x24u, CPU_FLAGS, 0x11, 0x5au, lda_abs_y_accesses,
        sizeof(lda_abs_y_accesses) / sizeof(lda_abs_y_accesses[0])
    };

    static const uint8_t lda_abs_y_cross_program[] = {
        0xa0u, 0x01u, 0xb9u, 0xffu, 0x00u
    };
    static const expected_access lda_abs_y_cross_accesses[] = {
        CART(0u, 0xa0u), CART(1u, 0x01u),
        CART(2u, 0xb9u), CART(3u, 0xffu), CART(4u, 0x00u),
        TIA(0x0000u, 0x00u), TIA(0x0100u, 0x00u)
    };
    static const cpu_expectation lda_abs_y_cross_case = {
        "LDA absolute-Y crosses through provisional page",
        lda_abs_y_cross_program, sizeof(lda_abs_y_cross_program), 7u,
        0x00u, 0u, 0x01u, 0xfdu, 0x26u, CPU_FLAGS, -1, 0u,
        lda_abs_y_cross_accesses,
        sizeof(lda_abs_y_cross_accesses) /
            sizeof(lda_abs_y_cross_accesses[0])
    };

    static const uint8_t cmp_zp_x_program[] = {
        0xa9u, 0x5au, 0x85u, 0x91u, 0xa2u, 0x01u, 0xd5u, 0x90u
    };
    static const expected_access cmp_zp_x_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x5au),
        CART(2u, 0x85u), CART(3u, 0x91u), WRITE_RIOT(0x0091u, 0x5au),
        CART(4u, 0xa2u), CART(5u, 0x01u),
        CART(6u, 0xd5u), CART(7u, 0x90u),
        RIOT(0x0090u, 0x00u), RIOT(0x0091u, 0x5au)
    };
    static const cpu_expectation cmp_zp_x_case = {
        "CMP zero-page-X uses the indexed effective read", cmp_zp_x_program,
        sizeof(cmp_zp_x_program), 11u, 0x5au, 0x01u, 0u, 0xfdu,
        0x27u, CPU_FLAGS, 0x11, 0x5au, cmp_zp_x_accesses,
        sizeof(cmp_zp_x_accesses) / sizeof(cmp_zp_x_accesses[0])
    };

    static const uint8_t sta_zp_x_program[] = {
        0xa9u, 0x5au, 0xa2u, 0x01u, 0x95u, 0x90u
    };
    static const expected_access sta_zp_x_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x5au),
        CART(2u, 0xa2u), CART(3u, 0x01u),
        CART(4u, 0x95u), CART(5u, 0x90u),
        RIOT(0x0090u, 0x00u), WRITE_RIOT(0x0091u, 0x5au)
    };
    static const cpu_expectation sta_zp_x_case = {
        "STA zero-page-X dummy read and effective write", sta_zp_x_program,
        sizeof(sta_zp_x_program), 8u, 0x5au, 0x01u, 0u, 0xfdu,
        0x24u, CPU_FLAGS, 0x11, 0x5au, sta_zp_x_accesses,
        sizeof(sta_zp_x_accesses) / sizeof(sta_zp_x_accesses[0])
    };

    static const uint8_t sta_abs_y_program[] = {
        0xa0u, 0x01u, 0xa9u, 0x5au, 0x99u, 0xffu, 0x00u
    };
    static const expected_access sta_abs_y_accesses[] = {
        CART(0u, 0xa0u), CART(1u, 0x01u),
        CART(2u, 0xa9u), CART(3u, 0x5au),
        CART(4u, 0x99u), CART(5u, 0xffu), CART(6u, 0x00u),
        TIA(0x0000u, 0x00u), WRITE_TIA(0x0100u, 0x5au)
    };
    static const cpu_expectation sta_abs_y_case = {
        "STA absolute-Y uses fixed provisional-read cycle",
        sta_abs_y_program, sizeof(sta_abs_y_program), 9u,
        0x5au, 0u, 0x01u, 0xfdu, 0x24u, CPU_FLAGS, -1, 0u,
        sta_abs_y_accesses,
        sizeof(sta_abs_y_accesses) / sizeof(sta_abs_y_accesses[0])
    };

    static const uint8_t lda_indirect_y_program[] = {
        0xa9u, 0x91u, 0x85u, 0xb0u, 0xa9u, 0x01u, 0x85u, 0xb1u,
        0xa9u, 0x5au, 0x8du, 0x91u, 0x01u, 0xa0u, 0x00u,
        0xb1u, 0xb0u
    };
    static const expected_access lda_indirect_y_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x91u),
        CART(2u, 0x85u), CART(3u, 0xb0u), WRITE_RIOT(0x00b0u, 0x91u),
        CART(4u, 0xa9u), CART(5u, 0x01u),
        CART(6u, 0x85u), CART(7u, 0xb1u), WRITE_RIOT(0x00b1u, 0x01u),
        CART(8u, 0xa9u), CART(9u, 0x5au),
        CART(10u, 0x8du), CART(11u, 0x91u), CART(12u, 0x01u),
        WRITE_RIOT(0x0191u, 0x5au),
        CART(13u, 0xa0u), CART(14u, 0x00u),
        CART(15u, 0xb1u), CART(16u, 0xb0u),
        RIOT(0x00b0u, 0x91u), RIOT(0x00b1u, 0x01u),
        RIOT(0x0191u, 0x5au)
    };
    static const cpu_expectation lda_indirect_y_case = {
        "LDA indirect-Y reads pointer then effective address",
        lda_indirect_y_program, sizeof(lda_indirect_y_program), 23u,
        0x5au, 0u, 0u, 0xfdu, 0x24u, CPU_FLAGS, 0x11, 0x5au,
        lda_indirect_y_accesses,
        sizeof(lda_indirect_y_accesses) /
            sizeof(lda_indirect_y_accesses[0])
    };

    static const uint8_t lda_indirect_y_cross_program[] = {
        0xa9u, 0xffu, 0x85u, 0xb0u, 0xa9u, 0x00u,
        0x85u, 0xb1u, 0xa0u, 0x01u, 0xb1u, 0xb0u
    };
    static const expected_access lda_indirect_y_cross_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0xffu),
        CART(2u, 0x85u), CART(3u, 0xb0u), WRITE_RIOT(0x00b0u, 0xffu),
        CART(4u, 0xa9u), CART(5u, 0x00u),
        CART(6u, 0x85u), CART(7u, 0xb1u), WRITE_RIOT(0x00b1u, 0x00u),
        CART(8u, 0xa0u), CART(9u, 0x01u),
        CART(10u, 0xb1u), CART(11u, 0xb0u),
        RIOT(0x00b0u, 0xffu), RIOT(0x00b1u, 0x00u),
        TIA(0x0000u, 0x00u), TIA(0x0100u, 0x00u)
    };
    static const cpu_expectation lda_indirect_y_cross_case = {
        "LDA indirect-Y crossing performs provisional and corrected reads",
        lda_indirect_y_cross_program, sizeof(lda_indirect_y_cross_program),
        18u, 0x00u, 0u, 0x01u, 0xfdu, 0x26u, CPU_FLAGS, -1, 0u,
        lda_indirect_y_cross_accesses,
        sizeof(lda_indirect_y_cross_accesses) /
            sizeof(lda_indirect_y_cross_accesses[0])
    };

    static const uint8_t pointer_wrap_program[] = {
        0xa0u, 0x00u, 0xb1u, 0xffu
    };
    static const expected_access pointer_wrap_accesses[] = {
        CART(0u, 0xa0u), CART(1u, 0x00u),
        CART(2u, 0xb1u), CART(3u, 0xffu),
        RIOT(0x00ffu, 0x00u), TIA(0x0000u, 0x00u),
        TIA(0x0000u, 0x00u)
    };
    static const cpu_expectation pointer_wrap_case = {
        "indirect-Y pointer high byte wraps FF to zero",
        pointer_wrap_program, sizeof(pointer_wrap_program), 7u,
        0x00u, 0u, 0u, 0xfdu, 0x26u, CPU_FLAGS, -1, 0u,
        pointer_wrap_accesses,
        sizeof(pointer_wrap_accesses) / sizeof(pointer_wrap_accesses[0])
    };

    const cpu_expectation *cases[] = {
        &lda_zp_x_case, &lda_zp_x_wrap_case, &lda_abs_x_case,
        &lda_abs_x_cross_case, &lda_abs_y_case, &lda_abs_y_cross_case,
        &cmp_zp_x_case, &sta_zp_x_case, &sta_abs_y_case,
        &lda_indirect_y_case, &lda_indirect_y_cross_case, &pointer_wrap_case
    };
    size_t i;
    bool ok = true;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (!run_case(cases[i])) {
            ok = false;
        }
    }
    if (!run_split_budget_case(&lda_indirect_y_cross_case) ||
        !run_indexed_wsync_store() || !run_indexed_wsync_read_stall() ||
        !run_interleaved_indexed_cases()) {
        ok = false;
    }
    return ok;
}

static bool run_wsync_store(const char *name,
                            const uint8_t *program,
                            size_t program_size,
                            uint64_t cycles_before_write,
                            uint16_t address,
                            uint8_t value,
                            size_t ram_offset)
{
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    twx_bus_trace_record actual;
    const size_t expected_trace_before = (size_t)cycles_before_write;
    bool ok;

    image_begin(image, program, program_size);
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result) &&
         reset_trace_is_exact(machine);
    if (ok) {
        twx_test_trace_clear(machine);
        ok = advance_clocks(machine, cycles_before_write * 3u, &result) &&
             twx_test_trace_count(machine) == expected_trace_before &&
             machine->cpu_stage == TWX_CPU_EXECUTE;
    }
    if (ok) {
        machine->tia_wsync_wait = true;
        ok = advance_clocks(machine, 3u, &result) &&
             result.consumed_color_clocks == 3u &&
             twx_test_trace_count(machine) == expected_trace_before + 1u &&
             twx_test_trace_get(machine, expected_trace_before, &actual) &&
             actual.cycle == cycles_before_write + 8u &&
             actual.address == address && actual.value == value &&
             actual.device == TWX_BUS_RIOT_RAM && actual.write &&
             machine->riot_ram[ram_offset] == value &&
             machine->cpu_stage == TWX_CPU_FETCH;
    }
    if (ok) {
        ok = advance_clocks(machine, 6u, &result) &&
             result.consumed_color_clocks == 6u &&
             twx_test_trace_count(machine) == expected_trace_before + 1u &&
             !machine->test_trace_overflow;
    }
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: WSYNC write phase %s", name);
        if (machine != NULL) {
            (void)printf(" stop=%d trace=%zu expected=%zu RAM[%zu]=%02X\n",
                         (int)result.stop_reason,
                         twx_test_trace_count(machine),
                         expected_trace_before + 1u, ram_offset,
                         machine->riot_ram[ram_offset]);
        } else {
            (void)printf(" setup failed\n");
        }
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_timer_bit_side_effect_case(void)
{
    static const uint8_t program[] = {
        0xa9u, 0x00u, 0x8du, 0x94u, 0x02u,
        0x2cu, 0x85u, 0x02u, 0x2cu, 0x84u, 0x02u
    };
    static const expected_access accesses_before_wait[] = {
        CART(0u, 0xa9u), CART(1u, 0x00u),
        CART(2u, 0x8du), CART(3u, 0x94u), CART(4u, 0x02u),
        WRITE_RIOT_IO(0x0294u, 0x00u),
        CART(5u, 0x2cu), CART(6u, 0x85u), CART(7u, 0x02u),
        RIOT_IO(0x0285u, 0x80u),
        CART(8u, 0x2cu), CART(9u, 0x84u), CART(10u, 0x02u)
    };
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    twx_bus_trace_record actual;
    size_t i;
    bool ok;

    image_begin(image, program, sizeof(program));
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result) &&
         reset_trace_is_exact(machine);
    if (ok) {
        twx_test_trace_clear(machine);
        ok = advance_clocks(machine, 30u, &result) &&
             result.consumed_color_clocks == 30u &&
             twx_test_trace_count(machine) == 10u &&
             machine->riot_timer_interrupt_flag &&
             machine->status == 0xa6u;
    }
    if (ok) {
        ok = advance_clocks(machine, 9u, &result) &&
             result.consumed_color_clocks == 9u &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses_before_wait) / sizeof(accesses_before_wait[0]) &&
             machine->riot_timer_interrupt_flag &&
             machine->status == 0xa6u;
    }
    if (ok) {
        machine->tia_wsync_wait = true;
        ok = advance_clocks(machine, 9u, &result) &&
             result.consumed_color_clocks == 9u &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses_before_wait) / sizeof(accesses_before_wait[0]) &&
             machine->riot_timer_interrupt_flag &&
             machine->status == 0xa6u;
    }
    if (ok) {
        machine->tia_wsync_wait = false;
        ok = advance_clocks(machine, 3u, &result) &&
             result.consumed_color_clocks == 3u &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses_before_wait) / sizeof(accesses_before_wait[0]) +
                     1u &&
             twx_test_trace_get(machine,
                                sizeof(accesses_before_wait) /
                                        sizeof(accesses_before_wait[0]),
                                &actual) &&
             actual.cycle == 24u && actual.address == 0x0284u &&
             actual.value == 0xf5u && actual.device == TWX_BUS_RIOT_IO &&
             !actual.write && !machine->riot_timer_interrupt_flag &&
             machine->accumulator == 0u && machine->status == 0xe6u &&
             machine->program_counter == 0xf00bu &&
             !machine->test_trace_overflow;
    }
    for (i = 0u; ok && i < sizeof(accesses_before_wait) /
                                 sizeof(accesses_before_wait[0]); i++) {
        twx_bus_trace_record trace;
        const expected_access *want = &accesses_before_wait[i];
        ok = twx_test_trace_get(machine, i, &trace) &&
             trace.cycle == i + 8u && trace.address == want->address &&
             trace.value == want->value && trace.device == want->device &&
             trace.write == want->write;
    }
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: RIOT TIMINT/INTIM BIT access count=%zu flag=%u P=%02X\n",
                     machine != NULL ? twx_test_trace_count(machine) : 0u,
                     machine != NULL && machine->riot_timer_interrupt_flag,
                     machine != NULL ? machine->status : 0u);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_riot_power_on_case(void)
{
    const char *failed = NULL;
    twx_machine *machine = NULL;
    twx_machine *second = NULL;
    size_t i;
    bool ok;

    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL;
    if (!ok) {
        failed = "machine create";
    }
    if (ok && twx_riot_read(machine, 0x0284u) != 0xffu) {
        failed = "power-on INTIM is not 0xFF";
        ok = false;
    }
    if (ok) {
        twx_riot_tick(machine);
        if (machine->riot_timer_value != 0xfeu) {
            failed = "first tick did not decrement to 0xFE";
            ok = false;
        } else if (machine->riot_timer_prescale != 64u) {
            failed = "power-on prescale is not divide-by-64";
            ok = false;
        } else if (machine->riot_timer_phase != 64u) {
            failed = "first tick did not reload the phase to 64";
            ok = false;
        }
    }
    if (ok) {
        for (i = 0u; ok && i < 64u; i++) {
            twx_riot_tick(machine);
        }
        if (machine->riot_timer_value != 0xfdu) {
            failed = "65 ticks did not reach 0xFD";
            ok = false;
        }
    }
    if (ok) {
        twx_riot_write(machine, 0x0294u, 0x80u);
        if (twx_riot_read(machine, 0x0284u) != 0x80u) {
            failed = "TIM1T write did not override the power-on value";
            ok = false;
        } else if (machine->riot_timer_prescale != 1u) {
            failed = "TIM1T write did not select divide-by-1";
            ok = false;
        } else if (machine->riot_timer_phase != 1u) {
            failed = "TIM1T write did not reset the phase to 1";
            ok = false;
        }
    }
    if (ok) {
        twx_riot_tick(machine);
        if (machine->riot_timer_value != 0x7fu) {
            failed = "tick after TIM1T did not decrement to 0x7F";
            ok = false;
        }
    }
    if (ok) {
        ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &second) == TWX_OK &&
             second != NULL;
        if (!ok) {
            failed = "second machine create";
        } else if (twx_riot_read(second, 0x0284u) != 0xffu) {
            failed = "power-on INTIM is not deterministic";
            ok = false;
        }
    }
    twx_machine_destroy(second);
    twx_machine_destroy(machine);
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: RIOT power-on policy failed: %s\n",
                     failed != NULL ? failed : "unknown");
        return false;
    }
    (void)puts("RIOT_POWER_ON_POLICY_PASS");
    return true;
}

static bool run_tia_input_alias_case(void)
{
    static const uint8_t program[] = {0xa9u, 0x00u, 0x2cu, 0x4cu, 0x00u};
    static const expected_access accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x00u), CART(2u, 0x2cu),
        CART(3u, 0x4cu), CART(4u, 0x00u), TIA(0x004cu, 0x00u)
    };
    uint8_t image[ROM_SIZE];
    const twx_input input = {.joystick_fire = true};
    twx_output_buffers output = {NULL, 0u, 0u};
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    size_t i;
    bool ok;

    image_begin(image, program, sizeof(program));
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result) && reset_trace_is_exact(machine);
    if (ok) {
        twx_test_trace_clear(machine);
        ok = twx_machine_advance(machine, &input, 18u, &output, &result) ==
                 TWX_OK &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             result.consumed_color_clocks == 18u &&
             machine->status == 0x26u &&
             machine->program_counter == 0xf005u &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses) / sizeof(accesses[0]) &&
             !machine->test_trace_overflow;
    }
    for (i = 0u; ok && i < sizeof(accesses) / sizeof(accesses[0]); i++) {
        twx_bus_trace_record actual;
        const expected_access *want = &accesses[i];
        ok = twx_test_trace_get(machine, i, &actual) &&
             actual.cycle == i + 8u && actual.address == want->address &&
             actual.value == want->value && actual.device == want->device &&
             actual.write == want->write;
    }
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: BIT absolute TIA input alias trace=%zu P=%02X\n",
                     machine != NULL ? twx_test_trace_count(machine) : 0u,
                     machine != NULL ? machine->status : 0u);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_register_cases(void)
{
    static const uint8_t sei_program[] = {0xf8u, 0x78u, 0xd8u};
    static const expected_access sei_accesses[] = {
        CART(0u, 0xf8u), CART(1u, 0x78u), CART(1u, 0x78u),
        CART(2u, 0xd8u), CART(2u, 0xd8u), CART(3u, 0xeau)
    };
    static const cpu_expectation sei_case = {
        "SEI/CLD startup", sei_program, sizeof(sei_program), 6u,
        0u, 0u, 0u, 0xfdu, 0x24u, CPU_FLAGS, -1, 0u,
        sei_accesses, sizeof(sei_accesses) / sizeof(sei_accesses[0])
    };

    static const uint8_t ldx_immediate_program[] = {0x38u, 0xa2u, 0x81u};
    static const expected_access ldx_immediate_accesses[] = {
        CART(0u, 0x38u), CART(1u, 0xa2u), CART(1u, 0xa2u), CART(2u, 0x81u)
    };
    static const cpu_expectation ldx_immediate_case = {
        "LDX immediate preserves carry", ldx_immediate_program,
        sizeof(ldx_immediate_program), 4u,
        0u, 0x81u, 0u, 0xfdu, (uint8_t)(0xa4u | FLAG_CARRY), CPU_FLAGS,
        -1, 0u, ldx_immediate_accesses,
        sizeof(ldx_immediate_accesses) / sizeof(ldx_immediate_accesses[0])
    };

    static const uint8_t ldy_immediate_program[] = {0x38u, 0xa0u, 0x00u};
    static const expected_access ldy_immediate_accesses[] = {
        CART(0u, 0x38u), CART(1u, 0xa0u), CART(1u, 0xa0u), CART(2u, 0x00u)
    };
    static const cpu_expectation ldy_immediate_case = {
        "LDY immediate zero and carry", ldy_immediate_program,
        sizeof(ldy_immediate_program), 4u,
        0u, 0u, 0u, 0xfdu, (uint8_t)(0x26u | FLAG_CARRY), CPU_FLAGS,
        -1, 0u, ldy_immediate_accesses,
        sizeof(ldy_immediate_accesses) / sizeof(ldy_immediate_accesses[0])
    };

    static const uint8_t tax_program[] = {0xa9u, 0x80u, 0x18u, 0xaau};
    static const expected_access tax_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x80u), CART(2u, 0x18u),
        CART(3u, 0xaau), CART(3u, 0xaau), CART(4u, 0xeau)
    };
    static const cpu_expectation tax_case = {
        "TAX sets N/Z and preserves A", tax_program, sizeof(tax_program), 6u,
        0x80u, 0x80u, 0u, 0xfdu, 0xa4u, CPU_FLAGS, -1, 0u,
        tax_accesses, sizeof(tax_accesses) / sizeof(tax_accesses[0])
    };

    static const uint8_t tay_program[] = {0xa9u, 0x00u, 0x38u, 0xa8u};
    static const expected_access tay_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x00u), CART(2u, 0x38u),
        CART(3u, 0xa8u), CART(3u, 0xa8u), CART(4u, 0xeau)
    };
    static const cpu_expectation tay_case = {
        "TAY sets zero and preserves carry", tay_program, sizeof(tay_program),
        6u, 0u, 0u, 0u, 0xfdu, 0x27u, CPU_FLAGS, -1, 0u,
        tay_accesses, sizeof(tay_accesses) / sizeof(tay_accesses[0])
    };

    static const uint8_t txa_program[] = {0xa2u, 0x80u, 0x18u, 0x8au};
    static const expected_access txa_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x80u), CART(2u, 0x18u),
        CART(3u, 0x8au), CART(3u, 0x8au), CART(4u, 0xeau)
    };
    static const cpu_expectation txa_case = {
        "TXA sets N/Z", txa_program, sizeof(txa_program), 6u,
        0x80u, 0x80u, 0u, 0xfdu, 0xa4u, CPU_FLAGS, -1, 0u,
        txa_accesses, sizeof(txa_accesses) / sizeof(txa_accesses[0])
    };

    static const uint8_t tsx_program[] = {0x38u, 0xbau};
    static const expected_access tsx_accesses[] = {
        CART(0u, 0x38u), CART(1u, 0xbau), CART(1u, 0xbau), CART(2u, 0xeau)
    };
    static const cpu_expectation tsx_case = {
        "TSX reads reset stack pointer", tsx_program, sizeof(tsx_program), 4u,
        0u, 0xfdu, 0u, 0xfdu, (uint8_t)(0xa4u | FLAG_CARRY), CPU_FLAGS,
        -1, 0u, tsx_accesses, sizeof(tsx_accesses) / sizeof(tsx_accesses[0])
    };

    static const uint8_t txs_program[] = {0xa2u, 0x80u, 0x38u, 0x9au};
    static const expected_access txs_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x80u), CART(2u, 0x38u),
        CART(3u, 0x9au), CART(3u, 0x9au), CART(4u, 0xeau)
    };
    static const cpu_expectation txs_case = {
        "TXS changes SP without flags", txs_program, sizeof(txs_program), 6u,
        0u, 0x80u, 0u, 0x80u, (uint8_t)(0xa4u | FLAG_CARRY), CPU_FLAGS,
        -1, 0u, txs_accesses, sizeof(txs_accesses) / sizeof(txs_accesses[0])
    };

    static const uint8_t inx_program[] = {0xa2u, 0xfeu, 0x38u, 0xe8u};
    static const expected_access inx_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0xfeu), CART(2u, 0x38u),
        CART(3u, 0xe8u), CART(3u, 0xe8u), CART(4u, 0xeau)
    };
    static const cpu_expectation inx_case = {
        "INX wraps and preserves carry", inx_program, sizeof(inx_program), 6u,
        0u, 0xffu, 0u, 0xfdu, (uint8_t)(0xa4u | FLAG_CARRY), CPU_FLAGS,
        -1, 0u, inx_accesses, sizeof(inx_accesses) / sizeof(inx_accesses[0])
    };

    static const uint8_t iny_program[] = {0xa0u, 0xffu, 0x18u, 0xc8u};
    static const expected_access iny_accesses[] = {
        CART(0u, 0xa0u), CART(1u, 0xffu), CART(2u, 0x18u),
        CART(3u, 0xc8u), CART(3u, 0xc8u), CART(4u, 0xeau)
    };
    static const cpu_expectation iny_case = {
        "INY wraps to zero", iny_program, sizeof(iny_program), 6u,
        0u, 0u, 0u, 0xfdu, 0x26u, CPU_FLAGS, -1, 0u,
        iny_accesses, sizeof(iny_accesses) / sizeof(iny_accesses[0])
    };

    static const uint8_t dex_program[] = {0xa2u, 0x01u, 0x38u, 0xcau};
    static const expected_access dex_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x01u), CART(2u, 0x38u),
        CART(3u, 0xcau), CART(3u, 0xcau), CART(4u, 0xeau)
    };
    static const cpu_expectation dex_case = {
        "DEX sets zero and preserves carry", dex_program, sizeof(dex_program),
        6u, 0u, 0u, 0u, 0xfdu, 0x27u, CPU_FLAGS, -1, 0u,
        dex_accesses, sizeof(dex_accesses) / sizeof(dex_accesses[0])
    };

    static const uint8_t dey_program[] = {0xa0u, 0x00u, 0x18u, 0x88u};
    static const expected_access dey_accesses[] = {
        CART(0u, 0xa0u), CART(1u, 0x00u), CART(2u, 0x18u),
        CART(3u, 0x88u), CART(3u, 0x88u), CART(4u, 0xeau)
    };
    static const cpu_expectation dey_case = {
        "DEY wraps and sets negative", dey_program, sizeof(dey_program), 6u,
        0u, 0u, 0xffu, 0xfdu, 0xa4u, CPU_FLAGS, -1, 0u,
        dey_accesses, sizeof(dey_accesses) / sizeof(dey_accesses[0])
    };

    static const uint8_t asl_program[] = {0xa9u, 0x81u, 0x0au};
    static const expected_access asl_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x81u), CART(2u, 0x0au), CART(3u, 0xeau)
    };
    static const cpu_expectation asl_case = {
        "ASL accumulator carries bit seven", asl_program, sizeof(asl_program),
        4u, 0x02u, 0u, 0u, 0xfdu, 0x25u, CPU_FLAGS, -1, 0u,
        asl_accesses, sizeof(asl_accesses) / sizeof(asl_accesses[0])
    };

    static const uint8_t lsr_program[] = {0xa9u, 0x01u, 0x18u, 0x4au};
    static const expected_access lsr_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x01u), CART(2u, 0x18u),
        CART(3u, 0x4au), CART(3u, 0x4au), CART(4u, 0xeau)
    };
    static const cpu_expectation lsr_case = {
        "LSR accumulator carries bit zero", lsr_program, sizeof(lsr_program),
        6u, 0u, 0u, 0u, 0xfdu, 0x27u, CPU_FLAGS, -1, 0u,
        lsr_accesses, sizeof(lsr_accesses) / sizeof(lsr_accesses[0])
    };

    const cpu_expectation *cases[] = {
        &sei_case, &ldx_immediate_case, &ldy_immediate_case,
        &tax_case, &tay_case, &txa_case, &tsx_case, &txs_case,
        &inx_case, &iny_case, &dex_case, &dey_case, &asl_case, &lsr_case
    };
    size_t i;
    bool ok = true;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (!run_case(cases[i])) {
            ok = false;
        }
    }
    return ok;
}

static bool run_direct_cases(void)
{
    static const uint8_t lda_zp_program[] = {
        0xa9u, 0x80u, 0x85u, 0x80u, 0xa5u, 0x80u
    };
    static const expected_access lda_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x80u),
        CART(2u, 0x85u), CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x80u),
        CART(4u, 0xa5u), CART(5u, 0x80u), RIOT(0x0080u, 0x80u)
    };
    static const cpu_expectation lda_zp_case = {
        "LDA zero page through RIOT RAM", lda_zp_program,
        sizeof(lda_zp_program), 8u, 0x80u, 0u, 0u, 0xfdu, 0xa4u,
        CPU_FLAGS, 0, 0x80u, lda_zp_accesses,
        sizeof(lda_zp_accesses) / sizeof(lda_zp_accesses[0])
    };

    static const uint8_t ldx_zp_program[] = {
        0xa9u, 0x00u, 0x85u, 0x80u, 0x38u, 0xa6u, 0x80u
    };
    static const expected_access ldx_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x00u),
        CART(2u, 0x85u), CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x00u),
        CART(4u, 0x38u), CART(5u, 0xa6u), CART(5u, 0xa6u),
        CART(6u, 0x80u), RIOT(0x0080u, 0x00u)
    };
    static const cpu_expectation ldx_zp_case = {
        "LDX zero page preserves carry", ldx_zp_program,
        sizeof(ldx_zp_program), 10u, 0u, 0u, 0u, 0xfdu, 0x27u,
        CPU_FLAGS, 0, 0u, ldx_zp_accesses,
        sizeof(ldx_zp_accesses) / sizeof(ldx_zp_accesses[0])
    };

    static const uint8_t ldy_zp_program[] = {
        0xa9u, 0x80u, 0x85u, 0x80u, 0xa4u, 0x80u
    };
    static const expected_access ldy_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x80u),
        CART(2u, 0x85u), CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x80u),
        CART(4u, 0xa4u), CART(5u, 0x80u), RIOT(0x0080u, 0x80u)
    };
    static const cpu_expectation ldy_zp_case = {
        "LDY zero page sets negative", ldy_zp_program,
        sizeof(ldy_zp_program), 8u, 0x80u, 0u, 0x80u, 0xfdu, 0xa4u,
        CPU_FLAGS, 0, 0x80u, ldy_zp_accesses,
        sizeof(ldy_zp_accesses) / sizeof(ldy_zp_accesses[0])
    };

    static const uint8_t sta_zp_program[] = {0xa9u, 0x5au, 0x85u, 0x80u};
    static const expected_access sta_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x5au), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x5au)
    };
    static const cpu_expectation sta_zp_case = {
        "STA zero page writes on final cycle", sta_zp_program,
        sizeof(sta_zp_program), 5u, 0x5au, 0u, 0u, 0xfdu, 0x24u,
        CPU_FLAGS, 0, 0x5au, sta_zp_accesses,
        sizeof(sta_zp_accesses) / sizeof(sta_zp_accesses[0])
    };

    static const uint8_t stx_zp_program[] = {0xa2u, 0x91u, 0x86u, 0x80u};
    static const expected_access stx_zp_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x91u), CART(2u, 0x86u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x91u)
    };
    static const cpu_expectation stx_zp_case = {
        "STX zero page writes X", stx_zp_program, sizeof(stx_zp_program),
        5u, 0u, 0x91u, 0u, 0xfdu, 0xa4u, CPU_FLAGS,
        0, 0x91u, stx_zp_accesses,
        sizeof(stx_zp_accesses) / sizeof(stx_zp_accesses[0])
    };

    static const uint8_t sty_zp_program[] = {0xa0u, 0x42u, 0x84u, 0x80u};
    static const expected_access sty_zp_accesses[] = {
        CART(0u, 0xa0u), CART(1u, 0x42u), CART(2u, 0x84u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x42u)
    };
    static const cpu_expectation sty_zp_case = {
        "STY zero page writes Y", sty_zp_program, sizeof(sty_zp_program),
        5u, 0u, 0u, 0x42u, 0xfdu, 0x24u, CPU_FLAGS,
        0, 0x42u, sty_zp_accesses,
        sizeof(sty_zp_accesses) / sizeof(sty_zp_accesses[0])
    };

    static const uint8_t lda_abs_program[] = {
        0xa9u, 0x80u, 0x85u, 0x80u, 0xadu, 0x80u, 0x00u
    };
    static const expected_access lda_abs_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x80u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x80u),
        CART(4u, 0xadu), CART(5u, 0x80u), CART(6u, 0x00u),
        RIOT(0x0080u, 0x80u)
    };
    static const cpu_expectation lda_abs_case = {
        "LDA absolute reads RIOT RAM", lda_abs_program,
        sizeof(lda_abs_program), 9u, 0x80u, 0u, 0u, 0xfdu, 0xa4u,
        CPU_FLAGS, 0, 0x80u, lda_abs_accesses,
        sizeof(lda_abs_accesses) / sizeof(lda_abs_accesses[0])
    };

    static const uint8_t sta_abs_program[] = {
        0xa9u, 0x5au, 0x8du, 0x80u, 0x00u
    };
    static const expected_access sta_abs_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x5au), CART(2u, 0x8du),
        CART(3u, 0x80u), CART(4u, 0x00u), WRITE_RIOT(0x0080u, 0x5au)
    };
    static const cpu_expectation sta_abs_case = {
        "STA absolute writes on final cycle", sta_abs_program,
        sizeof(sta_abs_program), 6u, 0x5au, 0u, 0u, 0xfdu, 0x24u,
        CPU_FLAGS, 0, 0x5au, sta_abs_accesses,
        sizeof(sta_abs_accesses) / sizeof(sta_abs_accesses[0])
    };

    const cpu_expectation *cases[] = {
        &lda_zp_case, &ldx_zp_case, &ldy_zp_case, &sta_zp_case,
        &stx_zp_case, &sty_zp_case, &lda_abs_case, &sta_abs_case
    };
    static const uint8_t wsync_stx_program[] = {0xa2u, 0x5au, 0x86u, 0x80u};
    static const uint8_t wsync_sty_program[] = {0xa0u, 0xa5u, 0x84u, 0x81u};
    size_t i;
    bool ok = true;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (!run_case(cases[i])) {
            ok = false;
        }
    }
    if (!run_wsync_store("STX zero page", wsync_stx_program,
                         sizeof(wsync_stx_program), 4u, 0x0080u, 0x5au, 0u) ||
        !run_wsync_store("STY zero page", wsync_sty_program,
                         sizeof(wsync_sty_program), 4u, 0x0081u, 0xa5u, 1u)) {
        ok = false;
    }
    return ok;
}

static bool run_alu_cases(void)
{
    static const uint8_t adc_zp_program[] = {
        0xa9u, 0x01u, 0x85u, 0x80u, 0xa9u, 0xffu, 0x18u, 0x65u, 0x80u
    };
    static const expected_access adc_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x01u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x01u),
        CART(4u, 0xa9u), CART(5u, 0xffu), CART(6u, 0x18u),
        CART(7u, 0x65u), CART(7u, 0x65u), CART(8u, 0x80u),
        RIOT(0x0080u, 0x01u)
    };
    static const cpu_expectation adc_zp_case = {
        "ADC zero page binary carry", adc_zp_program, sizeof(adc_zp_program),
        12u, 0x00u, 0u, 0u, 0xfdu, 0x27u, CPU_FLAGS, 0, 0x01u,
        adc_zp_accesses, sizeof(adc_zp_accesses) / sizeof(adc_zp_accesses[0])
    };

    static const uint8_t adc_decimal_program[] = {
        0xf8u, 0x18u, 0xa9u, 0x79u, 0x69u, 0x14u
    };
    static const expected_access adc_decimal_accesses[] = {
        CART(0u, 0xf8u), CART(1u, 0x18u), CART(1u, 0x18u),
        CART(2u, 0xa9u), CART(2u, 0xa9u), CART(3u, 0x79u),
        CART(4u, 0x69u), CART(5u, 0x14u)
    };
    static const cpu_expectation adc_decimal_case = {
        "ADC immediate valid BCD 79 plus 14", adc_decimal_program,
        sizeof(adc_decimal_program), 8u, 0x93u, 0u, 0u, 0xfdu,
        FLAG_DECIMAL, (uint8_t)(FLAG_DECIMAL | FLAG_CARRY), -1, 0u,
        adc_decimal_accesses,
        sizeof(adc_decimal_accesses) / sizeof(adc_decimal_accesses[0])
    };

    static const uint8_t sbc_no_borrow_program[] = {
        0xa9u, 0x29u, 0x85u, 0x80u, 0xa9u, 0x44u, 0x38u, 0xe5u, 0x80u
    };
    static const expected_access sbc_no_borrow_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x29u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x29u),
        CART(4u, 0xa9u), CART(5u, 0x44u), CART(6u, 0x38u),
        CART(7u, 0xe5u), CART(7u, 0xe5u), CART(8u, 0x80u),
        RIOT(0x0080u, 0x29u)
    };
    static const cpu_expectation sbc_no_borrow_case = {
        "SBC zero page binary no borrow", sbc_no_borrow_program,
        sizeof(sbc_no_borrow_program), 12u, 0x1bu, 0u, 0u, 0xfdu,
        0x25u, CPU_FLAGS, 0, 0x29u, sbc_no_borrow_accesses,
        sizeof(sbc_no_borrow_accesses) / sizeof(sbc_no_borrow_accesses[0])
    };

    static const uint8_t sbc_borrow_program[] = {
        0xa9u, 0x01u, 0x85u, 0x80u, 0xa9u, 0x00u, 0x38u, 0xe5u, 0x80u
    };
    static const expected_access sbc_borrow_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x01u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x01u),
        CART(4u, 0xa9u), CART(5u, 0x00u), CART(6u, 0x38u),
        CART(7u, 0xe5u), CART(7u, 0xe5u), CART(8u, 0x80u),
        RIOT(0x0080u, 0x01u)
    };
    static const cpu_expectation sbc_borrow_case = {
        "SBC zero page binary borrow", sbc_borrow_program,
        sizeof(sbc_borrow_program), 12u, 0xffu, 0u, 0u, 0xfdu,
        0xa4u, CPU_FLAGS, 0, 0x01u, sbc_borrow_accesses,
        sizeof(sbc_borrow_accesses) / sizeof(sbc_borrow_accesses[0])
    };

    static const uint8_t sbc_decimal_program[] = {
        0xa9u, 0x29u, 0x85u, 0x80u, 0xa9u, 0x44u,
        0xf8u, 0x38u, 0xe5u, 0x80u
    };
    static const expected_access sbc_decimal_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x29u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x29u),
        CART(4u, 0xa9u), CART(5u, 0x44u), CART(6u, 0xf8u),
        CART(7u, 0x38u), CART(7u, 0x38u), CART(8u, 0xe5u),
        CART(8u, 0xe5u), CART(9u, 0x80u), RIOT(0x0080u, 0x29u)
    };
    static const cpu_expectation sbc_decimal_case = {
        "SBC zero page valid BCD 44 minus 29", sbc_decimal_program,
        sizeof(sbc_decimal_program), 14u, 0x15u, 0u, 0u, 0xfdu,
        (uint8_t)(FLAG_DECIMAL | FLAG_CARRY),
        (uint8_t)(FLAG_DECIMAL | FLAG_CARRY), 0, 0x29u,
        sbc_decimal_accesses,
        sizeof(sbc_decimal_accesses) / sizeof(sbc_decimal_accesses[0])
    };

    static const uint8_t and_program[] = {
        0x38u, 0xa9u, 0xf0u, 0x29u, 0x0fu
    };
    static const expected_access and_accesses[] = {
        CART(0u, 0x38u), CART(1u, 0xa9u), CART(1u, 0xa9u),
        CART(2u, 0xf0u), CART(3u, 0x29u), CART(4u, 0x0fu)
    };
    static const cpu_expectation and_case = {
        "AND immediate preserves carry", and_program, sizeof(and_program),
        6u, 0u, 0u, 0u, 0xfdu, 0x27u, CPU_FLAGS, -1, 0u,
        and_accesses, sizeof(and_accesses) / sizeof(and_accesses[0])
    };

    static const uint8_t ora_zp_program[] = {
        0xa9u, 0x01u, 0x85u, 0x80u, 0xa9u, 0x80u, 0x05u, 0x80u
    };
    static const expected_access ora_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x01u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x01u),
        CART(4u, 0xa9u), CART(5u, 0x80u), CART(6u, 0x05u),
        CART(7u, 0x80u), RIOT(0x0080u, 0x01u)
    };
    static const cpu_expectation ora_zp_case = {
        "ORA zero page", ora_zp_program, sizeof(ora_zp_program), 10u,
        0x81u, 0u, 0u, 0xfdu, 0xa4u, CPU_FLAGS, 0, 0x01u,
        ora_zp_accesses, sizeof(ora_zp_accesses) / sizeof(ora_zp_accesses[0])
    };

    static const uint8_t eor_immediate_program[] = {
        0x38u, 0xa9u, 0xaau, 0x49u, 0xffu
    };
    static const expected_access eor_immediate_accesses[] = {
        CART(0u, 0x38u), CART(1u, 0xa9u), CART(1u, 0xa9u),
        CART(2u, 0xaau), CART(3u, 0x49u), CART(4u, 0xffu)
    };
    static const cpu_expectation eor_immediate_case = {
        "EOR immediate", eor_immediate_program,
        sizeof(eor_immediate_program), 6u, 0x55u, 0u, 0u, 0xfdu,
        0x25u, CPU_FLAGS, -1, 0u, eor_immediate_accesses,
        sizeof(eor_immediate_accesses) / sizeof(eor_immediate_accesses[0])
    };

    static const uint8_t cmp_immediate_program[] = {
        0xa9u, 0x7fu, 0x18u, 0x69u, 0x01u, 0xc9u, 0x80u
    };
    static const expected_access cmp_immediate_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x7fu), CART(2u, 0x18u),
        CART(3u, 0x69u), CART(3u, 0x69u), CART(4u, 0x01u),
        CART(5u, 0xc9u), CART(6u, 0x80u)
    };
    static const cpu_expectation cmp_immediate_case = {
        "CMP immediate preserves overflow", cmp_immediate_program,
        sizeof(cmp_immediate_program), 8u, 0x80u, 0u, 0u, 0xfdu,
        0x67u, CPU_FLAGS, -1, 0u, cmp_immediate_accesses,
        sizeof(cmp_immediate_accesses) / sizeof(cmp_immediate_accesses[0])
    };

    static const uint8_t cmp_zp_program[] = {
        0xa9u, 0x01u, 0x85u, 0x80u, 0xa9u, 0x00u, 0xc5u, 0x80u
    };
    static const expected_access cmp_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x01u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x01u),
        CART(4u, 0xa9u), CART(5u, 0x00u), CART(6u, 0xc5u),
        CART(7u, 0x80u), RIOT(0x0080u, 0x01u)
    };
    static const cpu_expectation cmp_zp_case = {
        "CMP zero page borrow preserves A", cmp_zp_program,
        sizeof(cmp_zp_program), 10u, 0x00u, 0u, 0u, 0xfdu,
        0xa4u, CPU_FLAGS, 0, 0x01u, cmp_zp_accesses,
        sizeof(cmp_zp_accesses) / sizeof(cmp_zp_accesses[0])
    };

    static const uint8_t cpx_immediate_program[] = {0xa2u, 0x00u, 0xe0u, 0x01u};
    static const expected_access cpx_immediate_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x00u), CART(2u, 0xe0u), CART(3u, 0x01u)
    };
    static const cpu_expectation cpx_immediate_case = {
        "CPX immediate borrow", cpx_immediate_program,
        sizeof(cpx_immediate_program), 4u, 0u, 0u, 0u, 0xfdu,
        0xa4u, CPU_FLAGS, -1, 0u, cpx_immediate_accesses,
        sizeof(cpx_immediate_accesses) / sizeof(cpx_immediate_accesses[0])
    };

    static const uint8_t cpx_zp_program[] = {
        0xa2u, 0x42u, 0xa9u, 0x42u, 0x85u, 0x80u, 0xe4u, 0x80u
    };
    static const expected_access cpx_zp_accesses[] = {
        CART(0u, 0xa2u), CART(1u, 0x42u), CART(2u, 0xa9u),
        CART(3u, 0x42u), CART(4u, 0x85u), CART(5u, 0x80u),
        WRITE_RIOT(0x0080u, 0x42u), CART(6u, 0xe4u), CART(7u, 0x80u),
        RIOT(0x0080u, 0x42u)
    };
    static const cpu_expectation cpx_zp_case = {
        "CPX zero page equality", cpx_zp_program, sizeof(cpx_zp_program),
        10u, 0x42u, 0x42u, 0u, 0xfdu, 0x27u, CPU_FLAGS,
        0, 0x42u, cpx_zp_accesses,
        sizeof(cpx_zp_accesses) / sizeof(cpx_zp_accesses[0])
    };

    static const uint8_t cpy_immediate_program[] = {0xa0u, 0x80u, 0xc0u, 0x01u};
    static const expected_access cpy_immediate_accesses[] = {
        CART(0u, 0xa0u), CART(1u, 0x80u), CART(2u, 0xc0u), CART(3u, 0x01u)
    };
    static const cpu_expectation cpy_immediate_case = {
        "CPY immediate compare", cpy_immediate_program,
        sizeof(cpy_immediate_program), 4u, 0u, 0u, 0x80u, 0xfdu,
        0x25u, CPU_FLAGS, -1, 0u, cpy_immediate_accesses,
        sizeof(cpy_immediate_accesses) / sizeof(cpy_immediate_accesses[0])
    };

    static const uint8_t bit_zp_program[] = {
        0xa9u, 0xc0u, 0x85u, 0x80u, 0xa9u, 0x00u, 0x24u, 0x80u
    };
    static const expected_access bit_zp_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0xc0u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0xc0u),
        CART(4u, 0xa9u), CART(5u, 0x00u), CART(6u, 0x24u),
        CART(7u, 0x80u), RIOT(0x0080u, 0xc0u)
    };
    static const cpu_expectation bit_zp_case = {
        "BIT zero page N/V/Z", bit_zp_program, sizeof(bit_zp_program), 10u,
        0u, 0u, 0u, 0xfdu, 0xe6u, CPU_FLAGS, 0, 0xc0u, bit_zp_accesses,
        sizeof(bit_zp_accesses) / sizeof(bit_zp_accesses[0])
    };

    static const uint8_t bit_riot_alias_program[] = {
        0xa9u, 0x80u, 0x85u, 0x80u, 0xa9u, 0x00u,
        0x2cu, 0x80u, 0x08u
    };
    static const expected_access bit_riot_alias_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x80u), CART(2u, 0x85u),
        CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x80u),
        CART(4u, 0xa9u), CART(5u, 0x00u), CART(6u, 0x2cu),
        CART(7u, 0x80u), CART(8u, 0x08u), RIOT(0x0880u, 0x80u)
    };
    static const cpu_expectation bit_riot_alias_case = {
        "BIT absolute RIOT RAM alias", bit_riot_alias_program,
        sizeof(bit_riot_alias_program), 11u, 0u, 0u, 0u, 0xfdu,
        0xa6u, CPU_FLAGS, 0, 0x80u, bit_riot_alias_accesses,
        sizeof(bit_riot_alias_accesses) / sizeof(bit_riot_alias_accesses[0])
    };

    const cpu_expectation *cases[] = {
        &adc_immediate_case, &adc_zp_case, &adc_decimal_case,
        &sbc_no_borrow_case, &sbc_borrow_case, &sbc_decimal_case,
        &and_case, &ora_zp_case, &eor_immediate_case,
        &cmp_immediate_case, &cmp_zp_case, &cpx_immediate_case,
        &cpx_zp_case, &cpy_immediate_case, &bit_zp_case,
        &bit_riot_alias_case
    };
    size_t i;
    bool ok = true;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (!run_case(cases[i])) {
            ok = false;
        }
    }
    if (!run_timer_bit_side_effect_case()) {
        ok = false;
    }
    if (!run_tia_input_alias_case()) {
        ok = false;
    }
    return ok;
}

static bool run_rmw_wsync_case(void)
{
    static const uint8_t program[] = {0xe6u, 0x02u};
    static const expected_access accesses[] = {
        CART(0u, 0xe6u), CART(1u, 0x02u), TIA(0x0002u, 0x02u),
        WRITE_TIA(0x0002u, 0x02u), WRITE_TIA(0x0002u, 0x03u)
    };
    uint8_t image[ROM_SIZE];
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    uint8_t timer_before_wait;
    uint16_t horizontal_after_wait;
    size_t i;
    bool ok;

    image_begin(image, program, sizeof(program));
    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result);
    if (ok) {
        twx_test_trace_clear(machine);
        machine->riot_timer_value = 0x40u;
        machine->riot_timer_prescale = 1u;
        machine->riot_timer_phase = 1u;
        machine->riot_timer_running = true;
        ok = advance_clocks(machine, 12u, &result) &&
             machine->cpu_stage == TWX_CPU_EXECUTE &&
             machine->opcode == 0xe6u && machine->micro_op == 3u &&
             machine->tia_wsync_wait &&
             twx_test_trace_count(machine) == 4u;
    }
    if (ok) {
        ok = advance_clocks(machine, 3u, &result) &&
             result.consumed_color_clocks == 3u &&
             machine->cpu_stage == TWX_CPU_FETCH &&
             machine->program_counter == 0xf002u &&
             machine->riot_ram[2u] == 0u && machine->status == 0x24u &&
             machine->tia_registers[2u] == 0x03u &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses) / sizeof(accesses[0]);
    }
    for (i = 0u; ok && i < sizeof(accesses) / sizeof(accesses[0]); i++) {
        ok = trace_record_matches(machine, i, i + 8u, &accesses[i]);
    }
    if (ok) {
        const uint16_t current_horizontal = machine->horizontal_clock;

        timer_before_wait = machine->riot_timer_value;
        horizontal_after_wait = (uint16_t)(
            (current_horizontal + 6u) % TWX_COLOR_CLOCKS_PER_LINE);
        ok = advance_clocks(machine, 6u, &result) &&
             result.consumed_color_clocks == 6u &&
             machine->cpu_cycle_count == 14u &&
             machine->riot_timer_value == (uint8_t)(timer_before_wait - 2u) &&
             machine->horizontal_clock == horizontal_after_wait &&
             twx_test_trace_count(machine) ==
                 sizeof(accesses) / sizeof(accesses[0]) &&
             machine->cpu_stage == TWX_CPU_FETCH && machine->tia_wsync_wait &&
             !machine->test_trace_overflow;
    }
    if (!ok) {
        (void)puts("ORACLE_MISMATCH: INC WSYNC write-old/write-new and held fetch");
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_rmw_cases(void)
{
    static const uint8_t inc_program[] = {
        0xa9u, 0x7fu, 0x85u, 0x80u, 0xe6u, 0x80u
    };
    static const expected_access inc_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x7fu),
        CART(2u, 0x85u), CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x7fu),
        CART(4u, 0xe6u), CART(5u, 0x80u), RIOT(0x0080u, 0x7fu),
        WRITE_RIOT(0x0080u, 0x7fu), WRITE_RIOT(0x0080u, 0x80u)
    };
    static const cpu_expectation inc_case = {
        "INC zero page writes old then incremented value",
        inc_program, sizeof(inc_program), 10u, 0x7fu, 0u, 0u, 0xfdu,
        0xa4u, CPU_FLAGS, 0, 0x80u, inc_accesses,
        sizeof(inc_accesses) / sizeof(inc_accesses[0])
    };
    static const uint8_t dec_program[] = {
        0xa9u, 0x80u, 0x85u, 0x80u, 0xc6u, 0x80u
    };
    static const expected_access dec_accesses[] = {
        CART(0u, 0xa9u), CART(1u, 0x80u),
        CART(2u, 0x85u), CART(3u, 0x80u), WRITE_RIOT(0x0080u, 0x80u),
        CART(4u, 0xc6u), CART(5u, 0x80u), RIOT(0x0080u, 0x80u),
        WRITE_RIOT(0x0080u, 0x80u), WRITE_RIOT(0x0080u, 0x7fu)
    };
    static const cpu_expectation dec_case = {
        "DEC zero page writes old then decremented value",
        dec_program, sizeof(dec_program), 10u, 0x80u, 0u, 0u, 0xfdu,
        0x24u, CPU_FLAGS, 0, 0x7fu, dec_accesses,
        sizeof(dec_accesses) / sizeof(dec_accesses[0])
    };

    return run_case(&inc_case) && run_case(&dec_case) &&
           run_rmw_wsync_case();
}

typedef struct branch_case {
    const char *name;
    uint8_t opcode;
    uint8_t taken_status;
    uint8_t not_taken_status;
} branch_case;

static bool run_branch_scenario(const branch_case *test,
                                uint8_t status,
                                bool taken,
                                bool crosses_page)
{
    uint8_t image[ROM_SIZE];
    const uint16_t start_pc = crosses_page ? 0xf0fdu : 0xf000u;
    const uint16_t next_pc = (uint16_t)(start_pc + 2u);
    const uint8_t displacement = crosses_page ? 0x01u : 0x00u;
    const uint16_t target = taken
                                ? (uint16_t)(next_pc +
                                             (int16_t)(int8_t)displacement)
                                : next_pc;
    const uint64_t cycles = taken ? (crosses_page ? 4u : 3u) : 2u;
    const size_t start_offset = (size_t)(start_pc & 0x0fffu);
    expected_access accesses[4];
    size_t access_count = 2u;
    uint8_t *program = image + start_offset;
    twx_machine *machine = NULL;
    twx_advance_result result = {0};
    size_t i;
    bool ok;

    memset(image, 0xeau, sizeof(image));
    program[0] = test->opcode;
    program[1] = displacement;
    image[0xffcu] = (uint8_t)(start_pc & 0x00ffu);
    image[0xffdu] = (uint8_t)(start_pc >> 8);
    accesses[0] = (expected_access)CART(start_offset, test->opcode);
    accesses[1] = (expected_access)CART(start_offset + 1u, displacement);
    if (taken) {
        accesses[2] =
            (expected_access)CART(start_offset + 2u, 0xeau);
        access_count++;
        if (crosses_page) {
            accesses[3] = (expected_access)CART(0u, 0xeau);
            access_count++;
        }
    }

    ok = twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) == TWX_OK &&
         machine != NULL &&
         twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                                    image, ROM_SIZE) == TWX_OK &&
         advance_clocks(machine, 21u, &result) &&
         machine->program_counter == start_pc &&
         reset_trace_is_exact_at(machine, start_pc);
    if (ok) {
        twx_test_trace_clear(machine);
        machine->status = status;
        ok = advance_clocks(machine, cycles * 3u, &result) &&
             result.stop_reason == TWX_STOP_BUDGET_EXHAUSTED &&
             result.consumed_color_clocks == cycles * 3u &&
             machine->cpu_cycle_count == cycles + 7u &&
             machine->program_counter == target &&
             machine->accumulator == 0u && machine->x_register == 0u &&
             machine->y_register == 0u && machine->stack_pointer == 0xfdu &&
             machine->status == status &&
             twx_test_trace_count(machine) == access_count &&
             !machine->test_trace_overflow;
    }
    for (i = 0u; ok && i < access_count; i++) {
        ok = trace_record_matches(machine, i, i + 8u, &accesses[i]);
    }
    if (!ok) {
        (void)printf("ORACLE_MISMATCH: %s %s%s branch cycles=%llu "
                     "trace=%zu/%zu PC=%04X P=%02X\n",
                     test->name, taken ? "taken" : "not-taken",
                     crosses_page ? " page-cross" : " same-page",
                     (unsigned long long)cycles,
                     machine == NULL ? 0u : twx_test_trace_count(machine),
                     access_count,
                     machine == NULL ? 0u : machine->program_counter,
                     machine == NULL ? 0u : machine->status);
    }
    twx_machine_destroy(machine);
    return ok;
}

static bool run_branch_cases(void)
{
    static const branch_case cases[] = {
        {"BCC", 0x90u, 0x24u, 0x25u},
        {"BCS", 0xb0u, 0x25u, 0x24u},
        {"BEQ", 0xf0u, 0x26u, 0x24u},
        {"BMI", 0x30u, 0xa4u, 0x24u},
        {"BNE", 0xd0u, 0x24u, 0x26u},
        {"BPL", 0x10u, 0x24u, 0xa4u}
    };
    size_t i;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (!run_branch_scenario(&cases[i], cases[i].not_taken_status,
                                 false, false) ||
            !run_branch_scenario(&cases[i], cases[i].taken_status,
                                 true, false) ||
            !run_branch_scenario(&cases[i], cases[i].taken_status,
                                 true, true)) {
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv)
{
    bool registers = true;
    bool direct = true;
    bool ok = true;
    int i;

    if (argc == 2 && strncmp(argv[1], "--control=", 10u) == 0) {
        cpu_expectation wrong = adc_immediate_case;
        expected_access wrong_accesses[6];
        const char *control = argv[1] + 10;
        const bool wrong_cycle = strcmp(control, "wrong-cycle") == 0;
        const bool wrong_access = strcmp(control, "wrong-access") == 0;

        if (strcmp(control, "wrong-result") != 0 && !wrong_cycle &&
            !wrong_access) {
            (void)fprintf(stderr, "CONTROL_FAILURE: unknown mutation '%s'\n",
                          control);
            return 2;
        }

        if (!run_case(&adc_immediate_case)) {
            (void)fprintf(stderr,
                          "CONTROL_FAILURE: positive ADC oracle did not pass\n");
            return 1;
        }
        if (wrong_cycle) {
            wrong.cycles++;
        } else if (wrong_access) {
            memcpy(wrong_accesses, adc_immediate_case.accesses,
                   sizeof(wrong_accesses));
            wrong_accesses[0].address++;
            wrong.accesses = wrong_accesses;
        } else {
            wrong.accumulator++;
        }
        if (run_case(&wrong)) {
            (void)fprintf(stderr,
                          "CONTROL_FAILURE: mutated expectation was accepted\n");
            return 1;
        }
        (void)printf("PASS: %s oracle rejects its mutated expectation\n",
                     control);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--case=indexed") == 0) {
        return run_indexed_cases() ? 0 : 1;
    } else if (argc == 2 && strcmp(argv[1], "--case=floor") == 0) {
        return run_cpu_floor() && run_rmw_cases() && run_branch_cases() ? 0 : 1;
    } else if (argc == 2 && strcmp(argv[1], "--case=registers") == 0) {
        direct = false;
    } else if (argc == 2 && strcmp(argv[1], "--case=direct") == 0) {
        registers = false;
    } else if (argc != 1) {
        (void)fprintf(stderr,
                      "usage: cpu_2048 [--case=registers|--case=direct|"
                      "indexed|floor] [--control=wrong-result|wrong-cycle|"
                      "wrong-access]\n");
        return 2;
    }

    (void)printf("# cpu_2048 source SHA-256 %s\n",
                 TWX_CPU_2048_SOURCE_SHA256);
    if (registers) {
        ok = run_register_cases() && ok;
    }
    if (direct) {
        ok = run_direct_cases() && ok;
        ok = run_alu_cases() && ok;
    }
    if (ok) {
        (void)puts("PASS: cpu_2048 direct behavior");
        return 0;
    }
    return 1;
}
