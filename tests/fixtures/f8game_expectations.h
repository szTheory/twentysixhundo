#ifndef TWX_F8GAME_EXPECTATIONS_H
#define TWX_F8GAME_EXPECTATIONS_H

#include "f8game_contract.h"

#include <stddef.h>
#include <stdint.h>

/* Hand-derived game contract for the f8game guest: its rules, RAM map, frame
 * and picture layout, timing budget, input script, expected states, picture
 * and audio anchors, and counting conventions. The values below were derived
 * from the rules written here, from the instruction semantics of the MOS
 * Technology MCS6500 Programming Manual (instruction cycle counts, branch and
 * page-crossing costs, the order of bus accesses) and from the register and
 * timing tables of the Stella Programmer's Guide.
 * These cells were not produced by running the emulator; a later
 * disagreement is resolved from the derivation and never by copying machine
 * output into this table.
 *
 * Public sources:
 *   Stella Programmer's Guide (Atari, 1979):
 *     https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf
 *   MCS6500 Microcomputer Family Programming Manual (MOS Technology, 1976):
 *     https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf
 *   R6532 RAM-I/O-Timer data sheet (Rockwell):
 *     https://www.retrodocs.fr/wp-content/uploads/pdf/Rockwell-R6532.pdf
 *   Model timing policy for this project: docs/hardware-timing.md; palette
 *   and crop rule: hosts/sdl3/presentation.c.
 *
 * The tracer assembly committed before this header contains no game-rule code:
 * its logic routine only counts frames and records bank signatures. The final
 * guest must be assembled only after this header exists, and must satisfy it.
 *
 * Reading guide: "call k" is the k-th run of the logic routine (k = 0, 1, ...),
 * one per frame. "State after call k" is the 13 cells of f8game_contract.h
 * read at the checkpoint that follows call k.
 */

/* ===========================================================================
 * 1. Rules
 * ===========================================================================
 * RAM map: the cells of f8game_contract.h (MODE $80, POS $81, TARGET $82,
 * SCORE $83, RNG $84, FRAME $85, DELAY $86, SOUND $87, LASTB $88, SPEED $89,
 * LOGICBANK $8A, PICKBANK $8B, DRAWBANK $8C). The three bank cells hold the
 * signature byte ($B0 for bank 0, $B1 for bank 1) copied by the routine that
 * wrote them, read from cartridge address $FFF7 of the bank then selected.
 *
 * Boot state: all RIOT RAM zero (model policy), then the guest's Reset code
 * sets TARGET 3, RNG $A5, SPEED 3 and LASTB $FF. MODE, POS, SCORE, DELAY,
 * SOUND, FRAME and the three bank cells stay 0 until the guest writes them.
 * DRAWBANK is written by the kernel at the start of every frame, before the
 * logic call, so after call 0 it is $B1. The Reset code clears RAM only inside
 * $80-$FF, never the TIA.
 *
 * Logic runs once per frame in bank 0, called through the common trampoline
 * (bank 0 selected for the call, bank 1 selected again on return). Order of
 * work in each call:
 *   a. FRAME increments (8 bits, wraps). LOGICBANK = bank signature.
 *   b. Read SWCHB. If the Reset switch (D0, active low) is pressed: InitGame
 *      (MODE 0, POS 0, TARGET 3, SCORE 0, RNG $A5, DELAY 0, SOUND 0, SPEED 3),
 *      LASTB = the SWCHB value just read, return. FRAME, LOGICBANK, PICKBANK
 *      and DRAWBANK are not touched by InitGame.
 *   c. Select edge: the Select switch (D1, active low) is pressed now and the
 *      same bit in LASTB was released. SPEED = SPEED exclusive-or 2 (3 <-> 1).
 *      Then LASTB = the SWCHB value just read. This runs in every mode.
 *   d. MODE 0 (title): if Fire (INPT4 bit 7, active low) is pressed, MODE = 1.
 *      Return. Nothing else runs in the title.
 *   e. MODE 1 (play): SOUND decrements if nonzero. If DELAY is nonzero it
 *      decrements and the call ends. Otherwise: if SWCHA bit 7 is low (Right)
 *      and POS is below 15, POS increments and DELAY = SPEED; else if SWCHA
 *      bit 6 is low (Left) and POS is above 0, POS decrements and DELAY =
 *      SPEED. A blocked Right (POS 15) falls through to the Left test. After
 *      a move, if POS equals TARGET: SCORE increments (8 bits, wraps), SOUND
 *      = 6, and the bank-1 routine runs through the pick trampoline (bank 1
 *      selected for the call, bank 0 selected again on return): it stores its
 *      signature in PICKBANK, steps RNG once as a Galois LFSR (shift right,
 *      exclusive-or $B8 when a 1 was shifted out) and sets TARGET = (POS + 1 +
 *      (RNG AND 7)) AND 15. Because the added amount is 1 to 8, TARGET never
 *      equals POS. Fire is ignored in play.
 * No target pick runs before the first score, so PICKBANK is $00 in every
 * state until then. Joystick directions use SWCHA bits 7 (Right), 6 (Left);
 * Up and Down are not used. SWCHB neutral is $FF; Select pressed $FD; Reset
 * pressed $FE; both $FC (the model seeds the unused switch lines high).
 * Input latching is off (VBLANK D6 is always written 0), so INPT4 is live.
 *
 * LFSR table, seed $A5, each step shift right and exclusive-or $B8 when bit 0
 * was set (derivation: $A5 = 1010 0101, bit 0 set, $52 xor $B8 = $EA; $EA has
 * bit 0 clear, so $75; $75 has bit 0 set, $3A xor $B8 = $82; $82 clear, $41;
 * $41 set, $20 xor $B8 = $98; $98 clear, $4C; $4C clear, $26; $26 clear,
 * $13): */
#define TWX_F8GAME_LFSR_STEPS 8u
static const uint8_t twx_f8game_lfsr[TWX_F8GAME_LFSR_STEPS + 1u] = {
    0xA5u, 0xEAu, 0x75u, 0x82u, 0x41u, 0x98u, 0x4Cu, 0x26u, 0x13u};

