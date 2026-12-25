# Selected CPU, bus, and raster timing

This document records source-backed subsets exercised by selected profiles and
cartridge boards. They are deterministic emulator models, not a full
6507/TIA/RIOT implementation or original-console measurements. Earlier
NTSC/unbanked-4-KiB observations retain their stated scope.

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

This two-channel deterministic digital model runs the documented 16-control
TIA audio generator. Atari documents the sixteen AUDC waveform families, AUDF
as a five-bit divider and AUDV as a four-bit volume code ([Stella Programmer's
Guide, pp. 27-28 and 43](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)).
The generator follows the documented 456-master-tick horizontal epoch and the
published functional recurrence; the epoch alignment, register latch and
emitted level are emulator policy, not a measurement of a specific TIA
revision.

One master tick is half a color clock, so the 456-tick horizontal epoch is the
228-color-clock line. Audio phase A occurs at color clocks 0 and 72, and phase
B at 32 and 144. The spacing between enabled B events therefore alternates 112
and 116 color clocks. That alternation is the observable signature of the
documented epoch: a uniform 114-clock reference matches its average but not
its sample positions.

At native create, reset, and accepted cartridge replacement, both channels
restart at the documented zero start: pending and effective AUDC/AUDF/AUDV
zero, divider count zero, noise and pulse registers zero, and the gate and
reset latches clear. The A/B phase is derived from the serialized horizontal
clock rather than stored, so no new state is introduced.

A write updates the channel's masked pending value (AUDC/AUDV: four bits;
AUDF: five bits). The latch is split by phase as documented: AUDC and AUDF
become effective at the next A phase, while AUDV is read live for the level
and takes effect immediately. A write between A and B can therefore change the
level and the B pulse feedback without moving the gate captured at A.

At each A phase the channel first latches pending AUDC/AUDF, then runs the
compare-first divider: when the five-bit counter equals effective AUDF the
counter clears and sets the B-enable latch; otherwise it increments modulo 32
and clears that latch. Only an enabled B shifts the registers. The
compare-first order makes AUDF code 0 a divide-by-1 and reproduces the
documented AUDF 20-to-5 example, where the next enabled step is delayed by 26
audio clocks including the wrap through 31.

At an enabled B phase the generator computes the noise and pulse inputs from
the pre-shift registers and the effective AUDC, then shifts the five-stage
noise register and, when the captured gate is set, the four-stage pulse
register. The reported output bit is the pulse register's top stage. The
sixteen controls differ only in the gate and input selection, so every legal
AUDC value runs the same recurrence.

The emitted level is zero when `effective_control == 0` or
`pending_volume == 0`; otherwise it is the four-bit volume multiplied by the
pulse register's top bit. Mode 0 is silent at any volume, and volume 0 mutes
any mode without stopping the generator. A legal AUDC value never stops
execution; `TWX_STOP_UNSUPPORTED_EXECUTION` remains reserved for CPU faults.

The documented sixteen-row zero-start table is the oracle: from an all-zero
start with AUDF 0, sample the top pulse bit after each complete enabled A/B
pair. AUDF multiplies a settled minimal period and its ones count by
`AUDF + 1`, and the documented frequency relation is
`31,399.52 / ((AUDF + 1) × period)` Hz. Controls 2, 6, 10 and 14 stay low for
more than forty steps, so a mode sweep must run long enough to observe them.

The tick order is capture the sample at the current color clock, then increment
guest time and run the TIA tick. An event at horizontal clock `H` executes
during the tick that sets `H` and is visible in sample index `H` of that line.
Because the machine starts at horizontal clock 0 and the first tick advances
to 1, the line-0 A at horizontal clock 0 is not processed; the first processed
A is the one at horizontal clock 72. That is a startup convention, not a
recurrence difference, and the independent model applies the same skip.

