#ifndef TWX_ORACLE_SST_EXPECTED_OPCODES_H
#define TWX_ORACLE_SST_EXPECTED_OPCODES_H

#include <stdint.h>

/*
 * Independent, hand-authored list of the opcode bytes the CPU is expected to
 * execute, labelled from the MOS Technology MCS6500 programming manual opcode
 * table. It is not generated from src/cpu6507.c.
 *
 * The table is the complete documented set (151 opcode bytes) and lists every
 * opcode byte the CPU executes; counts are pinned in
 * tests/oracle/CMakeLists.txt. The admitted 2048 program uses 57 opcode/mode
 * pairs (pair_count in tests/fixtures/game2048/cpu-manifest.json); the oracle
 * runs every listed byte.
 */
#define SST_GROUP_EXISTING 0x01u
#define SST_GROUP_CONTROL 0x02u
#define SST_GROUP_INDIRECT 0x04u
#define SST_GROUP_IMPLIED 0x08u
#define SST_GROUP_ALU 0x10u
#define SST_GROUP_SHIFT 0x20u
#define SST_GROUP_RMW 0x40u
#define SST_GROUP_STORE 0x80u

typedef struct sst_expected_opcode {
    uint8_t opcode;
    uint8_t group_mask;
    const char *label;
} sst_expected_opcode;

