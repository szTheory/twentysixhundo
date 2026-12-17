# NTSC 2048 local qualification

This record describes the admitted native 0.2.0 package and the local checks
for its bounded digital picture, sound, and 2048 behavior. It does not declare
a release, stable ABI, full-chip emulation, or physical Atari compatibility. This record was taken against the 0.2.0 package; the package is now 0.3.0 with API layout 1 unchanged, and the canonical check reruns these lanes against the current package.

## Admitted artifacts and scope

The baseline is the corrected, unbanked 2 KiB 2048 image at public source
revision [`35de3c1`](https://github.com/chesterbr/2048-2600/tree/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761).
Its generated image SHA-256 is
`eab50b6c4376868884a22399a32ffab0c676740c7a7efce1655240a44759bb97`; the
admitted DASM listing is `a4613d14507a3aab54adacc432bd2f3c426186a42b83044cf033012282e2a8f6`.
The local DASM 2.20.18 source archive is pinned to commit
`e629d260b92dd8d2b5c2ff11cbbc6265ebb46946` and SHA-256
`7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`.
The canonical command requires that explicit local archive and performs no
download.

The [fixture notice](../tests/fixtures/game2048/NOTICE.md) records the source
attribution and fixture-specific rights. The [provenance index](../tests/fixtures/PROVENANCE.md)
lists current diagnostic micro-guest source/image hashes, generated scenario
identities, static oracle identities, and the distinct historical input row.
No unlisted ROM, artwork, firmware, or save artifact is part of this record.

## Digital behavior exercised

- Public Color capture returns the raw seven-bit TIA winning color code and
  independent HBLANK/VBLANK/VSYNC flags on exact guest color-clock budgets.
  HBLANK is h=0..67; picture clocks are h=68..227. Audio exposes two digital
  channel levels. The API produces neither RGB pixels nor a complete frame.
- The bounded Color compositor checks selected PF0/PF1/PF2 bit order, repeated
  or reflected PF halves, four-clock cells, GRP player pixels and delayed
  latches, NUSIZ 0/2/3 copies, default P0>P1>PF>background priority, visible
  RESP latency, early HBLANK reset, and source-used early HMOVE stepping.
  `docs/hardware-timing.md` records which numerical edges are emulator policy.
- The deterministic audio model follows the documented 456-tick horizontal
  epoch (A at color clocks 0/72, B at 32/144) and the documented poly4/poly9
  recurrence for all sixteen AUDC controls from the zero start. AUDC and AUDF
  latch at the next A phase while AUDV takes effect immediately; mode 0 is
  silent at any volume and volume 0 mutes any mode. The installed 2048 lanes
  replay the authored register-write schedule through the independent
  `tia_audio_model`, so no expected sample is captured emulator output.
- The static 2048 replay derives inputs from the original source and admitted
  listing: first SWCHA poll at 60,057 color clocks, then every 59,736 clocks.
  Inputs are placed between reads. The installed consumer checks source-derived
  board, BCD score, animation, RNG, glyph, raw-pixel and raw-audio checkpoints
  through the normal Right/Up/neutral schedule. It reaches score `000004` and
  remains distinct from terminal-state tests.
- The `2048-attained` scenario image is
  `6953dfafb2ed0626e6c09298c344b4df995ec2daa19a01f1207355ddb0c09457`; the
  `no-moves` scenario image is
  `e13753eefc3b15ff55302af3f494ea0b116ed4b62e5c2c2fd97d1f4ae4e6b5c2`.
  Source-derived helpers seed a merge and a terminal board once per native
  boot. Original guest routines execute celebration, score, move detection,
  and game-over behavior. They are independent from the natural replay.
- A generated duplicate 4 KiB image used for a profile discriminator has SHA-256
  `6be5beb30518e3bed3060bc6f7ec4d78aac59105deae84d0947e59622d6bc5cf`. It is
  an explicitly labeled test transform of the admitted baseline, not another
  title or a broader board-compatibility claim.

The static listing and source-rules checks are independent of the emulator.
Canonical `game2048_replay_static` consumes the already admitted listing, tool,
and report instead of provisioning or assembling them again. Reports are parsed
as bounded data with complete finite schemas; malformed or executable metadata,
forged identities, missing/changed artifacts, and path disagreements are rejected
by mandatory controls whose harmless marker canaries must remain unchanged.
The standalone explicit-archive replay also passed after this repair and remains
available for a separate reproduction. The C17 rules
oracle checks fixed source vectors and requires each wrong-board/spawn/score
control to exit with its expected mismatch status and marker.

## Canonical acceptance

Run both fresh modes with:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake
```

`scripts/qualify.cmake` runs the same explicit-archive canonical pipeline first
with regular flags and then with ASan+UBSan. It captures separate transcripts
under `build/qualification-<run-id>/regular.log` and
`build/qualification-<run-id>/asan-ubsan.log`. Each run provisions one pinned
DASM tool, admits one baseline, derives the two scenario images from those
inputs, builds and tests the core, relocates the installed package, stages the
consumer sources and fixture images once, removes original staging paths, then
builds and tests the external consumer. CTest registration, skip/disable state,
pass lines, and the required semantic and harness controls are audited.

The installed compile and link metadata is checked for all three consumer
executables. Sanitizer mode requires compile and link instrumentation on each
executable, while the installed package export must contain neither source
paths nor sanitizer flags. The current inventory retains all 30 predecessor
core lanes and 15 predecessor consumer lanes. The inventory at the time of that
record required 36 core and 20 installed-consumer lanes; the current inventory
is 131 core and 68 installed-consumer lanes (82 consumer and host lanes with the
host), recorded in the [local qualification record](qualification.md).

The explicit full-host flag adds mandatory SDL3 lanes (13 at that record, 14 now) to that same
external consumer build. The current [installed host qualification](sdl3-qualification.md)
records its fresh full pair, exact artifact/source identities, target audits and
remaining independent review questions. Without the flag this driver still
provides the SDL-free native qualification (36/20 at that record, 131/68 now).

### Historical Phase 5 paired result

On 2026-11-11, after the replay metadata and profile-description repairs, the
paired regular and ASan+UBSan runs both completed from fresh build directories.
The following artifacts and timings supersede the earlier pre-repair receipt.
Timings below are stage elapsed seconds from the canonical
driver; they are qualification-pipeline cost, not emulator performance
measurements. Both runs passed 36/36 required core tests and 20/20 relocated
consumer tests, including the static replay reuse, independent rules oracle,
compositor and controls, audio, natural replay, seeded scenarios, and lifecycle
lanes. Both ran pinned offline DASM provisioning and the adversarial controls,
including data-only replay metadata rejection and the installed Color winning
compositor-code/observer descriptor assertion. No ABI or package version changed.

| Mode | Result | Toolchain / host | Core library SHA-256 |
|---|---|---|---|
| Regular | Passed; 36/36 core, 20/20 consumer | CMake/CTest 4.4.3, AppleClang 21.0.0.21000101, Darwin/arm64 | `a213f6a4ebbf1eed070597f61b5bf693c75aed6c9ae9cfb916f6024f946278c9` |
| ASan+UBSan | Passed; 36/36 core, 20/20 consumer | CMake/CTest 4.4.3, AppleClang 21.0.0.21000101, Darwin/arm64 | `9756243deb4f91b9e45b77146c98510c76ca7df62cc280e612006aa644b40e56` |

The installed consumer artifacts are, in order, `twx_installed_consumer`,
`twx_game2048_consumer`, and `twx_game2048_play`:

- Regular SHA-256: `a38b4ab7dabc1ac9860c622dd779a8204edc18c37a2723ef6fb808e1cd07054e`,
  `b8608002b9fa6ad26675d1b062b546dab42557da9d72ecf5dc941a6a501190fd`,
  `9840e24e7a8f8c413710151235e0aa94e4fc30b9774756ffdde833298284bd6e`.
- ASan+UBSan SHA-256: `ee3a12c23d500afb2ba57efafbe525b80e2fb2cbf1d55a7366587e4067ba113f`,
  `598bb9158187fd262417cf59463edc18850316b7f6fee250b0948ec2d5fbd94c`,
  `82c4a36325ffd0494e49d2b3e467f20732626941c18696ffcd69588e242592a6`.

| Measured stage (seconds) | Regular | ASan+UBSan |
|---|---:|---:|
| Fresh DASM provisioning and adversarial controls | 1.226 | 1.445 |
| Baseline content admission | 1.751 | 0.339 |
| Finite scenario admission | 0.121 | 0.153 |
| Core configure | 0.394 | 0.763 |
| Core build | 3.426 | 6.202 |
| Core CTest | 6.483 | 10.764 |
| Install and relocation | 0.036 | 0.031 |
| External consumer configure | 0.457 | 0.549 |
| External consumer build | 0.974 | 1.123 |
| Consumer CTest | 4.071 | 8.182 |
| Full canonical run | 19.735 | 30.273 |

The driver recorded source base `64801953a8c1f16f721fc7586ba6ee76c98fccd7` with
the profile-description repair applied, and
SHA-256 identities for its build and driver inputs in the retained transcripts.
The exact inventory, result-classifier, consumer wiring, replay verifier and
oracle-runner source hashes, plus the tested profile/installed-consumer source
hashes, are recorded in the [fixture provenance index](../tests/fixtures/PROVENANCE.md).
The transcript pair is retained under
`build/qualification-<run-id>/{regular.log,asan-ubsan.log}`. Paths in this
document are repository-relative and contain no local run locator.
Each mode retained one canonical tool provisioning and one baseline admission
(two clean assemblies for reproducibility). Static reuse plus all metadata
controls took under half a second per mode. The measured remaining cost is in
core builds/tests and consumer tests; no additional cache, lane, or dependency
was added to this repair.

## Limits and public sources

The selected digital model follows the historical [Atari Stella Programmer's
Guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
for the 228-clock line, 68/160 blank/picture split and documented registers;
the [TIA hardware manual](https://web.atari.org/stellaes.pdf) for register and
counter organization; the [Rockwell R6532 data
sheet](https://www.retrodocs.fr/wp-content/uploads/pdf/Rockwell-R6532.pdf) for
timer behavior; the [MOS MCS6500 programming
manual](https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf)
for the selected CPU semantics; and the published [Atari 2600 polynomial
formulas](https://www.astro.physik.uni-potsdam.de/~mwendt/2600scene/specs.html)
for recurrence form. These are public source observations, not a physical
measurement of this emulator.

The W+5 RESP timing, x3 HBLANK reset, four-clock HMOVE stepping, observer
threshold details, audio seed/reference phase, unsupported TIA read value, and
digital audio edge policy are bounded model choices. Late HMOVE and border
behavior, other TIA revisions, full CPU/TIA/RIOT/cartridge coverage, analog
color/audio, real-time output, physical consoles, minimum
CMake, Linux/Windows toolchains, and remote CI remain untested or unclaimed.
Digital RGB conversion and hidden dummy presentation now have the separate
host evidence linked above; they do not establish physical display quality.