Samples are emitted before the TIA tick for their guest clock. Therefore a
waveform change performed by an audio tick is observable in the next sample,
and an event's post-tick level must not be mislabeled as the sample at that
same index. First transition expectations are derived from each authored
guest's actual CPU bus-write clocks, the A/B latch rule, the zero start and
this sample-before-tick order. They are written in the fixture oracle only
after that independent schedule has been worked out.

The control-12 divergence stays visible. The documented reading lists `$C` and
`$D` as "div 6: pure tone"; under the documented recurrence they produce a
period-6, 50%-duty pattern with three leading zero outputs from a zero start,
which is what this model implements. Stella's silicon-level core instead takes
the same pulse-counter feedback path for controls 12-15, places its divider and
counter phases at different color clocks, and applies register setters
immediately. The documented table, not a captured trace, is the oracle, so the
divergence is recorded rather than hidden.

For the two authored audio layouts, the source schedule is: both begin after
the seven-cycle reset sequence (21 color clocks), then write their public RAM
marker and COLUBK color before the audio sequence. The base guest's AUDC0,
AUDF0, and AUDV0 bus writes complete at clocks 66, 81, and 96; its AUDF1 write
completes at 111, and one NOP puts AUDC1/AUDV1 at 132/147. The A at clock 72
latches AUDC0=4 while AUDF is still 0 and the B at 144 shifts the pulse
register; AUDF 31 latches at the next A (clock 228) for every channel. Under
the documented zero start all four first-high anchors converge at sample index
11088. The variant inserts three NOPs before the channel-0 setup, so
AUDC0/AUDF0/AUDV0 complete at 84/99/114 and channel 1's AUDC1/AUDV1 at
240/255; the pre-latch zero start keeps the same 11088 anchor. Both guests then
turn channel 0 volume off with a store completing at 18504 and restore it at
19503, inside the second high half-period `[18384, 22032)` of the AUDF-31
schedule; under sample-before-tick the first affected samples are 18504 and
19503. These clocks follow the authored instruction cycle counts, the 3:1
guest/CPU ratio, and sample-before-tick-before-CPU-commit order. They are model-derived expectations, not hardware measurements.

Both profiles run this one generator. The Diagnostic profile's verified claim
is the mode-4 tone plus the silent mode-0 and zero-volume startup; the Color
profile carries the same generator with its deterministic legacy poly seeds
retained as compatibility state. Analog filtering, channel mixing, host rate
resampling, and audible sound remain outside the supported claim; the integer
output stage below is a documented digital band-limiting and gain policy, not
an analog or audible-sound claim.

## Band-limited integer output stage

Phase 39 adds a core-owned, integer-only band-limited output stage after the
documented audio generator. It is the only audio path in the tree: the SDL3
host scales the produced int16 samples once to float32 for its device buffer,
and the libretro adapter duplicates the same int16 samples into both stereo
channels. Neither host resamples, filters or converts the core stream a second
time. The stage state is exactly the frozen format-5 Group B record at bytes
405-560; no wire field, offset or extent changed.

The exact-rational accumulator advances by 528,000 units per color clock and
wraps at the 39,375,000-unit output-sample denominator, so the output rate is
48,000 Hz at the selected NTSC color-clock rate. The reduced ratio is 176/13,125
and at most one sample is emitted per color clock. The 64 phases and 16 taps
select a Kaiser-beta8 windowed-sinc kernel whose cells are integrated from the
documented recipe and rounded to Q23 (8,388,608); every row is corrected to sum
exactly to Q23. The runtime row interpolates between adjacent phases and applies
the same exact row-sum correction.

Each level change adds its delta times the current row to the 16-slot impulse
ring. The stage derives its previous level and integrator from the ring and the
stored DC input word instead of serializing either value:
`previous_current = (dc_previous_input / 128 + sum(filter_history)) >> 23`.
Because each delta adds `delta * 8,388,608` in total, that identity is exact and
the frozen 16-slot history fully determines the next output.

