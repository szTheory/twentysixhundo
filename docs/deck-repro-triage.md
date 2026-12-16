# twentysixhundo Deck repro triage

This record classifies the carried Steam Deck repros through the libretro path.
It names titles, mapper values and byte extents only; no commercial content is
committed, copied into a fixture or redistributed. The owner runs each title on
the Deck; this record holds the derived determinations and the exact owner steps
until an owner-observed capture confirms them.

## Evidence classes

Every claim in this record carries exactly one class:

- **owner-observed** - a Deck log or capture the owner supplies. This class is
  used only after the owner reports a run.
- **measured** - a headless lane or harness run in this repository, reproducible
  from the recorded commit.
- **derived** - inferred from code and documented TIA/cartridge behavior.

A derived claim is never presented as observed. A mapper determination stays
derived, pending owner confirmation, until an owner-observed run matches it; it
then becomes owner-observed, confirmed.

## Owner Deck human-check

This is the one human step. Install the published core and `twx_libretro.info`
together per `docs/libretro-hands-on.md`, then for each title open RetroArch
Quick Menu -> Core Options, set `twx_mapper` to the value below, launch the
title, and report only these path-free fields. Do not send a ROM file, a content
capture, a private machine path, or any title beyond these four.

| Title | Selected `twx_mapper` | Report |
|---|---|---|
| Beamrider | `f8-8k` | File byte size, whether it loads, whether it plays, any refusal text |
| Space Invaders | `unbanked-4k` | File byte size, whether it loads, whether it plays, any refusal text |
| Ms. Pac-Man | `f8-8k` | Whether it loads, whether and when audio stops, any path-free RetroArch log line |
| Missile Command | `unbanked-4k` | Whether it loads, and the rendering, audio or pacing symptom (or none) |

Quit through RetroArch's normal path per `docs/libretro-hands-on.md`. The owner
observation supplies the symptom only: it does not by itself name the Ms. Pac-Man
AUDC control, and it does not upgrade a derived mapper to owner-observed until
the reported run matches the documented mapper and byte extent. A refusal whose
text names the expected byte extent is itself evidence of a wrong mapper or a
wrong dump.

## Owner-observed Deck harness run (v0.8.0-preview.1)

These are automated harness results from the published prerelease, reported by
the owner. They are owner-observed and do not establish physical playability,
perceived audio or perceived pacing.

| Title | Mapper | Result | Control |
|---|---|---|---|
| Beamrider | `f8-8k` | Admitted; presentation refused on harness call 1 | Wrong-mapper control refused with a path-free size diagnostic |
| Space Invaders | `unbanked-4k` | Admitted; presentation refused on harness call 31 | Wrong-mapper control refused with a path-free size diagnostic |
| Ms. Pac-Man (PAL) | `f8-8k` | Nonzero audio through call 306, then "guest stopped" on call 309; the no-input run stopped on call 277 without nonzero audio | Adapter result does not establish the fault domain or the AUDC value |
| Missile Command | `unbanked-4k` | Stopped on call 32 after scripted Reset; the no-input run completed all 3,600 calls without a stop or nonzero audio | The scripted Reset transition is the repro |

Diagnosis rule for this run: the private replay and instrumented first fault
pinned the audio stops to control 5 and control 2 at volume 0, so the `$0D`
hypothesis is retired. Physical playability and perceived audio or pacing remain
unverified.

### Local replay result (private carts, workstation)

A private replay advanced the staged cartridges in the adapter's per-call shape
(4096-clock chunks until a frame boundary or the 228x320 bound) and attached
`twx_diagnostics`. It reproduces the receipts exactly: Beamrider stops on call 1
with zero boundaries, Space Invaders on call 31 with 30 boundaries, Ms. Pac-Man
on call 277 with no input, and Missile Command on call 32 with the scripted
Reset at calls 31-35 while the no-input control completes.

| Title | Stop | First fault | Audio control at stop |
|---|---|---|---|
| Beamrider | call 1, zero VSYNC | none (budget) | — |
| Space Invaders | call 31, 30 frames then no VSYNC | none (budget) | — |
| Ms. Pac-Man | call 277 (no input) | `pc=$F0D1`, `opcode=$85`, AUDIO/FETCH | `control=5`, `volume=0` |
| Missile Command | call 32 after Reset | `pc=$F66A`, `opcode=$C9`, AUDIO/EXECUTE | `control=2`, `volume=0` |

The two audio stops are unsupported AUDC modes **at volume 0**. The core's stop
branch fires whenever the control is outside {0,1,4,8} even when the volume is
zero (`src/tia.c:567-574`), while documented TIA behavior mutes at volume 0
regardless of control. `AUDC0=$0D` is therefore not supported by this trace: the
observed controls are 5 and 2, both silent. The owner approved the narrow
`src/tia.c` change; it is applied and covered by a regression (see the audio-fix
section below).