/* ===========================================================================
 * 2. Frame and picture contract
 * ===========================================================================
 * A frame is 262 lines of 228 color clocks counted from the WSYNC release that
 * opens line 0. VSYNC is switched on early in line 0 and switched off early in
 * line 3, so VSYNC is high at clock 0 of lines 1, 2 and 3 (three samples) and
 * falls during line 3: the raw-stream frame boundary is that fall. Lines
 * 3-39 are VBLANK (37 lines; the logic call starts on line 3 immediately after
 * VSYNC is switched off, AUDV0 is set to 8 when SOUND is nonzero and to 0
 * otherwise right after the call returns, AUDC0 = 4 and AUDF0 = 3 every
 * frame). Kernel lines j = 0..191 are frame lines 40+j with VBLANK off. Lines
 * 232-261 are overscan with VBLANK on (30 lines). The kernel returns during
 * line 261 and the frame loop calls it again, so the next WSYNC that opens
 * line 0 follows within line 261.
 *
 * Fixed frame length: the end of VBLANK is delimited by the RIOT timer, not by
 * counting WSYNC lines, so the logic routine's run time (which differs by
 * class) can never move the picture or lengthen the frame. Line 3 starts with
 * LDA #0, STA VSYNC (5 cycles), then LDA #44, STA TIM64T (2 + 4 cycles; the
 * write completes at cycle 11 of line 3), then JSR CallLogic. After the
 * logic call and the audio register writes the kernel polls INTIM (LDA INTIM,
 * BNE, 7 cycles per round) until it reads 0, then STA WSYNC, then VBLANK off
 * (kernel line 0 = frame line 40). Derivation from the interval-timer rule in
 * docs/hardware-timing.md (zero from 1 + (N - 1) * P clocks after the write
 * until 1 + N * P): with N = 44 and P = 64 the zero window is cycles
 * [11 + 1 + 43 * 64, +64) = [2764, 2828) counted from the start of line 3.
 * The first poll that reads 0 completes its read within 7 cycles of the window
 * start, so the STA WSYNC write falls in cycles [2769, 2787], inside line 39
 * which spans [36 * 76, 37 * 76) = [2736, 2812). The WSYNC therefore releases
 * at the start of line 40 for every class. The timer write needs TIM64T ($0296)
 * and INTIM ($0284); the final guest adds them to its register definitions.
 *
 * Playfield: CTRLPF 0 (repeated right half), PF0 0. COLUBK is $62 in MODE 0
 * and $00 in MODE 1. Bands by kernel line j (each band's register writes
 * complete before color clock 68 of its first line, at most 22 cycles after
 * the WSYNC release, so the band changes exactly at its first line):
 *   j   0- 31  score band: PF1 = SCORE, PF2 = 0, COLUPF $8E
 *   j  32- 47  blank (PF1 = PF2 = 0)
 *   j  48- 95  player band: cell POS lit, COLUPF $1E
 *   j  96-111  blank
 *   j 112-159  target band: cell TARGET lit, COLUPF $5E
 *   j 160-191  blank
 * Cell c (0..15) is playfield pixel 4 + c (PF0 holds pixels 0-3): cells 0-7
 * are PF1 bits 7 down to 0 and cells 8-15 are PF2 bits 0 up to 7. A pixel
 * lasts 4 color clocks, so cell c covers picture x = 16 + 4c .. 19 + 4c in the
 * left half and x = 96 + 4c .. 99 + 4c in the repeated right half (x equals
 * color clock minus 68). A lit pixel's raw color code is COLUPF shifted right
 * one bit; every other picture pixel is COLUBK shifted right one bit. HBLANK
 * is clocks 0-67 of each line. Score band: PF1 = SCORE shows the low eight
 * bits as cells 0 (bit 7) to 7 (bit 0); SCORE 1 lights cell 7 only.
 *
 * Raw-stream rule: row 0 is the line containing the VSYNC fall (frame line
 * 3), so kernel line j is row 37 + j. The host crop keeps rows 38..229 and
 * clocks 68..227, so crop y = j - 1 (kernel lines 1..192) and crop x = clock
 * minus 68. Kernel line 192 is the first overscan line (VBLANK on), which the
 * host paints black; crop row 191 is therefore black in every frame.
 *
 * Literal ARGB colors, derived by hand with the palette rule of
 * hosts/sdl3/presentation.c (channel = 32 * (code AND 7) + offset[code >> 3],
 * clamped to 0..255, offsets {R,G,B} of the hue rows used: 1 {48,16,-64},
 * 5 {48,-48,48}, 6 {16,-40,64}, 8 {-48,-8,64}):
 *   COLUBK $00 -> code $00: hue 0, black                      $FF000000
 *   COLUBK $62 -> code $31: hue 6 lum 1: 48, -8 -> 0, 96      $FF300060
 *   COLUPF $8E -> code $47: hue 8 lum 7: 176, 216, 288->255   $FFB0D8FF
 *   COLUPF $1E -> code $0F: hue 1 lum 7: 272->255, 240, 160   $FFFFF0A0
 *   COLUPF $5E -> code $2F: hue 5 lum 7: 272->255, 176, 272->255 $FFFFB0FF
 * Blanked samples (any video flag) are painted $FF000000. */
#define TWX_F8GAME_CODE_BLACK 0x00u
#define TWX_F8GAME_CODE_TITLE_BG 0x31u
#define TWX_F8GAME_CODE_SCORE 0x47u
#define TWX_F8GAME_CODE_PLAYER 0x0Fu
#define TWX_F8GAME_CODE_TARGET 0x2Fu
#define TWX_F8GAME_ARGB_BLACK 0xFF000000u
#define TWX_F8GAME_ARGB_TITLE_BG 0xFF300060u
#define TWX_F8GAME_ARGB_SCORE 0xFFB0D8FFu
#define TWX_F8GAME_ARGB_PLAYER 0xFFFFF0A0u
#define TWX_F8GAME_ARGB_TARGET 0xFFFFB0FFu

#define TWX_F8GAME_LINES_PER_FRAME 262u
#define TWX_F8GAME_VBLANK_FIRST_LINE 3u
#define TWX_F8GAME_KERNEL_FIRST_LINE 40u
#define TWX_F8GAME_ROW_OF_KERNEL_LINE(j) (37u + (j))
#define TWX_F8GAME_CROP_Y_OF_KERNEL_LINE(j) ((j) - 1u)

