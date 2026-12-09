#ifndef TWX_FSERIES_GUEST_EXPECTATIONS_H
#define TWX_FSERIES_GUEST_EXPECTATIONS_H

#include <stddef.h>
#include <stdint.h>

/* Hand-derived expectations for the F-series bank-switching probe guests,
 * authored from the MOS Technology MCS6500 Programming Manual instruction
 * semantics (the order of read, write, dummy-read and read-modify-write bus
 * accesses) and the hotspot rules: a read or a write of a hotspot address
 * selects the bank it names; address lines A13 to A15 are not wired, so
 * the 13-bit window folds every mirror of a hotspot onto it; the starting bank
 * is the last bank, as emulator model policy and not as physical power-on
 * behavior. The byte returned on the hotspot cycle itself is also model policy
 * and no guest cell depends on it. These cells were not produced by running the
 * emulator; a later disagreement is resolved from those sources and never by
 * copying the machine's output into this table.
 *
 * Table convention: RIOT RAM offset, with offset equal to address minus $80.
 * Cells not listed are zero. RIOT RAM starts at zero by model policy, and the
 * guest initializes every cell it later increments.
 *
 * ---------------------------------------------------------------------------
 * Signature scheme
 *   sig(board, bank) = tag + bank; tags: F8 0x80, F6 0x60, F4 0x40.
 *   Bank b holds sig at image offset 0xF00, which the guest reads through the
 *   window address $FF00 (13-bit $1F00, cartridge offset 0xF00 of whichever
 *   bank is selected at that moment).
 *
 * Layout contract (image offset equals CPU address minus $F000, bank b starts
 * at image byte 4096*b)
 *   0x000-0xEEF  common program, identical in every bank
 *   0xEF0-0xEF6  trap code A9 EE 85 FE 4C F4 FE (LDA #$EE, STA $FE, JMP $FEF4)
 *   0xEF7-0xEFF  filler 0xEA
 *   0xF00        signature byte
 *   0xF01-0xFF3  filler 0xEA
 *   0xFF4-0xFFB  eight tag bytes, 0xB0 plus the bank index, in every position
 *   0xFFC-0xFFD  reset vector; 0xFFE-0xFFF equal to the same bank's vector
 *   Marker cell: address $FE (offset 0x7E) holds 0xA5 on completion and 0xEE
 *   from the trap. Sampler cell: address $FD (offset 0x7D).
 *
 * Reset-vector probes (the starting bank is the last bank by policy):
 *   reset-any: reset vector $F000 in every bank. The guest is
 *     LDA $FF00; STA $80; LDA #$A5; STA $FE; JMP self.
 *     Derivation: reset starts in bank n-1; LDA $FF00 reads the signature of
 *     that bank (F8: tag 0x80 + 1 = 0x81), so cell 0 is 0x81 and the marker is
 *     0xA5.
 *   main: reset vector $F000 only in the last bank and the trap address
 *     $FEF0 in every other bank. A machine starting in bank 0 would run the
 *     trap and leave 0xEE in the marker cell instead of 0xA5.
 *
 * ---------------------------------------------------------------------------
 * Guest section rules for a board with n banks and first hotspot low byte h.
 * hot(b) is the CPU address $FF00 + h + b. Result cell k is stored at zero
 * page $80 + k. A "pair" below means LDA $FF00 then STA of the next result
 * cell; it reads the signature of whichever bank is current. Sections run in
 * this order, each entering from the bank the previous section left, and
 * visit banks in ascending order, so every step selects a bank different from
 * the one before it (except where noted).
 *   S0  LDA $FF00; STA cell 0.                    the starting bank
 *   SB  for b: BIT hot(b); pair.                  read of the hotspot
 *   SW  for b: STA hot(b); pair.                  write to the hotspot
 *   SD  LDX #$FF once; for b: CMP $1F00+(h+b+1),X; pair.
 *       X=$FF makes the effective address cross a page. The uncorrected
 *       dummy read is at $1F00 + h + b (the hotspot, as the low byte is
 *       (h+b+1+$FF) mod 256 = h+b); the corrected read is at $2000 + h + b,
 *       which the 13-bit window folds to $00(h+b), zero page h+b of RIOT RAM,
 *       and selects nothing.
 *   SS  for b: STA $1F00+(h+b+1),X; pair.
 *       STA absolute,X performs a dummy read at the uncorrected address
 *       (the hotspot) and then writes zero page h+b.
 *   SE  for b: INC hot(b); pair.
 *       The read, the old-value write and the new-value write are all at the
 *       hotspot and select the same bank.
 *   init for b: LDA #$5A; STA zero page (h+b).    scratch initialization
 *   SF  for b: INC $1F00+(h+b+1),X; pair.
 *       The dummy read at the uncorrected address is the hotspot; the
 *       read-modify-write then happens at zero page h+b ($5A becomes $5B).
 *   SG  for b: CMP $1E00+(h+b+1),X; pair.
 *       The uncorrected dummy read is at $1E00 + h + b, a cartridge address
 *       that is no hotspot; the corrected read at $1F00 + h + b is the
 *       hotspot and selects bank b.
 *   SM  three loops over b: BIT $3F00+(h+b); pair. Then STA $DF00+(h+b); pair.
 *       Then INC $5F00+(h+b); pair. All three fold to the hotspot.
 *   N   for state s in (bank 0, bank n-1): BIT hot(s); then BIT below; pair;
 *       BIT above; pair; STA below; pair; STA above; pair, where below is
 *       $FF00 + (h-1) and above is $FF00 + (h+n). The neighbors are no
 *       hotspots, so neither a read nor a write there selects a bank.
 *   SA  BIT hot(0); BIT $0F00+(h+b) for every b (A12 clear: these decode to
 *       RIOT, not to the cartridge); pair; then BIT $F123; STA $F456 (an
 *       ordinary cartridge read and an ignored ROM write); pair.
 *   SZ  BIT hot(0); LDA #$A5; STA $FE; then loop: LDA $FF00; STA $FD; JMP
 *       loop. The BIT reselects bank 0, so the guest ends in bank 0, which
 *       is not the starting bank.
 * The RIOT reads of the SA aliases are harmless: the guest never programs
 * the timer, and the accumulator is changed only by LDA.
 *
 * ---------------------------------------------------------------------------
 * F8 trace (n=2, h=$F8, tag 0x80; hot(0)=$FFF8, hot(1)=$FFF9; start bank 1)
 *   cell 0  = 0x81  S0, bank 1 by the starting-bank policy.
 *   cells 1,2   = 0x80,0x81  SB: BIT $FFF8 selects bank 0, BIT $FFF9 bank 1.
 *   cells 3,4   = 0x80,0x81  SW: STA $FFF8 selects bank 0, STA $FFF9 bank 1.
 *   cells 5,6   = 0x80,0x81  SD: CMP $1FF9,X dummy-reads $1FF8 (bank 0) and
 *                            CMP $1FFA,X dummy-reads $1FF9 (bank 1).
 *   cells 7,8   = 0x80,0x81  SS: STA $1FF9,X then STA $1FFA,X, whose dummy
 *                            reads are $1FF8 and $1FF9.
 *   cells 9,10  = 0x80,0x81  SE: INC $FFF8 then INC $FFF9.
 *   cells 11,12 = 0x80,0x81  SF: INC $1FF9,X then INC $1FFA,X (dummy reads at
 *                            $1FF8 and $1FF9).
 *   cells 13,14 = 0x80,0x81  SG: CMP $1EF9,X then CMP $1EFA,X; the corrected
 *                            reads are $1FF8 and $1FF9.
 *   cells 15,16 = 0x80,0x81  SM BIT loop: BIT $3FF8 then BIT $3FF9.
 *   cells 17,18 = 0x80,0x81  SM STA loop: STA $DFF8 then STA $DFF9.
 *   cells 19,20 = 0x80,0x81  SM INC loop: INC $5FF8 then INC $5FF9.
 *   cells 21-24 = 0x80 x4    N in bank 0: BIT $FFF8 selects bank 0; BIT $FFF7,
 *                            BIT $FFFA, STA $FFF7 and STA $FFFA select nothing,
 *                            so every pair reads bank 0.
 *   cells 25-28 = 0x81 x4    N in bank 1: BIT $FFF9 selects bank 1; the same
 *                            four neighbor accesses change nothing.
 *   cells 29,30 = 0x80,0x80  SA: BIT $FFF8 selects bank 0 from bank 1; the
 *                            RIOT aliases $0FF8 and $0FF9, BIT $F123 and
 *                            STA $F456 leave bank 0 selected.
 *   offsets 0x78,0x79 = 0x5B,0x5B  zero page $F8,$F9: initialized to $5A by
 *                            init and incremented once each by SF. SS wrote
 *                            there earlier but init follows it, and nothing
 *                            after SF writes them (the SM accesses fold to
 *                            the cartridge hotspot, not RIOT RAM).
 *   offset 0x7D = 0x80       sampler: SZ ends in bank 0, which the loop
 *                            samples forever.
 *   offset 0x7E = 0xA5       completion marker.
 * F8 reset-any: offset 0x00 = 0x81 and the marker offset 0x7E = 0xA5.
 *
 * F8 main cell count: 31 result cells + 2 scratch + sampler + marker = 35.
 *
 * ---------------------------------------------------------------------------
 * F6 trace (n=4, h=$F6, tag 0x60; hot(b)=$FFF6+b; start bank 3; signatures
 * 0x60 through 0x63). Neighbors: below $FFF5, above $FFFA; neither is a
 * hotspot. A12-clear aliases: $0FF6, $0FF7, $0FF8, $0FF9. Each section
 * visits banks 0,1,2,3 in order, so each pair stores 0x60,0x61,0x62,0x63.
 *   cell 0       = 0x63  S0, bank 3 by the starting-bank policy.
 *   cells 1-4    = 0x60..0x63  SB: BIT $FFF6 through BIT $FFF9.
 *   cells 5-8    = 0x60..0x63  SW: STA $FFF6 through STA $FFF9.
 *   cells 9-12   = 0x60..0x63  SD: CMP $1FF7,X through CMP $1FFA,X; the
 *                              uncorrected dummy reads are $1FF6 to $1FF9.
 *   cells 13-16  = 0x60..0x63  SS: STA $1FF7,X through STA $1FFA,X.
 *   cells 17-20  = 0x60..0x63  SE: INC $FFF6 through INC $FFF9.
 *   cells 21-24  = 0x60..0x63  SF: INC $1FF7,X through INC $1FFA,X.
 *   cells 25-28  = 0x60..0x63  SG: CMP $1EF7,X through CMP $1EFA,X; the
 *                              corrected reads are $1FF6 to $1FF9.
 *   cells 29-32  = 0x60..0x63  SM BIT: BIT $3FF6 through BIT $3FF9.
 *   cells 33-36  = 0x60..0x63  SM STA: STA $DFF6 through STA $DFF9.
 *   cells 37-40  = 0x60..0x63  SM INC: INC $5FF6 through INC $5FF9.
 *   cells 41-44  = 0x60 x4     N in bank 0: BIT $FFF6 selects bank 0; BIT
 *                              $FFF5, BIT $FFFA, STA $FFF5 and STA $FFFA
 *                              select nothing.
 *   cells 45-48  = 0x63 x4     N in bank 3: BIT $FFF9 selects bank 3; the
 *                              same four neighbor accesses change nothing.
 *   cells 49,50  = 0x60,0x60   SA: BIT $FFF6 selects bank 0 from bank 3; the
 *                              RIOT aliases $0FF6 to $0FF9, BIT $F123 and
 *                              STA $F456 leave bank 0 selected.
 *   offsets 0x76-0x79 = 0x5B x4  zero page $F6 to $F9: initialized to $5A by
 *                              init, incremented once each by SF.
 *   offset 0x7D = 0x60       sampler: SZ ends in bank 0.
 *   offset 0x7E = 0xA5       completion marker.
 * The highest result offset 0x32 is below the lowest scratch offset 0x76.
 * F6 reset-any: offset 0x00 = 0x63 and the marker offset 0x7E = 0xA5.
 * F6 main cell count: 51 result cells + 4 scratch + sampler + marker = 57.
 *
 * ---------------------------------------------------------------------------
 * F4 trace (n=8, h=$F4, tag 0x40; hot(b)=$FFF4+b; start bank 7; signatures
 * 0x40 through 0x47). Neighbors: below $FFF3, above $FFFC; the latter is a
 * vector byte, read and written without any switch. A12-clear aliases:
 * $0FF4 through $0FFB. Each section visits banks 0 through 7 in order, so
 * each pair stores 0x40 through 0x47.
 *   cell 0       = 0x47  S0, bank 7 by the starting-bank policy.
 *   cells 1-8    = 0x40..0x47  SB: BIT $FFF4 through BIT $FFFB.
 *   cells 9-16   = 0x40..0x47  SW: STA $FFF4 through STA $FFFB.
 *   cells 17-24  = 0x40..0x47  SD: CMP $1FF5,X through CMP $1FFC,X; the
 *                              uncorrected dummy reads are $1FF4 to $1FFB.
 *   cells 25-32  = 0x40..0x47  SS: STA $1FF5,X through STA $1FFC,X.
 *   cells 33-40  = 0x40..0x47  SE: INC $FFF4 through INC $FFFB.
 *   cells 41-48  = 0x40..0x47  SF: INC $1FF5,X through INC $1FFC,X.
 *   cells 49-56  = 0x40..0x47  SG: CMP $1EF5,X through CMP $1EFC,X; the
 *                              corrected reads are $1FF4 to $1FFB.
 *   cells 57-64  = 0x40..0x47  SM BIT: BIT $3FF4 through BIT $3FFB.
 *   cells 65-72  = 0x40..0x47  SM STA: STA $DFF4 through STA $DFFB.
 *   cells 73-80  = 0x40..0x47  SM INC: INC $5FF4 through INC $5FFB.
 *   cells 81-84  = 0x40 x4     N in bank 0: BIT $FFF4 selects bank 0; BIT
 *                              $FFF3, BIT $FFFC, STA $FFF3 and STA $FFFC
 *                              select nothing.
 *   cells 85-88  = 0x47 x4     N in bank 7: BIT $FFFB selects bank 7; the
 *                              same four neighbor accesses change nothing.
 *   cells 89,90  = 0x40,0x40   SA: BIT $FFF4 selects bank 0 from bank 7; the
 *                              RIOT aliases $0FF4 to $0FFB, BIT $F123 and
 *                              STA $F456 leave bank 0 selected.
 *   offsets 0x74-0x7B = 0x5B x8  zero page $F4 to $FB: initialized to $5A by
 *                              init, incremented once each by SF.
 *   offset 0x7D = 0x40       sampler: SZ ends in bank 0.
 *   offset 0x7E = 0xA5       completion marker.
 * The highest result offset 0x5A is below the lowest scratch offset 0x74.
 * F4 reset-any: offset 0x00 = 0x47 and the marker offset 0x7E = 0xA5.
 * F4 main cell count: 91 result cells + 8 scratch + sampler + marker = 101.
 */