Emission shifts the ring, forms `x = integrator * 128` in Q30 and applies the
high-pass/DC blocker with pole 1,070,934,451 (Q30, about 20 Hz at 48 kHz). The
feedback product is evaluated as a quotient and remainder:
`(y / 2^30) * R + ((y % 2^30) * R) / 2^30`, which keeps every intermediate
product below 2^60 and fits int64. The output is `y / 2^30` rounded to nearest
with ties away from zero, then clamped to int16.

The level sum is 0..30. A gain of 612 makes the maximum current 18,360. The
worst-case 16-tap/64-phase reconstruction plus one PCM LSB is 29,203.28, below
the 29,203.62 -1 dBFS bound, so normal TIA operation never clips and the
pre-clamp clip count stays zero. A synthetic level above the guest range moves
the peak and count, which the clip-control lane requires.

The spectral acceptance lane drives an authored 1 kHz square wave through the
real stage and judges a 65,536-sample Blackman-Harris window with a Goertzel
recurrence over every alias fold strictly below 16,000 Hz. The documented limit
is -80 dB; the measured worst case is -95.049 dB at 1005.973 Hz. A
nearest-sample bypass that picks the level at
`round(j * 39,375,000 / 528,000)` and applies the same blocker and gain fails
the same judge at -30.371 dB, and an injected spur 10 dB above the limit fails
at -69.459 dB, so the acceptance is not vacuous. The libretro lanes report 768
to 824 samples per publishing call and a nominal mean of 801.031314 at the
48000 Hz output rate.

The stage advances once per color clock whether or not audio capture was
requested; only the per-call PCM scratch count resets. The persistent phase,
ring, DC words and counters survive pause, focus loss, reset and cartridge
replacement and are the format-5 Group B state.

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
| Players | GRP0/GRP1 and ENABL are read live per pixel through new/old latches; the VDEL bit selects the new latch when clear and the old latch when set at pixel generation, so the pixel-time select is the corrected rule. A GRP0 write writes only the P0 new latch and unconditionally cross-loads P1 new into P1 old. A GRP1 write writes only the P1 new latch and unconditionally cross-loads P0 new into P0 old and the ball new enable into the ball old enable. An ENABL write writes only the ball new latch. NUSIZ D2:D0 selects all eight modes: one copy; two close at +16; two medium at +32; three close at +16/+32; two wide at +64; double width (eight data bits over 16 clocks); three medium at +32/+64; quad width (eight data bits over 32 clocks). REFP D3 reverses the serialized bit order: D0 first when set, D7 first otherwise. Missiles use the same NUSIZ D2:D0 copy decode as the player; modes 5 and 7 are one unstretched copy, and width comes from NUSIZ D5:D4 (1/2/4/8) in every mode; the ball uses CTRLPF D5:D4 for widths 1/2/4/8. Legal mid-line writes change only the clocks not yet drawn. |
| Position and reset | Each object runs the documented 40-count counter at four color clocks per count, with a quarter phase, a phase replant on RESP/RESM/RESBL, a pause through HBLANK, and a 159→0 wrap. A visible player-1x reset starts at W+5, player 2x/4x at W+6, and missile/ball at W+4; blank-armed resets start at `blank_end`+3 (player) and `blank_end`+2 (missile/ball), where `blank_end` is 68 normally and 76 on a combed line. The normal-line W=69 player-1x first pixel at x=7 is pinned as a measured exception, not a formula. These are explicit model timings, not measured silicon delays for every case. |
| Motion | An early-HMOVE comb extends HBLANK from 68 to 76 clocks and blanks playfield x 0–7. HMOVE reads the signed HMxx high nibbles (0–7 left, 8–15 right) and applies v = HMxx+8 pulses on the c ≡ 1 (mod 4) grid from the first c ≥ W+7; the early net displacement is Δx = −HMxx. A late k=74 write has no comb and moves Δx = −(HMxx+8); k=75 and k=76 writes defer the latch to an early HMOVE on the next line. HMCLR zeroes the five HMxx registers but leaves a deferred more-motion latch intact. The late-HMOVE staircase and comb set/clear clocks are policy, not hardware. |
| Priority | The selected overlap order in normal mode is P0/M0 over P1/M1 over BL/PF over BK. PFP (CTRLPF D2) puts PF/BL over P0/M0 over P1/M1. Score mode (CTRLPF D1) colors the left playfield half from COLUP0 and the right half from COLUP1, with left tier order P0/M0 over PF/BL over P1/M1 and right tier order P1/M1 over PF/BL over P0/M0. Each missile shares its player's color and tier, and the ball shares the playfield tier. The old M1-over-M0 and P1-over-M0 draw-order inversion is retired. The raw color code is the winning object's register value shifted right by one; register bit 0 is discarded. The score-mode ball-versus-playfield order within the PF/BL tier is policy and is pinned by the ball-versus-PF case; `score-half-swap` pins only the per-half COLUP0/COLUP1 colors. |
| Collisions | Fifteen latches (P0-P1, P0-M0, P0-M1, P0-BL, P0-PF, P1-M0, P1-M1, P1-BL, P1-PF, M0-M1, M0-BL, M0-PF, M1-BL, M1-PF, BL-PF) are presented through the eight CX registers with the documented D7/D6 assignments. They are sampled once per color clock from the same emit predicates as composition, gated by VBLANK D1 and all HBLANK (68 normal, 76 combed), and persist until CXCLR or a restart. CXCLR clears all 15 collision latches; a register read never clears. RESMP-hidden missiles and comb-swallowed dots emit nothing and therefore collide with nothing. RESMP set hides and locks the missile to its player with no emission and no collision; on the 1-to-0 release the missile appears at the player's first pixel +4 (1x), +6 (2x) or +10 (4x). The all-clear power-on and reset latch state is policy. |

