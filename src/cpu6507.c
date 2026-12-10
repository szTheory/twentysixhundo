#include "internal/twx_internal.h"

#include <stdint.h>

#define FLAG_CARRY 0x01u
#define FLAG_ZERO 0x02u
#define FLAG_INTERRUPT 0x04u
#define FLAG_DECIMAL 0x08u
#define FLAG_OVERFLOW 0x40u
#define FLAG_NEGATIVE 0x80u

static void set_flag(twx_machine *machine, uint8_t flag, bool enabled)
{
    if (enabled) {
        machine->status = (uint8_t)(machine->status | flag);
    } else {
        machine->status = (uint8_t)(machine->status & (uint8_t)~flag);
    }
}

static void update_nz(twx_machine *machine, uint8_t value)
{
    set_flag(machine, FLAG_ZERO, value == 0u);
    set_flag(machine, FLAG_NEGATIVE, (value & 0x80u) != 0u);
}

static void finish_instruction(twx_machine *machine)
{
    machine->cpu_stage = TWX_CPU_FETCH;
    machine->micro_op = 0u;
}

/* Decode table contract: every executed opcode byte is one row of
 * {addressing mode, access kind, operation}. micro_op is the zero-based index
 * of the current execute tick and increments once per execute tick. */
typedef enum cpu_mode {
    MODE_NONE = 0,
    MODE_IMPL,
    MODE_ACC,
    MODE_IMM,
    MODE_ZP,
    MODE_ZPX,
    MODE_ZPY,
    MODE_ABS,
    MODE_ABX,
    MODE_ABY,
    MODE_IZX,
    MODE_IZY,
    MODE_IND,
    MODE_REL,
    MODE_CTRL
} cpu_mode;

typedef enum cpu_kind {
    KIND_NONE = 0,
    KIND_READ,
    KIND_WRITE,
    KIND_RMW,
    KIND_CONTROL
} cpu_kind;

typedef enum cpu_op {
    OP_NONE = 0,
    OP_LDA, OP_LDX, OP_LDY, OP_STA, OP_STX, OP_STY,
    OP_AND, OP_ORA, OP_EOR, OP_ADC, OP_SBC,
    OP_CMP, OP_CPX, OP_CPY, OP_BIT,
    OP_ASL, OP_ROL, OP_ROR, OP_LSR, OP_INC, OP_DEC,
    OP_CLC, OP_SEC, OP_SEI, OP_CLD, OP_SED,
    OP_TAX, OP_TAY, OP_TXA, OP_TSX, OP_TXS,
    OP_INX, OP_INY, OP_DEX, OP_DEY, OP_NOP,
    OP_BPL, OP_BMI, OP_BVC, OP_BVS, OP_BCC, OP_BCS, OP_BNE, OP_BEQ,
    OP_JMP,
    OP_PHA, OP_PLA, OP_PHP, OP_PLP, OP_JSR, OP_RTS,
    OP_RTI, OP_BRK, OP_JMP_IND,
    OP_TYA, OP_CLI, OP_CLV
} cpu_op;

typedef struct cpu_entry {
    uint8_t mode;
    uint8_t kind;
    uint8_t op;
} cpu_entry;

#define CPU_ROW(mode_, kind_, op_) \
    { (uint8_t)(mode_), (uint8_t)(kind_), (uint8_t)(op_) }

/* Every documented NMOS opcode byte has a row. The 105 undocumented bytes
 * are intentionally unlisted and stop the machine with unsupported
 * execution. Adding a row requires an entry in
 * tests/oracle/sst_expected_opcodes.h. */
