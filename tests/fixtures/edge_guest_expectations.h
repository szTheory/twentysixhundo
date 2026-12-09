#ifndef TWX_EDGE_GUEST_EXPECTATIONS_H
#define TWX_EDGE_GUEST_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Hand-derived expectations for the "edge" recipe guest, authored from the
 * MOS MCS6500 Programming Manual instruction semantics and the Atari 2600
 * Field Service Manual address decoding. These cells were
 * not produced by running the emulator; a later disagreement is resolved from
 * those documents and never by copying the machine's output into this table.
 *
 * Table convention: RIOT RAM offset (address): value, with offset equal to
 * address minus $80. Cells not listed are zero. RIOT RAM starts at zero
 * (model policy); the guest writes every cell it later reads, so the result
 * does not depend on RAM contents at entry. Reset state: P=$24 (I set, bit 5
 * set, D, C, V, N, Z clear).
 *
 * Address decoding used (6507: 13 address lines, A13 to A15 are not wired):
 *  - cartridge: A12 = 1; image offset is the address AND $0FFF. Addresses such
 *    as $30FF, $3280 and $D840 are therefore the image offsets $0FF, $280 and
 *    $840 after masking with $1FFF and then $0FFF.
 *  - RIOT RAM: A12 = 0, A9 = 0, A7 = 1. Offset = address AND $7F. So $0180
 *    to $01FF mirror $80 to $FF, and so do $0090, $0190 and $01A5 (which is
 *    offset $25, address $A5).
 *  - TIA: A12 = 0, A7 = 0. The guest never reads or writes there; the stack
 *    never goes below $80 (the last push is at stack pointer $80, address
 *    $0180).
 * Consequence recorded here: a zero-page or absolute wrap whose both
 * candidate addresses fall in the RIOT RAM mirror (the DEC and (zp,X) wraps,
 * and the ASL page crossing, whose uncorrected address $0090 and corrected
 * address $0190 are both offset $10) writes the same RAM cell either way.
 * Those operations are exercised here for their results but their address
 * arithmetic is proven on the bus traces in test_cpu_edge_vectors.c, not
 * here. The edges that ARE discriminated at the RAM level are the cartridge
 * page crossing (decoy byte at $F300), the JMP ($30FF) page wrap (decoy
 * byte at $F100 sends a non-wrapping CPU to $F340) and the $3280 mirror.
 *
 * Dual role of the first image byte (address $F000, offset 0): it is the
 * first executed opcode and the wrapped high byte of the JMP ($30FF)
 * pointer. It is $D8 (CLD): as an opcode it has no effect at reset because
 * decimal mode is clear; as the pointer high byte the jump target is
 * $D8:$40 = $D840, which the 13-bit fold reduces to $1840 and the cartridge
 * decode to image offset $840 (address $F840 in the trace). The pointer low
 * byte $40 sits at offset $0FF. A CPU that did not wrap the pointer would
 * read its high byte from $3100 (offset $100, holding $F3) and jump to $F340,
 * where a self-jump parks without writing the marker.
 *
 * Instruction trace. Notation: P is shown as the pushed byte where PHP is
 * used (bit 4 set and bit 5 set on push).
 *
 * Setup and implied group
 *  F000 D8          CLD                 no effect (dual role above)
 *  F001 A2 FF       LDX #$FF
 *  F003 9A          TXS                 S=$FF
 *  F004 A0 3D       LDY #$3D
 *  F006 98          TYA                 implied: A=$3D, N=0, Z=0
 *  F007 85 96       STA $96             0x16 ($96)=$3D
 *  F009 58          CLI                 implied: I cleared, P=$20 (C=0 V=0)
 *  F00A 08          PHP                 pushes $20|$10=$30 at $01FF, S=$FE
 *  F00B 68          PLA                 A=$30, S=$FF
 *  F00C 85 82       STA $82             0x02 ($82)=$30  (I read back clear)
 *  F00E A9 50       LDA #$50
 *  F010 18          CLC
 *  F011 69 50       ADC #$50            A=$A0, C=0, V=1 ($50+$50 overflows
 *                                       signed), N=1, Z=0
 *  F013 08          PHP                 pushes N,V,bit5,B = $F0
 *  F014 68          PLA                 A=$F0, N=1, Z=0, V still 1
 *  F015 85 83       STA $83             0x03 ($83)=$F0  (V read back set)
 *  F017 B8          CLV                 implied: V=0
 *  F018 08          PHP                 N=1 from the PLA: $80|$20|$10 = $B0
 *  F019 68          PLA                 A=$B0
 *  F01A 85 84       STA $84             0x04 ($84)=$B0  (V read back clear)
 * ALU group: ADC absolute in decimal mode with carry out
 *  F01C F8          SED
 *  F01D A9 58       LDA #$58
 *  F01F 18          CLC
 *  F020 6D C0 F3    ADC $F3C0           operand $46. Low digits 8+6=14 >9, so
 *                                       low = 14+6 = $14; high 5+4=9, sum
 *                                       $50+$40+$14 = $A4 >$9F, so +$60 gives
 *                                       $104: A=$04, C=1 (58+46=104)
 *  F023 85 85       STA $85             0x05 ($85)=$04  (binary would be $9E)
 *  F025 A9 00       LDA #$00
 *  F027 69 00       ADC #$00            decimal, carry in 1: A=$01, C=0
 *  F029 85 86       STA $86             0x06 ($86)=$01  (carry out was seen)
 *  F02B D8          CLD
 * ALU group: SBC zero-page,X
 *  F02C A9 17       LDA #$17
 *  F02E 85 90       STA $90             0x10 ($90)=$17 (changed again below)
 *  F030 A2 10       LDX #$10
 *  F032 A9 50       LDA #$50
 *  F034 38          SEC
 *  F035 F5 80       SBC $80,X           address $80+$10 = $90: $50-$17 = $39,
 *                                       C=1, V=0 (no signed overflow)
 *  F037 85 87       STA $87             0x07 ($87)=$39
 * ALU group: AND absolute,Y crossing a cartridge page
 *  F039 A0 20       LDY #$20
 *  F03B A9 F6       LDA #$F6
 *  F03D 39 E0 F3    AND $F3E0,Y         $F3E0+$20 = $F400 (offset $400, byte
 *                                       $3C): $F6 AND $3C = $34. Without the
 *                                       carry into the high byte the read
 *                                       would be $F300 (decoy $0F, giving $06)
 *  F040 85 88       STA $88             0x08 ($88)=$34
 * Load group: LDX zero-page,Y and LDY absolute,X
 *  F042 A9 6B       LDA #$6B
 *  F044 85 95       STA $95             0x15 ($95)=$6B
 *  F046 A0 05       LDY #$05
 *  F048 B6 90       LDX $90,Y           address $95: X=$6B
 *  F04A 86 89       STX $89             0x09 ($89)=$6B
 *  F04C A2 04       LDX #$04
 *  F04E BC C4 F3    LDY $F3C4,X         $F3C4+4 = $F3C8 (byte $C9): Y=$C9
 *  F051 98          TYA                 A=$C9
 *  F052 85 8A       STA $8A             0x0A ($8A)=$C9
 * ALU group: CMP and CPX absolute with flags captured
 *  F054 A9 7E       LDA #$7E
 *  F056 CD C1 F3    CMP $F3C1           operand $7E: equal, Z=1 C=1 N=0
 *  F059 08          PHP                 V is 0 (set by the SBC at F035); pushed
 *                                       $20|$10|$02|$01 = $33
 *  F05A 68          PLA                 A=$33
 *  F05B 85 8B       STA $8B             0x0B ($8B)=$33
 *  F05D A2 10       LDX #$10
 *  F05F EC C2 F3    CPX $F3C2           operand $90: $10-$90 = $80, N=1, C=0
 *                                       (borrow), Z=0
 *  F062 08          PHP                 pushed $80|$20|$10 = $B0 at $01FF
 *  F063 68          PLA                 A=$B0
 *  F064 85 8C       STA $8C             0x0C ($8C)=$B0
 * Shift group: ROL and ROR accumulator with carry chaining
 *  F066 38          SEC
 *  F067 A9 81       LDA #$81
 *  F069 2A          ROL A               ($81<<1) AND $FF = $02, carry in 1
 *                                       gives $03; C=1 (old bit 7)
 *  F06A 85 8D       STA $8D             0x0D ($8D)=$03
 *  F06C 2A          ROL A               $06 plus carry in 1 = $07; C=0
 *  F06D 85 8E       STA $8E             0x0E ($8E)=$07
 *  F06F 6A          ROR A               $07>>1 = $03, carry in 0; C=1 (old
 *                                       bit 0)
 *  F070 85 8F       STA $8F             0x0F ($8F)=$03
 *  F072 6A          ROR A               $03>>1 = $01 OR carry in 1 << 7 = $81;
 *                                       C=1
 *  F073 85 91       STA $91             0x11 ($91)=$81
 * Shift group: LSR and ROR zero page (read-modify-write)
 *  F075 A9 B5       LDA #$B5
 *  F077 85 92       STA $92             0x12 ($92)=$B5 (changed below)
 *  F079 46 92       LSR $92             $B5>>1 = $5A, C=1
 *  F07B A5 92       LDA $92             A=$5A
 *  F07D 85 93       STA $93             0x13 ($93)=$5A
 *  F07F 66 92       ROR $92             $5A>>1 = $2D, carry in 1 gives $AD;
 *                                       0x12 ($92)=$AD
 * RMW group: INC absolute on the RIOT RAM mirror $0180 (offset 0)
 *  F081 A9 0E       LDA #$0E
 *  F083 85 80       STA $80             0x00 ($80)=$0E (first write to offset 0)
 *  F085 EE 80 01    INC $0180           mirror of $80: $0E -> $0F
 *  F088 A5 80       LDA $80             A=$0F
 *  F08A 85 94       STA $94             0x14 ($94)=$0F (the INC result is kept
 *                                       here because offset 0 is rewritten)
 * RMW group: ASL absolute,X with a true page crossing
 *  F08C A2 A0       LDX #$A0
 *  F08E 1E F0 00    ASL $00F0,X         $00F0+$A0 = $0190 (page carry); offset
 *                                       $10 is address $90 again, holding
 *                                       $17: $17<<1 = $2E, C=0. The discarded
 *                                       dummy read is at $0090, offset $10
 *                                       too; 0x10 ($90)=$2E
 * Indexed stores
 *  F091 A9 D2       LDA #$D2
 *  F093 A2 05       LDX #$05
 *  F095 9D A0 01    STA $01A0,X         $01A5 is offset $25: 0x25 ($A5)=$D2
 *  F098 A2 7C       LDX #$7C
 *  F09A A0 03       LDY #$03
 *  F09C 96 A0       STX $A0,Y           address $A3: 0x23 ($A3)=$7C
 *  F09E A2 3E       LDX #$3E
 *  F0A0 8E A4 01    STX $01A4           offset $24: 0x24 ($A4)=$3E
 *  F0A3 A0 C5       LDY #$C5
 *  F0A5 A2 06       LDX #$06
 *  F0A7 94 A0       STY $A0,X           address $A6: 0x26 ($A6)=$C5
 *  F0A9 A0 44       LDY #$44
 *  F0AB 8C A7 01    STY $01A7           offset $27: 0x27 ($A7)=$44
 * Jump through the page-wrapped pointer
 *  F0AE 6C FF 30    JMP ($30FF)         low byte from offset $0FF = $40; the
 *                                       high byte wraps to $3000 (offset 0,
 *                                       the CLD byte $D8): target $D840, which
 *                                       is image offset $840 (address $F840)
 * Wrapped target
 *  F840 A9 E1       LDA #$E1
 *  F842 85 98       STA $98             0x18 ($98)=$E1 (proof the wrapped jump
 *                                       landed)
 *  F844 A9 80       LDA #$80
 *  F846 85 99       STA $99             0x19 ($99)=$80 (changed below)
 *  F848 A2 E0       LDX #$E0
 *  F84A D6 B9       DEC $B9,X           RMW zero-page,X: $B9+$E0 = $199 wraps
 *                                       to $99 (8-bit index); $80-1 = $7F, N=0;
 *                                       0x19 ($99)=$7F. The unwrapped $0199 is
 *                                       the same RAM cell (mirror, see above)
 *  F84C A9 80       LDA #$80
 *  F84E 85 80       STA $80             0x00 ($80)=$80 (pointer low; second
 *                                       write to offset 0)
 *  F850 A9 32       LDA #$32
 *  F852 85 81       STA $81             0x01 ($81)=$32 (pointer high)
 *  F854 A2 FF       LDX #$FF
 *  F856 A1 81       LDA ($81,X)         pointer address $81+$FF = $180, wrapped
 *                                       to $80 (equivalent cell, see above):
 *                                       pointer $3280, image offset $280, byte
 *                                       $9B: A=$9B
 *  F858 85 97       STA $97             0x17 ($97)=$9B
 * PHA at stack pointer $80
 *  F85A A2 80       LDX #$80
 *  F85C 9A          TXS                 S=$80
 *  F85D A9 6D       LDA #$6D
 *  F85F 48          PHA                 writes $0180 = offset 0: 0x00 ($80)=$6D
 *                                       (third and last write to offset 0, so
 *                                       the final value is $6D; the earlier
 *                                       values $0F and $80 are visible through
 *                                       the copies at 0x14 and the load at
 *                                       0x17). S=$7F; nothing is pushed or
 *                                       pulled afterwards.
 *  F860 A9 A5       LDA #$A5
 *  F862 85 A0       STA $A0             0x20 ($A0)=$A5 completion marker
 *  F864 4C 64 F8    JMP $F864           parks
 *
 * Residual stack byte: the last PHP (F062, value $B0) wrote $01FF, offset
 * 0x7F; no later write touches it.
 */