#define TWX_FSERIES_MARKER_OFFSET 0x7eu
#define TWX_FSERIES_MARKER_VALUE 0xa5u
#define TWX_FSERIES_TRAP_VALUE 0xeeu
#define TWX_FSERIES_SAMPLER_OFFSET 0x7du

typedef struct twx_fseries_cell {
    uint8_t offset;
    uint8_t value;
} twx_fseries_cell;

#if defined(__GNUC__)
#define TWX_FSERIES_MAYBE_UNUSED __attribute__((unused))
#else
#define TWX_FSERIES_MAYBE_UNUSED
#endif

static const twx_fseries_cell twx_fseries_f8_main_cells[] TWX_FSERIES_MAYBE_UNUSED = {
    {0x00u, 0x81u}, /* S0 start bank by policy */
    {0x01u, 0x80u}, {0x02u, 0x81u}, /* SB */
    {0x03u, 0x80u}, {0x04u, 0x81u}, /* SW */
    {0x05u, 0x80u}, {0x06u, 0x81u}, /* SD */
    {0x07u, 0x80u}, {0x08u, 0x81u}, /* SS */
    {0x09u, 0x80u}, {0x0au, 0x81u}, /* SE */
    {0x0bu, 0x80u}, {0x0cu, 0x81u}, /* SF */
    {0x0du, 0x80u}, {0x0eu, 0x81u}, /* SG */
    {0x0fu, 0x80u}, {0x10u, 0x81u}, /* SM BIT */
    {0x11u, 0x80u}, {0x12u, 0x81u}, /* SM STA */
    {0x13u, 0x80u}, {0x14u, 0x81u}, /* SM INC */
    {0x15u, 0x80u}, {0x16u, 0x80u}, {0x17u, 0x80u}, {0x18u, 0x80u}, /* N bank 0 */
    {0x19u, 0x81u}, {0x1au, 0x81u}, {0x1bu, 0x81u}, {0x1cu, 0x81u}, /* N bank 1 */
    {0x1du, 0x80u}, {0x1eu, 0x80u}, /* SA */
    {0x78u, 0x5bu}, {0x79u, 0x5bu}, /* scratch $F8 and $F9 */
    {0x7du, 0x80u}, /* sampler */
    {0x7eu, 0xa5u}  /* marker */
};