static const cpu_entry cpu_table[256] = {
    [0x18] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_CLC),
    [0x38] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_SEC),
    [0x78] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_SEI),
    [0xd8] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_CLD),
    [0xf8] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_SED),
    [0xea] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_NOP),
    [0x88] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_DEY),
    [0x8a] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_TXA),
    [0xa8] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_TAY),
    [0xaa] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_TAX),
    [0xba] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_TSX),
    [0xc8] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_INY),
    [0xca] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_DEX),
    [0xe8] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_INX),
    [0x9a] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_TXS),
    [0x98] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_TYA),
    [0x58] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_CLI),
    [0xb8] = CPU_ROW(MODE_IMPL, KIND_NONE, OP_CLV),
    [0x6d] = CPU_ROW(MODE_ABS, KIND_READ, OP_ADC),
    [0xcd] = CPU_ROW(MODE_ABS, KIND_READ, OP_CMP),
    [0xdd] = CPU_ROW(MODE_ABX, KIND_READ, OP_CMP),
    [0xd9] = CPU_ROW(MODE_ABY, KIND_READ, OP_CMP),
    [0xec] = CPU_ROW(MODE_ABS, KIND_READ, OP_CPX),
    [0xc4] = CPU_ROW(MODE_ZP, KIND_READ, OP_CPY),
    [0xcc] = CPU_ROW(MODE_ABS, KIND_READ, OP_CPY),
    [0xb6] = CPU_ROW(MODE_ZPY, KIND_READ, OP_LDX),
    [0xae] = CPU_ROW(MODE_ABS, KIND_READ, OP_LDX),
    [0xbe] = CPU_ROW(MODE_ABY, KIND_READ, OP_LDX),
    [0xb4] = CPU_ROW(MODE_ZPX, KIND_READ, OP_LDY),
    [0xac] = CPU_ROW(MODE_ABS, KIND_READ, OP_LDY),
    [0xbc] = CPU_ROW(MODE_ABX, KIND_READ, OP_LDY),
    [0x75] = CPU_ROW(MODE_ZPX, KIND_READ, OP_ADC),
    [0x7d] = CPU_ROW(MODE_ABX, KIND_READ, OP_ADC),
    [0x79] = CPU_ROW(MODE_ABY, KIND_READ, OP_ADC),
    [0x25] = CPU_ROW(MODE_ZP, KIND_READ, OP_AND),
    [0x35] = CPU_ROW(MODE_ZPX, KIND_READ, OP_AND),
    [0x2d] = CPU_ROW(MODE_ABS, KIND_READ, OP_AND),
    [0x3d] = CPU_ROW(MODE_ABX, KIND_READ, OP_AND),
    [0x39] = CPU_ROW(MODE_ABY, KIND_READ, OP_AND),
    [0x45] = CPU_ROW(MODE_ZP, KIND_READ, OP_EOR),
    [0x55] = CPU_ROW(MODE_ZPX, KIND_READ, OP_EOR),
    [0x4d] = CPU_ROW(MODE_ABS, KIND_READ, OP_EOR),
    [0x5d] = CPU_ROW(MODE_ABX, KIND_READ, OP_EOR),
    [0x59] = CPU_ROW(MODE_ABY, KIND_READ, OP_EOR),
    [0x09] = CPU_ROW(MODE_IMM, KIND_READ, OP_ORA),
    [0x15] = CPU_ROW(MODE_ZPX, KIND_READ, OP_ORA),
    [0x0d] = CPU_ROW(MODE_ABS, KIND_READ, OP_ORA),
    [0x1d] = CPU_ROW(MODE_ABX, KIND_READ, OP_ORA),
    [0x19] = CPU_ROW(MODE_ABY, KIND_READ, OP_ORA),
    [0xf5] = CPU_ROW(MODE_ZPX, KIND_READ, OP_SBC),
    [0xed] = CPU_ROW(MODE_ABS, KIND_READ, OP_SBC),
    [0xfd] = CPU_ROW(MODE_ABX, KIND_READ, OP_SBC),
    [0xf9] = CPU_ROW(MODE_ABY, KIND_READ, OP_SBC),
    [0x0a] = CPU_ROW(MODE_ACC, KIND_NONE, OP_ASL),
    [0x4a] = CPU_ROW(MODE_ACC, KIND_NONE, OP_LSR),
    [0x2a] = CPU_ROW(MODE_ACC, KIND_NONE, OP_ROL),
    [0x6a] = CPU_ROW(MODE_ACC, KIND_NONE, OP_ROR),
    [0xa9] = CPU_ROW(MODE_IMM, KIND_READ, OP_LDA),
    [0xa2] = CPU_ROW(MODE_IMM, KIND_READ, OP_LDX),
    [0xa0] = CPU_ROW(MODE_IMM, KIND_READ, OP_LDY),
    [0x29] = CPU_ROW(MODE_IMM, KIND_READ, OP_AND),
    [0x49] = CPU_ROW(MODE_IMM, KIND_READ, OP_EOR),
    [0x69] = CPU_ROW(MODE_IMM, KIND_READ, OP_ADC),
    [0xc0] = CPU_ROW(MODE_IMM, KIND_READ, OP_CPY),
    [0xc9] = CPU_ROW(MODE_IMM, KIND_READ, OP_CMP),
    [0xe0] = CPU_ROW(MODE_IMM, KIND_READ, OP_CPX),
    [0xe9] = CPU_ROW(MODE_IMM, KIND_READ, OP_SBC),
    [0x05] = CPU_ROW(MODE_ZP, KIND_READ, OP_ORA),
    [0x24] = CPU_ROW(MODE_ZP, KIND_READ, OP_BIT),
    [0x65] = CPU_ROW(MODE_ZP, KIND_READ, OP_ADC),
    [0xa4] = CPU_ROW(MODE_ZP, KIND_READ, OP_LDY),
    [0xa5] = CPU_ROW(MODE_ZP, KIND_READ, OP_LDA),
    [0xa6] = CPU_ROW(MODE_ZP, KIND_READ, OP_LDX),
    [0xc5] = CPU_ROW(MODE_ZP, KIND_READ, OP_CMP),
    [0xe4] = CPU_ROW(MODE_ZP, KIND_READ, OP_CPX),
    [0xe5] = CPU_ROW(MODE_ZP, KIND_READ, OP_SBC),
    [0x84] = CPU_ROW(MODE_ZP, KIND_WRITE, OP_STY),
    [0x85] = CPU_ROW(MODE_ZP, KIND_WRITE, OP_STA),
    [0x86] = CPU_ROW(MODE_ZP, KIND_WRITE, OP_STX),
    [0x06] = CPU_ROW(MODE_ZP, KIND_RMW, OP_ASL),
    [0x26] = CPU_ROW(MODE_ZP, KIND_RMW, OP_ROL),
    [0x46] = CPU_ROW(MODE_ZP, KIND_RMW, OP_LSR),
    [0x66] = CPU_ROW(MODE_ZP, KIND_RMW, OP_ROR),
    [0xc6] = CPU_ROW(MODE_ZP, KIND_RMW, OP_DEC),
    [0xe6] = CPU_ROW(MODE_ZP, KIND_RMW, OP_INC),
    [0xee] = CPU_ROW(MODE_ABS, KIND_RMW, OP_INC),
    [0xfe] = CPU_ROW(MODE_ABX, KIND_RMW, OP_INC),
    [0xde] = CPU_ROW(MODE_ABX, KIND_RMW, OP_DEC),
    [0x1e] = CPU_ROW(MODE_ABX, KIND_RMW, OP_ASL),
    [0x5e] = CPU_ROW(MODE_ABX, KIND_RMW, OP_LSR),
    [0x3e] = CPU_ROW(MODE_ABX, KIND_RMW, OP_ROL),
    [0x7e] = CPU_ROW(MODE_ABX, KIND_RMW, OP_ROR),
    [0xce] = CPU_ROW(MODE_ABS, KIND_RMW, OP_DEC),
    [0x0e] = CPU_ROW(MODE_ABS, KIND_RMW, OP_ASL),
    [0x4e] = CPU_ROW(MODE_ABS, KIND_RMW, OP_LSR),
    [0x2e] = CPU_ROW(MODE_ABS, KIND_RMW, OP_ROL),
    [0x6e] = CPU_ROW(MODE_ABS, KIND_RMW, OP_ROR),
    [0xf6] = CPU_ROW(MODE_ZPX, KIND_RMW, OP_INC),
    [0xd6] = CPU_ROW(MODE_ZPX, KIND_RMW, OP_DEC),
    [0x16] = CPU_ROW(MODE_ZPX, KIND_RMW, OP_ASL),
    [0x56] = CPU_ROW(MODE_ZPX, KIND_RMW, OP_LSR),
    [0x36] = CPU_ROW(MODE_ZPX, KIND_RMW, OP_ROL),
    [0x76] = CPU_ROW(MODE_ZPX, KIND_RMW, OP_ROR),
    [0xb5] = CPU_ROW(MODE_ZPX, KIND_READ, OP_LDA),
    [0xd5] = CPU_ROW(MODE_ZPX, KIND_READ, OP_CMP),
    [0x95] = CPU_ROW(MODE_ZPX, KIND_WRITE, OP_STA),
    [0x2c] = CPU_ROW(MODE_ABS, KIND_READ, OP_BIT),
    [0xad] = CPU_ROW(MODE_ABS, KIND_READ, OP_LDA),
    [0x8d] = CPU_ROW(MODE_ABS, KIND_WRITE, OP_STA),
    [0x4c] = CPU_ROW(MODE_ABS, KIND_CONTROL, OP_JMP),
    [0x48] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_PHA),
    [0x68] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_PLA),
    [0x08] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_PHP),
    [0x28] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_PLP),
    [0x20] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_JSR),
    [0x60] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_RTS),
    [0x40] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_RTI),
    [0x00] = CPU_ROW(MODE_CTRL, KIND_CONTROL, OP_BRK),
    [0x6c] = CPU_ROW(MODE_IND, KIND_CONTROL, OP_JMP_IND),
    [0xbd] = CPU_ROW(MODE_ABX, KIND_READ, OP_LDA),
    [0xb9] = CPU_ROW(MODE_ABY, KIND_READ, OP_LDA),
    [0x99] = CPU_ROW(MODE_ABY, KIND_WRITE, OP_STA),
    [0x9d] = CPU_ROW(MODE_ABX, KIND_WRITE, OP_STA),
    [0x96] = CPU_ROW(MODE_ZPY, KIND_WRITE, OP_STX),
    [0x8e] = CPU_ROW(MODE_ABS, KIND_WRITE, OP_STX),
    [0x94] = CPU_ROW(MODE_ZPX, KIND_WRITE, OP_STY),
    [0x8c] = CPU_ROW(MODE_ABS, KIND_WRITE, OP_STY),
    [0x01] = CPU_ROW(MODE_IZX, KIND_READ, OP_ORA),
    [0x21] = CPU_ROW(MODE_IZX, KIND_READ, OP_AND),
    [0x41] = CPU_ROW(MODE_IZX, KIND_READ, OP_EOR),
    [0x61] = CPU_ROW(MODE_IZX, KIND_READ, OP_ADC),
    [0xc1] = CPU_ROW(MODE_IZX, KIND_READ, OP_CMP),
    [0xe1] = CPU_ROW(MODE_IZX, KIND_READ, OP_SBC),
    [0x81] = CPU_ROW(MODE_IZX, KIND_WRITE, OP_STA),
    [0xa1] = CPU_ROW(MODE_IZX, KIND_READ, OP_LDA),
    [0x11] = CPU_ROW(MODE_IZY, KIND_READ, OP_ORA),
    [0x31] = CPU_ROW(MODE_IZY, KIND_READ, OP_AND),
    [0x51] = CPU_ROW(MODE_IZY, KIND_READ, OP_EOR),
    [0x71] = CPU_ROW(MODE_IZY, KIND_READ, OP_ADC),
    [0x91] = CPU_ROW(MODE_IZY, KIND_WRITE, OP_STA),
    [0xd1] = CPU_ROW(MODE_IZY, KIND_READ, OP_CMP),
    [0xf1] = CPU_ROW(MODE_IZY, KIND_READ, OP_SBC),
    [0xb1] = CPU_ROW(MODE_IZY, KIND_READ, OP_LDA),
    [0x10] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BPL),
    [0x30] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BMI),
    [0x50] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BVC),
    [0x70] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BVS),
    [0x90] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BCC),
    [0xb0] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BCS),
    [0xd0] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BNE),
    [0xf0] = CPU_ROW(MODE_REL, KIND_CONTROL, OP_BEQ),
};

