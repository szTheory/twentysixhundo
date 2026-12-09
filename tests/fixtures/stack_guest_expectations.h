#ifndef TWX_STACK_GUEST_EXPECTATIONS_H
#define TWX_STACK_GUEST_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Hand-derived expectations for the "stack" recipe guest, authored from the
 * MOS MCS6500 Programming Manual instruction semantics. They were not
 * produced by running the emulator. Table convention: RIOT RAM offset
 * (address): value, with offset equal to address minus $80; the stack lives
 * at $01FF downward (a RIOT RAM mirror) and appears at offsets 0x7F downward.
 * Cells not listed are zero. RIOT RAM starts at zero (model policy) and the
 * machine starts with status $24 (I and bit 5 set).
 *
 * Semantics used: JSR pushes the address of its last byte (high then low)
 * and RTS pulls it and adds one; PHA/PHP push then decrement S; PHP and BRK
 * push status with bits 4 and 5 set; PLP and RTI force bit 5 on and bit 4
 * off in the register; BRK pushes the opcode address plus two (PCH, PCL,
 * status), sets I and fetches the vector at $FFFE/$FFFF (cartridge offsets
 * 0xFFE/0xFFF through the 13-bit fold); RTI pulls status, PCL, PCH.
 *
 * Trace (P is the status register as P=NV-BDIZC value):
 *  F000 LDX #$FF; F002 TXS            X=$FF S=$FF
 *  F003 LDA #$12                      A=$12
 *  F005 JSR $F100                     push $F007: $01FF=$F0 $01FE=$07 S=$FD
 *  F100 ASL A                         A=$24 C=0 P=$24
 *  F101 STA $80                       0x00 ($80)=$24
 *  F103 RTS                           PC=$F008 S=$FF
 *  F008 JSR $F110                     push $F00A: $01FF=$F0 $01FE=$0A S=$FD
 *  F110 PHA                           $01FD=$24 S=$FC
 *  F111 JSR $F100                     push $F113: $01FC=$F1 $01FB=$13 S=$FA
 *  F100 ASL A                         A=$48
 *  F101 STA $80                       0x00 ($80)=$48
 *  F103 RTS                           PC=$F114 S=$FC
 *  F114 STA $81                       0x01 ($81)=$48
 *  F116 PLA                           A=$24 S=$FD
 *  F117 STA $82                       0x02 ($82)=$24
 *  F119 RTS                           PC=$F00B S=$FF   P=$24
 *  F00B SEC                           P=$25
 *  F00C SED                           P=$2D
 *  F00D PHP                           pushes $2D|$30=$3D at $01FF S=$FE
 *  F00E CLC; F00F CLD                 P=$24
 *  F010 LDA #$00                      A=0 Z=1 P=$26
 *  F012 PLP                           pulls $3D: P=$2D (C=1 I=1 D=1) S=$FF
 *  F013 PHP                           pushes $3D at $01FF S=$FE
 *  F014 PLA                           A=$3D S=$FF P=$2D
 *  F015 STA $83                       0x03 ($83)=$3D
 *  F017 CLD                           P=$25
 *  F018 LDA #$77                      A=$77 P=$25
 *  F01A BRK                           push PCH $F0 ($01FF), PCL $1C ($01FE),
 *                                     status $25|$30=$35 ($01FD), S=$FC, I=1
 *  F200 TSX                           X=$FC
 *  F201 LDA $0101,X                   $01FD=$35
 *  F204 STA $84                       0x04 ($84)=$35
 *  F206 LDA $0102,X                   $01FE=$1C
 *  F209 STA $85                       0x05 ($85)=$1C
 *  F20B LDA $0103,X                   $01FF=$F0
 *  F20E STA $86                       0x06 ($86)=$F0
 *  F210 LDA #$A5; F212 STA $89        0x09 ($89)=$A5
 *  F214 RTI                           P=$35 -> $25, PC=$F01C, S=$FF
 *  F01C LDA #$F3; F01E PHA            $01FF=$F3 S=$FE
 *  F01F LDA #$30; F021 PHA            $01FE=$30 S=$FD
 *  F022 LDA #$C3; F024 PHA            $01FD=$C3 S=$FC
 *  F025 RTI                           P=$C3 -> $E3, PC=$F330, S=$FF
 *  F330 PHP                           pushes $E3|$30=$F3 at $01FF S=$FE
 *  F331 PLA                           A=$F3 S=$FF
 *  F332 STA $87                       0x07 ($87)=$F3
 *  F334 LDA #$40; F336 STA $90        0x10 ($90)=$40
 *  F338 LDA #$F3; F33A STA $91        0x11 ($91)=$F3
 *  F33C JMP ($0090)                   pointer $F340
 *  F340 LDA #$80; F342 STA $92        0x12 ($92)=$80
 *  F344 LDA #$F3; F346 STA $93        0x13 ($93)=$F3 (pointer $F380)
 *  F348 LDY #$02
 *  F34A LDA ($92),Y                   reads $F380+2=$F382 = $2B
 *  F34C STA $94                       0x14 ($94)=$2B
 *  F34E LDY #$80
 *  F350 LDA ($92),Y                   $F380+$80=$F400 (page crossed; dummy
 *                                     read at $F300) = $5C
 *  F352 STA $96                       0x16 ($96)=$5C
 *  F354 LDX #$02
 *  F356 LDA ($90,X)                   pointer at $92/$93 = $F380 -> $C6
 *  F358 STA $95                       0x15 ($95)=$C6
 *  F35A LDA #$5A; F35C STA $88        0x08 ($88)=$5A marker
 *  F35E JMP $F35E                     parks
 * Residual stack bytes: $01FB=$13 (0x7B), $01FC=$F1 (0x7C), $01FD=$C3 (0x7D),
 * $01FE=$30 (0x7E), $01FF=$F3 (0x7F; the PHP at $F330 rewrites the forged
 * value with the same byte).
 */
#define TWX_STACK_GUEST_MARKER_OFFSET 0x08u
#define TWX_STACK_GUEST_MARKER_VALUE 0x5au

typedef struct twx_stack_guest_cell {
    uint8_t offset;
    uint8_t value;
} twx_stack_guest_cell;

static const twx_stack_guest_cell twx_stack_guest_cells[] = {
    {0x00u, 0x48u}, /* $80 nested call doubles $24 again */
    {0x01u, 0x48u}, /* $81 */
    {0x02u, 0x24u}, /* $82 PHA/PLA preserved A */
    {0x03u, 0x3du}, /* $83 PHP after PLP */
    {0x04u, 0x35u}, /* $84 BRK pushed status */
    {0x05u, 0x1cu}, /* $85 BRK return low */
    {0x06u, 0xf0u}, /* $86 BRK return high */
    {0x07u, 0xf3u}, /* $87 PHP after forged RTI */
    {0x08u, 0x5au}, /* $88 completion marker */
    {0x09u, 0xa5u}, /* $89 handler ran */
    {0x10u, 0x40u}, /* $90 */
    {0x11u, 0xf3u}, /* $91 */
    {0x12u, 0x80u}, /* $92 */
    {0x13u, 0xf3u}, /* $93 */
    {0x14u, 0x2bu}, /* $94 (zp),Y */
    {0x15u, 0xc6u}, /* $95 (zp,X) */
    {0x16u, 0x5cu}, /* $96 (zp),Y page crossing */
    {0x7bu, 0x13u}, /* $FB */
    {0x7cu, 0xf1u}, /* $FC */
    {0x7du, 0xc3u}, /* $FD */
    {0x7eu, 0x30u}, /* $FE */
    {0x7fu, 0xf3u}  /* $FF */
};

#endif
