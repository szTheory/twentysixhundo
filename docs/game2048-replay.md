# Static NTSC 2048 replay

This is a source prediction for the admitted corrected 2 KiB image, before
installed emulator replay. It uses the pinned [2048 source revision
35de3c1b3b7bc4c3aadc8cf7fe630050a6984761](https://github.com/chesterbr/2048-2600/tree/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761),
the correction and original startup in [`2048.asm`](../tests/fixtures/game2048/2048.asm),
and the reproduced DASM listing. Rights remain in
[`NOTICE.md`](../tests/fixtures/game2048/NOTICE.md); artifact identities are in
[`admission.cmake`](../tests/fixtures/game2048/admission.cmake) and
[`PROVENANCE.md`](../tests/fixtures/PROVENANCE.md#static-gameplay-replay-and-rules-oracle).
No new ROM bytes are embedded here. No emulator output supplies expectations.

## Clock convention and model boundary

Clocks are absolute guest color clocks (CC) after native reset, with 3 CC per
CPU tick and 228 CC per scanline. An instruction-entry boundary means its
predecessor has completed; the next opcode fetch is the next CPU tick. A
WSYNC release instead permits the next opcode fetch on that h=0 tick itself.
An N-cycle path starting with an h=0 fetch completes at `3*(N-1) CC`.

These calculations use the qualified scheduling policy: TIA advances before
CPU, WSYNC holds reads until h=0, and a RIOT load first decrements on the next
CPU tick. See [`hardware-timing.md`](hardware-timing.md) for the model and its
public hardware references. The timer/observer policies and digital replay do
not establish silicon accuracy. Endpoint conventions are explicit; there is
no arbitrary timing margin.

For a TIM64T value N written at T, INTIM first equals zero at
`Z = T + (1+(N-1)*64)*3`; zero lasts 64 CPU ticks before underflow. Both
source wait loops use absolute LDA4 and taken BNE3, without a branch page
crossing. Once waiting before Z, the first zero read lies in `[Z,Z+18]`.
The untaken branch2 and STA WSYNC3 write at `[Z+15,Z+33]`. Rounding these
endpoints to the following h=0 proves a unique release below. The header's
nominal `N*64*3` timer constants are not zero-read timestamps.

## Listing path derivation

The baseline image/listing hashes remain
`eab50b6c4376868884a22399a32ffab0c676740c7a7efce1655240a44759bb97` /
`a4613d14507a3aab54adacc432bd2f3c426186a42b83044cf033012282e2a8f6`.
The static checker counts emitted opcode/addressing costs for explicit finite
paths, applies branch page penalties, expands loops algebraically and rounds
between-WSYNC instruction costs to scanlines. It does not execute registers or
memory, link the core, or invoke an emulator.

| Source/listing path | CPU cycles / line arithmetic | Result |
|---|---|---|
| Known reset prefix to StartFrame `$F99C` | 1813 CPU cycles | 5439 CC, h195 |
| Four initial WSYNC releases | first write after8 cycles, then three lines | last release6156 CC |
| `$F9AC..$F9B9`, Color setup | LDX2+LDA2+BIT4+taken BNE3+LDA abs,X4+STA abs4=19 | timer write6210 CC |
| `$F9BC..$FA16`, early Fire | 47 cycles after timer write; LastSWCHB starts zero so first compare is unequal | INPT4 read6351 CC |
| `$FA18..$FA2C`, Fire restart | BPL3+LDA3+CMP2+BEQ3+STX3+JMP3=17 | StartNewGame entry6402 CC |
| `$F96A..$F99A`, one-player new game | setup10+4*(LDY2+4*11-1)+(4*7-1)+score-select13+(3*9-1)+tail17=273 | nested StartFrame7221 CC, h153 |
| Nested sync and setup | final release7980, then19-cycle setup with h=0 fetch | timer write8034 CC |
| VBlank zero wait | Z=16293, WSYNC writes[16308,16326] | release16416 CC |

Fire is pressed during `[6200,6400)`, bracketing the exact6351 read, and released
before the nested early read. It skips the title's SWCHA poll and re-enters
StartFrame through StartNewGame's **fall-through**. The withdrawn F0..F27 sketch
is not an authority.

### Visible kernel

Source comments describe intended lines; emitted cycles determine actual lines:

| Segment | Listing anchors / proof | Lines |
|---|---|---:|
| Top space | `$FB72..$FB79`, 36-loop plus final WSYNC | 37 |
| Each score: initial setup | `$FB7B..$FBD0`, three short synchronized paths | 3 |
| Each score: pointer setup | `$FBFE..$FC25`, taken BPL crosses FC→FB:66cycles, final64. P0/P1 prefix32/49, then STA3:231/248cycles; ceil(/76) | 4 |
| Each score: glyph rows | `$FC35..$FC5B`, repeat61+14=75cycles; digits+Y stay within F8 | 5 |
| Each score: cleanup | final row60+`$FC5D..$FC67`17=77; write at h=0 waits another line | 2 |
| Grid setup | `$FC70..$FCAE`, four synchronized short paths | 4 |
| Each grid row | four pointer lines + two color lines + eleven row lines + final WSYNC | 18 |
| Grid between rows / bottom | three waits between each of three row pairs; bottom loop five | 14 |
| Bottom space | `$FDA0..$FDA5`, 36-loop | 36 |
| **Total** | `37+2*14+(4+4*18+9+5)+36` | **191** |

Unmerged tile-pointer work is65cycles; a merged tile adds4. The limiting
inter-row JMP3+LDA2+LDY2 prefix totals76 and still fits one line. The color
path is128..132cycles, hence two lines. First-row work including the nine-step
delay is70cycles; later row intervals are73. Indirect-Y reads do not cross a
page for these values (tile exponents0/1/2, animation0..11, BCD digits0/4).

After the last bottom WSYNC releases, DEX2+BNE2+VBLANK setup5+timer setup19+
absolute SWCHA4 total32cycles; the read is at h93:
`G0 = 16416+191*228+93 = 60057 CC`.

### Deadlines and recurrence

Reaching the wait loops before zero is essential. This replay has at most two
occupied cells and one merge. These bounds count mutually exclusive work
together where convenient:

| Work before wait | Conservative CPU cycles |
|---|---:|
| VBlank: clear/spawn80, switches/fire50, animation prefix50, nineteen score iterations at22 plus sole merge extra80, remaining party/gameover/config100 | 778 < zero deadline2753 |
| Overscan: joystick60, shift setup50, nineteen candidate checks/advances at40, at most two tile pushes each with setup10 + four probes at29 + three transfers at37 + merge19, noise30 | 1412 < zero deadline2177 |

The outer shift loop visits offsets5..23 once, pushing toward already visited
cells; each original tile is picked once and travels at most three cells plus
one stopping probe. Score processing includes the internal sentinels. GameOver
finds the first cell empty; celebration stays inactive. These bounds do not
qualify arbitrary full boards or scenario helpers.

G0's overscan timer write is60045. Its zero begins66576; WSYNC writes in
[66591,66609] release66804. JMP StartFrame fetches at h=0 and completes66810,
**h6**, not h0. Its four waits put the next VBlank timer at67770. These phases
repeat, proving `poll(Gn)=60057+n*59736 CC`, for0≤n≤26 (262lines/frame).

There is no cumulative uncertainty: both zero-read bounds round to the same
release each time. Header START/END bounds coincide. Inputs change at adjacent
poll midpoints: Right `[89925,149661)`, Up `[866493,926229)`, otherwise neutral.
Color is selected, Reset/Select and P1 Fire inactive. A snapshot applied at CC K
is available for subsequent reads; no input edge coincides with a read.
State checkpoints must follow processing: `poll+4236 CC` bounds the1412-cycle
late-work budget and precedes the next frame. Pixel checkpoints need their own
following render interval in the installed consumer.

## Fixed source checkpoints

Playable offsets are `5+5*row+column`; thirteen sentinels stay `$7F`. The board
below is after late processing; unlisted playable cells are empty. Cell2 is
exponent1, Cell4 exponent2, and `$82` a temporarily marked Cell4.

| Poll/event | Absolute read CC | Input | RNG before→after | Spawn | Board | State / animation | P0 / P1 BCD |
|---|---:|---|---|---|---|---|---|
| Title Fire | 6351 | Fire | 0→1 | none | replaced on restart | Title→AddingRandomTile | 000000 /000000 |
| G0 | 60057 | Neutral | 1→2 | relative1→offset6, Cell2 | 6:1 | WaitingJoyPress /11 | 000000 /000000 |
| G1 | 119793 | Right | 2→3 | none | 8:1 | ShowingMerged /11 | 000000 /000000 |
| G2..G12 | formula above | Neutral | 3→14 | none | 8:1 | ShowingMerged→AddingRandomTile /10→0 | 000000 /000000 |
| G13 | 836625 | Neutral | 14→15 | wall14→relative18→offset23, Cell2 | 8:1,23:1 | WaitingJoyPress /11 | 000000 /000000 |
| G14 | 896361 | Up | 15→16 | none | 8:$82 | ShowingMerged /11 | 000000 /000000 |
| G15..G25 | formula above | Neutral | 16→27 | none | 8:2 after score commit | ShowingMerged→AddingRandomTile /10→0 | 000004 /000000 at G25 |
| G26 | 1613193 | Neutral | 27→28 | relative11→offset16, Cell2 | 8:2,16:1 | WaitingJoyPress /11 | 000004 /000000 |

Right moves the first tile to offset8; eleven animation decrements finish at
G12. G13 spawns using counter14 and accepts neutral release. Up at G14 merges
the equal tiles; eleven decrements commit the source three-byte BCD score at
G25, before the G26 spawn. The independent line-compaction oracle and literal
vectors check this sequence plus empty/no-op behavior, all directions, merge
markers, release gating, spawn retry/remapping/threshold/wrap, animation
boundaries and valid six-digit BCD wrap. Normal scoring remains separate from
later guest-seeded **2048 celebration** (continued play) and **no-move
GameOverFX/GameOver** cases.

## Restart bounds

Native reset establishes a new zero-clock epoch and cleared machine state;
with baseline image and neutral input the StartFrame prefix is again5439 CC.
Guest Reset/Select use `$F9FA..$FA2C`, preserving machine time and RNG. During
this sparse baseline route, a newly held switch reaches an early sample within
one59736-CC frame plus the778-cycle early-work envelope. Another350cycles
bounds switch branching and new-game initialization (two-player clearing is
below300), so completion is within `59736+(778+350)*3 = 63120 CC` of assertion.
LastSWCHB suppresses repeats until release; a pulse must reach the sample.
One-player Reset preserves P1 high score; Select toggles mode and may clear both
scores. Neither path may reuse the native RNG/prefix epoch. Scenario helper
timing is separately owned and is not established by this baseline proof.

## Installed picture and sound expectations

The installed replay uses only public API calls, the exact admitted baseline,
and fixed input/checkpoint splits. Its independent rules oracle checks all29
table bytes, RNG, state, animation and both three-byte BCD scores after every
G0..G26 poll. Six-digit score glyphs and all16 cells are sampled in render
intervals G0, G2, G14, G25 and G26; these show the initial spawn, movement,
second spawn, scored merge and final spawn. G25's score has become000004.

Literal rows come from the pinned [graphics.asm Tiles and Digits](https://github.com/chesterbr/2048-2600/blob/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761/graphics.asm),
with the same [fixture rights notice](../tests/fixtures/game2048/NOTICE.md).
They are stored bottom-first; the kernel decrements Y. From each visible
release `16416+G*59736`, the37-line top space,3 setup lines,4 pointer lines and
first glyph WSYNC put P0 score rows on lines45..49. Two cleanup lines and4
grid setup lines,4 tile pointer lines,2 color lines and first row WSYNC put
the first tile row on lines62..72. Subsequent rows start21 lines apart.

Grid RESP stores are at h111/129. The qualified5-clock visible latency and
HMP `$F0/$10` place normal-width players at h117/133; NUSIZ2 copies follow
at h149/165. GRP0 is overwritten at h123, so the first cell's last two pixels
are deliberately excluded, as the source warns. Score RESP h114/123 with
HMP `$E0/$F0` puts six NUSIZ3 digit starts at h121/129/137/145/153/161.
GRP0/GRP1 cross-load and VDELP choose the successive source glyphs. The checks
exercise every bit of all six digits and multiple normal/copy tile positions.

GridPF0/1/2 are `$00/$01/$99`; reflection selects playfield at h[112,120),
[128,136),[144,152),[160,168),[176,184). **The source's `lda GridColor` is
zero-page `A5 04`, without an immediate marker.** It reads TIA `$04`, where
CXM0FB drives no bits (no missile is enabled and CXCLR is never written), so
the shared last-driven-bus latch supplies the returned byte `$04`; COLUPF
stores `$04`, and the documented `twx_tia_color` right shift gives palette
index 2 (RGB64/64/64). Zero player bits therefore expose that playfield or
black background; set bits win with raw tile colors0/12/20. The returned byte
and palette index are derived from the decode rule and the pinned source; an
emulator run is only a cross-check. The cartridge remains unchanged.

For audio, TurnNoiseSetup's Right path takes817CPU cycles from the SWCHA
read to AUDC0: prefix89 + outer checks240 + advances321 + push149 + noise18.
The Up path takes932: prefix75 + checks245 + advances321 + first push39 +
merging push233 + noise19. AUDF0 follows5 cycles later;90 masks to26. Under
the documented 456-tick epoch, AUDC/AUDF latch at the next A phase (color
clocks0/72) while AUDV takes effect immediately, and the documented poly4 and
poly9 recurrences run from the zero start. The installed consumer replays the
authored write clocks through the independent `tia_audio_model`; no expected
sample is emulator output.

G2..G12 and G15..G25 each write AUDV0 after63CPU cycles from the VBlank timer:
VBLANK5 + no-spawn8 + RNG5 + switches15 + released fire13 (INPT4/INPT5 are
zero-page loads) + animation17. Thus the write is `visibleRelease-8193CC`, and
the immediate-AUDV order makes the new level visible at that clock. Every
captured audio sample, including volume edges and muted tails, is checked;
channel1 remains silent. The assertions cover6600 tile pixels,1200 digit
pixels and five complete191-line visibility masks. Initial VSYNC pulses are
[5454,5940) and [7236,7764), independently following the two StartFrame phases
above.

## Automated evidence and limitations

Run the canonical check from the repository root with the explicit admitted
local archive:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/check.cmake
cmake -P tests/game2048_oracle_check.cmake
```

The canonical `game2048_replay_static` lane consumes the baseline admission
report, listing, DASM executable, and provenance that the same check already
verified. It does not provision another tool or assemble the title a second
time. The static driver checks finite instruction paths, timer deadlines/phases,
every header poll and input edge, then mutates header window/counter values and
requires the intended rejections. A standalone repro can still run
`cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/verify-game2048-replay.cmake`;
that separate command creates its own tool and listing. The C17 rules driver
uses bounded children and accepts each wrong-board/spawn/score control only
when it exits with the expected mismatch status and marker. Neither static
check executes the emulator.

The earlier checker reproduced coarse constants and passed despite omitted
switch/branch/loop and multi-line costs. That self-consistency was insufficient
evidence. The replacement counts emitted paths and synchronization phases;
installed gameplay now supplies a separate public-API challenge. Any mismatch must
challenge the proof or implementation without taking successful emulator output
as new expected clocks or semantic states.