_Static_assert(sizeof(cpu_table) / sizeof(cpu_table[0]) == 256u,
               "cpu_table must have exactly 256 entries");

/* Execute ticks that form the effective address before the data cycle. */
static uint8_t mode_address_cycles(uint8_t mode)
{
    switch (mode) {
    case MODE_ZP:
        return 1u;
    case MODE_ZPX:
    case MODE_ZPY:
    case MODE_ABS:
        return 2u;
    case MODE_ABX:
    case MODE_ABY:
        return 3u;
    case MODE_IZX:
    case MODE_IZY:
        return 4u;
    default:
        return 0u;
    }
}

/* True when a MODE_CTRL operation writes on this execute tick. */
static bool control_phase_is_write(uint8_t op, uint8_t micro_op)
{
    switch (op) {
    case OP_PHA:
    case OP_PHP:
        return micro_op == 1u;
    case OP_JSR:
        return micro_op == 2u || micro_op == 3u;
    case OP_BRK:
        return micro_op >= 1u && micro_op <= 3u;
    default:
        return false;
    }
}

/* True when the current execute tick drives a write on the bus. Writes
 * proceed during RDY; reads hold. Derived from the table: a WRITE entry
 * writes on the tick after the address cycles, an RMW entry writes on the
 * dummy-write and final ticks. */
static bool cpu_phase_is_write(const twx_machine *machine)
{
    const cpu_entry *entry;
    uint8_t address_cycles;

    if (machine->cpu_stage != TWX_CPU_EXECUTE) {
        return false;
    }
    entry = &cpu_table[machine->opcode];
    address_cycles = mode_address_cycles(entry->mode);
    if (entry->kind == KIND_WRITE) {
        return machine->micro_op == address_cycles;
    }
    if (entry->kind == KIND_RMW) {
        return machine->micro_op >= (uint8_t)(address_cycles + 1u);
    }
    if (entry->mode == MODE_CTRL) {
        return control_phase_is_write(entry->op, machine->micro_op);
    }
    return false;
}

static bool branch_is_taken(uint8_t status, uint8_t op)
{
    switch (op) {
    case OP_BPL:
        return (status & FLAG_NEGATIVE) == 0u;
    case OP_BMI:
        return (status & FLAG_NEGATIVE) != 0u;
    case OP_BVC:
        return (status & FLAG_OVERFLOW) == 0u;
    case OP_BVS:
        return (status & FLAG_OVERFLOW) != 0u;
    case OP_BCC:
        return (status & FLAG_CARRY) == 0u;
    case OP_BCS:
        return (status & FLAG_CARRY) != 0u;
    case OP_BNE:
        return (status & FLAG_ZERO) == 0u;
    case OP_BEQ:
        return (status & FLAG_ZERO) != 0u;
    default:
        return false;
    }
}

