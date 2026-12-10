# Selected CPU, bus, and raster timing

This document records the source-backed subset exercised by the selected
Diagnostic and Color profiles. It is a deterministic NTSC/unbanked-4-KiB
emulator model, not a full 6507/TIA/RIOT implementation or original-console
measurement.

## Sources and limits

- Atari, *Stella Programmer's Guide* (1979), §3.1–3.3, pp. 4–5: 228 color
  clocks per line, 68 horizontal-blank clocks plus 160 picture clocks, a
  3-color-clock CPU cycle, and VSYNC held for at least three scan lines.
  The timing diagram labels used here are **TIA WRITE TIMING
  CHARACTERISTICS**, p. 47; **TIA READ TIMING CHARACTERISTICS**, p. 48;
  **TIA COMP-SYN AND READY TIMING**, p. 49; and **TIA RSYNC AND BLANK AND
  READY TIMING**, p. 51. These are historical programmer/hardware references,
  not measurements of the selected physical console revision. [Public PDF](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
- MOS, *KIM-1 User's Manual* (1976), Appendix G, “Ready (RDY)”: RDY holds
  the 6502-family processor on a read cycle until the signal is released. The
  cited Atari COMP-SYN/READY diagram supplies the TIA line edge; KIM-1 is used
  only for the CPU read/write distinction, not as evidence for 2600 wiring.
  [Public PDF](https://bitsavers.computerhistory.org/components/mosTechnology/kim-1/6500-15B_KIM-1_Users_Manual_197608.pdf)
- Atari, *Stella Programmer's Guide* (1979), §5.3, pp. 14–15: SWCHA bits D7–D4
  carry P0 right, left, down, and up respectively; zero represents a pressed
  direction and one a released direction. Section 12.2 describes INPT4/5 and
  VBLANK D6 input latching; the selected probe writes VBLANK D6 low and observes
  live INPT4 bit 7. INPT5/P1 remains disconnected. This is source
  documentation, not a physical-console measurement. [Public PDF](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
- Atari, *Stella Programmer's Guide* (1979), §5.3, pp. 14–15: SWCHB D0 is
  Game Reset and D1 is Game Select, both active-low; other named console
  switch lines include color/black-and-white, difficulty, and TV type. The
  guide's description of Port B as hardwired input records the Atari board's
  use, not a chip-level DDR restriction. Rockwell, *R6532 RAM-I/O-Timer*,
  pp. 3–4, describes the device's two data-direction registers and separate
  port latches. This model applies only D0/D1 as logical inputs, seeds other
  switch lines high, and tests selected unconnected DDR/output bits as RIOT
  capabilities; it does not model electrical contention. [Atari guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf), [R6532 data sheet](https://www.retrodocs.fr/wp-content/uploads/pdf/Rockwell-R6532.pdf)
- MOS Technology, *MCS6500 Microcomputer Family Programming Manual*, 2nd ed.
  (1976), §2.2.1.2, p. 13: `CLC; SED; LDA #$79; ADC #$14` yields `$93`;
  §2.2.2.2, p. 19: `SED; SEC; LDA #$44; SBC #$29` yields `$15`. The manual
  defines ADC's carry input and SBC's complemented-carry borrow. Its relative
  branch discussion, pp. 66–68, distinguishes 2-cycle not-taken, 3-cycle
  same-page, and 4-cycle page-cross branches; the page-cross sequence reads an
  intermediate address using the old page and target low byte before changing
  the high byte. §10.6, pp. 149–152, shows the ordered read/old-value write/
  final-value write behavior for a memory read-modify-write instruction. Reset
  startup is described on pp. 124–126. [Public PDF](https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf)
- Atari, *2600/2600A Domestic VCS Field Service Manual*, Table 4-1, p. 4-47,
  and the motherboard schematic: chip-select wiring and the 13-bit physical
  address subset. The table is applied only to this selected linear board.
  [Public PDF](https://www.atarimania.com/2600/files/vcs_domestic_field_service_manual.pdf)
- Rockwell, *R6532 RAM-I/O-Timer*, pp. 2-86–2-87: the timer selects 1, 8, 64,
  or 1024 system-clock intervals; after reaching zero it sets timer flag D7,
  reads `$FF`, and then decrements at one system-clock per count. The worked
  `N=52`, `P=8` example gives `(52 × 8) + 1 = 417` clocks from the timer write
  edge to the interrupt flag. A timer read or write clears D7, except a timer
  read on the underflow edge retains the newly-set flag. TIMINT exposes timer
  flag D7 and edge flag D6; this diagnostic asserts only D7 and does not claim
  PA7/IRQ behavior. [R6532 data sheet](https://www.retrodocs.fr/wp-content/uploads/pdf/Rockwell-R6532.pdf)

The TIA write/read and COMP-SYN/RDY diagrams establish bus timing relationships.
They do not specify the public API's exact point for emitting a raw per-color-
clock sample. The sample/commit order below is therefore an explicit model
policy, tested at both sides of one selected edge. Likewise, the frame observer
is a software observation policy; its boundary count is not a fixed frame
length or a silicon-accuracy claim.

## One ordered event per color clock

For every guest color clock, `twx_machine_advance_internal` performs these
events in order:

1. Emit the current raw seven-bit `COLUBK` code and the current HBLANK, VBLANK,
   and VSYNC flags, if video capture was requested.
2. Tick TIA horizontal phase. Advance the RIOT interval timer once on each
   divided CPU clock edge, before that edge's CPU bus operation.
3. Advance the retained CPU divider phase. On every third color clock, execute
   exactly one CPU bus micro-operation through the 13-bit decoder.
4. Apply any TIA or RIOT write in that bus micro-operation after the sample for
   that color clock. The first later sample sees the new register/RAM state.

Horizontal clocks 0–67 carry HBLANK; clocks 68–227 carry picture output. Raw
color is reported independently of those flags. For example, after a
`COLUBK` write during HBLANK, the color code field may already contain the new
register value while HBLANK remains set.

## Selected raw-audio model

This two-channel deterministic digital model combines the documented
AUDC/AUDF/AUDV fields with a 114-color-clock reference phase. Atari documents
AUDC modes 1, 4, and 8 as polynomial, pure-tone, and noise selections, AUDF as
a five-bit divider, and AUDV as a four-bit volume code ([Stella Programmer's
Guide, pp. 43–45](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)).
The selected deterministic sequences follow the published right-shift,
low-bit-output recurrences and all-ones starts ([Atari 2600 specifications,
polynomial formulas](https://www.astro.physik.uni-potsdam.de/~mwendt/2600scene/specs.html)).
Cadence, initial phase, and seeds are emulator policy, not a measurement of a
specific TIA revision.

At native create, reset, and accepted cartridge replacement, both channels
restart with pending and effective AUDC/AUDF/AUDV values zero, a zero divider,
a low output, and the shared reference phase positioned so its first edge
occurs after 114 guest color clocks. On the Color profile each channel's
poly4/poly9 registers start at `0x0f`/`0x1ff`. Reference edges then remain at
guest-clock boundaries 114, 228, 342, and so on. A write updates that
channel's masked pending value (AUDC/AUDV: four bits; AUDF: five bits).
Pending values become effective at the next reference edge; writes do not
restart or shift the reference phase.

At each reference edge, first latch pending registers. For mode 4, a zero
divider toggles the output and reloads from effective AUDF; otherwise the
divider decrements. With AUDF `f`, transitions are `114 × (f + 1)` clocks
apart, so AUDF 31 produces 3,648-clock transitions and a 7,296-clock full
period. For Color mode 1, the low bit of the retained four-bit state is the
edge output, then the state shifts right with bit 1 XOR bit 0 entering bit 3.
Mode 8 uses the same convention with the nine-bit state and bit 4 XOR bit 0
entering bit 8. Each polynomial advances when its selected mode's divider
expires; the inactive polynomial retains its state. Mode switches preserve
both polynomial states and the channel divider. AUDF `f` advances a selected
polynomial every `114 × (f + 1)` clocks; the selected recurrences have 15- and
511-step output periods. AUDV zero mutes the reported level without stopping
mode 1/8 polynomial progression or mode 4's oscillator/divider.

The Diagnostic profile accepts mode 4 plus silent mode-0/zero-volume startup.
The Color profile also accepts modes 1 and 8. At mode 0 with zero volume, the
channel remains silent and holds its waveform and divider while reference
phase continues. Mode 0 with nonzero volume and controls outside the selected
profile's supported modes stop execution at the next reference edge. The
scheduler returns the already consumed prefix, including samples emitted
before that edge, and does not run a later CPU bus operation after the
unsupported TIA edge. Unsupported state remains latched until native restart
or accepted cartridge replacement.

Samples are emitted before the TIA tick for their guest clock. Therefore a
waveform change performed by a reference-edge tick is observable in the next
sample, and an edge's post-tick level must not be mislabeled as the sample at
that same index. First transition expectations are derived from each authored
guest's actual CPU bus-write clocks, the next-reference-edge latch rule, the
counter initialization and this sample-before-tick order. They are written in
the fixture oracle only after that independent schedule has been worked out.

For the two authored audio layouts, the source schedule is: both begin after
the seven-cycle reset sequence (21 color clocks), then write their public RAM
marker and COLUBK color before the audio sequence. The base guest's AUDC0,
AUDF0, and AUDV0 bus writes complete at clocks 66, 81, and 96; its AUDF1 write
completes at 111. AUDC1/AUDV1 complete at 132/147, after the edge at 114.
Thus edge 114 starts channel 0 high, while channel 1 remains in silent mode-0
startup; edge 228 starts channel 1 high. The first sampled high levels are
indices 114 and 228 respectively.

The variant inserts three two-cycle NOPs before the channel-0 setup. AUDC0 and
AUDF0 complete at 84 and 99, while the AUDV0 write completes at clock 114,
after that clock's TIA reference tick. At edge 114 the mode-4/AUDF31 oscillator
therefore toggles high with volume still zero; edge 228 applies volume 15, so
the first sampled nonzero channel-0 level is index 228. Its oscillator has
continued while muted. Channel 1's AUDF1 write completes at 129; sixteen
two-cycle NOPs leave AUDC1/AUDV1 writes after edge 228 (240/255), so channel 1
starts high at edge 342 and first appears high at sample index 342. These
clocks follow the authored instruction cycle counts, 3:1 guest/CPU ratio, and
sample-before-TIA-tick-before-CPU-commit order. They are model-derived
expectations, not hardware measurements.

Only mode 4 and the narrowly defined silent startup are accepted by this
diagnostic. Noise sequences, other AUDC modes, analog filtering/gain, channel
mixing and host-rate resampling are outside the supported claim.

## Selected Color picture compositor

The Color profile emits a raw seven-bit digital color code for every guest
color clock, including HBLANK. HBLANK is clocks 0–67; the 160 picture clocks
are 68–227. The pixel code is independent of the blanking flags and is not converted to RGB, a
television palette, or a presented frame. Atari's [Stella Programmer's
Guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
and [TIA hardware
manual](https://web.atari.org/stellaes.pdf) describe the register organization,
playfield/player serialization, cross-loads, copies, position, and motion
controls. They do not establish every numeric latency below; those values are
the bounded digital model pinned by the literal compositor and installed-game
oracles.

| Signal group | Selected behavior |
|---|---|
| Playfield | PF0 uses D4 first, PF1 D7 first, and PF2 D0 first. Each bit selects a four-color-clock cell; 20 bits form each half-line. CTRLPF selects repeated or reflected right-half order. Playfield color and color rewrites take effect at the current beam position. |
| Players | GRP0/GRP1 and ENABL are read live per pixel through new/old latches; the display reads the old latch. A GRP0 write sets the P0 new latch and, when VDELP0 is clear, the P0 old latch, and copies P1 new to P1 old when VDELP1 is set. A GRP1 write is symmetric, also copying the ball new enable to the ball old enable when VDELBL is set. An ENABL write sets the ball new enable and, when VDELBL is clear, the ball old enable. NUSIZ D2:D0 selects all eight modes: one copy; two close at +16; two medium at +32; three close at +16/+32; two wide at +64; double width (eight data bits over 16 clocks); three medium at +32/+64; quad width (eight data bits over 32 clocks). REFP D3 reverses the serialized bit order: D0 first when set, D7 first otherwise. Missiles use NUSIZ D5:D4 for widths 1/2/4/8 and ignore NUSIZ copy scaling; the ball uses CTRLPF D5:D4 for widths 1/2/4/8. Legal mid-line writes change only the clocks not yet drawn. |
| Position and reset | Each object runs the documented 40-count counter at four color clocks per count, with a quarter phase, a phase replant on RESP/RESM/RESBL, a pause through HBLANK, and a 159→0 wrap. A visible player-1x reset starts at W+5, player 2x/4x at W+6, and missile/ball at W+4; blank-armed resets start at `blank_end`+3 (player) and `blank_end`+2 (missile/ball), where `blank_end` is 68 normally and 76 on a combed line. The normal-line W=69 player-1x first pixel at x=7 is pinned as a measured exception, not a formula. These are explicit model timings, not measured silicon delays for every case. |
| Motion | An early-HMOVE comb extends HBLANK from 68 to 76 clocks and blanks playfield x 0–7. HMOVE reads the signed HMxx high nibbles (0–7 left, 8–15 right) and applies v = HMxx+8 pulses on the c ≡ 1 (mod 4) grid from the first c ≥ W+7; the early net displacement is Δx = −HMxx. A late k=74 write has no comb and moves Δx = −(HMxx+8); k=75 and k=76 writes defer the latch to an early HMOVE on the next line. HMCLR zeroes the five HMxx registers but leaves a deferred more-motion latch intact. The late-HMOVE staircase and comb set/clear clocks are policy, not hardware. |
| Priority | The selected overlap order in normal mode is P0/M0 over P1/M1 over BL/PF over BK. PFP (CTRLPF D2) puts PF/BL over P0/M0 over P1/M1. Score mode (CTRLPF D1) colors the left playfield half from COLUP0 and the right half from COLUP1, with left tier order P0/M0 over PF/BL over P1/M1 and right tier order P1/M1 over PF/BL over P0/M0. Each missile shares its player's color and tier, and the ball shares the playfield tier. The old M1-over-M0 and P1-over-M0 draw-order inversion is retired. The raw color code is the winning object's register value shifted right by one; register bit 0 is discarded. The score-mode ball-versus-playfield order within the PF/BL tier is policy and is pinned by the ball-versus-PF case; `score-half-swap` pins only the per-half COLUP0/COLUP1 colors. |
| Collisions | Fifteen latches (P0-P1, P0-M0, P0-M1, P0-BL, P0-PF, P1-M0, P1-M1, P1-BL, P1-PF, M0-M1, M0-BL, M0-PF, M1-BL, M1-PF, BL-PF) are presented through the eight CX registers with the documented D7/D6 assignments. They are sampled once per color clock from the same emit predicates as composition, gated by VBLANK D1 and all HBLANK (68 normal, 76 combed), and persist until CXCLR or a restart. CXCLR clears all 15 collision latches; a register read never clears. RESMP-hidden missiles and comb-swallowed dots emit nothing and therefore collide with nothing. RESMP lock-on repositioning is not modeled in v0.6; only the documented hiding (no emission and no collision) is implemented. The all-clear power-on and reset latch state is policy. |

The model exercises P0/P1/playfield overlap, the normal, PFP and score
priority tiers, the per-half COLUP0/COLUP1 score colors, all fifteen collision
latches with the VBLANK and all-HBLANK gate and CXCLR-only clearing, midline register
changes, same-line RESP, live new/old GRP and ENABL latches, the full NUSIZ copy
and scale table, REFP reflection, missile and ball widths, the four-phase object
counter with its HBLANK pause and 159→0 wrap, the measured RESP/RESM/RESBL
reset offsets, and the early/late/deferred HMOVE comb, signed HMxx
displacement and HMCLR, plus visible-counter wrap, capture-independent
motion, and reset/replacement clearing. Formats 1-3
restore deterministically seed the new/old latches from the stored latch, GRP
and ENABL; the new latch state is not serialized until format 4 in Phase 23.
The numeric RESP latency, early HBLANK reset phase, motion stepping,
the score-mode ball-versus-playfield order and the all-clear power-on collision
state are model policies. The collision-read `$FF` fallback is likewise a
policy for unmodeled registers. The late-HMOVE staircase
and the comb set/clear clocks are labeled policy, not hardware, and
visible-line HMOVE distortion is outside this model. HMOVE border behavior and
silicon propagation or serial-restrobe quirks are likewise unmodeled.
RESMP lock-on repositioning, full-frame images, and other TIA revisions are
not modeled. Missile and ball pixel rendering,
priority tiers, collisions, and the CTRLPF score/priority overrides are
implemented and pinned by the per-clock compositor lane. The compositor oracle
hashes and exact guest rights/provenance
are recorded in [`PROVENANCE.md`](../tests/fixtures/PROVENANCE.md).

Every moved or deliberately retained object expectation is consolidated in the
FIX-09 re-derivation ledger in
[`PROVENANCE.md`](../tests/fixtures/PROVENANCE.md#fix-09-re-derivation-ledger).
Each row names the phase that recorded it, the old and new literal, and the
documented derivation rule; no ledger value was derived from emulator output.

### Model limits exposed by the external cross-check

The missingno RAM-verdict self-test suite cannot cross-check priority, mid-line
writes or the early-HMOVE comb because those upstream tests are screenshot-only;
those claims rest on the frozen model, compositor and Beacon Relay lanes. The
remaining model limits are collected here:

- The model does not implement missile copy scaling; NUSIZ D5:D4 controls width
  only.
- RESMP release repositioning is not modeled; only the documented hiding (no
  emission and no collision) is implemented.
- Sub-cycle and two-arm reset landing are not modeled.
- The model does not implement serial-restrobe or serialiser merge delivery.
- The model does not model visible-line HMOVE distortion.
- RSYNC is not implemented.
- Collision gating is HBLANK-only: VBLANK D1 plus the whole 68- or 76-clock
  blank, not VBLANK alone.

### Frozen TIA object model policy

The Phase 19 reference model freezes eight non-derived policy labels. They are
not hardware claims, and the same names appear in `twx_tia_model_policy[]` and
in the documentation gate's required-field list.

| Policy | Selected treatment |
|---|---|
| `power-on/reset state` | Counter, motion and collision-latch power-on and reset state is policy. |
| `comb set/clear clocks` | The comb extends HBLANK from 68 to 76 clocks and blanks x 0–7; its exact set/clear clocks are policy. |
| `late-HMOVE staircase` | Late-HMOVE intermediate staircase outputs are policy; only the net displacement is frozen. |
| `visible-line HMOVE distortion not modeled` | Visible-line HMOVE distortion, including missile width changes at x mod 4, is measured but not modeled in v0.6. |
| `one selected NTSC profile` | Console-revision quirks are out of scope; one selected NTSC profile is frozen. |
| `RESP first pixel` | RESP/RESM/RESBL first lit pixel, blank-armed offsets and the measured W=69 exception are frozen expectations. |
| `cycle-23 timing` | Cycle-23 timing is labeled policy where the cited sources disagree. |
| `late-HMOVE artifacts` | Late-HMOVE artifacts are labeled policy, not hardware. |

The fixture probes make the selected edge inspectable. Seven CPU reset cycles
consume 21 color clocks. With the guide's three-color-clock CPU cycle, the
`edge-before` guest reaches its TIA data-write bus operation at cumulative
guest clock 66: five two-cycle `LDA`s, then a two-cycle `LDA` and three-cycle
`STA` (15 program cycles). The `edge-after` guest reaches it at cumulative
guest clock 69: four `LDA`s, a three-cycle RIOT `STA`, then the same `LDA` and
TIA `STA` (16 program cycles). The scheduler emits the sample before advancing
the clock and ticking the CPU, so at sample index 68 the first write has
committed and the second has not; sample index 69 sees the latter write.
This arithmetic comes from the source-authored instruction sequence and the
documented 3:1 ratio. The exact sample-before-bus-commit point is the explicit
model policy above, not a claim inferred solely from the diagram.

The tests also run each edge guest as one 100-clock call and as 68 plus 32
clocks. Both paths must produce identical samples and final RIOT RAM. This
places the split between samples 67 and 68, with CPU divider phase preserved.

The source-authored `$F100`/`$F200` input guests first write zero to VBLANK,
then poll SWCHA and TIA inputs. After the seven reset cycles and five setup
cycles, SWCHA is read at cumulative guest clock 48, its masked nibble is stored
at 72, the direction marker at 93, and direction COLUBK at 105. INPT4 is read
at 117 and its derived COLUBK marker is written at 165. The 55-cycle polling
loop repeats every 165 color clocks. These timings derive from the authored
instruction sequence, source-described 3:1 ratio, and sample-before-bus-commit
policy. Independent expected masks are `$E0`, `$D0`, `$B0`, and `$70` for
single P0 directions; the combined up+left mask is `$A0`. Fire reads INPT4 bit
7 as `$80` released and `$00` pressed while VBLANK D6 is low. Tests compare
only those source-described driven bits and verify INPT5/P1 stays released.

## R6532 interval timer

The exercised timer addresses are TIM1T/TIM8T/TIM64T/T1024T at `$0294`–`$0297`,
INTIM at `$0284`, and TIMINT at `$0285`. A timer write loads the count and
selects its prescaler. The source waveform's first decrement is one system
clock after the write edge; later pre-underflow decrements are separated by
the selected prescale. For a count `N` and prescale `P`, zero follows
`1 + (N - 1) × P` clocks and underflow follows `1 + N × P` clocks. This
transcribes the R6532 waveform's write-edge phase; the `N=52`, `P=8` example
therefore flags on clock 417 rather than after an assumed `N × P` full period.

On the underflow edge INTIM is `$FF` and TIMINT D7 becomes set. Thereafter
INTIM decrements once per CPU clock regardless of the previously selected
prescale. A status read does not access INTIM and leaves D7 set. Ordinary INTIM
reads and timer writes clear D7; an INTIM read on the underflow edge is the
documented exception and retains D7. The model exposes only timer flag D7 in
TIMINT; D6 and IRQ/PA7 edge qualification are not exercised. These source
derived R6532 rules are exercised through a normally booted guest, not claimed
as a physical-console measurement.

The timer guest records five-byte observations in public RIOT RAM offsets
`$00–$04` (divide-by-1), `$05–$09` (divide-by-8), `$0A–$0E`
(divide-by-64), and `$0F–$13` (divide-by-1024). Its separate zero-count and
write-clear observations occupy `$20–$21`; the boot marker remains at `$7F`.
Compile-time range assertions in `diagnostic_expectations.h` keep these result
regions disjoint and inside the 128-byte RAM window.

## Bus decode and selected instruction manifest

Each CPU address is first masked to 13 physical bits. The selected decode is:

| Physical predicate | Device and behavior |
|---|---|
| A12 = 1 | Linear 4 KiB cartridge at physical address `& 0x0FFF`; reset-vector reads `$1FFC/$1FFD` select image offsets `$FFC/$FFD`. |
| A12 = 0, A7 = 0 | TIA; A0–A5 select the register, while A6 aliases. TIA writes update the selected register. INPT4 `$000C` returns `$FF` released or `$7F` pressed when VBLANK D6 is low; INPT5 and unmodeled reads return `$FF`. |
| A12 = 0, A7 = 1, A9 = 0 | RIOT RAM; A0–A6 select one of 128 bytes. Other address bits in this selected region mirror RAM. |
| A12 = 0, A7 = 1, A9 = 1 | RIOT I/O; low register nibble 0–3 selects SWCHA, SWACNT, SWCHB, and SWBCNT. Nibbles 4–7 select INTIM/TIMINT reads and the four timer writes. SWCHA reads Port A pin levels; this model uses external levels for inputs and the latch for output-configured, unconnected P1 bits, with no contention claim. SWCHB input-configured bits read the modeled pins, while output-configured Port B bits read the R6532 output register. Direction-register reads return DDR. SWCHA exposes active-low P0 right/left/down/up on D7-D4 and the unconnected P1 nibble high. SWCHB D0/D1 expose active-low guest Reset/Select; other switch lines are high under the profile policy. Other unmodeled reads return `$FF`. |

The RAM alias pair `$0080+i` / `$0880+i` changes A11 while preserving A12=0,
A7=1, A9=0 and A0-A6=`i`; Table 4-1 and the selected motherboard schematic
show those chip-select connections, and the decoder ignores A11 in this RIOT
RAM region. The alias guest exercises each `i` from 0 through 127 and observes
readback through the public RAM-copy API.

The CPU oracle checks a TIA write through `$0049` as the `$09` register alias
(A6 differs), a separate TIA read at `$004F`, RIOT RAM `$0080/$0180` mirrors,
and reset-vector cartridge reads from `$FFFC/$FFFD` after 13-bit masking. The
address predicates are documented chip-select connections; `$FF` on
unmodeled reads is an emulator policy, not a claim about all open-bus bits.

The first test-owned instruction manifest exercises these forms; the full
executed set is listed in the opcode coverage section below:

| Opcode family | Exercised form |
|---|---|
| `LDA` | immediate, absolute |
| `AND` | immediate |
| `STA` | zero page, absolute |
| `ADC`, `SBC` | immediate, decimal and binary modes |
| `SED`, `CLD`, `SEC`, `CLC`, `NOP` | implied |
| `BCC`, `BCS` | relative; BCC not-taken and page-cross taken; BCS not-taken and same-page taken |
| `ASL`, `ROL` | zero-page RMW; read, old-value write, final-value write |
| `JMP` | absolute |

The `cpu_2048_direct` lane adds these separately authored pairs, each run after
normal reset with an exact CPU-cycle count and complete ordered bus trace:

| Opcode family | Exercised forms |
|---|---|
| `LDA` | immediate, zero page, absolute |
| `LDX`, `LDY` | immediate, zero page |
| `STA` | zero page, absolute |
| `STX`, `STY` | zero page |
| `ADC` | immediate, zero page |
| `SBC` | zero page; immediate remains covered by the predecessor oracle |
| `AND`, `EOR` | immediate |
| `ORA` | zero page |
| `CMP` | immediate, zero page |
| `CPX` | immediate, zero page |
| `CPY` | immediate |
| `BIT` | zero page, absolute |
| `SEI`, `CLD`, `SED`, `SEC`, `CLC`, `NOP` | implied |
| `TAX`, `TAY`, `TXA`, `TSX`, `TXS` | implied |
| `INX`, `INY`, `DEX`, `DEY`, `ASL`, `LSR` | implied; `ASL` and `LSR` use the accumulator form |

The `cpu_2048_indexed` lane adds source-used indexed addressing forms with
authored exact timing and ordered bus traces:

| Operation | Exercised forms and bus behavior |
|---|---|
| `LDA` | zero-page-X, absolute-X, absolute-Y, and `(zero-page),Y`; crossing and non-crossing reads, including provisional wrong-page access |
| `STA` | zero-page-X and absolute-Y; zero-page dummy read and fixed-cycle absolute-Y provisional read before the write |
| `CMP` | zero-page-X |
| Address wrap | zero-page indexed addition and indirect pointer high-byte fetch at `$FF` wrapping to `$00` |

The `cpu_2048_floor` lane binds the test's emitted opcode/mode identifiers to
the independently admitted 691-instruction, 57-pair manifest. It requires
exact set equality and authored result, status, CPU-cycle, and full bus-trace
expectations for every pair. The floor includes `SEI`, `CLD`, and `SEC` along
with its other listing-used implied, arithmetic, load/store, compare, RMW, and
branch forms. The six source-used branch conditions (`BCC`, `BCS`, `BEQ`,
`BMI`, `BNE`, `BPL`) each have separate not-taken, taken same-page, and taken
cross-page scenarios. The cross-page trace checks the intermediate old-page
read before the target fetch. INC/DEC and retained ASL/ROL tests assert the
real device-bus read, write-old, and write-new sequence. The WSYNC RMW case
asserts that the second write completes, then a held fetch read does not repeat
an access while RIOT and TIA time advance. A separate controls lane mutates
the expected result, cycle count, and bus address one at a time and requires
each intended mismatch dimension; a generic failure is not accepted.

Normal instruction traces assert physical address, value, device, read/write
direction, and one access for each executed CPU cycle. The WSYNC cases assert
that held read cycles cause no access and the pending store completes once.
The bounded 4096-record trace must not overflow. A `$0285` `TIMINT` read
observes the RIOT timer flag without clearing it; the later `$0284` `INTIM`
read clears it. The test holds that side-effecting read for three CPU ticks,
proves the flag and trace remain unchanged, then releases one exact `$0284`
read. The `$004C` TIA access is the documented A6 mirror of `INPT4` `$000C`;
a pressed fire input returns `$7F`. The RIOT RAM mirror probe reads `$0880`
after writing `$0080`, changing A11 while leaving the other decoded lines
fixed.

The valid BCD examples (`$79 + $14 = $93`, and `$44 - $29 = $15` with carry
set) are source-derived program claims from the MOS manual; they also assert
that decimal mode remains set. Decimal results and flags for all operands agree
with the recorded NMOS behavior of the SingleStepTests oracle; that is
differential evidence, not silicon measurement. No Ricoh 2A03/NES decimal
behavior is used. The binary probes
separately assert ADC overflow/carry, SBC borrow/no-borrow, and compare carry,
zero, and negative results. TIA read aliases and the 6507/RIOT wiring follow
the [Atari 2600/2600A Domestic VCS Field Service Manual](https://www.atarimania.com/2600/files/vcs_domestic_field_service_manual.pdf)
and [Stella Programmer's Guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf).
The timer flag behavior follows the [Rockwell R6532 data sheet](https://www.retrodocs.fr/wp-content/uploads/pdf/Rockwell-R6532.pdf).
The worked valid BCD examples and binary arithmetic are from the [MOS MCS6500 Programming Manual](https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf),
§§2.2.1.2 and 2.2.2.2. These are source-derived program/test claims, not
measurements of a physical 2600.

The reset sequence is seven bus cycles: two discarded reads, three stack-page
reads/decrements, then low and high reset-vector reads. The trace records the
actual physical address, cycle, direction, value, and decoded device. No
undocumented opcode byte is treated as a NOP; it stops with `TWX_STOP_UNSUPPORTED_EXECUTION` and returns only the
valid guest-time/output prefix. Undocumented opcodes remain unclaimed. The `cpu_2048_floor` recipe separately
exercises all six source-used branch conditions. BVC and BVS remain supported
by the same relative-branch family, but are not among the admitted image's 57
pairs.

## Banked cartridge hotspot access semantics

The banked boards (F8, F6 and F4; see [Cartridge boards](native-api.md#cartridge-boards))
map one 4096-byte window of the image at a time. The selected rules, as
implemented on the guest bus, are:

- Hotspot windows, as 13-bit addresses, are `$1FF8-$1FF9` for F8, `$1FF6-$1FF9`
  for F6 and `$1FF4-$1FFB` for F4. In address order the first hotspot selects
  bank 0, the next bank 1, and so on.
- A CPU read and a CPU write both select the bank at the moment of the bus
  access. This includes opcode and operand fetches that land on a hotspot, the
  dummy read of an indexed access that crosses a page, and the dummy read and
  the writes of a read-modify-write instruction: every bus cycle that touches
  the hotspot address switches.
- The address is first folded to 13 bits, so mirrors above bit 12 reach the
  same hotspots. An address with A12 clear never reaches the cartridge; it
  decodes to the TIA or the RIOT as described above.
- The neighbors just outside each window and every other cartridge address
  never switch banks. Host API paths (load, reset, RAM copy, board
  information and refused calls) never switch banks either; load, reset and
  restart only establish the starting bank. No bank query exists, so evidence
  for the selected bank is a signature the guest reads from it.
- The starting bank (the last bank) and the byte returned on a hotspot cycle
  (the newly selected bank's byte) are emulator model policy, not claims about
  physical power-on state or gate-level behavior.

Sources and limits. The hotspot ranges and the rule that reads and writes both
switch are source observations and a bus-model inference from Kevin Horton's
[Atari 2600 mappers note](https://www.kevtris.org/mappers/atari2600/f8.html) and
the Atari *Stella Programmer's Guide* (1979), the
[public PDF](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
already cited above; instruction access orders come from the MOS MCS6500
Programming Manual cited below. These are historical references, not
measurements, and no source defines a power-on bank. The probes agree with
these rules differentially: they are model probes written against the rules,
not hardware verification. In particular a `BIT` at a hotspot is a model probe,
since reports about real cartridges conflict, and no commercial-title
compatibility is claimed.

## Documented NMOS opcode coverage and refusals

The CPU executes the 151 documented NMOS 6502 opcode bytes, labelled from the
[MOS MCS6500 Programming Manual](https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf)
opcode table, and refuses the other 105 bytes. The exact lists, in ascending
order, are:

Supported documented opcode bytes (151): 00 01 05 06 08 09 0a 0d 0e 10 11 15 16 18 19 1d 1e 20 21 24 25 26 28 29 2a 2c 2d 2e 30 31 35 36 38 39 3d 3e 40 41 45 46 48 49 4a 4c 4d 4e 50 51 55 56 58 59 5d 5e 60 61 65 66 68 69 6a 6c 6d 6e 70 71 75 76 78 79 7d 7e 81 84 85 86 88 8a 8c 8d 8e 90 91 94 95 96 98 99 9a 9d a0 a1 a2 a4 a5 a6 a8 a9 aa ac ad ae b0 b1 b4 b5 b6 b8 b9 ba bc bd be c0 c1 c4 c5 c6 c8 c9 ca cc cd ce d0 d1 d5 d6 d8 d9 dd de e0 e1 e4 e5 e6 e8 e9 ea ec ed ee f0 f1 f5 f6 f8 f9 fd fe

Refused opcode bytes (105): 02 03 04 07 0b 0c 0f 12 13 14 17 1a 1b 1c 1f 22 23 27 2b 2f 32 33 34 37 3a 3b 3c 3f 42 43 44 47 4b 4f 52 53 54 57 5a 5b 5c 5f 62 63 64 67 6b 6f 72 73 74 77 7a 7b 7c 7f 80 82 83 87 89 8b 8f 92 93 97 9b 9c 9e 9f a3 a7 ab af b2 b3 b7 bb bf c2 c3 c7 cb cf d2 d3 d4 d7 da db dc df e2 e3 e7 eb ef f2 f3 f4 f7 fa fb fc ff

A refused byte stops guest execution with `TWX_STOP_UNSUPPORTED_EXECUTION` and
returns only the valid guest-time/output prefix; it is never treated as a NOP.
Opcode `$02` (JAM) is the refusal control. The lists above are checked by the
documentation lane against an independent, hand-authored expected list that is
itself pinned against the CPU, so the text cannot drift from the tests.

The evidence for the executed set is a committed 32-vector-per-opcode subset of
the [SingleStepTests 65x02](https://github.com/SingleStepTests/65x02) vectors
(pin, license, selection and refresh procedure in
[oracle-provenance.md](oracle-provenance.md)) for every executed byte, a one-time full-archive run recorded in
`tests/fixtures/sst6502/QUALIFICATION.md`, hand-derived 2600 edge vectors on the
production bus, and an installed stack-using guest. Limits:

- Agreement with the SingleStepTests vectors is differential evidence from one
  conforming implementation; it is not original-hardware proof.
- The 6507 has no interrupt pins, so `BRK` executes while IRQ and NMI are not
  modeled.
- Undocumented opcodes, including `$02`, are not claimed.
- The CPU is not claimed to run commercial titles.

## Admitted 2048 title-initialization boundary

The installed consumer's title-prefix oracle is derived from the admitted
source and exact DASM listing, before emulator execution. The symbol file binds
`Initialize=$F914`, `StartFrame=$F99C`, `Tiles=$F800`, and
`TitleTiles=$F956`. Following the seven reset bus cycles, the literal guest
schedule is:

| Source region | CPU cycles |
|---|---:|
| Reset sequence | 7 |
| `Initialize` through RAM clear and register setup | 1,169 |
| `CTRLPF` setup | 5 |
| Six pointer-fill iterations | 69 |
| 29-byte sentinel fill | 264 |
| Title state/color/index setup | 12 |
| 19 title-table iterations | 284 |
| Final `JMP StartFrame` | 3 |
| **Total** | **1,813** |

The reset count follows the seven-cycle sequence documented in the [MOS
MCS6500 programming manual](https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf).
The Atari programmer's guide describes the 3:1 color-clock/CPU relationship;
under that selected NTSC model, the prefix is exactly 5,439 color clocks. The
RAM-indexed stores use four cycles, the loop branches remain on the same page,
and the indexed title-table reads stay within page `$F9`; none of these loops
incurs an additional page-cross cycle.

The authored expectations assert `CellTable[0..4]` and `[24..28]` as `$7F`;
offsets 5 through 23 are `1,14,2,3,$7F,1,15,14,14,$7F,0,0,0,0,$7F,0,0,16,17`.
`GameState` at RIOT offset `$28` is `TitleScreen` (`0`). The twelve graphics
pointer bytes at offsets `$30..$3B` alternate zero and `$F8`, because the
initialization writes the `Tiles` page to the table's odd addresses. The six
score bytes at `$40..$45` remain zero because the new-game routine has not
run. These values are independently recorded in
[`game2048_expectations.h`](../tests/fixtures/game2048_expectations.h).

The required consumer reaches `StartFrame` with `TWX_STOP_BUDGET_EXHAUSTED`,
5,439 consumed clocks, both requested output channels valid for the full
prefix, and no complete frame boundary. The [admitted game source revision](https://github.com/chesterbr/2048-2600/tree/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761)
and the pinned local listing supply the startup and title-table bytes. This
qualifies a bounded nonzero guest marker alongside the separately authored
57-pair CPU floor. It does not qualify a rendered title image, audio behavior,
full boot, gameplay, or physical hardware accuracy. The raw output is retained
only as a bounded capture extent under the model's sample-before-device-tick
policy described above.

## Raster observation and sync bounds

`COLUBK` is converted to the raw seven-bit code as `register >> 1`; bit 0 is
not part of the raw color. HBLANK, VBLANK, and VSYNC remain independent flags.
The Diagnostic profile counts a VSYNC falling edge only after at least three
complete horizontal lines stayed high for their entire duration. A line that
starts with VSYNC low and rises mid-line does not count, even if VSYNC remains
high through that line's end; any other mid-line transition also disqualifies
that line.

The Color profile uses the selected title-facing observer policy: it counts
three consecutive VSYNC-high observations at horizontal clock 0 within one
uninterrupted pulse, then reports one boundary on the falling write. Any low
sample clears its qualification. The admitted 2048 source's first pulse is
486 color clocks high: its line-start observations occur at h=0 three times,
although it spans fewer than three complete horizontal lines. The installed
consumer checks the source-derived h=210 rise, h=219 first WSYNC, resumed h=6
strobes, and h=12 fall through the public advance call. This software event
does not establish television synchronization or a fixed frame length. No
VSYNC is needed to consume an exact finite guest-time budget; frame detection
never controls the scheduler's return.

The validated private profile identity belongs to the machine and remains
outside device/session restart clearing. Native reset and accepted cartridge
replacement clear observer progress while retaining the profile's policy;
refused operations preserve machine state and caller output as documented by
the native API.

The sync tests are project-authored reset-boot guests: a short pulse clears
before one full line; a mid-line start that includes exactly two complete high
lines does not qualify; and a third complete high line does. The raw VSYNC
samples and observed-boundary count are asserted separately. The guide's “at
least three scan lines” is the source for the threshold; requiring VSYNC high
through every clock of each line is the selected observer policy.

The COMP-SYN/READY and RSYNC/BLANK/READY diagrams are applied by bounded
WSYNC probes: a WSYNC write holds the next CPU read while TIA and RIOT continue,
and releases RDY at the leading edge of horizontal blank. An in-flight CPU
write completes before a held read. The guests use only ordinary ROM fetches
for held reads; repeated side-effecting reads during RDY and arbitrary mid-line
resynchronization are not claimed. Sprite/collision behavior and a full frame
image also remain outside this model.

The authored `timed-wsync` guest writes WSYNC at H=66; its variant uses the
three-cycle zero-page store and writes at H=63. Both resume on the next line's
H=0 edge. Their later `ASL $02` performs its old-value write at H=147 and
H=150, respectively, followed by the final write one CPU cycle later. The
variant's second `COLUBK` write uses a four-cycle absolute store instead of the
base's three-cycle zero-page store, shifting its raw change by three color
clocks. TIM1T is loaded with `$FF` at CPU cycle 18; the two post-wait INTIM reads
at cycles 79 and 155 are `$C2` and `$76`. These literals follow the authored
CPU-cycle schedule and timer 1:1 behavior. They test the wait with ordinary
cartridge reads and preserve exact split-call output/RAM/time; no internal bus
trace or repeated side-effecting read is used as an oracle.

After the timer observations the guests assert a short VSYNC pulse at sample
504 and clear it at 519, before a full line is high. They then assert VBLANK
at 534 and VSYNC at 543, clear VSYNC at 1464 and VBLANK at 1479. The longer
VSYNC interval includes three complete high lines, so its falling edge
contributes one observer boundary; the short pulse contributes none. Raw
VBLANK/VSYNC flags are checked separately at every sample, alongside HBLANK
and the independent seven-bit color code. These are authored event tables
under the selected sample-before-bus-commit policy, not a complete frame or
physical-console measurement.

## Test recipes and provenance

Both test files build their 4096-byte cartridge in memory, include the reset
vector, and execute only via normal cartridge boot. No assembler, downloaded
fixture, or external emulator output is used. The SHA-256 emitted in each test
log fingerprints the complete source recipe that constructs those image bytes;
the images are not stored as separate binaries.

| Recipe source | Source revision | Command | Recipe SHA-256 from the run | Expected-result basis |
|---|---|---|---|---|
| `tests/unit/test_cpu_bus_oracle.c` | `5ac5777` | `cpu_bus_oracle` under `cmake -DTWX_DASM_ARCHIVE=<verified-local-archive> -P scripts/check.cmake` | `e35e985dd450a929a6030d8f610cf016a86d8db2fa76a8133f269dd656d0edfb` | MOS decimal/branch/RMW/reset sections and Atari address wiring above. |
| `tests/machine/test_timed_boot_raster.c` | `59c2b288ba525909dc23b9bfda4efb8b07ecf700` | `timed_boot_raster` under `cmake -DTWX_DASM_ARCHIVE=<verified-local-archive> -P scripts/check.cmake` | `bb056c0594481c5dfa06d5a19e435b03741a908ec2e2bfa3a9c18ee6e1584ed1` | Atari guide §§3.1–3.3 and timing diagrams above; exact sample edge labeled model policy. |

The recipes and generated bytes are original project-authored material. Local
use is based on project authorship. No license grant or redistribution
permission is inferred; redistribution remains reserved for a separate rights
review.