/* ===========================================================================
 * 3. Timing contract (hand-counted cycles)
 * ===========================================================================
 * One scanline is 76 CPU cycles (228 color clocks, 3 clocks per cycle). P is
 * the frame period in color clocks: 262 * 228 = 59736.
 *
 * Logic routine, instruction by instruction (cycles; a taken branch costs one
 * more than a branch not taken; every branch below stays in one 256-byte
 * page, so no page-crossing cycle applies; the routine and its stubs fit
 * $F100-$F1FF):
 *   Logic: INC FRAME 5; LDA $1FF7 4; STA LOGICBANK 3; LDA SWCHB 4; TAY 2;
 *     AND #$01 2; BNE noreset 3/2; JMP reset 3
 *   noreset: TYA 2; EOR #$FF 2; AND LASTB 3; AND #$02 2; BEQ nosel 3/2;
 *     LDA SPEED 3; EOR #$02 2; STA SPEED 3
 *   nosel: STY LASTB 3; LDA MODE 3; BNE play 3/2
 *     title: BIT INPT4 3; BMI done 3/2; LDA #1 2; STA MODE 3
 *     done: RTS 6
 *   play: LDA SOUND 3; BEQ nosnd 3/2; DEC SOUND 5
 *   nosnd: LDA DELAY 3; BEQ move 3/2; DEC DELAY 5; RTS 6
 *   move: LDA SWCHA 4; ASL 2; TAY 2; BCS left 3/2; LDX POS 3; CPX #15 2;
 *     BCS left 3/2; INX 2; STX POS 3; JMP moved 3
 *   left: TYA 2; BMI nomove 3/2; LDX POS 3; BEQ nomove 3/2; DEX 2; STX POS 3
 *   moved: LDA SPEED 3; STA DELAY 3; CPX TARGET 3; BNE nomove 3/2; INC SCORE 5;
 *     LDA #6 2; STA SOUND 3; JSR CallPick 6
 *   nomove: RTS 6
 *   reset: LDA #0 2; STA MODE, POS, SCORE, DELAY, SOUND 5 x 3; LDA #3 2;
 *     STA TARGET 3; STA SPEED 3; LDA #$A5 2; STA RNG 3; STY LASTB 3; RTS 6
 *   PickTarget: LDA $1FF7 4; STA PICKBANK 3; LDA RNG 3; LSR 2; BCC nox 3/2;
 *     EOR #$B8 2; nox: STA RNG 3; AND #$07 2; SEC 2; ADC POS 3; AND #$0F 2;
 *     STA TARGET 3; RTS 6 (36 cycles with the branch taken, 37 not taken)
 *   Pick trampoline round trip: LDA $1FF9 4; JSR PickTarget 6; body 37;
 *     LDA $1FF8 4; RTS 6 = 57, plus the JSR CallPick 6 in Logic = 63.
 * Worst-case body cycles B, first Logic instruction through its RTS:
 *   title idle (no Select edge, no Fire)        23 + 12 + 3 + 3 + 2 + 12 = 55
 *   title worst (Select edge and Fire)          23 + 19 + 3 + 3 + 2 + 16 = 66
 *   skipped delay worst (sound active)          23 + 19 + 3 + 3 + 3 + 10 + 16 = 77
 *   move without score worst (Right blocked,
 *     Left moves, no score)                     117
 *   move with score worst (same path, score)    189
 *   Reset path                                  22 + 3 + 39 = 64
 * (Move paths: the skipped-delay prefix is 77 - 16 = 61 cycles up to the
 * DELAY test, +6 for LDA DELAY and the taken BEQ = 67, +8 for LDA SWCHA, ASL
 * and TAY = 75. The slowest direction path is Right pressed but blocked at
 * POS 15 while Left is also pressed: BCS not taken 2, LDX 3, CPX 2, BCS taken
 * 3 = 85, then TYA 2, BMI not taken 2, LDX 3, BEQ not taken 2, DEX 2, STX 3 =
 * 99, then the moved block LDA, STA, CPX 9 = 108. Without a score BNE is taken
 * 3 = 111 and RTS 6 = 117. With a score BNE is not taken 2 = 110, INC, LDA, STA
 * 10 = 120, the pick call 63 = 183, RTS 6 = 189. The common single-direction
 * moves cost 110 (no score) and 182 (score), below these worst cases.)
 * Logic call overhead around B: LDA #0, STA VSYNC 5, LDA #44, STA TIM64T 6,
 * JSR CallLogic 6, LDA $1FF8 4, JSR Logic 6, [B], LDA $1FF9 4, RTS 6, so the
 * call has returned at cycle 37 + B of line 3 (a trampoline round trip is 26
 * cycles with the kernel's JSR, 22 without). Return cycle and the line it
 * falls in (line 3 spans cycles 0-75, line 4 76-151, line 5 152-227):
 *   title idle 92 (line 4), title worst 103 (line 4), skipped delay 114
 *   (line 4), move without score 154 (line 5), move with score 226 (line 5),
 *   Reset path 101 (line 4).
 * The audio register writes after the return take at most 25 cycles, so every
 * class finishes them before cycle 251 of line 3 (line 6) and the frame is
 * set up long before the timer window at cycle 2764. Frame length by class:
 * the poll loop absorbs the difference, so every class is a 262-line frame
 * (the "occupied lines" of the table above never become overrun lines). */
#define TWX_F8GAME_BUDGET_TITLE_IDLE_CYCLES 55u
#define TWX_F8GAME_BUDGET_TITLE_WORST_CYCLES 66u
#define TWX_F8GAME_BUDGET_SKIP_WORST_CYCLES 77u
#define TWX_F8GAME_BUDGET_MOVE_CYCLES 117u
#define TWX_F8GAME_BUDGET_SCORE_CYCLES 189u
#define TWX_F8GAME_BUDGET_RESET_CYCLES 64u
#define TWX_F8GAME_CALL_OVERHEAD_CYCLES 37u /* return cycle = 37 + body */
#define TWX_F8GAME_TIMER_ZERO_WINDOW_START_CYCLE 2764u
#define TWX_F8GAME_FRAME_LINES_ORDINARY 262u
#define TWX_F8GAME_FRAME_LINES_SCORE 262u
#define TWX_F8GAME_FRAME_LINES_RESET 262u
#define TWX_F8GAME_P_CC UINT64_C(59736)
#define TWX_F8GAME_CHECKPOINT_BASE_CC UINT64_C(29640) /* 130 * 228 */