static void adc(twx_machine *machine, uint8_t operand)
{
    const uint8_t old_accumulator = machine->accumulator;
    const unsigned int carry_in =
        (machine->status & FLAG_CARRY) != 0u ? 1u : 0u;
    const unsigned int binary_sum =
        (unsigned int)old_accumulator + (unsigned int)operand + carry_in;
    const uint8_t binary_result = (uint8_t)binary_sum;

    if ((machine->status & FLAG_DECIMAL) != 0u) {
        /* NMOS decimal ADC (6502.org decimal-mode tutorial, Appendix A):
         * Z from the binary sum; N and V from the sum after the low-nibble
         * correction and before the high-nibble correction. */
        unsigned int low = (unsigned int)(old_accumulator & 0x0fu) +
                           (unsigned int)(operand & 0x0fu) + carry_in;
        unsigned int sum;
        if (low >= 0x0au) {
            low = ((low + 0x06u) & 0x0fu) + 0x10u;
        }
        sum = (unsigned int)(old_accumulator & 0xf0u) +
              (unsigned int)(operand & 0xf0u) + low;
        set_flag(machine, FLAG_ZERO, binary_result == 0u);
        set_flag(machine, FLAG_NEGATIVE, (sum & 0x80u) != 0u);
        set_flag(machine, FLAG_OVERFLOW,
                 ((~(old_accumulator ^ operand) & (old_accumulator ^ sum) &
                   0x80u) != 0u));
        if (sum >= 0xa0u) {
            sum += 0x60u;
        }
        set_flag(machine, FLAG_CARRY, sum >= 0x100u);
        machine->accumulator = (uint8_t)sum;
    } else {
        const bool overflow =
            ((~(old_accumulator ^ operand) & (old_accumulator ^ binary_result) &
              0x80u) != 0u);
        set_flag(machine, FLAG_OVERFLOW, overflow);
        set_flag(machine, FLAG_CARRY, binary_sum > 0xffu);
        machine->accumulator = binary_result;
        update_nz(machine, binary_result);
    }
}

static void sbc(twx_machine *machine, uint8_t operand)
{
    const uint8_t old_accumulator = machine->accumulator;
    const int borrow_in =
        (machine->status & FLAG_CARRY) != 0u ? 0 : 1;
    const int binary_difference =
        (int)old_accumulator - (int)operand - borrow_in;
    const uint8_t binary_result = (uint8_t)binary_difference;
    const bool overflow =
        (((old_accumulator ^ operand) & (old_accumulator ^ binary_result) &
          0x80u) != 0u);

    /* NMOS SBC takes all four flags from the binary subtraction, in both
     * binary and decimal mode; decimal mode corrects only the accumulator
     * (6502.org decimal-mode tutorial, Appendix A). */
    set_flag(machine, FLAG_OVERFLOW, overflow);
    set_flag(machine, FLAG_CARRY, binary_difference >= 0);
    update_nz(machine, binary_result);
    if ((machine->status & FLAG_DECIMAL) != 0u) {
        int low = (int)(old_accumulator & 0x0fu) -
                  (int)(operand & 0x0fu) - borrow_in;
        int diff;
        if (low < 0) {
            low = ((low - 6) & 0x0f) - 0x10;
        }
        diff = (int)(old_accumulator & 0xf0u) - (int)(operand & 0xf0u) + low;
        if (diff < 0) {
            diff -= 0x60;
        }
        machine->accumulator = (uint8_t)diff;
    } else {
        machine->accumulator = binary_result;
    }
}

static void op_compare(twx_machine *machine, uint8_t register_value,
                       uint8_t value)
{
    set_flag(machine, FLAG_CARRY, register_value >= value);
    update_nz(machine, (uint8_t)(register_value - value));
}

/* Read-kind operations: apply an operand value to the registers and flags. */
static void op_read(twx_machine *machine, uint8_t op, uint8_t value)
{
    switch (op) {
    case OP_LDA:
        machine->accumulator = value;
        update_nz(machine, value);
        break;
    case OP_LDX:
        machine->x_register = value;
        update_nz(machine, value);
        break;
    case OP_LDY:
        machine->y_register = value;
        update_nz(machine, value);
        break;
    case OP_AND:
        machine->accumulator = (uint8_t)(machine->accumulator & value);
        update_nz(machine, machine->accumulator);
        break;
    case OP_ORA:
        machine->accumulator = (uint8_t)(machine->accumulator | value);
        update_nz(machine, machine->accumulator);
        break;
    case OP_EOR:
        machine->accumulator = (uint8_t)(machine->accumulator ^ value);
        update_nz(machine, machine->accumulator);
        break;
    case OP_ADC:
        adc(machine, value);
        break;
    case OP_SBC:
        sbc(machine, value);
        break;
    case OP_CMP:
        op_compare(machine, machine->accumulator, value);
        break;
    case OP_CPX:
        op_compare(machine, machine->x_register, value);
        break;
    case OP_CPY:
        op_compare(machine, machine->y_register, value);
        break;
    case OP_BIT:
        set_flag(machine, FLAG_ZERO,
                 (machine->accumulator & value) == 0u);
        set_flag(machine, FLAG_NEGATIVE, (value & FLAG_NEGATIVE) != 0u);
        set_flag(machine, FLAG_OVERFLOW, (value & FLAG_OVERFLOW) != 0u);
        break;
    default:
        break;
    }
}

static uint8_t mode_index_register(const twx_machine *machine, uint8_t mode)
{
    return (mode == MODE_ZPY || mode == MODE_ABY || mode == MODE_IZY)
               ? machine->y_register
               : machine->x_register;
}

static void mode_form_indexed_address(twx_machine *machine, uint16_t base,
                                      uint8_t index)
{
    machine->base_address = base;
    machine->address_latch = (uint16_t)(base + index);
    machine->provisional_address =
        (uint16_t)((base & 0xff00u) | (machine->address_latch & 0x00ffu));
    machine->page_crossed =
        (base & 0xff00u) != (machine->address_latch & 0xff00u);
}

/* Address-forming ticks. Each tick performs at most one bus action and
 * advances micro_op once, except that a read with no page crossing finishes
 * at its indexed dummy read because that read already is the data read. */