The model exercises P0/P1/playfield overlap, the normal, PFP and score
priority tiers, the per-half COLUP0/COLUP1 score colors, all fifteen collision
latches with the VBLANK and all-HBLANK gate and CXCLR-only clearing, midline register
changes, same-line RESP, live new/old GRP and ENABL latches, the full NUSIZ copy
and scale table, REFP reflection, missile and ball widths, the four-phase object
counter with its HBLANK pause and 159→0 wrap, the measured RESP/RESM/RESBL
reset offsets, and the early/late/deferred HMOVE comb, signed HMxx
displacement and HMCLR, plus visible-counter wrap, capture-independent
motion, and reset/replacement clearing. Format 1
restore deterministically seeds the new latch from GRP and the old latch from
the captured delayed byte unconditionally (Phase 47); formats 2-4 use the stored
latch. The new latch state is not serialized until format 4 in Phase 23.
The numeric RESP latency, early HBLANK reset phase, motion stepping,
the score-mode ball-versus-playfield order and the all-clear power-on collision
state are model policies. The open-bus read model is likewise deterministic
policy: a TIA read returns `(driven & mask) | (latch & ~mask)` from one shared
last-driven-bus latch seeded `$FF` at reset, so an undriven bit is the last
value the guest bus drove, not a measurement of silicon or of a particular
console or board. The late-HMOVE staircase
and the comb set/clear clocks are labeled policy, not hardware, and
visible-line HMOVE distortion is outside this model. HMOVE border behavior and
silicon propagation or serial-restrobe quirks are likewise unmodeled.
Full-frame images and other TIA revisions are not modeled. Missile and ball pixel rendering,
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

- Sub-cycle and two-arm reset landing are not modeled.
- The model does not implement serial-restrobe or serialiser merge delivery.
- The model does not model visible-line HMOVE distortion.
- RSYNC is not implemented.
- Collision gating is HBLANK-only: VBLANK D1 plus the whole 68- or 76-clock
  blank, not VBLANK alone.