static const twx_fseries_cell twx_fseries_f8_reset_any_cells[] TWX_FSERIES_MAYBE_UNUSED = {
    {0x00u, 0x81u},
    {0x7eu, 0xa5u}
};

static const twx_fseries_cell twx_fseries_f6_main_cells[] TWX_FSERIES_MAYBE_UNUSED = {
    {0x00u, 0x63u}, /* S0 start bank by policy */
    {0x01u, 0x60u}, /* SB */
    {0x02u, 0x61u}, /* SB */
    {0x03u, 0x62u}, /* SB */
    {0x04u, 0x63u}, /* SB */
    {0x05u, 0x60u}, /* SW */
    {0x06u, 0x61u}, /* SW */
    {0x07u, 0x62u}, /* SW */
    {0x08u, 0x63u}, /* SW */
    {0x09u, 0x60u}, /* SD */
    {0x0au, 0x61u}, /* SD */
    {0x0bu, 0x62u}, /* SD */
    {0x0cu, 0x63u}, /* SD */
    {0x0du, 0x60u}, /* SS */
    {0x0eu, 0x61u}, /* SS */
    {0x0fu, 0x62u}, /* SS */
    {0x10u, 0x63u}, /* SS */
    {0x11u, 0x60u}, /* SE */
    {0x12u, 0x61u}, /* SE */
    {0x13u, 0x62u}, /* SE */
    {0x14u, 0x63u}, /* SE */
    {0x15u, 0x60u}, /* SF */
    {0x16u, 0x61u}, /* SF */
    {0x17u, 0x62u}, /* SF */
    {0x18u, 0x63u}, /* SF */
    {0x19u, 0x60u}, /* SG */
    {0x1au, 0x61u}, /* SG */
    {0x1bu, 0x62u}, /* SG */
    {0x1cu, 0x63u}, /* SG */
    {0x1du, 0x60u}, /* SM BIT */
    {0x1eu, 0x61u}, /* SM BIT */
    {0x1fu, 0x62u}, /* SM BIT */
    {0x20u, 0x63u}, /* SM BIT */
    {0x21u, 0x60u}, /* SM STA */
    {0x22u, 0x61u}, /* SM STA */
    {0x23u, 0x62u}, /* SM STA */
    {0x24u, 0x63u}, /* SM STA */
    {0x25u, 0x60u}, /* SM INC */
    {0x26u, 0x61u}, /* SM INC */
    {0x27u, 0x62u}, /* SM INC */
    {0x28u, 0x63u}, /* SM INC */
    {0x29u, 0x60u}, /* N bank 0 */
    {0x2au, 0x60u}, /* N bank 0 */
    {0x2bu, 0x60u}, /* N bank 0 */
    {0x2cu, 0x60u}, /* N bank 0 */
    {0x2du, 0x63u}, /* N last bank */
    {0x2eu, 0x63u}, /* N last bank */
    {0x2fu, 0x63u}, /* N last bank */
    {0x30u, 0x63u}, /* N last bank */
    {0x31u, 0x60u}, /* SA */
    {0x32u, 0x60u}, /* SA */
    {0x76u, 0x5bu}, /* scratch */
    {0x77u, 0x5bu}, /* scratch */
    {0x78u, 0x5bu}, /* scratch */
    {0x79u, 0x5bu}, /* scratch */
    {0x7du, 0x60u}, /* sampler */
    {0x7eu, 0xa5u}  /* marker */
};