/* Boot: the 6502 reset sequence takes 7 cycles; Reset code is SEI, CLD, LDX,
 * TXS, LDA, LDX (12 cycles), the clearing loop of 128 rounds of STA zp,X 4 +
 * DEX 2 + BPL 3 (the last round's BPL is 2) = 1151 cycles, and at most 40
 * cycles of table setup and jumps; Frame, CallKernel and the kernel entry up
 * to the opening STA WSYNC add 26 cycles. That is at most 1236 cycles, which
 * is below 17 lines, so the opening WSYNC releases by line 17, line 0 of frame
 * 0 begins at absolute line L0 <= 17 and the first VSYNC fall F0 = L0 + 3 is
 * at most line 20. The contract only relies on F0 <= 40. */
#define TWX_F8GAME_FIRST_FALL_LINES_MAX 40u

/* Call time. T(k) = k * P + 130 * 228 color clocks after the guest's first
 * clock is the scripted boundary after logic call k and before call k + 1.
 * Input changes and RAM checkpoints happen only at T(k). The input in effect
 * from T(k - 1) to T(k) is what call k samples (call 0 samples the input in
 * effect from time zero). */
#define TWX_F8GAME_T_CC(k) (TWX_F8GAME_CHECKPOINT_BASE_CC + (uint64_t)(k) * TWX_F8GAME_P_CC)
/* Guard arithmetic (nominal frame k opens at absolute line L0 + 262 k; call k
 * runs in lines 3 to at most 10 of that frame; E is the cumulative extra
 * lines of earlier frames, 0 by the fixed frame length, allowed here up to
 * 12 as a margin):
 *   before T(k): 130 - (40 + 12 + 10) = 68 lines, required at least 60;
 *   after T(k): call k + 1 starts no earlier than line 262 + 3 of frame k,
 *   so 262 + 3 - 130 = 135 lines, required at least 100.
 * The fall of frame k happens by line F0 + E + 3 <= 40 + 12 + 3 = 55, below
 * 130, so the image published by that fall has completed before T(k). */
#define TWX_F8GAME_GUARD_BEFORE_LINES 68u
#define TWX_F8GAME_GUARD_AFTER_LINES 135u
#define TWX_F8GAME_GUARD_BEFORE_MIN_LINES 60u
#define TWX_F8GAME_GUARD_AFTER_MIN_LINES 100u

/* Boundary convention: at T(k) the falls of frames 0 through k have all
 * passed, so exactly k + 1 frame boundaries have been observed. Frame k + 1
 * falls at line L0 + 262 (k + 1) + 3, which is after T(k) (262 k + 130). */
#define TWX_F8GAME_BOUNDARIES_AT(k) ((k) + 1u)

/* ===========================================================================
 * 4. Input script
 * ===========================================================================
 * 90 calls. Each entry is the logical input in effect when that call samples
 * its ports. Bits: Right 1, Left 2, Fire 4, Select 8, Reset 16. Segments:
 *   calls  0- 3 neutral (title idle)        calls 28-42 Left
 *   calls  4- 5 Fire                        calls 43-74 Right
 *   calls  6-14 Right                       calls 75-76 Select
 *   calls 15-20 neutral (sound plays)       calls 77-82 Left
 *   calls 21-22 Select                      calls 83-84 Fire (ignored in play)
 *   calls 23-27 Right                       calls 85-86 Reset
 *                                           calls 87-89 neutral */
#define TWX_F8GAME_IN_RIGHT 0x01u
#define TWX_F8GAME_IN_LEFT 0x02u
#define TWX_F8GAME_IN_FIRE 0x04u
#define TWX_F8GAME_IN_SELECT 0x08u
#define TWX_F8GAME_IN_RESET 0x10u
#define TWX_F8GAME_SCRIPT_CALLS 90u
static const uint8_t twx_f8game_script[TWX_F8GAME_SCRIPT_CALLS] = {
    0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x01, 0x01, 0x01, 0x01, /* 0-9 */
    0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, /* 10-19 */
    0x00, 0x08, 0x08, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x02, /* 20-29 */
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, /* 30-39 */
    0x02, 0x02, 0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, /* 40-49 */
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, /* 50-59 */
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, /* 60-69 */
    0x01, 0x01, 0x01, 0x01, 0x01, 0x08, 0x08, 0x02, 0x02, 0x02, /* 70-79 */
    0x02, 0x02, 0x02, 0x04, 0x04, 0x10, 0x10, 0x00, 0x00, 0x00, /* 80-89 */
};