The RESMP release offsets are a recorded source disagreement rather than a
model limit: the console-measured missingno case and the dbhq TIA facts sheet
give +4 (1x), +6 (2x) and +10 (4x), while 2k6 specifications give +3 at 1x. The
model follows the measured +4, and the disagreement is recorded, not tuned.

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

## Presentation policy

The 160x192 crop, the 68-clock HBLANK split and the blank override are
presentation policy, documented in
[`video-presentation.md`](video-presentation.md). They convert the raw
seven-bit code to host RGB and do not change machine timing. The machine still
emits a raw code for every color clock, including HBLANK, and the presented
palette is not a measured composite or CRT color.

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

### Power-on and reset policy

The R6532 RES clears the four I/O registers and disables the timer interrupt,
but the interval timer is not one of those registers and free-runs; the device
does not specify the reset value. The model chooses a deterministic power-on
state: INTIM reads `$FF`, the prescale is divide-by-64, the phase is 1, and the
timer runs. This deterministic power-on state is a model policy, not a claimed hardware value.
Any TIM1T/TIM8T/TIM64T/T1024T write overrides it exactly as the write path
specifies. The choice is recorded so a snapshot taken before any timer write is
deterministic and round-trips through the unchanged 562-byte wire.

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
| A12 = 0, A7 = 0 | TIA; reads decode A0–A3 and writes decode A0–A5, while A6 aliases. A read returns `(driven & mask) | (latch & ~mask)`: the collision registers `$00–$07` drive D7/D6 (CXBLPF drives D7 only), the input registers `$08–$0D` drive D7, and `$0E/$0F` drive nothing, so every undriven bit follows the shared last-driven-bus latch. INPT4 `$000C` D7 is live fire (`0` pressed, `1` released) while VBLANK D6 input latching is disabled; with latching enabled the unmodeled latched value keeps a high D7 and the low seven bits follow the latch. INPT0–INPT3 and INPT5 D7 = 1 is profile policy, not a paddle or P1 measurement. |
| A12 = 0, A7 = 1, A9 = 0 | RIOT RAM; A0–A6 select one of 128 bytes. Other address bits in this selected region mirror RAM. |
| A12 = 0, A7 = 1, A9 = 1 | RIOT I/O; reads decode A0–A2 (`address & 0x07`): cases 0–3 are SWCHA, SWACNT, SWCHB and SWBCNT, and cases 4/6 read INTIM while 5/7 read TIMINT, so every 3-bit read value is a register and no read fallback exists. Writes keep the wider A0–A3 decode: cases 0–3 are the port and direction registers, 4/6 load INTIM and 5/7 load TIMINT at divide-by-1/8/64/1024, and 8–15 remain the unmodeled write default. SWCHA reads Port A pin levels; this model uses external levels for inputs and the latch for output-configured, unconnected P1 bits, with no contention claim. SWCHB input-configured bits read the modeled pins, while output-configured Port B bits read the R6532 output register. Direction-register reads return DDR. SWCHA exposes active-low P0 right/left/down/up on D7-D4 and the unconnected P1 nibble high. SWCHB D0/D1 expose active-low guest Reset/Select; other switch lines are high under the profile policy. |

The RIOT write path keeps the wider A0–A3 decode, so a write at `$0288–$028F`
or `$0298–$029F` — and at their A8/A10/A11 aliases, which the decoder ignores —
decodes to an A3-set default and is dropped; it does not alias
the low register. This is a named decode limit: the read path selects registers
by A0–A2 and the write path is expected to as well, but the current tree keeps
the wider write decode pending a readable R6532 write-select source. The
`$0294–$0297` timer loads are unaffected because they map to the same cases
under either mask. No test covers a write in the dropped range.

The RAM alias pair `$0080+i` / `$0880+i` changes A11 while preserving A12=0,
A7=1, A9=0 and A0-A6=`i`; Table 4-1 and the selected motherboard schematic
show those chip-select connections, and the decoder ignores A11 in this RIOT
RAM region. The alias guest exercises each `i` from 0 through 127 and observes
readback through the public RAM-copy API.