Beamrider and Space Invaders stop because the guest produces no VSYNC within the
228x320-clock bound; their diagnostics record no guest fault, so the cause is a
guest behavior (waiting or looping without a sync) rather than a captured
exception.

### Audio fix and rerun

The narrow TIA change mutes a zero-volume channel regardless of control and
keeps unsupported nonzero-volume modes refused. Re-running the private replay on
the fixed core:

- Ms. Pac-Man (no input, and fire held) no longer stops in 400 calls; it
  publishes 400 boundaries. The previous stop at call 277/309 is gone.
- Missile Command with the scripted Reset now passes call 32 and runs to call
  101, where it stops on a different unsupported mode: control 12 at volume 8
  (`pc=$F65A`, `opcode=$85`). That mode is outside the implemented set at
  nonzero volume, which the fix deliberately keeps refusing.
- Missile Command without Reset still completes 400 calls.

`AUDC0=$0D` is retired: the observed stops were modes 5 and 2 at volume 0.

### VSYNC trace

Bounded PC sampling of the no-VSYNC window:

- Beamrider: the sampled PC clusters at `$FE14`-`$FE18` with no frame boundary.
- Space Invaders: after 30 frames the PC clusters at `$FDE6` and
  `$FA44`-`$FA48`, again with no further boundary.

Both are guest loops that never reach a VSYNC write; neither is an audio stop.
Identifying the loop's wait condition needs a disassembly of those addresses and
remains open.

### Adventure handoff

The exact Adventure input schedule was not retained, so the key-pickup freeze
cannot be replayed locally yet. One Deck capture is requested with the input
recorder enabled: launch the regular Atari 2600 -> Adventure entry, move until
the key is collected, then press each direction and fire once. Report the
recorded input state per call and whether the guest responded, plus any
path-free RetroArch log line. That trace is the only remaining Deck-only item;
everything else in this record is automated or derived.

### Receipt detail and first-pass mapping

The private receipts record, per title: admitted bytes and mapper, video and
audio counts, the audio batch range, distinct sampled frames, the wrong-mapper
refusal, and the adapter's stop message with its call number.

| Title | Calls | Boundaries / published | Audio batches | Stop |
|---|---|---|---|---|
| Beamrider | 1 | 0 / 0 | 1 (801 frames) | `reason=4 chunks=18` |
| Space Invaders | 31 | 30 / 29 | 30 (768–824) | `reason=4 chunks=18` |
| Ms. Pac-Man (PAL) | 309 | 308 / 307 | 308 (801–989) | `reason=5 chunks=17` |
| Missile Command | 32 | 31 / 30 | 31 (768–824) | `reason=5 chunks=1` |

`hosts/libretro/video.h` defines reason 4 as
`TWX_VIDEO_STOP_PRESENTATION_REFUSED` and reason 5 as
`TWX_VIDEO_STOP_GUEST_STOPPED`. In `hosts/libretro/video.c`, reason 4 is set
only when `twx_presentation_consume` returns false while audio samples were
written (line 217); reason 5 is set when the machine reports
`TWX_STOP_UNSUPPORTED_EXECUTION` or `TWX_STOP_GUEST_FAULT` (line 252).

- Beamrider stops on reason 4 at the first call with zero native boundaries and
  zero published frames, so the refusal precedes any completed frame. Its
  `chunks=18` is 73,728 clocks, and `twx_presentation_consume` refuses once
  `clocks_since_sync` exceeds 228×320 = 72,960 (`hosts/sdl3/presentation.c:100`),
  so the guest produced no VSYNC at all within the bound.
- Space Invaders stops on reason 4 at call 31 after 30 boundaries and 29
  published frames, also at `chunks=18`: it synced for 30 frames and then
  produced no VSYNC for the same 72,960-clock bound. Both reason-4 receipts are
  therefore the never-VSYNC bound inside `twx_presentation_consume`, not a
  malformed span.
- Ms. Pac-Man and Missile Command stop on reason 5, which is a guest stop, not a
  presentation refusal; the domain and guest location need
  `twx_diagnostics_first_fault` on a local replay.
- Missile Command's no-input control completes all 3,600 calls, so the scripted
  Reset transition at calls 31–35 is the repro.

Physical playability and perceived audio or pacing remain unverified.

## Beamrider