#define TWX_EDGE_GUEST_MARKER_OFFSET 0x20u
#define TWX_EDGE_GUEST_MARKER_VALUE 0xa5u

typedef struct twx_edge_guest_cell {
    uint8_t offset;
    uint8_t value;
} twx_edge_guest_cell;

#if defined(__GNUC__)
#define TWX_EDGE_GUEST_MAYBE_UNUSED __attribute__((unused))
#else
#define TWX_EDGE_GUEST_MAYBE_UNUSED
#endif

static const twx_edge_guest_cell twx_edge_guest_cells[] TWX_EDGE_GUEST_MAYBE_UNUSED = {
    {0x00u, 0x6du}, /* $80 PHA at stack pointer $80 */
    {0x01u, 0x32u}, /* $81 pointer high for the (zp,X) load */
    {0x02u, 0x30u}, /* $82 CLI read back through PHP */
    {0x03u, 0xf0u}, /* $83 ADC overflow read back through PHP */
    {0x04u, 0xb0u}, /* $84 CLV read back through PHP */
    {0x05u, 0x04u}, /* $85 decimal ADC absolute */
    {0x06u, 0x01u}, /* $86 decimal carry out */
    {0x07u, 0x39u}, /* $87 SBC zero-page,X */
    {0x08u, 0x34u}, /* $88 AND absolute,Y with page crossing */
    {0x09u, 0x6bu}, /* $89 LDX zero-page,Y */
    {0x0au, 0xc9u}, /* $8A LDY absolute,X */
    {0x0bu, 0x33u}, /* $8B CMP absolute flags */
    {0x0cu, 0xb0u}, /* $8C CPX absolute flags */
    {0x0du, 0x03u}, /* $8D ROL A */
    {0x0eu, 0x07u}, /* $8E ROL A with carry chained */
    {0x0fu, 0x03u}, /* $8F ROR A */
    {0x10u, 0x2eu}, /* $90 ASL absolute,X through the page crossing */
    {0x11u, 0x81u}, /* $91 ROR A with carry chained */
    {0x12u, 0xadu}, /* $92 ROR zero page */
    {0x13u, 0x5au}, /* $93 LSR zero page */
    {0x14u, 0x0fu}, /* $94 INC absolute through the $0180 mirror */
    {0x15u, 0x6bu}, /* $95 source for LDX zero-page,Y */
    {0x16u, 0x3du}, /* $96 TYA */
    {0x17u, 0x9bu}, /* $97 (zp,X) load through the $3280 mirror */
    {0x18u, 0xe1u}, /* $98 wrapped JMP ($30FF) landed */
    {0x19u, 0x7fu}, /* $99 DEC zero-page,X with 8-bit index wrap */
    {0x20u, 0xa5u}, /* $A0 completion marker */
    {0x23u, 0x7cu}, /* $A3 STX zero-page,Y */
    {0x24u, 0x3eu}, /* $A4 STX absolute */
    {0x25u, 0xd2u}, /* $A5 STA absolute,X */
    {0x26u, 0xc5u}, /* $A6 STY zero-page,X */
    {0x27u, 0x44u}, /* $A7 STY absolute */
    {0x7fu, 0xb0u}  /* $FF residual PHP at stack pointer $FF */
};

_Static_assert(sizeof(twx_edge_guest_cells) / sizeof(twx_edge_guest_cells[0]) <= 128u,
               "the table cannot have more cells than RIOT RAM");
_Static_assert(TWX_EDGE_GUEST_MARKER_OFFSET < 128u,
               "the marker must be a RIOT RAM offset");

#endif