The CPU oracle checks a TIA write through `$0049` as the `$09` register alias
(A6 differs), a separate TIA read at `$004F`, RIOT RAM `$0080/$0180` mirrors,
and reset-vector cartridge reads from `$FFFC/$FFFD` after 13-bit masking. The
address predicates are documented chip-select connections; the undriven read
bits come from the deterministic last-driven-bus latch, which is an emulator
policy, not a claim about all open-bus bits and not a measurement of console or
board variance.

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
pressed fire drives D7 low and the low seven bits follow the bus latch (here
`$00`). The RIOT RAM mirror probe reads `$0880`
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

### Open-bus read model: deterministic last-driven policy and named limits

The model implements one shared last-driven-bus latch, seeded `$FF` at reset.
Format 6 serializes it at offset 561 and applies the stored byte on restore;
every legacy (format 1–5) restore seeds `$FF`. Each guest read stores the value the
access places on the bus and each guest write stores the written value, so an
unmodeled read is idempotent. A TIA read decodes A0–A3 and returns
`(driven & mask) | (latch & ~mask)` from a static 16-entry driven-mask table;
the collision registers drive D7/D6, the input registers drive D7, and
`$0E/$0F` drive nothing. This is deterministic policy, not measured silicon:
the real 2600 data bus is open or floating at an undriven bit, so the value
depends on prior bus activity and on console and board variance. The `$FF`
seed and the per-register masks are the model's chosen values, not a claim
about any particular machine.

CXBLPF (`$06`) drives D7 only, so its D6 is undriven and follows the latch.
The non-vacuous control is `LDA $46`: with D6 undriven the read returns `$46`,
whereas a D6-driven-zero model would return `$06`. The INPT registers drive D7
only; Stella and Gopher2600 drive D7 and D6 for the input registers, and this
D7-only choice is a labeled disagreement with those implementations. INPT0–INPT3
and INPT5 D7 = 1 is profile policy, not a paddle or P1 measurement. With VBLANK
D6 input latching enabled, the latched input value is unmodeled and the read
keeps a high D7 with the low seven bits following the latch.

Three authored input sites read INPT4. `beacon_relay.asm` and `f8game.asm` use
`BIT INPT4` and branch only on N (bit 7); `2048.asm` uses `LDA INPT4` and
branches only on N. `BIT` sets V from bit 6 of the read value, which under this
model is the latch's bit 6 (the `$0C` operand's bit 6 is 0), so V clears where
the retired `$FF` constant set it. No authored site branches on V, and the
fixtures contain no BVS or BVC, so the flag change is inert for these guests;
the Beacon Relay F4/F6 and F8 lanes are re-run as the cross-check.

Three related limits are named, not silently modeled:

- The RIOT A3 interrupt-flag qualifier side effect is not modeled. On real
  hardware the timer-flag read depends on address bit A3; this model decodes
  reads by A0–A2 only and does not apply that qualifier, so `$0286/$0287` read
  INTIM/TIMINT without it.
- WSYNC-halted cycles that skip repeated reads are outside the latch model, so
  a snapshot cut taken mid-hold does not capture a skipped access. The split-call
  equality lane covers non-halted cycles only.
- TIA analog behavior, capacitance, per-bit timing, paddle input and seeded
  random undriven bits remain outside this model.

The Phase 54 opt-in unmodelled-I/O counter is a test-only instrument, not a
behavior change. It counts two reachable fallback sites: the TIA no-register
read at `$E`/`$F` (a read whose driven mask is zero) as
`tia_no_register_reads`, and the RIOT unmodeled write default at `$0288–$028F`
and its aliases (the write decode keeps the wider A0–A3 mask) as
`riot_unmodeled_writes`. The RIOT read path has no fallback because reads
decode `address & 0x07` exhaustively, and the bus `default` is unreachable, so
neither is a counter site. The counters are per-machine, compiled only into the
test cores behind `TWX_ENABLE_IO_COUNTERS`, never serialized, and they change no
A/V sample, snapshot byte or work-ratchet value.