- Classification: `f8-8k` (8K F8 banked, 8192-byte standard dump).
- Evidence class: owner-observed, confirmed.
- Basis: the canonical cartridge list records Beamrider as 8K F8, and the core's
  explicit board extents give `f8-8k` an 8192-byte image. The five explicit
  mapper values come from `hosts/libretro/mapper.c`; the extents come from
  `src/cartridge_4k.c`. The board is selected explicitly and never inferred from
  the image size. This is a correction: the default `unbanked-4k` is wrong.
- Wrong-mapper signature: selecting `unbanked-4k` for an 8192-byte image is
  refused before any machine exists, with the path-free message
  `twx_mapper=unbanked-4k expects 4096 bytes; received 8192 bytes`.
- Owner test: in RetroArch Quick Menu -> Core Options, set `twx_mapper` to
  `f8-8k`, load Beamrider, and confirm it boots and plays. Report the selected
  mapper and the image byte size. A refusal naming 8192 bytes means the mapper
  is wrong; a load under `f8-8k` confirms the determination.
- Observed: the Deck harness admitted the 8192-byte image under `f8-8k`, and the
  wrong-mapper control refused path-free. The guest then produced no VSYNC, so
  presentation refused at call 1; that is a separate failure from the mapper.
- Evidence needed: none for the mapper; the VSYNC loop needs a disassembly of the sampled addresses.
- Next actor: none for the mapper; the VSYNC failure is traced below.

## Space Invaders

- Classification: `unbanked-4k` (4K unbanked, 4096-byte standard dump).
- Evidence class: owner-observed, confirmed.
- Basis: the canonical cartridge list records Space Invaders as 4K unbanked, and
  `src/cartridge_4k.c` gives `unbanked-4k` a 4096-byte extent. This confirms the
  default board; no correction is expected.
- Wrong-mapper signature: selecting `unbanked-2k` for a 4096-byte image is
  refused with `twx_mapper=unbanked-2k expects 2048 bytes; received 4096 bytes`.
- Owner test: leave `twx_mapper` at `unbanked-4k`, load Space Invaders, and
  confirm it boots and plays. Report the selected mapper and the image byte size.
  A refusal naming 4096 bytes means the mapper is wrong; a load under
  `unbanked-4k` confirms the determination.
- Observed: the Deck harness admitted the 4096-byte image under `unbanked-4k`,
  and the wrong-mapper control refused path-free. The guest produced no VSYNC
  after 30 frames, so presentation refused at call 31; that is a separate
  failure from the mapper.
- Evidence needed: none for the mapper; the VSYNC loop needs a disassembly of the sampled addresses.
- Next actor: none for the mapper; the VSYNC failure is traced below.

## Ms. Pac-Man

- Required load mapper: `f8-8k` (8K F8, 8192-byte standard dump).
- Evidence class: owner-observed (admitted under `f8-8k`) and measured (private replay).
- Basis: the canonical cartridge list records Ms. Pac-Man as 8K F8; loaded under
  the default `unbanked-4k` it is refused before the audio stop can be
  classified.
- Supported AUDC controls: the core implements exactly four audio modes from
  `src/tia.c` lines 17-20: `AUDIO_MODE_SILENT` (mode 0:), `AUDIO_MODE_POLY4`
  (mode 1:), `AUDIO_MODE_PURE_TONE` (mode 4:) and `AUDIO_MODE_POLY9` (mode 8:).
  Mode 0 is accepted only when the channel volume is 0. On the NTSC Color
  profile the libretro adapter uses, modes 1 and 8 are accepted at any volume;
  mode 4 is accepted on any profile (`src/tia.c:548`); the NTSC Color guard at `src/tia.c:555` applies to modes 1 and 8.
- Stop condition before the fix: any control outside {0, 1, 4, 8}, and control
  0 at a nonzero volume, latched `TWX_DIAG_DOMAIN_AUDIO` with
  `TWX_STOP_UNSUPPORTED_EXECUTION` at the next 114-clock reference edge, even
  when the volume was zero. That diverged from the Stella Programmer's Guide,
  which states AUDV 0 mutes the channel regardless of AUDC.
- Observed control: the private replay and the instrumented first fault pin the
  Ms. Pac-Man stop to `control=5`, `volume=0` at `pc=$F0D1`, `opcode=$85`
  (AUDIO/FETCH). `AUDC0=$0D` is retired; it is not what the guest wrote.
- Fix: `src/tia.c:567-575` now gates the stop on a nonzero volume, so a zero volume mutes the channel regardless of control; unsupported nonzero-volume modes still stop. The Ms. Pac-Man replay then runs 400 calls without a stop. A regression
  covers modes 5 and 2 at zero volume and mode 5 at nonzero volume.
- Observability limit: the current libretro log exposes neither the audio domain
  nor the AUDC value, so the stop was pinned by the private instrumented replay
  above, not by the log. The adapter maps both `TWX_STOP_UNSUPPORTED_EXECUTION`
  and `TWX_STOP_GUEST_FAULT` to reason=5, so a reason=5 log line alone does not
  identify an audio-domain stop.