static const twx_fseries_cell twx_fseries_f6_reset_any_cells[] TWX_FSERIES_MAYBE_UNUSED = {
    {0x00u, 0x63u},
    {0x7eu, 0xa5u}
};

static const twx_fseries_cell twx_fseries_f4_main_cells[] TWX_FSERIES_MAYBE_UNUSED = {
    {0x00u, 0x47u}, /* S0 start bank by policy */
    {0x01u, 0x40u}, /* SB */
    {0x02u, 0x41u}, /* SB */
    {0x03u, 0x42u}, /* SB */
    {0x04u, 0x43u}, /* SB */
    {0x05u, 0x44u}, /* SB */
    {0x06u, 0x45u}, /* SB */
    {0x07u, 0x46u}, /* SB */
    {0x08u, 0x47u}, /* SB */
    {0x09u, 0x40u}, /* SW */
    {0x0au, 0x41u}, /* SW */
    {0x0bu, 0x42u}, /* SW */
    {0x0cu, 0x43u}, /* SW */
    {0x0du, 0x44u}, /* SW */
    {0x0eu, 0x45u}, /* SW */
    {0x0fu, 0x46u}, /* SW */
    {0x10u, 0x47u}, /* SW */
    {0x11u, 0x40u}, /* SD */
    {0x12u, 0x41u}, /* SD */
    {0x13u, 0x42u}, /* SD */
    {0x14u, 0x43u}, /* SD */
    {0x15u, 0x44u}, /* SD */
    {0x16u, 0x45u}, /* SD */
    {0x17u, 0x46u}, /* SD */
    {0x18u, 0x47u}, /* SD */
    {0x19u, 0x40u}, /* SS */
    {0x1au, 0x41u}, /* SS */
    {0x1bu, 0x42u}, /* SS */
    {0x1cu, 0x43u}, /* SS */
    {0x1du, 0x44u}, /* SS */
    {0x1eu, 0x45u}, /* SS */
    {0x1fu, 0x46u}, /* SS */
    {0x20u, 0x47u}, /* SS */
    {0x21u, 0x40u}, /* SE */
    {0x22u, 0x41u}, /* SE */
    {0x23u, 0x42u}, /* SE */
    {0x24u, 0x43u}, /* SE */
    {0x25u, 0x44u}, /* SE */
    {0x26u, 0x45u}, /* SE */
    {0x27u, 0x46u}, /* SE */
    {0x28u, 0x47u}, /* SE */
    {0x29u, 0x40u}, /* SF */
    {0x2au, 0x41u}, /* SF */
    {0x2bu, 0x42u}, /* SF */
    {0x2cu, 0x43u}, /* SF */
    {0x2du, 0x44u}, /* SF */
    {0x2eu, 0x45u}, /* SF */
    {0x2fu, 0x46u}, /* SF */
    {0x30u, 0x47u}, /* SF */
    {0x31u, 0x40u}, /* SG */
    {0x32u, 0x41u}, /* SG */
    {0x33u, 0x42u}, /* SG */
    {0x34u, 0x43u}, /* SG */
    {0x35u, 0x44u}, /* SG */
    {0x36u, 0x45u}, /* SG */
    {0x37u, 0x46u}, /* SG */
    {0x38u, 0x47u}, /* SG */
    {0x39u, 0x40u}, /* SM BIT */
    {0x3au, 0x41u}, /* SM BIT */
    {0x3bu, 0x42u}, /* SM BIT */
    {0x3cu, 0x43u}, /* SM BIT */
    {0x3du, 0x44u}, /* SM BIT */
    {0x3eu, 0x45u}, /* SM BIT */
    {0x3fu, 0x46u}, /* SM BIT */
    {0x40u, 0x47u}, /* SM BIT */
    {0x41u, 0x40u}, /* SM STA */
    {0x42u, 0x41u}, /* SM STA */
    {0x43u, 0x42u}, /* SM STA */
    {0x44u, 0x43u}, /* SM STA */
    {0x45u, 0x44u}, /* SM STA */
    {0x46u, 0x45u}, /* SM STA */
    {0x47u, 0x46u}, /* SM STA */
    {0x48u, 0x47u}, /* SM STA */
    {0x49u, 0x40u}, /* SM INC */
    {0x4au, 0x41u}, /* SM INC */
    {0x4bu, 0x42u}, /* SM INC */
    {0x4cu, 0x43u}, /* SM INC */
    {0x4du, 0x44u}, /* SM INC */
    {0x4eu, 0x45u}, /* SM INC */
    {0x4fu, 0x46u}, /* SM INC */
    {0x50u, 0x47u}, /* SM INC */
    {0x51u, 0x40u}, /* N bank 0 */
    {0x52u, 0x40u}, /* N bank 0 */
    {0x53u, 0x40u}, /* N bank 0 */
    {0x54u, 0x40u}, /* N bank 0 */
    {0x55u, 0x47u}, /* N last bank */
    {0x56u, 0x47u}, /* N last bank */
    {0x57u, 0x47u}, /* N last bank */
    {0x58u, 0x47u}, /* N last bank */
    {0x59u, 0x40u}, /* SA */
    {0x5au, 0x40u}, /* SA */
    {0x74u, 0x5bu}, /* scratch */
    {0x75u, 0x5bu}, /* scratch */
    {0x76u, 0x5bu}, /* scratch */
    {0x77u, 0x5bu}, /* scratch */
    {0x78u, 0x5bu}, /* scratch */
    {0x79u, 0x5bu}, /* scratch */
    {0x7au, 0x5bu}, /* scratch */
    {0x7bu, 0x5bu}, /* scratch */
    {0x7du, 0x40u}, /* sampler */
    {0x7eu, 0xa5u}  /* marker */
};