No board or profile gap exists: no member of the diagnosed group requires a new
cartridge board or television profile. The read model is an evidenced fidelity
improvement, not a board or profile gap. This record carries counts and classes
only.

## Banked cartridge hotspot access semantics

The F-series boards (F8, F6, F4 and their SuperChip variants; see
[Cartridge boards](native-api.md#cartridge-boards))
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

### SuperChip RAM

F8SC, F6SC and F4SC use the corresponding F-series hotspots and add one
shared, unbanked 128-byte RAM array. After 13-bit address folding, the
cartridge window `$1000–$10FF` shadows ROM in every bank. Writes to
`$1000–$107F` store at `address & $7F`; reads from `$1080–$10FF` return that
same RAM. A write to the read port is ignored by RAM. A read from the write
port stores **and returns the pre-access shared bus latch**; it is destructive,
not a ROM fallback. The access then updates the latch like any other read or
write. CPU accesses, including dummy and read-modify-write cycles, occur in
their normal bus order and can exercise these effects through aliases.

Create and fresh load zero cartridge RAM; reset preserves it while selecting the
F-series starting bank. Successful replacement clears the new cartridge RAM.
A valid matching current snapshot restores RAM and selectors atomically;
refused replacement or restore preserves the prior machine. Formats 1–7 cannot
represent a SuperChip identity. These lifecycle and wrong-port rules are
deterministic project policies, not physical power-on or electrical
measurements. The [Horton mirror](https://atariage.com/2600/programming/bankswitch_sizes.txt)
describes separate ports and 128 bytes; the cited [Stella implementation](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartEnhanced.cxx)
models unwanted writes. Authored guest and direct-port probes distinguish the
selected behavior from bank-local RAM, ROM fallback and non-destructive reads;
they do not prove SARA recovery timing, physical latch values, or execution
from cartridge RAM.

### E0 sliced banking

E0 uses an 8192-byte image divided into eight 1 KiB banks and four 1 KiB
windows. Three selectors independently choose banks 0–7 for the first three
windows; the fourth is fixed at bank 7, including the reset vectors. Load and
reset select 4/5/6 for the first three windows. After 13-bit folding, reads
and writes at `$1FE0–$1FE7`, `$1FE8–$1FEF`, and `$1FF0–$1FF7` select the
low three address bits for windows 0, 1 and 2 respectively. Aliases act the
same way; adjacent `$1FF8` does not select a bank. A switching read completes
the access and returns the fixed-window ROM byte, while a switching write
completes with its driven bus value. Fetches, dummy accesses and RMW cycles
participate in the same CPU bus order. A successful matching snapshot restore
recovers all three selectors; refused restore and replacement preserve the
prior machine, and a successful replacement starts the selected new board.

[Stella's E0 implementation](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartE0.cxx)
and [REFORGE's mapper discussion](https://www.portthepast.com/reforge/research/atari2600/)
describe the sliced geometry; Stella also offers random and 4/5/6 startup.
Indeterminate and 7/7/7 startup remain plausible alternatives. The modified
Horton mirror's prose ends the third range at `$1FF8`, while its mapper key
ends at `$1FF7`; the original was unavailable for comparison. Choosing 4/5/6,
the `$1FF7` endpoint and the fixed-slice read result is project policy, not a
settled electrical latch timing claim. The authored guest and direct matrix
test selector independence, all eight banks, both access directions, aliases,
neighbors and cycle results. These comparisons and probes do not establish
physical hardware behavior or broad cartridge compatibility. The full evidence,
competing models and limitations are in [cartridge board design](cartridge-board-design.md).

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