- Evidence needed: none for the classification; a canonical disassembly would
  only confirm the documented mode mapping.
- Next actor: none for the classification; the retired `$0D` candidate is not
  part of the record.

## Missile Command

- Required load mapper: `unbanked-4k` (4K unbanked, 4096-byte standard dump).
- Evidence class: owner-observed (admitted under `unbanked-4k`) and measured (private replay).
- Basis: the canonical cartridge list records Missile Command as 4K unbanked;
  `src/cartridge_4k.c` gives `unbanked-4k` a 4096-byte extent.
- Rendering hypothesis (hypothesis, derived): the adapter declares a 160x192
  geometry at a 4:3 aspect ratio, requests XRGB8888 first with an RGB565
  fallback, and submits the XRGB8888 frame at pitch 640 (`hosts/libretro/libretro.c`
  and `hosts/libretro/video.c`). A rendering defect is possible only if the owner
  observes a specific wrong picture; no such observation exists yet.
- Audio hypothesis (hypothesis, derived): audio crosses the adapter as one
  interleaved int16 stereo batch per publishing call at 48000 Hz, carrying
  768-824 mono samples per call. An audio defect is possible only if the owner
  observes a specific wrong or missing sound; no such observation exists yet.
- Pacing hypothesis (hypothesis, derived): the frontend owns the 59.922743 fps
  cadence, while each `retro_run` advances the guest in bounded 4096-clock
  chunks with a 32-chunk outer bound (`hosts/libretro/video.h`). A pacing defect
  is possible only if the owner observes a specific cadence fault; wall-clock
  timing is never performance evidence, so no pacing fix is made.
- Fix status: the zero-volume audio defect was measured and fixed (see the
  audio-fix section); the three Missile Command-specific hypotheses (rendering,
  the adapter audio path, pacing) stay hypotheses with no fix applied until an
  owner-observed symptom or a measured defect supports a change.
- Evidence needed: the owner's Deck symptom report for the three specific
  hypotheses. Without it they stay unverified; no fix is applied on the strength
  of the code and the measured pacing values alone.
- Next actor: the owner reports the Missile Command symptom on the Deck (the
  exact rendering, audio or pacing fault, or none observed); a researcher then
  tests only the observed hypothesis against the measured pacing values below.

## Measured libretro pacing

These values are measured from the headless harness and the adapter's declared
`av_info`, and each is attributed to its source file. They are deterministic
counts, not wall-clock timings.

| Measured value | Value | Source |
|---|---|---|
| Frame rate | `59.922743` fps | `hosts/libretro/libretro.c` (`av_info` timing) |
| Sample rate | `48000` Hz | `hosts/libretro/libretro.c` (`av_info` timing) |
| Advance chunk | `4096` color clocks | `hosts/libretro/video.h` (`TWX_LIBRETRO_CHUNK`) |
| Outer chunk bound | `32` chunks | `hosts/libretro/video.h` (`TWX_LIBRETRO_MAX_CHUNKS`) |
| Minimum per-call samples | `768` | `tests/libretro/audio_frame.c` (`TWX_MODEL_MIN_CALL`) |
| Maximum per-call samples | `824` | `tests/libretro/audio_frame.c` (`TWX_MODEL_MAX_CALL`) |
| Nominal mean per-call samples | `801.031314` | `tests/libretro/audio_frame.c` (`TWX_MODEL_NOMINAL_MEAN`) |
| Derived frame duration | about `16.688` ms | `801.031314` samples at `48000` Hz |

The measured frame duration is the deterministic `801.031314` samples per
publishing call at `48000` Hz, about `16.688` ms. It is a count derived from the
harness constants, not a wall-clock measurement. The adapter does not
self-pace, so wall-clock timing is never performance evidence: only these
deterministic sample and clock counts may support a pacing claim.

## Evidence limits

- The mapper determinations are derived from the canonical cartridge list (Kevin
  Horton / AtariAge, https://atariage.com/2600/programming/bankswitch_sizes.txt)
  and the core's explicit board extents in `hosts/libretro/mapper.c` and
  `src/cartridge_4k.c`. All four titles were admitted under the recorded mappers
  by the owner Deck harness, with the wrong-mapper controls refusing path-free.
- The documented TIA behavior cited for the audio classification is the Stella Programmer's Guide (reformatted PDF, AtariCompendium). It describes what TIA does, not what this core implements.
- No compatibility claim beyond these titles is made. No commercial content is
  committed or redistributed. The Linux x86_64 libretro lane is build and
  qualification evidence only, never performance evidence.