static const twx_fseries_cell twx_fseries_f4_reset_any_cells[] TWX_FSERIES_MAYBE_UNUSED = {
    {0x00u, 0x47u},
    {0x7eu, 0xa5u}
};

typedef struct twx_fseries_board_expectation {
    const char *command_name;
    const char *info_name;
    size_t image_size;
    unsigned bank_count;
    unsigned ram_bytes;
    const twx_fseries_cell *main_cells;
    size_t main_count;
    const twx_fseries_cell *reset_any_cells;
    size_t reset_any_count;
} twx_fseries_board_expectation;

static const twx_fseries_board_expectation twx_fseries_boards[] TWX_FSERIES_MAYBE_UNUSED = {
    {"f8", "f8-8k", 8192u, 2u, 0u,
     twx_fseries_f8_main_cells,
     sizeof(twx_fseries_f8_main_cells) / sizeof(twx_fseries_f8_main_cells[0]),
     twx_fseries_f8_reset_any_cells,
     sizeof(twx_fseries_f8_reset_any_cells) /
         sizeof(twx_fseries_f8_reset_any_cells[0])},
    {"f6", "f6-16k", 16384u, 4u, 0u,
     twx_fseries_f6_main_cells,
     sizeof(twx_fseries_f6_main_cells) / sizeof(twx_fseries_f6_main_cells[0]),
     twx_fseries_f6_reset_any_cells,
     sizeof(twx_fseries_f6_reset_any_cells) /
         sizeof(twx_fseries_f6_reset_any_cells[0])},
    {"f4", "f4-32k", 32768u, 8u, 0u,
     twx_fseries_f4_main_cells,
     sizeof(twx_fseries_f4_main_cells) / sizeof(twx_fseries_f4_main_cells[0]),
     twx_fseries_f4_reset_any_cells,
     sizeof(twx_fseries_f4_reset_any_cells) /
         sizeof(twx_fseries_f4_reset_any_cells[0])}
};