static const sst_expected_opcode sst_expected_table[] = {
    {0x00, SST_GROUP_CONTROL, "BRK"},
    {0x05, SST_GROUP_EXISTING, "ORA zp"},
    {0x06, SST_GROUP_EXISTING, "ASL zp"},
    {0x08, SST_GROUP_CONTROL, "PHP"},
    {0x0a, SST_GROUP_EXISTING, "ASL acc"},
    {0x10, SST_GROUP_EXISTING, "BPL"},
    {0x11, SST_GROUP_INDIRECT, "ORA (zp),Y"},
    {0x18, SST_GROUP_EXISTING, "CLC"},
    {0x20, SST_GROUP_CONTROL, "JSR"},
    {0x24, SST_GROUP_EXISTING, "BIT zp"},
    {0x26, SST_GROUP_EXISTING, "ROL zp"},
    {0x28, SST_GROUP_CONTROL, "PLP"},
    {0x29, SST_GROUP_EXISTING, "AND imm"},
    {0x2c, SST_GROUP_EXISTING, "BIT abs"},
    {0x30, SST_GROUP_EXISTING, "BMI"},
    {0x31, SST_GROUP_INDIRECT, "AND (zp),Y"},
    {0x38, SST_GROUP_EXISTING, "SEC"},
    {0x48, SST_GROUP_CONTROL, "PHA"},
    {0x40, SST_GROUP_CONTROL, "RTI"},
    {0x49, SST_GROUP_EXISTING, "EOR imm"},
    {0x4a, SST_GROUP_EXISTING, "LSR acc"},
    {0x4c, SST_GROUP_EXISTING, "JMP abs"},
    {0x50, SST_GROUP_EXISTING, "BVC"},
    {0x51, SST_GROUP_INDIRECT, "EOR (zp),Y"},
    {0x60, SST_GROUP_CONTROL, "RTS"},
    {0x65, SST_GROUP_EXISTING, "ADC zp"},
    {0x68, SST_GROUP_CONTROL, "PLA"},
    {0x69, SST_GROUP_EXISTING, "ADC imm"},
    {0x6c, SST_GROUP_CONTROL, "JMP (ind)"},
    {0x70, SST_GROUP_EXISTING, "BVS"},
    {0x71, SST_GROUP_INDIRECT, "ADC (zp),Y"},
    {0x78, SST_GROUP_EXISTING, "SEI"},
    {0x84, SST_GROUP_EXISTING, "STY zp"},
    {0x85, SST_GROUP_EXISTING, "STA zp"},
    {0x86, SST_GROUP_EXISTING, "STX zp"},
    {0x88, SST_GROUP_EXISTING, "DEY"},
    {0x8a, SST_GROUP_EXISTING, "TXA"},
    {0x8d, SST_GROUP_EXISTING, "STA abs"},
    {0x90, SST_GROUP_EXISTING, "BCC"},
    {0x91, SST_GROUP_INDIRECT, "STA (zp),Y"},
    {0x95, SST_GROUP_EXISTING, "STA zp,X"},
    {0x99, SST_GROUP_EXISTING, "STA abs,Y"},
    {0x9a, SST_GROUP_EXISTING, "TXS"},
    {0xa0, SST_GROUP_EXISTING, "LDY imm"},
    {0x01, SST_GROUP_INDIRECT, "ORA (zp,X)"},
    {0x21, SST_GROUP_INDIRECT, "AND (zp,X)"},
    {0x41, SST_GROUP_INDIRECT, "EOR (zp,X)"},
    {0x61, SST_GROUP_INDIRECT, "ADC (zp,X)"},
    {0x81, SST_GROUP_INDIRECT, "STA (zp,X)"},
    {0xc1, SST_GROUP_INDIRECT, "CMP (zp,X)"},
    {0xd1, SST_GROUP_INDIRECT, "CMP (zp),Y"},
    {0xe1, SST_GROUP_INDIRECT, "SBC (zp,X)"},
    {0xa1, SST_GROUP_INDIRECT, "LDA (zp,X)"},
    {0xa2, SST_GROUP_EXISTING, "LDX imm"},
    {0xa4, SST_GROUP_EXISTING, "LDY zp"},
    {0xa5, SST_GROUP_EXISTING, "LDA zp"},
    {0xa6, SST_GROUP_EXISTING, "LDX zp"},
    {0xa8, SST_GROUP_EXISTING, "TAY"},
    {0xa9, SST_GROUP_EXISTING, "LDA imm"},
    {0xaa, SST_GROUP_EXISTING, "TAX"},
    {0xad, SST_GROUP_EXISTING, "LDA abs"},
    {0xb0, SST_GROUP_EXISTING, "BCS"},
    {0xb1, SST_GROUP_EXISTING | SST_GROUP_INDIRECT, "LDA (zp),Y"},
    {0xb5, SST_GROUP_EXISTING, "LDA zp,X"},
    {0xb9, SST_GROUP_EXISTING, "LDA abs,Y"},
    {0xba, SST_GROUP_EXISTING, "TSX"},
    {0xbd, SST_GROUP_EXISTING, "LDA abs,X"},
    {0xc0, SST_GROUP_EXISTING, "CPY imm"},
    {0xc5, SST_GROUP_EXISTING, "CMP zp"},
    {0xc6, SST_GROUP_EXISTING, "DEC zp"},
    {0xc8, SST_GROUP_EXISTING, "INY"},
    {0xc9, SST_GROUP_EXISTING, "CMP imm"},
    {0xca, SST_GROUP_EXISTING, "DEX"},
    {0xd0, SST_GROUP_EXISTING, "BNE"},
    {0xd5, SST_GROUP_EXISTING, "CMP zp,X"},
    {0xd8, SST_GROUP_EXISTING, "CLD"},
    {0xe0, SST_GROUP_EXISTING, "CPX imm"},
    {0xe4, SST_GROUP_EXISTING, "CPX zp"},
    {0xe5, SST_GROUP_EXISTING, "SBC zp"},
    {0xe6, SST_GROUP_EXISTING, "INC zp"},
    {0xe8, SST_GROUP_EXISTING, "INX"},
    {0xe9, SST_GROUP_EXISTING, "SBC imm"},
    {0xea, SST_GROUP_EXISTING, "NOP"},
    {0xf0, SST_GROUP_EXISTING, "BEQ"},
    {0xf1, SST_GROUP_INDIRECT, "SBC (zp),Y"},
    {0xf8, SST_GROUP_EXISTING, "SED"},
    /* phase 8 */
    {0x98, SST_GROUP_IMPLIED, "TYA"},
    {0x58, SST_GROUP_IMPLIED, "CLI"},
    {0xb8, SST_GROUP_IMPLIED, "CLV"},
    {0x6d, SST_GROUP_ALU, "ADC abs"},
    {0xcd, SST_GROUP_ALU, "CMP abs"},
    {0xdd, SST_GROUP_ALU, "CMP abs,X"},
    {0xd9, SST_GROUP_ALU, "CMP abs,Y"},
    {0xec, SST_GROUP_ALU, "CPX abs"},
    {0xc4, SST_GROUP_ALU, "CPY zp"},
    {0xcc, SST_GROUP_ALU, "CPY abs"},
    {0xb6, SST_GROUP_ALU, "LDX zp,Y"},
    {0xae, SST_GROUP_ALU, "LDX abs"},
    {0xbe, SST_GROUP_ALU, "LDX abs,Y"},
    {0xb4, SST_GROUP_ALU, "LDY zp,X"},
    {0xac, SST_GROUP_ALU, "LDY abs"},
    {0xbc, SST_GROUP_ALU, "LDY abs,X"},
    {0x75, SST_GROUP_ALU, "ADC zp,X"},
    {0x7d, SST_GROUP_ALU, "ADC abs,X"},
    {0x79, SST_GROUP_ALU, "ADC abs,Y"},
    {0x25, SST_GROUP_ALU, "AND zp"},
    {0x35, SST_GROUP_ALU, "AND zp,X"},
    {0x2d, SST_GROUP_ALU, "AND abs"},
    {0x3d, SST_GROUP_ALU, "AND abs,X"},
    {0x39, SST_GROUP_ALU, "AND abs,Y"},
    {0x45, SST_GROUP_ALU, "EOR zp"},
    {0x55, SST_GROUP_ALU, "EOR zp,X"},
    {0x4d, SST_GROUP_ALU, "EOR abs"},
    {0x5d, SST_GROUP_ALU, "EOR abs,X"},
    {0x59, SST_GROUP_ALU, "EOR abs,Y"},
    {0x09, SST_GROUP_ALU, "ORA imm"},
    {0x15, SST_GROUP_ALU, "ORA zp,X"},
    {0x0d, SST_GROUP_ALU, "ORA abs"},
    {0x1d, SST_GROUP_ALU, "ORA abs,X"},
    {0x19, SST_GROUP_ALU, "ORA abs,Y"},
    {0xf5, SST_GROUP_ALU, "SBC zp,X"},
    {0xed, SST_GROUP_ALU, "SBC abs"},
    {0xfd, SST_GROUP_ALU, "SBC abs,X"},
    {0xf9, SST_GROUP_ALU, "SBC abs,Y"},
    {0x6a, SST_GROUP_SHIFT, "ROR acc"},
    {0x2a, SST_GROUP_SHIFT, "ROL acc"},
    {0x46, SST_GROUP_SHIFT, "LSR zp"},
    {0x66, SST_GROUP_SHIFT, "ROR zp"},
    {0xee, SST_GROUP_RMW, "INC abs"},
    {0xfe, SST_GROUP_RMW, "INC abs,X"},
    {0xde, SST_GROUP_RMW, "DEC abs,X"},
    {0x1e, SST_GROUP_RMW, "ASL abs,X"},
    {0x5e, SST_GROUP_RMW, "LSR abs,X"},
    {0x3e, SST_GROUP_RMW, "ROL abs,X"},
    {0x7e, SST_GROUP_RMW, "ROR abs,X"},
    {0xce, SST_GROUP_RMW, "DEC abs"},
    {0x0e, SST_GROUP_RMW, "ASL abs"},
    {0x4e, SST_GROUP_RMW, "LSR abs"},
    {0x2e, SST_GROUP_RMW, "ROL abs"},
    {0x6e, SST_GROUP_RMW, "ROR abs"},
    {0xf6, SST_GROUP_RMW, "INC zp,X"},
    {0xd6, SST_GROUP_RMW, "DEC zp,X"},
    {0x16, SST_GROUP_RMW, "ASL zp,X"},
    {0x56, SST_GROUP_RMW, "LSR zp,X"},
    {0x36, SST_GROUP_RMW, "ROL zp,X"},
    {0x76, SST_GROUP_RMW, "ROR zp,X"},
    {0x9d, SST_GROUP_STORE, "STA abs,X"},
    {0x96, SST_GROUP_STORE, "STX zp,Y"},
    {0x8e, SST_GROUP_STORE, "STX abs"},
    {0x94, SST_GROUP_STORE, "STY zp,X"},
    {0x8c, SST_GROUP_STORE, "STY abs"},
};

#define SST_EXPECTED_COUNT (sizeof(sst_expected_table) / sizeof(sst_expected_table[0]))

/* The documented NMOS 6502 instruction set has exactly 151 opcode bytes
 * (MOS programming manual opcode table); drift in either direction fails the
 * build. */
_Static_assert(sizeof(sst_expected_table) / sizeof(sst_expected_table[0]) == 151u,
               "expected list must hold exactly the 151 documented opcodes");

#endif