static void mode_tick(twx_machine *machine, const cpu_entry *entry)
{
    const uint8_t mode = entry->mode;
    const uint8_t index = mode_index_register(machine, mode);

    switch (mode) {
    case MODE_ZP:
        machine->address_latch =
            twx_bus_read(machine, machine->program_counter);
        machine->program_counter++;
        machine->micro_op++;
        return;
    case MODE_ZPX:
    case MODE_ZPY:
        if (machine->micro_op == 0u) {
            machine->base_address =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else {
            (void)twx_bus_read(machine, machine->base_address);
            machine->address_latch =
                (uint8_t)(machine->base_address + index);
        }
        machine->micro_op++;
        return;
    case MODE_ABS:
        if (machine->micro_op == 0u) {
            machine->operand_low =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else {
            const uint8_t high =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
            machine->address_latch =
                (uint16_t)(((uint16_t)high << 8) | machine->operand_low);
        }
        machine->micro_op++;
        return;
    case MODE_ABX:
    case MODE_ABY:
        if (machine->micro_op == 0u) {
            machine->operand_low =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else if (machine->micro_op == 1u) {
            const uint8_t high =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
            mode_form_indexed_address(
                machine,
                (uint16_t)(((uint16_t)high << 8) | machine->operand_low),
                index);
        } else {
            const uint8_t value =
                twx_bus_read(machine, machine->provisional_address);
            if (entry->kind == KIND_READ && !machine->page_crossed) {
                op_read(machine, entry->op, value);
                finish_instruction(machine);
                return;
            }
        }
        machine->micro_op++;
        return;
    case MODE_IZX:
        if (machine->micro_op == 0u) {
            machine->base_address =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else if (machine->micro_op == 1u) {
            (void)twx_bus_read(machine, machine->base_address);
            machine->base_address =
                (uint8_t)(machine->base_address + index);
        } else if (machine->micro_op == 2u) {
            machine->operand_low =
                twx_bus_read(machine, machine->base_address);
        } else {
            const uint8_t pointer_high = twx_bus_read(
                machine, (uint8_t)((uint8_t)machine->base_address + 1u));
            machine->address_latch =
                (uint16_t)(((uint16_t)pointer_high << 8) |
                           machine->operand_low);
        }
        machine->micro_op++;
        return;
    case MODE_IZY:
        if (machine->micro_op == 0u) {
            machine->address_latch =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else if (machine->micro_op == 1u) {
            machine->operand_low =
                twx_bus_read(machine, (uint8_t)machine->address_latch);
        } else if (machine->micro_op == 2u) {
            const uint8_t pointer_high = twx_bus_read(
                machine, (uint8_t)((uint8_t)machine->address_latch + 1u));
            mode_form_indexed_address(
                machine,
                (uint16_t)(((uint16_t)pointer_high << 8) |
                           machine->operand_low),
                index);
        } else {
            const uint8_t value =
                twx_bus_read(machine, machine->provisional_address);
            if (entry->kind == KIND_READ && !machine->page_crossed) {
                op_read(machine, entry->op, value);
                finish_instruction(machine);
                return;
            }
        }
        machine->micro_op++;
        return;
    default:
        twx_diagnostics_capture_stop(machine, TWX_DIAG_DOMAIN_CPU,
                                     TWX_STOP_UNSUPPORTED_EXECUTION);
        machine->unsupported_execution = true;
        machine->cpu_stage = TWX_CPU_STOPPED;
        return;
    }
}

static uint8_t op_store_value(const twx_machine *machine, uint8_t op)
{
    switch (op) {
    case OP_STX:
        return machine->x_register;
    case OP_STY:
        return machine->y_register;
    default: /* OP_STA */
        return machine->accumulator;
    }
}

/* Shift and increment operations shared by read-modify-write and
 * accumulator forms. Carry follows the shift; callers set N and Z. */
static uint8_t op_modify(twx_machine *machine, uint8_t op, uint8_t old_value)
{
    const bool carry_in = (machine->status & FLAG_CARRY) != 0u;

    switch (op) {
    case OP_ASL:
        set_flag(machine, FLAG_CARRY, (old_value & 0x80u) != 0u);
        return (uint8_t)(old_value << 1);
    case OP_ROL:
        set_flag(machine, FLAG_CARRY, (old_value & 0x80u) != 0u);
        return (uint8_t)((old_value << 1) | (carry_in ? 1u : 0u));
    case OP_ROR:
        set_flag(machine, FLAG_CARRY, (old_value & 0x01u) != 0u);
        return (uint8_t)((old_value >> 1) | (carry_in ? 0x80u : 0u));
    case OP_LSR:
        set_flag(machine, FLAG_CARRY, (old_value & 0x01u) != 0u);
        return (uint8_t)(old_value >> 1);
    case OP_DEC:
        return (uint8_t)(old_value - 1u);
    case OP_INC:
        return (uint8_t)(old_value + 1u);
    default:
        return old_value;
    }
}

/* Data ticks after the address is formed. */
static void tail_tick(twx_machine *machine, const cpu_entry *entry)
{
    const uint8_t step =
        (uint8_t)(machine->micro_op - mode_address_cycles(entry->mode));

    switch (entry->kind) {
    case KIND_READ:
        op_read(machine, entry->op,
                twx_bus_read(machine, machine->address_latch));
        finish_instruction(machine);
        return;
    case KIND_WRITE:
        twx_bus_write(machine, machine->address_latch,
                      op_store_value(machine, entry->op));
        finish_instruction(machine);
        return;
    default: /* KIND_RMW */
        if (step == 0u) {
            machine->data_latch =
                twx_bus_read(machine, machine->address_latch);
            machine->micro_op++;
        } else if (step == 1u) {
            twx_bus_write(machine, machine->address_latch,
                          machine->data_latch);
            machine->micro_op++;
        } else {
            const uint8_t value =
                op_modify(machine, entry->op, machine->data_latch);
            twx_bus_write(machine, machine->address_latch, value);
            machine->data_latch = value;
            update_nz(machine, value);
            finish_instruction(machine);
        }
        return;
    }
}

static void cpu_execute_memory(twx_machine *machine, const cpu_entry *entry)
{
    if (machine->micro_op < mode_address_cycles(entry->mode)) {
        mode_tick(machine, entry);
    } else {
        tail_tick(machine, entry);
    }
}

static void execute_jmp_absolute(twx_machine *machine)
{
    if (machine->micro_op == 0u) {
        machine->operand_low =
            twx_bus_read(machine, machine->program_counter);
        machine->program_counter++;
        machine->micro_op = 1u;
    } else {
        const uint8_t value =
            twx_bus_read(machine, machine->program_counter);
        machine->program_counter =
            (uint16_t)(((uint16_t)value << 8) | machine->operand_low);
        finish_instruction(machine);
    }
}

/* The stack lives in page one: the address is 0x0100 OR the stack pointer
 * byte, unfolded (the 2600 bus folds it, not the CPU). */
static uint16_t stack_address(const twx_machine *machine)
{
    return (uint16_t)(0x0100u | machine->stack_pointer);
}

static void stack_push(twx_machine *machine, uint8_t value)
{
    twx_bus_write(machine, stack_address(machine), value);
    machine->stack_pointer--;
}

/* PLP and RTI restore status with bit 5 forced set and bit 4 clear. */
static uint8_t restored_status(uint8_t pulled)
{
    return (uint8_t)((pulled | 0x20u) & (uint8_t)~0x10u);
}

/* Dedicated tick sequences for stack and interrupt-style instructions; each
 * tick performs exactly one bus access. */
static void control_tick(twx_machine *machine, const cpu_entry *entry)
{
    const uint8_t tick = machine->micro_op;

    switch (entry->op) {
    case OP_PHA:
        if (tick == 0u) {
            (void)twx_bus_read(machine, machine->program_counter);
            machine->micro_op = 1u;
        } else {
            stack_push(machine, machine->accumulator);
            finish_instruction(machine);
        }
        return;
    case OP_PLA:
        if (tick == 0u) {
            (void)twx_bus_read(machine, machine->program_counter);
            machine->micro_op = 1u;
        } else if (tick == 1u) {
            (void)twx_bus_read(machine, stack_address(machine));
            machine->stack_pointer++;
            machine->micro_op = 2u;
        } else {
            machine->accumulator =
                twx_bus_read(machine, stack_address(machine));
            update_nz(machine, machine->accumulator);
            finish_instruction(machine);
        }
        return;
    case OP_PHP:
        if (tick == 0u) {
            (void)twx_bus_read(machine, machine->program_counter);
            machine->micro_op = 1u;
        } else {
            stack_push(machine, (uint8_t)(machine->status | 0x30u));
            finish_instruction(machine);
        }
        return;
    case OP_PLP:
        if (tick == 0u) {
            (void)twx_bus_read(machine, machine->program_counter);
            machine->micro_op = 1u;
        } else if (tick == 1u) {
            (void)twx_bus_read(machine, stack_address(machine));
            machine->stack_pointer++;
            machine->micro_op = 2u;
        } else {
            machine->status = restored_status(
                twx_bus_read(machine, stack_address(machine)));
            finish_instruction(machine);
        }
        return;
    case OP_JSR:
        if (tick == 0u) {
            machine->operand_low =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else if (tick == 1u) {
            (void)twx_bus_read(machine, stack_address(machine));
        } else if (tick == 2u) {
            stack_push(machine, (uint8_t)(machine->program_counter >> 8));
        } else if (tick == 3u) {
            stack_push(machine, (uint8_t)machine->program_counter);
        } else {
            const uint8_t high =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter =
                (uint16_t)(((uint16_t)high << 8) | machine->operand_low);
            finish_instruction(machine);
            return;
        }
        machine->micro_op++;
        return;
    case OP_RTS:
        if (tick == 0u) {
            (void)twx_bus_read(machine, machine->program_counter);
        } else if (tick == 1u) {
            (void)twx_bus_read(machine, stack_address(machine));
            machine->stack_pointer++;
        } else if (tick == 2u) {
            machine->operand_low =
                twx_bus_read(machine, stack_address(machine));
            machine->stack_pointer++;
        } else if (tick == 3u) {
            const uint8_t high =
                twx_bus_read(machine, stack_address(machine));
            machine->program_counter =
                (uint16_t)(((uint16_t)high << 8) | machine->operand_low);
        } else {
            (void)twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
            finish_instruction(machine);
            return;
        }
        machine->micro_op++;
        return;
    case OP_RTI:
        if (tick == 0u) {
            (void)twx_bus_read(machine, machine->program_counter);
        } else if (tick == 1u) {
            (void)twx_bus_read(machine, stack_address(machine));
            machine->stack_pointer++;
        } else if (tick == 2u) {
            machine->status = restored_status(
                twx_bus_read(machine, stack_address(machine)));
            machine->stack_pointer++;
        } else if (tick == 3u) {
            machine->operand_low =
                twx_bus_read(machine, stack_address(machine));
            machine->stack_pointer++;
        } else {
            const uint8_t high =
                twx_bus_read(machine, stack_address(machine));
            machine->program_counter =
                (uint16_t)(((uint16_t)high << 8) | machine->operand_low);
            finish_instruction(machine);
            return;
        }
        machine->micro_op++;
        return;
    case OP_BRK:
        if (tick == 0u) {
            (void)twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else if (tick == 1u) {
            stack_push(machine, (uint8_t)(machine->program_counter >> 8));
        } else if (tick == 2u) {
            stack_push(machine, (uint8_t)machine->program_counter);
        } else if (tick == 3u) {
            stack_push(machine, (uint8_t)(machine->status | 0x30u));
            set_flag(machine, FLAG_INTERRUPT, true);
        } else if (tick == 4u) {
            /* Plain 16-bit vector address; the production bus folds it. */
            machine->operand_low = twx_bus_read(machine, 0xfffeu);
        } else {
            const uint8_t high = twx_bus_read(machine, 0xffffu);
            machine->program_counter =
                (uint16_t)(((uint16_t)high << 8) | machine->operand_low);
            finish_instruction(machine);
            return;
        }
        machine->micro_op++;
        return;
    case OP_JMP_IND:
        if (tick == 0u) {
            machine->operand_low =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
        } else if (tick == 1u) {
            const uint8_t high =
                twx_bus_read(machine, machine->program_counter);
            machine->program_counter++;
            machine->address_latch =
                (uint16_t)(((uint16_t)high << 8) | machine->operand_low);
        } else if (tick == 2u) {
            machine->data_latch =
                twx_bus_read(machine, machine->address_latch);
        } else {
            /* NMOS page-wrap: the high byte comes from the same page. */
            const uint16_t pointer = machine->address_latch;
            const uint8_t high = twx_bus_read(
                machine,
                (uint16_t)((pointer & 0xff00u) |
                           (uint8_t)((pointer & 0x00ffu) + 1u)));
            machine->program_counter =
                (uint16_t)(((uint16_t)high << 8) | machine->data_latch);
            finish_instruction(machine);
            return;
        }
        machine->micro_op++;
        return;
    default:
        twx_diagnostics_capture_stop(machine, TWX_DIAG_DOMAIN_CPU,
                                     TWX_STOP_UNSUPPORTED_EXECUTION);
        machine->unsupported_execution = true;
        machine->cpu_stage = TWX_CPU_STOPPED;
        return;
    }
}

/* Implied, accumulator and immediate forms finish in one execute tick. */
static void cpu_execute_register_or_immediate(twx_machine *machine,
                                              const cpu_entry *entry)
{
    if (entry->mode == MODE_IMM) {
        const uint8_t value =
            twx_bus_read(machine, machine->program_counter);
        machine->program_counter++;
        op_read(machine, entry->op, value);
        finish_instruction(machine);
        return;
    }

    (void)twx_bus_read(machine, machine->program_counter);
    switch (entry->op) {
    case OP_CLC:
        set_flag(machine, FLAG_CARRY, false);
        break;
    case OP_SEC:
        set_flag(machine, FLAG_CARRY, true);
        break;
    case OP_SEI:
        set_flag(machine, FLAG_INTERRUPT, true);
        break;
    case OP_CLD:
        set_flag(machine, FLAG_DECIMAL, false);
        break;
    case OP_SED:
        set_flag(machine, FLAG_DECIMAL, true);
        break;
    case OP_TXS:
        machine->stack_pointer = machine->x_register;
        break;
    case OP_TXA:
        machine->accumulator = machine->x_register;
        update_nz(machine, machine->accumulator);
        break;
    case OP_CLI:
        /* No interrupt pins on the 6507: only the bit PHP/BRK push changes. */
        set_flag(machine, FLAG_INTERRUPT, false);
        break;
    case OP_CLV:
        set_flag(machine, FLAG_OVERFLOW, false);
        break;
    case OP_TYA:
        machine->accumulator = machine->y_register;
        update_nz(machine, machine->accumulator);
        break;
    case OP_TAY:
        machine->y_register = machine->accumulator;
        update_nz(machine, machine->y_register);
        break;
    case OP_TAX:
        machine->x_register = machine->accumulator;
        update_nz(machine, machine->x_register);
        break;
    case OP_TSX:
        machine->x_register = machine->stack_pointer;
        update_nz(machine, machine->x_register);
        break;
    case OP_INX:
        machine->x_register++;
        update_nz(machine, machine->x_register);
        break;
    case OP_INY:
        machine->y_register++;
        update_nz(machine, machine->y_register);
        break;
    case OP_DEX:
        machine->x_register--;
        update_nz(machine, machine->x_register);
        break;
    case OP_DEY:
        machine->y_register--;
        update_nz(machine, machine->y_register);
        break;
    case OP_ASL:
    case OP_ROL:
    case OP_ROR:
    case OP_LSR:
        machine->accumulator =
            op_modify(machine, entry->op, machine->accumulator);
        update_nz(machine, machine->accumulator);
        break;
    default: /* OP_NOP */
        break;
    }
    finish_instruction(machine);
}

static bool opcode_supported(uint8_t opcode)
{
    return cpu_table[opcode].op != OP_NONE;
}

static uint8_t snapshot_index_register(const twx_cpu_snapshot *cpu,
                                      uint8_t mode)
{
    return (mode == MODE_ZPY || mode == MODE_ABY || mode == MODE_IZY)
               ? cpu->y_register
               : cpu->x_register;
}

static bool snapshot_indexed_address_valid(const twx_cpu_snapshot *cpu,
                                           uint8_t mode)
{
    const uint8_t index = snapshot_index_register(cpu, mode);
    const uint16_t address = (uint16_t)(cpu->base_address + index);
    const uint16_t provisional =
        (uint16_t)((cpu->base_address & 0xff00u) | (address & 0x00ffu));
    const bool crossed =
        (cpu->base_address & 0xff00u) != (address & 0xff00u);

    return cpu->address_latch == address &&
           cpu->provisional_address == provisional &&
           cpu->page_crossed == crossed;
}

bool twx_cpu_snapshot_valid(const twx_cpu_snapshot *cpu,
                            bool unsupported_execution)
{
    const cpu_entry *entry;
    uint8_t max_micro_op;

    if (cpu == NULL || (cpu->status & 0x20u) == 0u ||
        (cpu->status & 0x10u) != 0u) {
        return false;
    }

    switch (cpu->stage) {
    case TWX_CPU_RESET:
        return cpu->reset_phase <= 6u && cpu->micro_op == 0u &&
               cpu->cycle_count == cpu->reset_phase;
    case TWX_CPU_FETCH:
        return cpu->reset_phase == 7u && cpu->micro_op == 0u;
    case TWX_CPU_STOPPED:
        return cpu->reset_phase == 7u && cpu->micro_op == 0u &&
               unsupported_execution && !opcode_supported(cpu->opcode);
    case TWX_CPU_EXECUTE:
        break;
    default:
        return false;
    }

    if (cpu->reset_phase != 7u || !opcode_supported(cpu->opcode)) {
        return false;
    }
    entry = &cpu_table[cpu->opcode];

    if (entry->mode == MODE_IMPL || entry->mode == MODE_ACC ||
        entry->mode == MODE_IMM) {
        return cpu->micro_op == 0u;
    }
    if (entry->mode == MODE_REL) {
        if (cpu->micro_op > 2u) {
            return false;
        }
        if (cpu->micro_op == 0u) {
            return true;
        }
        return branch_is_taken(cpu->status, entry->op) &&
               cpu->branch_page_crossed ==
                   ((cpu->program_counter & 0xff00u) !=
                    (cpu->branch_target & 0xff00u)) &&
               (cpu->micro_op != 2u || cpu->branch_page_crossed);
    }
    if (entry->mode == MODE_ABS && entry->op == OP_JMP) {
        return cpu->micro_op <= 1u;
    }
    if (entry->mode == MODE_IND && entry->op == OP_JMP_IND) {
        return cpu->micro_op <= 3u;
    }
    if (entry->mode == MODE_CTRL) {
        switch (entry->op) {
        case OP_PHA:
        case OP_PHP:
            return cpu->micro_op <= 1u;
        case OP_PLA:
        case OP_PLP:
            return cpu->micro_op <= 2u;
        case OP_JSR:
        case OP_RTS:
        case OP_RTI:
            return cpu->micro_op <= 4u;
        case OP_BRK:
            return cpu->micro_op <= 5u;
        default:
            return false;
        }
    }

    if (entry->kind != KIND_READ && entry->kind != KIND_WRITE &&
        entry->kind != KIND_RMW) {
        return false;
    }
    max_micro_op = mode_address_cycles(entry->mode);
    if (max_micro_op == 0u) {
        return false;
    }
    if (entry->kind == KIND_RMW) {
        max_micro_op = (uint8_t)(max_micro_op + 2u);
    }
    if (cpu->micro_op > max_micro_op) {
        return false;
    }

    switch (entry->mode) {
    case MODE_ZP:
        if (cpu->micro_op >= 1u && cpu->address_latch > 0x00ffu) {
            return false;
        }
        break;
    case MODE_ZPX:
    case MODE_ZPY:
        if (cpu->micro_op >= 1u && cpu->base_address > 0x00ffu) {
            return false;
        }
        if (cpu->micro_op >= 2u &&
            cpu->address_latch !=
                (uint8_t)(cpu->base_address +
                          snapshot_index_register(cpu, entry->mode))) {
            return false;
        }
        break;
    case MODE_ABS:
        if (cpu->micro_op >= 2u &&
            (uint8_t)cpu->address_latch != cpu->operand_low) {
            return false;
        }
        break;
    case MODE_ABX:
    case MODE_ABY:
        if (cpu->micro_op >= 2u &&
            !snapshot_indexed_address_valid(cpu, entry->mode)) {
            return false;
        }
        break;
    case MODE_IZX:
        if (cpu->micro_op >= 1u && cpu->base_address > 0x00ffu) {
            return false;
        }
        if (cpu->micro_op >= 4u &&
            (uint8_t)cpu->address_latch != cpu->operand_low) {
            return false;
        }
        break;
    case MODE_IZY:
        if (cpu->micro_op >= 1u && cpu->micro_op < 3u &&
            cpu->address_latch > 0x00ffu) {
            return false;
        }
        if (cpu->micro_op >= 3u &&
            !snapshot_indexed_address_valid(cpu, entry->mode)) {
            return false;
        }
        break;
    default:
        return false;
    }

    /* An indexed read without a page crossing finishes in its dummy phase;
     * a live post-dummy state therefore proves that the page was crossed. */
    if (entry->kind == KIND_READ &&
        (entry->mode == MODE_ABX || entry->mode == MODE_ABY ||
         entry->mode == MODE_IZY) &&
        cpu->micro_op == mode_address_cycles(entry->mode) &&
        !cpu->page_crossed) {
        return false;
    }
    return true;
}

static void execute_branch(twx_machine *machine)
{
    if (machine->micro_op == 0u) {
        const uint8_t displacement =
            twx_bus_read(machine, machine->program_counter);
        const uint16_t next_pc = (uint16_t)(machine->program_counter + 1u);
        machine->program_counter = next_pc;
        if (!branch_is_taken(machine->status,
                             cpu_table[machine->opcode].op)) {
            finish_instruction(machine);
            return;
        }
        machine->branch_target =
            (uint16_t)(next_pc + (int16_t)(int8_t)displacement);
        machine->branch_page_crossed =
            (next_pc & 0xff00u) != (machine->branch_target & 0xff00u);
        machine->micro_op = 1u;
        return;
    }

    if (machine->micro_op == 1u) {
        (void)twx_bus_read(machine, machine->program_counter);
        if (machine->branch_page_crossed) {
            machine->micro_op = 2u;
        } else {
            machine->program_counter = machine->branch_target;
            finish_instruction(machine);
        }
        return;
    }

    (void)twx_bus_read(
        machine,
        (uint16_t)((machine->program_counter & 0xff00u) |
                   (machine->branch_target & 0x00ffu)));
    machine->program_counter = machine->branch_target;
    finish_instruction(machine);
}

void twx_cpu_restart(twx_machine *machine)
{
    machine->accumulator = 0u;
    machine->x_register = 0u;
    machine->y_register = 0u;
    machine->status = 0x24u;
    machine->stack_pointer = 0u;
    machine->program_counter = 0u;
    machine->cpu_stage = TWX_CPU_RESET;
    machine->reset_phase = 0u;
    machine->opcode = 0u;
    machine->micro_op = 0u;
    machine->operand_low = 0u;
    machine->data_latch = 0u;
    machine->address_latch = 0u;
    machine->base_address = 0u;
    machine->provisional_address = 0u;
    machine->page_crossed = false;
    machine->branch_target = 0u;
    machine->branch_page_crossed = false;
    machine->cpu_cycle_count = 0u;
    machine->unsupported_execution = false;
}

void twx_cpu_tick(twx_machine *machine)
{
    uint8_t value;

    if (machine->cpu_stage == TWX_CPU_STOPPED) {
        return;
    }
    machine->cpu_cycle_count++;
    if (machine->tia_wsync_wait && !cpu_phase_is_write(machine)) {
        /* RDY holds the pending read phase. Do not repeat bus reads while
         * waiting; that keeps unqualified side-effecting reads outside scope. */
        return;
    }

    if (machine->cpu_stage == TWX_CPU_RESET) {
        switch (machine->reset_phase) {
        case 0u:
        case 1u:
            (void)twx_bus_read(machine, machine->program_counter);
            break;
        case 2u:
        case 3u:
        case 4u:
            (void)twx_bus_read(
                machine,
                (uint16_t)(0x0100u | machine->stack_pointer));
            machine->stack_pointer--;
            break;
        case 5u:
            machine->operand_low = twx_bus_read(machine, 0x1ffcu);
            break;
        case 6u:
            value = twx_bus_read(machine, 0x1ffdu);
            machine->program_counter =
                (uint16_t)(((uint16_t)value << 8) | machine->operand_low);
            machine->cpu_stage = TWX_CPU_FETCH;
            break;
        default:
            twx_diagnostics_capture_stop(machine, TWX_DIAG_DOMAIN_CPU,
                                         TWX_STOP_UNSUPPORTED_EXECUTION);
            machine->unsupported_execution = true;
            machine->cpu_stage = TWX_CPU_STOPPED;
            return;
        }
        machine->reset_phase++;
        return;
    }

    if (machine->cpu_stage == TWX_CPU_FETCH) {
        machine->opcode = twx_bus_read(machine, machine->program_counter);
        machine->program_counter++;
        machine->micro_op = 0u;
        if (!opcode_supported(machine->opcode)) {
            twx_diagnostics_capture_stop(machine, TWX_DIAG_DOMAIN_CPU,
                                         TWX_STOP_UNSUPPORTED_EXECUTION);
            machine->unsupported_execution = true;
            machine->cpu_stage = TWX_CPU_STOPPED;
        } else {
            machine->cpu_stage = TWX_CPU_EXECUTE;
        }
        return;
    }

    {
        const cpu_entry *entry = &cpu_table[machine->opcode];
        if (entry->mode == MODE_IMPL || entry->mode == MODE_ACC ||
            entry->mode == MODE_IMM) {
            cpu_execute_register_or_immediate(machine, entry);
            return;
        }
    }

    {
        const cpu_entry *entry = &cpu_table[machine->opcode];
        switch (entry->kind) {
        case KIND_READ:
        case KIND_WRITE:
        case KIND_RMW:
            cpu_execute_memory(machine, entry);
            return;
        case KIND_CONTROL:
            if (entry->mode == MODE_CTRL || entry->op == OP_JMP_IND) {
                control_tick(machine, entry);
            } else if (entry->op == OP_JMP) {
                execute_jmp_absolute(machine);
            } else {
                execute_branch(machine);
            }
            return;
        default:
            twx_diagnostics_capture_stop(machine, TWX_DIAG_DOMAIN_CPU,
                                         TWX_STOP_UNSUPPORTED_EXECUTION);
            machine->unsupported_execution = true;
            machine->cpu_stage = TWX_CPU_STOPPED;
            return;
        }
    }
}