_Static_assert(sizeof(twx_fseries_f8_main_cells) /
                       sizeof(twx_fseries_f8_main_cells[0]) == 35u,
               "the F8 main guest has 35 listed cells");
_Static_assert(sizeof(twx_fseries_f8_main_cells) /
                       sizeof(twx_fseries_f8_main_cells[0]) <= 128u,
               "the table cannot have more cells than RIOT RAM");
_Static_assert(sizeof(twx_fseries_f8_reset_any_cells) /
                       sizeof(twx_fseries_f8_reset_any_cells[0]) <= 128u,
               "the table cannot have more cells than RIOT RAM");
_Static_assert(sizeof(twx_fseries_f6_main_cells) /
                       sizeof(twx_fseries_f6_main_cells[0]) == 57u,
               "the F6 main guest has 57 listed cells");
_Static_assert(sizeof(twx_fseries_f4_main_cells) /
                       sizeof(twx_fseries_f4_main_cells[0]) == 101u,
               "the F4 main guest has 101 listed cells");
_Static_assert(sizeof(twx_fseries_f6_reset_any_cells) /
                       sizeof(twx_fseries_f6_reset_any_cells[0]) == 2u &&
                   sizeof(twx_fseries_f4_reset_any_cells) /
                       sizeof(twx_fseries_f4_reset_any_cells[0]) == 2u,
               "each reset-any guest lists two cells");
_Static_assert(0x32u < 0x76u && 0x5au < 0x74u,
               "result offsets stay below the scratch offsets");
_Static_assert(TWX_FSERIES_MARKER_OFFSET < 128u &&
                   TWX_FSERIES_SAMPLER_OFFSET < 128u,
               "marker and sampler must be RIOT RAM offsets");

#endif