/* ===========================================================================
 * 5. Hand-derived anchors
 * ===========================================================================
 * Each anchor lists the call index and the 13 cells in the order MODE, POS,
 * TARGET, SCORE, RNG, FRAME, DELAY, SOUND, LASTB, SPEED, LOGICBANK, PICKBANK,
 * DRAWBANK, followed by the numbered derivation. FRAME equals the call index
 * plus one at every anchor, because it increments once per call and neither
 * the Reset switch nor InitGame touch it. LOGICBANK is $B0 and DRAWBANK is
 * $B1 in every anchor. PICKBANK is $00 until the first score and $B1 from it
 * on (InitGame does not clear it).
 *
 * Common moves: the script starts neutral, so SWCHB is $FF and LASTB is $FF
 * after every call that has no Select or Reset input. With SPEED s a move
 * loads DELAY = s, and the s following calls are skipped delays (DELAY counts
 * s-1, ..., 0 on them), so the next move happens s + 1 calls after the last.
 *
 * ANCHOR 1, after call 3 (title idle):
 *   1. Boot sets TARGET 3, RNG $A5, SPEED 3, LASTB $FF; everything else 0.
 *   2. Calls 0-3 are neutral: no Reset, no Select edge, MODE 0 and Fire not
 *      pressed, so each call only increments FRAME and records LOGICBANK.
 *   3. FRAME = 4. DRAWBANK $B1 from the kernel. No pick has run: PICKBANK 0.
 * ANCHOR 2, after call 4 (start):
 *   1. From anchor 1; call 4 samples Fire: title, Fire pressed, MODE = 1.
 *   2. Nothing else changes; FRAME = 5.
 * ANCHOR 3, after call 6 (first move):
 *   1. Call 5: play mode, SOUND 0, DELAY 0, no direction: no move. FRAME 6.
 *   2. Call 6: Right pressed, POS 0 below 15: POS = 1, DELAY = SPEED = 3.
 *      POS 1 is not TARGET 3: no score. FRAME = 7.
 * ANCHOR 4, after call 14 (first score):
 *   1. Calls 7-9 are skipped delays (DELAY 2, 1, 0); call 10 moves (POS 2,
 *      DELAY 3); calls 11-13 skip; call 14 moves: POS 3.
 *   2. POS 3 equals TARGET 3: SCORE = 1, SOUND = 6, the pick runs: PICKBANK =
 *      $B1, RNG $A5 -> $EA (table above), TARGET = (3 + 1 + ($EA AND 7 = 2))
 *      AND 15 = 6. DELAY was loaded with 3 before the compare. FRAME = 15.
 * ANCHOR 5, after call 16 (mid-sound):
 *   1. Calls 15 and 16 are neutral: SOUND 6 -> 5 -> 4; DELAY 3 -> 2 -> 1;
 *      no move; FRAME = 17.
 * ANCHOR 6, after call 19 (last audible frame):
 *   1. Call 17: SOUND 3, DELAY 0. Calls 18 and 19: SOUND 2, then 1; DELAY is
 *      0 so a move is attempted but no direction is pressed. FRAME = 20.
 *      SOUND 1 is nonzero after the call, so AUDV0 is 8 in this frame.
 * ANCHOR 7, after call 22 (Select effect):
 *   1. Call 20: SOUND 0. Call 21: SWCHB $FD: Select pressed now, released in
 *      LASTB ($FF): edge, SPEED = 3 xor 2 = 1; LASTB = $FD.
 *   2. Call 22: still pressed, LASTB bit 1 already low: no edge; LASTB $FD.
 *      FRAME = 23.
 * ANCHOR 8, after call 27 (second score):
 *   1. Call 23: Select released, LASTB $FF; DELAY 0: Right moves POS 4,
 *      DELAY = SPEED = 1. Call 24 skips (DELAY 0). Call 25: POS 5. Call 26
 *      skips. Call 27: POS 6.
 *   2. POS 6 equals TARGET 6: SCORE 2, SOUND 6, pick: RNG $EA -> $75, TARGET =
 *      (6 + 1 + ($75 AND 7 = 5)) AND 15 = 12. DELAY 1. FRAME = 28.
 * ANCHOR 9, after call 42 (Left clamp):
 *   1. Left is held from call 28. Call 28 skips (DELAY 1 -> 0); calls 29, 31,
 *      33, 35, 37 and 39 move POS 5, 4, 3, 2, 1, 0 (DELAY 1 each) and the
 *      even calls between them skip. SOUND counts 6 -> 0 over calls 28-33.
 *   2. Call 41 and call 42: DELAY 0, Left pressed, POS 0: the move is
 *      refused, POS stays 0 and DELAY stays 0. POS never equals TARGET 12.
 *      FRAME = 43.
 * ANCHOR 10, after call 65 (third score, PF2 cells):
 *   1. Right is held from call 43. Calls 43, 45, ... move POS 1, 2, ..., so
 *      call 43 + 2m leaves POS = 1 + m; m = 11 gives call 65 with POS 12.
 *   2. POS 12 equals TARGET 12: SCORE 3, SOUND 6, pick: RNG $75 -> $82,
 *      TARGET = (12 + 1 + ($82 AND 7 = 2)) AND 15 = 15. DELAY 1. FRAME = 66.
 * ANCHOR 11, after call 74 (Right clamp with a blocked move):
 *   1. Call 66 skips (SOUND 5); calls 67, 69 move POS 13, 14; call 70 skips.
 *   2. Call 71: POS 15 equals TARGET 15: SCORE 4, SOUND 6, RNG $82 -> $41,
 *      TARGET = (15 + 1 + ($41 AND 7 = 1)) AND 15 = 1. DELAY 1. Call 72
 *      skips (DELAY 0, SOUND 5).
 *   3. Calls 73 and 74: DELAY 0, Right pressed with POS 15 (blocked), Left
 *      not pressed: no move; DELAY stays 0. SOUND 4 then 3. FRAME = 75.
 * ANCHOR 12, after call 76 (Select back):
 *   1. Call 75: SWCHB $FD, edge, SPEED = 1 xor 2 = 3, LASTB $FD. Call 76: no
 *      edge. SOUND 2 then 1. FRAME = 77.
 * ANCHOR 13, after call 85 (Reset):
 *   1. Calls 77-82: Left moves at 77 (POS 14, DELAY 3) and 81 (POS 13);
 *      calls 83 and 84 sample Fire in play (ignored): skipped delays only.
 *   2. Call 85 samples SWCHB $FE: InitGame: MODE 0, POS 0, TARGET 3, SCORE 0,
 *      RNG $A5, DELAY 0, SOUND 0, SPEED 3; LASTB = $FE. FRAME = 86 is not
 *      cleared. PICKBANK stays $B1.
 * ANCHOR 14, after call 89 (title again):
 *   1. Call 86 repeats the Reset. Call 87: SWCHB $FF, no Reset, Select bit
 *      released in both: no edge, LASTB = $FF. MODE 0, Fire not pressed.
 *   2. Calls 88 and 89 are title idle. FRAME = 90 = $5A. */
#define TWX_F8GAME_ANCHOR_COUNT 14u
typedef struct twx_f8game_anchor {
    uint16_t call;
    uint8_t cells[TWX_F8GAME_CELL_COUNT];
} twx_f8game_anchor;
static const twx_f8game_anchor twx_f8game_anchors[TWX_F8GAME_ANCHOR_COUNT] = {
    /* ANCHOR 1  */ {3u, {0x00, 0x00, 0x03, 0x00, 0xA5, 0x04, 0x00, 0x00, 0xFF, 0x03, 0xB0, 0x00, 0xB1}},
    /* ANCHOR 2  */ {4u, {0x01, 0x00, 0x03, 0x00, 0xA5, 0x05, 0x00, 0x00, 0xFF, 0x03, 0xB0, 0x00, 0xB1}},
    /* ANCHOR 3  */ {6u, {0x01, 0x01, 0x03, 0x00, 0xA5, 0x07, 0x03, 0x00, 0xFF, 0x03, 0xB0, 0x00, 0xB1}},
    /* ANCHOR 4  */ {14u, {0x01, 0x03, 0x06, 0x01, 0xEA, 0x0F, 0x03, 0x06, 0xFF, 0x03, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 5  */ {16u, {0x01, 0x03, 0x06, 0x01, 0xEA, 0x11, 0x01, 0x04, 0xFF, 0x03, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 6  */ {19u, {0x01, 0x03, 0x06, 0x01, 0xEA, 0x14, 0x00, 0x01, 0xFF, 0x03, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 7  */ {22u, {0x01, 0x03, 0x06, 0x01, 0xEA, 0x17, 0x00, 0x00, 0xFD, 0x01, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 8  */ {27u, {0x01, 0x06, 0x0C, 0x02, 0x75, 0x1C, 0x01, 0x06, 0xFF, 0x01, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 9  */ {42u, {0x01, 0x00, 0x0C, 0x02, 0x75, 0x2B, 0x00, 0x00, 0xFF, 0x01, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 10 */ {65u, {0x01, 0x0C, 0x0F, 0x03, 0x82, 0x42, 0x01, 0x06, 0xFF, 0x01, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 11 */ {74u, {0x01, 0x0F, 0x01, 0x04, 0x41, 0x4B, 0x00, 0x03, 0xFF, 0x01, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 12 */ {76u, {0x01, 0x0F, 0x01, 0x04, 0x41, 0x4D, 0x00, 0x01, 0xFD, 0x03, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 13 */ {85u, {0x00, 0x00, 0x03, 0x00, 0xA5, 0x56, 0x00, 0x00, 0xFE, 0x03, 0xB0, 0xB1, 0xB1}},
    /* ANCHOR 14 */ {89u, {0x00, 0x00, 0x03, 0x00, 0xA5, 0x5A, 0x00, 0x00, 0xFF, 0x03, 0xB0, 0xB1, 0xB1}},
};

/* Scores in the script: calls 14, 27, 65 and 71. */
#define TWX_F8GAME_SCRIPT_SCORES 4u

/* ===========================================================================
 * 6. Picture and audio anchors
 * ===========================================================================
 * The image drawn by frame f uses the state after call f (call f runs in line
 * 3 of that frame, before any picture line). Each sample is (call f, kernel
 * line j, picture x, raw color code); the raw-stream position is row 37 + j,
 * clock 68 + x, and the host crop position is (x, j - 1). Derivations:
 *   Frame after call 3 (title; MODE 0 so background code $31; POS 0 is cell 0
 *     at x 16-19 and 96-99; TARGET 3 is cell 3 at x 28-31 and 108-111; SCORE
 *     0): player band lines 48-95, target band lines 112-159, gaps between.
 *   Frame after call 12 (play before any score; background $00; POS 2 is cell
 *     2 at x 24-27; TARGET 3 at x 28-31).
 *   Frame after call 21 (SCORE 1: PF1 = $01 lights cell 7 at x 44-47 and
 *     124-127 in lines 0-31; POS 3 at x 28-31; TARGET 6 is cell 6 at x 40-43;
 *     SOUND 0).
 *   Frame after call 16 (same picture as call 21; SOUND 4).
 *   Frame after call 65 (SCORE 3: PF1 = $03 lights cells 6 and 7, x 40-47 and
 *     120-127; POS 12 is PF2 bit 4, cell 12 at x 64-67 and 144-147; TARGET 15
 *     is PF2 bit 7 at x 76-79 and 156-159; SOUND 6). */
typedef struct twx_f8game_pixel_anchor {
    uint8_t call;
    uint8_t line;
    uint8_t x;
    uint8_t code;
} twx_f8game_pixel_anchor;
#define TWX_F8GAME_PIXEL_ANCHOR_COUNT 58u
static const twx_f8game_pixel_anchor
    twx_f8game_pixels[TWX_F8GAME_PIXEL_ANCHOR_COUNT] = {
    /* title frame, call 3 */
    {3, 10, 16, 0x31}, {3, 10, 44, 0x31}, {3, 47, 16, 0x31},
    {3, 48, 16, 0x0F}, {3, 48, 19, 0x0F}, {3, 48, 20, 0x31},
    {3, 50, 15, 0x31}, {3, 50, 96, 0x0F}, {3, 50, 99, 0x0F},
    {3, 50, 100, 0x31}, {3, 95, 17, 0x0F}, {3, 96, 16, 0x31},
    {3, 111, 28, 0x31}, {3, 112, 28, 0x2F}, {3, 130, 27, 0x31},
    {3, 130, 32, 0x31}, {3, 159, 31, 0x2F}, {3, 160, 28, 0x31},
    /* play frame before any score, call 12 */
    {12, 5, 44, 0x00}, {12, 40, 24, 0x00}, {12, 60, 23, 0x00},
    {12, 60, 24, 0x0F}, {12, 60, 27, 0x0F}, {12, 60, 28, 0x00},
    {12, 100, 28, 0x00}, {12, 130, 27, 0x00}, {12, 130, 28, 0x2F},
    {12, 130, 31, 0x2F}, {12, 130, 32, 0x00},
    /* frame with SCORE nonzero, call 21 */
    {21, 0, 44, 0x47}, {21, 15, 43, 0x00}, {21, 15, 48, 0x00},
    {21, 15, 124, 0x47}, {21, 15, 127, 0x47}, {21, 15, 128, 0x00},
    {21, 31, 47, 0x47}, {21, 32, 44, 0x00}, {21, 50, 28, 0x0F},
    {21, 120, 40, 0x2F}, {21, 120, 43, 0x2F}, {21, 120, 44, 0x00},
    /* frame during sound, call 16 */
    {16, 20, 44, 0x47}, {16, 50, 28, 0x0F}, {16, 70, 40, 0x00},
    {16, 120, 40, 0x2F},
    /* frame with playfield-2 cells, call 65 */
    {65, 10, 39, 0x00}, {65, 10, 40, 0x47}, {65, 10, 47, 0x47},
    {65, 10, 48, 0x00}, {65, 70, 63, 0x00}, {65, 70, 64, 0x0F},
    {65, 70, 67, 0x0F}, {65, 70, 68, 0x00}, {65, 70, 147, 0x0F},
    {65, 140, 76, 0x2F}, {65, 140, 79, 0x2F}, {65, 140, 155, 0x00},
    {65, 140, 159, 0x2F},
};

/* Audio statement: AUDC0 4 (pure tone), AUDF0 3 and AUDV0 written every frame
 * right after the logic call, which returns by cycle 226 of line 3, so the
 * writes complete by line 6. Under the documented 456-tick epoch AUDC/AUDF
 * latch at the next A phase (color clocks 0/72) while AUDV takes effect
 * immediately; because the writes complete by line 6, the frame's own values
 * are effective from line 7 and the line-10 assertions remain valid. From
 * frame line 10 on (raw-stream row 7 of the frame's span, counting row 0 as
 * the line of the fall) the level is the frame's own: during frames whose
 * SOUND is nonzero after the logic call every audio_channel_0 sample is 0 or
 * 8 and at least one is 8 (the mode-4 output toggles every four A events,
 * 456 clocks or two lines, with the phase set by the A latch rather than a
 * uniform 114-clock edge); during frames whose SOUND is zero every sample is
 * 0. audio_channel_1 stays 0. */
#define TWX_F8GAME_AUDIO_FIRST_ROW 7u
#define TWX_F8GAME_AUDIO_ROWS_PER_FRAME (TWX_F8GAME_LINES_PER_FRAME - TWX_F8GAME_AUDIO_FIRST_ROW)
#define TWX_F8GAME_AUDIO_LEVEL_ON 8u

/* ===========================================================================
 * 7. Counting and coverage (final once this header is committed)
 * ===========================================================================
 * Frames are numbered by their VSYNC fall: frame f spans the raw samples from
 * fall f to fall f + 1 (262 lines) and shows the state after call f. At T(k),
 * exactly k + 1 falls have been seen, so frames 0 through k - 1 are complete.
 * A replay that ends at T(N - 1) with N = 90 calls has therefore seen 90 falls
 * and completed 89 frames (0 through 88).
 *   Not displayed before the first checked frame: 0. The guest raises no
 *     VSYNC before frame 0, so the raw stream has no earlier anchored frame;
 *     the startup fragment before the first fall is not a frame.
 *   Not displayed after the last checkpoint: 1. Frame 89 has begun but its
 *     image completes at fall 90, after T(89).
 * Frames checked = 90 - 0 - 1 = 89. Per checked frame the replay covers
 * the 192 crop rows of 160 visible samples (30720) and 68 HBLANK samples per
 * row (13056), and the audio samples of rows 7 to 261 (255 rows of 228 =
 * 58140). Sound frames among the 89 are the frames whose state has SOUND
 * nonzero: four scores of six frames each (calls 14-19, 27-32, 65-70, 71-76),
 * 24 in all, which is also the minimum sound-frame count the replay must
 * reach (scores times 6); the other 65 frames are silent. */
#define TWX_F8GAME_BOUNDARY_FRAMES_TOTAL TWX_F8GAME_SCRIPT_CALLS
#define TWX_F8GAME_FRAMES_NOT_DISPLAYED_BEFORE 0u
#define TWX_F8GAME_FRAMES_NOT_DISPLAYED_AFTER 1u
#define TWX_F8GAME_FRAMES_CHECKED 89u
#define TWX_F8GAME_VISIBLE_SAMPLES_PER_FRAME (192u * 160u)
#define TWX_F8GAME_HBLANK_SAMPLES_PER_FRAME (192u * 68u)
#define TWX_F8GAME_AUDIO_SAMPLES_PER_FRAME (TWX_F8GAME_AUDIO_ROWS_PER_FRAME * 228u)
#define TWX_F8GAME_SOUND_FRAMES_MIN (TWX_F8GAME_SCRIPT_SCORES * 6u)
#define TWX_F8GAME_SOUND_FRAMES 24u
#define TWX_F8GAME_SILENT_FRAMES 65u
#define TWX_F8GAME_COVERAGE_VISIBLE_SAMPLES 2734080u   /* 89 * 30720 */
#define TWX_F8GAME_COVERAGE_HBLANK_SAMPLES 1161984u    /* 89 * 13056 */
#define TWX_F8GAME_COVERAGE_AUDIO_SILENT_SAMPLES 3779100u /* 65 * 58140 */
#define TWX_F8GAME_COVERAGE_AUDIO_SOUND_SAMPLES 1395360u  /* 24 * 58140 */

/* Early frame-length check ("frames" case): Fire and Right held from time
 * zero for 14 calls. Derivation with SPEED 3, TARGET 3: call 0 is the title
 * (Fire starts play; Right is ignored), call 1 moves POS to 1 (DELAY 3), calls
 * 2-4 are skipped delays, call 5 moves to 2, calls 6-8 skip, call 9 moves to
 * 3 = TARGET and scores (SOUND 6, TARGET 6), calls 10-12 skip, call 13 moves
 * to 4. Every class is a fixed 262-line frame (the length constants above). */
#define TWX_F8GAME_FRAMES_CASE_CALLS 14u
typedef enum twx_f8game_call_class {
    TWX_F8GAME_CLASS_TITLE,
    TWX_F8GAME_CLASS_MOVE,
    TWX_F8GAME_CLASS_SKIP,
    TWX_F8GAME_CLASS_SCORE,
    TWX_F8GAME_CLASS_RESET
} twx_f8game_call_class;
static const uint8_t twx_f8game_frames_case_input = TWX_F8GAME_IN_FIRE | TWX_F8GAME_IN_RIGHT;
static const twx_f8game_call_class
    twx_f8game_frames_case_classes[TWX_F8GAME_FRAMES_CASE_CALLS] = {
    TWX_F8GAME_CLASS_TITLE, TWX_F8GAME_CLASS_MOVE, TWX_F8GAME_CLASS_SKIP,
    TWX_F8GAME_CLASS_SKIP, TWX_F8GAME_CLASS_SKIP, TWX_F8GAME_CLASS_MOVE,
    TWX_F8GAME_CLASS_SKIP, TWX_F8GAME_CLASS_SKIP, TWX_F8GAME_CLASS_SKIP,
    TWX_F8GAME_CLASS_SCORE, TWX_F8GAME_CLASS_SKIP, TWX_F8GAME_CLASS_SKIP,
    TWX_F8GAME_CLASS_SKIP, TWX_F8GAME_CLASS_MOVE};
static const uint16_t twx_f8game_class_lines[] = {
    TWX_F8GAME_FRAME_LINES_ORDINARY, TWX_F8GAME_FRAME_LINES_ORDINARY,
    TWX_F8GAME_FRAME_LINES_ORDINARY, TWX_F8GAME_FRAME_LINES_SCORE,
    TWX_F8GAME_FRAME_LINES_RESET};

/* ===========================================================================
 * 8. Static assertions
 * =========================================================================== */
_Static_assert(sizeof(twx_f8game_script) / sizeof(twx_f8game_script[0]) ==
                   TWX_F8GAME_SCRIPT_CALLS,
               "the script table length matches its constant");
_Static_assert(TWX_F8GAME_SCRIPT_CALLS <= 200u, "the script has at most 200 calls");
_Static_assert(sizeof(twx_f8game_anchors) / sizeof(twx_f8game_anchors[0]) ==
                   TWX_F8GAME_ANCHOR_COUNT,
               "anchor count matches its constant");
_Static_assert(TWX_F8GAME_ANCHOR_COUNT >= 10u, "at least ten anchors");
_Static_assert(sizeof(twx_f8game_pixels) / sizeof(twx_f8game_pixels[0]) ==
                   TWX_F8GAME_PIXEL_ANCHOR_COUNT,
               "pixel anchor count matches its constant");
_Static_assert(TWX_F8GAME_CELL_COUNT == 13, "thirteen state cells");
_Static_assert(TWX_F8GAME_CELL_DRAWBANK < 0x80, "cell offsets are below 0x80");
_Static_assert(TWX_F8GAME_CELL_LOGICBANK < 0x80, "cell offsets are below 0x80");
_Static_assert(TWX_F8GAME_FRAME_LINES_ORDINARY >= 262u, "ordinary frame length");
_Static_assert(TWX_F8GAME_FRAME_LINES_SCORE >= 262u, "score frame length");
_Static_assert(TWX_F8GAME_FRAME_LINES_RESET >= 262u, "reset frame length");
_Static_assert(TWX_F8GAME_P_CC == 262u * 228u, "frame period in color clocks");
_Static_assert(TWX_F8GAME_CHECKPOINT_BASE_CC == 130u * 228u,
               "checkpoint base is 130 lines");
_Static_assert(TWX_F8GAME_GUARD_BEFORE_LINES ==
                   130u - (40u + 12u + 10u),
               "guard before the checkpoint");
_Static_assert(TWX_F8GAME_GUARD_AFTER_LINES == 262u + 3u - 130u,
               "guard after the checkpoint");
_Static_assert(TWX_F8GAME_GUARD_BEFORE_LINES >= TWX_F8GAME_GUARD_BEFORE_MIN_LINES,
               "guard before is large enough");
_Static_assert(TWX_F8GAME_GUARD_AFTER_LINES >= TWX_F8GAME_GUARD_AFTER_MIN_LINES,
               "guard after is large enough");
_Static_assert(TWX_F8GAME_FIRST_FALL_LINES_MAX == 40u, "boot bound");
_Static_assert(TWX_F8GAME_CALL_OVERHEAD_CYCLES + TWX_F8GAME_BUDGET_SCORE_CYCLES <
                   TWX_F8GAME_TIMER_ZERO_WINDOW_START_CYCLE,
               "the worst logic call returns long before the timer window");
_Static_assert(TWX_F8GAME_FRAMES_CHECKED ==
                   TWX_F8GAME_BOUNDARY_FRAMES_TOTAL -
                       TWX_F8GAME_FRAMES_NOT_DISPLAYED_BEFORE -
                       TWX_F8GAME_FRAMES_NOT_DISPLAYED_AFTER,
               "frames checked follows from the script length and the counts");
_Static_assert(TWX_F8GAME_COVERAGE_VISIBLE_SAMPLES ==
                   TWX_F8GAME_FRAMES_CHECKED * 192u * 160u,
               "visible coverage equals frames times 192 times 160");
_Static_assert(TWX_F8GAME_COVERAGE_HBLANK_SAMPLES ==
                   TWX_F8GAME_FRAMES_CHECKED * TWX_F8GAME_HBLANK_SAMPLES_PER_FRAME,
               "HBLANK coverage");
_Static_assert(TWX_F8GAME_SOUND_FRAMES + TWX_F8GAME_SILENT_FRAMES ==
                   TWX_F8GAME_FRAMES_CHECKED,
               "sound and silent frames cover the checked frames");
_Static_assert(TWX_F8GAME_SOUND_FRAMES >= TWX_F8GAME_SOUND_FRAMES_MIN,
               "sound frames reach scores times six");
_Static_assert(TWX_F8GAME_COVERAGE_AUDIO_SOUND_SAMPLES ==
                   TWX_F8GAME_SOUND_FRAMES * TWX_F8GAME_AUDIO_SAMPLES_PER_FRAME,
               "sound audio coverage");
_Static_assert(TWX_F8GAME_COVERAGE_AUDIO_SILENT_SAMPLES ==
                   TWX_F8GAME_SILENT_FRAMES * TWX_F8GAME_AUDIO_SAMPLES_PER_FRAME,
               "silent audio coverage");
_Static_assert(sizeof(twx_f8game_frames_case_classes) /
                       sizeof(twx_f8game_frames_case_classes[0]) ==
                   TWX_F8GAME_FRAMES_CASE_CALLS,
               "frames case length");
_Static_assert(sizeof(twx_f8game_lfsr) / sizeof(twx_f8game_lfsr[0]) ==
                   TWX_F8GAME_LFSR_STEPS + 1u,
               "LFSR table length");

/* Runtime-free structural checks are expressed above; the strictly increasing
 * order of the anchor calls and the byte range of every cell (uint8_t) are
 * checked by the consumer that includes this header, as C constant
 * expressions cannot walk a table. */
static inline int twx_f8game_anchors_well_formed(void)
{
    size_t index;

    for (index = 0u; index < TWX_F8GAME_ANCHOR_COUNT; index++) {
        if (twx_f8game_anchors[index].call >= TWX_F8GAME_SCRIPT_CALLS) {
            return 0;
        }
        if (index > 0u && twx_f8game_anchors[index].call <=
                              twx_f8game_anchors[index - 1u].call) {
            return 0;
        }
    }
    return 1;
}

#endif
