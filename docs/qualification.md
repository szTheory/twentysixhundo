# Local qualification record

This record separates executed local evidence from candidate environments. The
selected target is qualified only by a fresh successful run of
`cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake`
(without the host flag the same driver runs the SDL-free inventory),
which runs the full canonical check once with the regular C17 configuration
and once with AddressSanitizer plus UBSan. Each
configuration uses a new marked build root and the same required
relocated-consumer inventory. Both also require the same core inventory, except
that on UNIX the sanitized configuration omits `release_controls`, which runs
no compiled project code. The script retains the transcripts under the
ignored local `build/qualification-<run-id>/` directory after the check removes
its marked build and external-consumer roots. It records toolchain identity,
artifact hashes and the admitted fixture hashes before cleanup.

## Current qualification policy

The regular deadline is 180 seconds and the sanitized deadline is 240 seconds
per canonical run. The current UNIX inventory is 274 required core lanes,
103 installed consumer lanes, 41 SDL3 host lanes (144 combined), and 124
required libretro lanes; non-UNIX uses 267 core and 139 combined installed
lanes. The sanitized UNIX mode requires 273 core lanes: the `release_controls`
lane, which runs the publisher and qualification controls, is registered in the
regular mode only. Current snapshots are 692 bytes, formats 8 and 9. The latest completed
pair is the preview.3 observation below; release publication remains a separate gate.

Phase 63 measured the guest expansion and retained all guests after eliminating
duplicate keyed sweep work. Phase 65 completed sanitized in 172.843 s; Phase 66
completed regular in 75.3333 s and sanitized in 156.392 s. Two Phase 66 paired
attempts timed out at 180 s; a separate 186.283 s sanitized diagnostic completed
outside the pair. That diagnostic is 77.62% of 240 s, leaving 53.717 s of
headroom. Reassess at 192 s; a run reaching 240 s is incomplete, not an
automatic reason to increase the bound. Regular remains at 180 s because its
measured cost does not support a change. Full coverage, stage and per-test
caps remain intact. See the [current wire contract](snapshot-format-v8.md).

## Release control lane (2026-12-28)

The required core lane `release_controls` runs `tests/release_controls.sh`: the
snapshot, tag and workflow groups of `tests/publish_release_controls.sh` and
`tests/qualification_controls.cmake`, all four at the same time. It passes only
when all four exit 0 and each prints its own final marker. The qualification
group runs with `GIT_DIR` naming a decoy repository, as a Git hook would leave
it, and the lane fails if anything is written there. The publisher groups use a
local Git remote and a stand-in `gh`, so none of them reaches GitHub. The lane
needs `sh`, `git`, `python3`, `jq` and CMake and has a 180 s per-test
timeout. It is registered on UNIX in the regular mode only, which the canonical
check runs locally and in CI and which publication requires.

Cost was measured on Darwin arm64 with 18 CPUs at commit `80738b5`, with other
work on the host (load average 35 to 89):

| Run | Snapshot | Tag | Workflow | Qualification | Elapsed |
|---|---|---|---|---|---|
| Groups one after another | 16 s | 27 s | 19 s | 10 s | 72 s |
| Lane inside the canonical check | 11 s | 21 s | 11 s | 9 s | 21.35 s |

That canonical check, regular mode with the SDL3 host, took 139 s wall: 60.38 s
of core CTest and 25.28 s of installed CTest. It passed 274 core and 142
installed lanes. Two earlier runs at lower load took 78 and 86 s with the lane at
11.38 and 13.66 s, before four workflow cases were added. The sanitized check on
the same commit passed 273 core and 142 installed lanes.

On Linux the four groups ran once in a throwaway `ubuntu:24.04` container on
arm64 (dash, mawk, Git 2.43.0, Python 3.12.3, jq 1.7, CMake 3.28.3) and passed
in 9 s. That is a container observation, not a run on the x86_64 CI runner. No
deadline was changed.

## Changed board-state lanes (2026-12-28)

Four required lanes save and restore board state that a guest has changed, using
the two original guests in `tests/fixtures/board_state_guest.h`. Each publishes a
frame on every loop. The F8SC guest keeps its frame counter only in SuperChip
RAM, and the E0 guest moves all three slice selectors every frame. Every lane
first requires the saved state to differ from the state at power-on.

| Lane | Surface | What must hold |
|---|---|---|
| `installed_sdl3_board_state` | SDL3 host, UNIX | After an F6 save and an F7 resume in a fresh host, the pictures and the final 692-byte snapshot equal the uninterrupted run |
| `installed_sdl3_board_state_skipped_restore` | SDL3 host, UNIX | Leaves out F7 and passes only when both the pictures and the snapshot differ |
| `libretro_board_state` | built libretro module, Linux x86_64 | After a save, unload, reload and load of the state, the states match on every call and the pictures and audio from the second; a mid-run snapshot from the native API loads and keeps publishing in step with a native mirror |
| `libretro_board_state_skipped_restore` | built libretro module, Linux x86_64 | Leaves out the load and passes only when both cases differ |

Each lane restores into a fresh SDL3 host or a reloaded module. Its presentation
only anchors on the first frame boundary, so no picture is compared for that
boundary. These lanes do not cover a load into a session that has already
published. They run NTSC, and of the SuperChip boards they run F8SC only. They do
not load a state file written by the SDL3 application into the module. The
application writes the native snapshot bytes unchanged, so a snapshot from the
native API stands in for that file.

## Preview.3 local qualification (2026-12-28)

Reviewed base `c7f5803b9cd97520b14cb02f3cbca0a20bc30610`, token
`4ddc8e68bc3a1fa082fe5c7a` and ordered 362-file manifest SHA-256
`020b7acdab9b85bf84a46291a82768e459105fd3dfa59e87d27353e0be950d37`
identify both passing modes. Manifest bytes matched the reviewed Git blobs and
working tree. Darwin arm64 with SDL dummy drivers passed 273 core and 142
installed lanes (103 consumer and 39 SDL3 host) per mode, with full-host,
paired identity and combined qualification markers, no skips or sanitizer
findings.

The first attempt on the same base stopped when the regular mode exceeded its
180 s bound, after all 273 core lanes had passed (70.04 s of core CTest). Other
work on the shared 18-CPU host had raised its load average above 50. The bounds
were not changed; the retry began after the load had stayed below 16.

In the passing run regular took 83.875 s of 180 s and ASan+UBSan took 195.150 s
of 240 s, exceeding the 192 s reassessment threshold by 3.150 s. Core and
installed CTest took 21.26 and 15.69 s regular, 70.56 and 49.06 s sanitized.
The preview.2 pair took 211.911 s sanitized and the Phase 67 pair 150.621 s on
the same source selection, so host load dominates the spread; no single cause
is isolated. Sanitized `sst_manifest_verify` (11.33 s) and
`installed_game2048_lifecycle` (5.63 s) cover distinct behavior. Coverage,
bounds and the reassessment threshold are retained.

The pinned libretro driver passed 126 release and 109 sanitized tests with 121
inventory names per mode. CTest took 64.10 s release and 158.42 s sanitized.
Live version was `0.13.0`; the release-only packaging receipt staged
`v0.13.0-preview.3`. The image and DASM digests match the preview.2 record
below. Linux x86_64 ran under emulation on arm64, not as native performance
evidence. Physical-console accuracy and compatibility rates are not
established; LADDER-03 remains owner-held. No post-record or publication result
is asserted here.

### Publish-token access and draft releases

The preview.2 publish job stopped because its token reported `push: false`
despite `contents: write`. The guard now accepts that explicit value only in the
tag publish job and only when the repository response carries the merge
settings that a read-only token does not receive. Operator access still requires
`push: true`.

Whether that workflow token can list draft releases is unproven. The operator
check before tagging does list drafts. A draft created after tagging could be
missed, so before re-running any publish job an operator runs
`sh scripts/publish-release.sh --assert-release-absent TAG`.

## Preview.4 local qualification (2026-12-30)

Reviewed base `44044b71bd56249c72d0a1ff06e31ef0a95da939`, token `c373fd91813416d302a10310` and ordered 368-file manifest SHA-256
`3a5a218c510b1f012aeda13a3f6723749ba187c404f24da3b7c47eebb874a493`
identify both passing modes. Manifest bytes matched the reviewed Git blobs and
working tree. Darwin arm64 with SDL dummy drivers passed 274 core and 144
installed lanes (103 consumer and 41 SDL3 host) regular, and 273 core and 144
installed lanes under ASan+UBSan, with no skips or sanitizer findings.

The pair took 219 s, inside the 180 s regular and 240 s sanitized bounds. From
log times, the sanitized mode took about 137 s. Core and installed CTest took
34.03 and 15.84 s regular, 47.00 and 37.21 s sanitized. Load was about 7 to 12.
Earlier runs on the same day at load near 100 failed one 2 s control in
`installed_game2048_play_controls`; no limit was changed.

The pinned libretro driver passed 129 release and 112 sanitized tests with 124
inventory names per mode, including the restore-continuity, board-state and
skipped-restore lanes. The release-only packaging receipt staged
`v0.13.0-preview.4`; the live version was `0.13.0`. CTest took 88.83 s release
and 222.90 s sanitized; the driver took 634 s. The image ID was
`sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`.
Linux x86_64 ran under emulation on arm64, not as native performance evidence.
Physical-console accuracy and compatibility rates are not established;
LADDER-03 remains owner-held. No publication result is asserted here.

An earlier qualified tree of this preview passed Linux CI but failed the macOS
platform check: jq 1.8 bound two filters in the publisher differently and the
publisher refused good CI evidence. It was not tagged. This record covers the
corrected tree; the publisher controls pass with jq 1.7.1 and 1.8.1.

## v0.13.0-preview.3 release (2026-12-28)

This is a local post-publication record. It is not part of the tagged tree or
the published note.

- Tag `v0.13.0-preview.3` dereferences to snapshot
  `46407fe9d70be1263cd54f00165213898d9dbd41`, whose tree
  `a650fe93467c3caac6f2393ee093987db4600b7e` equals qualified HEAD
  `3de39488f11e4de7cea4cd04cbd3466034422069`.
- Main CI run `52359751667` and tag run `52360400156` passed; all eight tag jobs
  succeeded on attempt 1. The publish job confirmed access from installation
  identity and merge settings.
- The prerelease has four assets. Downloaded archives match their checksum files
  and the package job logs: libretro
  `b91040ec18213256c7ea9b54528677f1d08cb283e5b579756cfbe11dcee83bb5`, SDL3
  `6066c4c91636cf9b5341e7de24dd9d245f6c0bdcdab6e5b886c386fd29ea71c5`. The
  libretro artifact verifier passed against those bytes.
- The release-test job took 700 s, of which the sanitized check took 322 s and
  libretro 218 s.

## Preview.2 local qualification (2026-12-24)

Reviewed base `fd6e6d2dc8de84562d56dedc1728bf47077246de`, token
`64e8ac25b35b552a369e1ead` and ordered 362-file manifest SHA-256
`bd84a0e923d6472b2945273ac393926f7fb57d499a8b8777589c8b42d4717027`
identify both passing modes. Manifest bytes matched the reviewed Git blobs and
working tree. Darwin arm64 with SDL dummy drivers passed 273 core and 142
installed lanes (103 consumer and 39 SDL3 host) per mode, with full-host,
paired identity and combined qualification markers, no skips or sanitizer
findings. The non-UNIX inventory is 267 core and 139 installed lanes.

Regular took 110.873 s of its 180 s bound and ASan+UBSan took 211.911 s of
240 s, exceeding the 192 s reassessment threshold by 19.911 s and leaving
28.089 s. Core and installed CTest took 37.73 and 19.73 s regular, 74.07 and
56.69 s sanitized. The previous sanitized run took 150.621 s, including 53.57
and 42.84 s CTest; regular rose from 73.3329 s. The shared 18-CPU workstation
reported load 27.87 during regular. Contention is plausible but unproven.
Sanitized `sst_manifest_verify` (14.07 s) and `installed_game2048_lifecycle`
(9.28 s) cover distinct behavior. Retain coverage, limits and reassessment; use
a quieter window for the next pair. There was no CI queue.

Verified receipts include SuperChip guests and controls, E0, snapshot and
nine-board parity; `SDL3_BOARD_PASS boards=9 cross_restore=10 wrong_size=62`,
swapped-ID and changed-state controls, `SDL3_BOARD_CLI_PASS lists=3 new=4`,
`SDL3_WIRE_DOMAINS_PASS versions=6,7,8,9 directions=2 silent=1`,
`SDL3_WIRE_RESUME_PASS legacy=1-6 current=8`, inventory and documentation
controls, `PUBLIC_TREE_PASS` and `PACKAGE_VERSION_PASS`.

The independent pinned libretro driver passed 126 release and 109 sanitized
tests with 121 inventory names per mode, including nine-board, cross-restore,
wrong-size, restart, mapper, snapshot, legacy, refusal, preservation and
workflow controls. Live version was `0.13.0`; the release-only packaging receipt
staged `v0.13.0-preview.2`. CTest took 71.07 s release and 111.57 s sanitized;
the driver took 476.677 s. The image ID was
`sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`;
the DASM archive SHA-256 was
`7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`.
Linux x86_64 ran under emulation on arm64, not as native performance evidence.
Physical-console accuracy and compatibility rates are not established;
LADDER-03 remains owner-held. [Fixture provenance](../tests/fixtures/PROVENANCE.md)
describes rights and redistribution limits. No preview.2 post-record or
publication result is asserted here.

## Phase 67 local qualification (2026-12-24)

This preview.1 observation is historical. Its publication attempt failed at a
workflow access check; the existing tag was preserved and preview.2 is the
separate recovery candidate.

The reviewed source base was `640858e5554ab362c5813780e0ea8d1419d8f849`.
Run token `86dd1f17cfcdf7efceb062e0` identified the pair; both modes matched
the ordered 362-file manifest and source SHA-256
`acc68f00c44f6ac3463e22b84157b9f04c2b2a2d38f3583096f2812817a76546`.
The manifest files matched the reviewed Git blobs and working bytes. The pair
passed on Darwin arm64 with SDL dummy drivers: each mode passed 273 core and
142 installed lanes (103 consumer and 39 SDL3 host), with no skips or sanitizer
findings. Both emitted `FULL_HOST_CHECK_PASSED`, and the driver emitted
`QUALIFICATION_IDENTITY_PASS` and the combined `QUALIFICATION_PASSED`.

Regular took 73.3329 s against its 180 s limit; ASan+UBSan took 150.621 s
against 240 s, below the 192 s reassessment threshold. Core and installed
CTest took 29.56 s and 13.08 s regular, 53.57 s and 42.84 s sanitized. There
was no CI queue. Core and installed tests dominated; the slowest sanitized
cases included `sst_manifest_verify` (10.84 s) and `installed_sdl3_events`
(5.41 s). Distinct manifest, documentation, PAL and host checks remain.

Verified case receipts covered the three SuperChip guests, port, lifecycle and
snapshot controls, E0 guest, selectors and snapshot, and nine-board host parity.
The SDL receipts included `SDL3_BOARD_PASS boards=9 cross_restore=10 wrong_size=62`,
its swapped-ID and changed-state controls, `SDL3_BOARD_CLI_PASS lists=3 new=4`,
`SDL3_WIRE_DOMAINS_PASS versions=6,7,8,9 directions=2 silent=1` and
`SDL3_WIRE_RESUME_PASS legacy=1-6 current=8`. Inventory omission and
documentation controls, `PUBLIC_TREE_PASS` and `PACKAGE_VERSION_PASS` passed.

The independent pinned libretro driver passed 126 release and 109 sanitized
tests, with 121 required inventory names in each mode and
`LIBRETRO_LANE_PASS: release=126 sanitized=109`. Its board receipt covered nine
boards, ten cross-restores, 62 wrong sizes and restart, with swapped-ID and
changed-state controls. Mapper, snapshot, legacy, refusal, preservation and
workflow controls passed. The live version was `0.13.0`; the release-only
packaging receipt reported staged version `v0.13.0-preview.1`. CTest took
67.43 s release and 89.76 s sanitized; the full driver took 363.295 s.
The pinned image was `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`
and the DASM archive SHA-256 was
`7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`.
Linux x86_64 ran under emulation on the arm64 host, so these timings are not
native performance evidence. These local checks establish neither physical
hardware accuracy nor a compatibility rate; LADDER-03 remains owner-held.
Fixture provenance and redistribution limits remain in
[PROVENANCE.md](../tests/fixtures/PROVENANCE.md). No post-record or release
result is asserted here.

## Executed target

The following table records the historical v0.12 target and inventory.

| Field | Observed value |
|---|---|
| Operating system / architecture | macOS 26.6.2 / arm64 |
| C compiler and exact version | AppleClang 21.0.0.21000101 (`cc`) |
| CMake / CTest | 4.4.3 / 4.4.3 |
| Generator / configuration | Unix Makefiles / Release |
| Language mode | C17, required, extensions disabled; core and installed consumer compile commands checked |
| Regular canonical inventory | Observed required inventory: 253 required core lanes and 142 installed consumer and host lanes: 172 pre-Phase-26 core lanes plus 10 Phase 26 core lanes plus 4 Phase 30 core lanes plus 4 Phase 38 core lanes plus 8 Phase 39 core lanes plus 3 Phase 41 core lanes plus 4 Phase 42 doc-gate core lanes plus 12 Phase 43 core lanes plus 1 Phase 45 core lane plus 2 Phase 50 core lanes plus 5 Phase 52 core lanes plus 5 Phase 54 core lanes plus 7 Phase 56 core lanes plus 5 Phase 57 core lanes plus 6 Phase 58 core lanes plus 2 Phase 59 core lanes plus 2 Phase 60 core lanes plus 1 Phase 61 core lane; 103 installed consumer lanes; 39 SDL3 host lanes (28 pre-Phase-26 plus one Phase 26 host lane plus four Phase 42 host lanes plus one Phase 43 host lane plus five Phase 58 host lanes); all required lanes executed and passed |
| Sanitized canonical inventory | Observed required inventory: 253 core lanes and 142 installed consumer and host lanes, with the relocated consumers and host instrumented too |
| Fixture inventory | The 36 authored probe images (the fourteen original 4 KiB images, the stack, edge, object-probe, frame-probe, audio-probe, frame-stall, input-probe, latency-probe and the eight openbus guests, and the F8, F6 and F4 probe images with their reset-any variants), the admitted 2048 image, the two finite scenario images, the admitted 8 KiB F8 game image, and the pinned missingno MIT source subset with its 19 assembled RAM-verdict self-test images; the authored probes and admitted images are checked against `tests/fixtures/PROVENANCE.md` and the missingno subset against its manifest |
| Host runtime | SDL SDK and runtime 3.4.22 with the dummy video and audio drivers; no window or audio device |
| Core runtime dependencies | None |

The core and installed additions are registered exactly once in the fail-closed inventory:
the exact 274 core, 103 consumer and 41 SDL3 host entries match the committed
manifest, no required lane is disabled, skipped or `WILL_FAIL`, and every host
lane is matched to its own numbered marker row. The canonical check rejects a
missing, extra, duplicated, disabled, skipped or inverted required lane before
acceptance. The required libretro inventory is 124 lanes, measured in the pinned
Linux release lane. Non-UNIX platforms require 267 core lanes; the six
determinism lint lanes are UNIX-only. The non-UNIX installed set is 139
(103 consumers and 36 host lanes).

The historical v0.12 pair under "Current paired
run" below is the Phase 61 qualification at base
`f9048d7`: 253 required core
lanes and 142 installed consumer and host lanes, with the canonical check green
in both modes. The
Phase 31 measured evidence records the newer libretro video matrix and supersedes
the older runs for the libretro video path. Sections after it that carry older artifact
hashes and lane counts remain historical. The supported statement is limited to
those runs and these local configurations.
The 2026-12-08 paired run predates the twenty-three core lanes added in Phases
19-24 (the eight Phase 19-22 lanes `tia_object_model`,
`tia_object_model_freeze`, `tia_object_model_controls`,
`tia_object_model_independence`, `tia_object_compositor`,
`tia_object_compositor_controls`, `beacon_live_rows_independence` and
`tia_compositor_focus22`, plus the fifteen Phase 24 lanes) and the nine Phase 24
installed lanes; its recorded 149/120 counts remain that run's observation. The 2026-12-10 pair predates the Phase 25 owner-launch host lane
and the Phase 26 diagnostics lanes; its recorded 172/129 counts remain that
run's observation (102 consumer and 27 SDL3 host lanes). The exact current
inventory is 274 required core lanes and 144
installed consumer and host lanes: 172 pre-Phase-26 core lanes plus 10 Phase 26
core lanes plus 4 Phase 30 core lanes plus 4 Phase 38 core lanes
(`tia_audio_model_freeze`, `tia_audio_model`, `tia_audio_model_controls`,
`tia_audio_model_independence`) plus 8 Phase 39 core lanes plus 3 Phase 41 core
lanes plus 4 Phase 42 doc-gate core lanes plus 12 Phase 43 core lanes plus 1
Phase 45 core lane plus 2 Phase 50 core lanes plus 5 Phase 52 core lanes plus 5
Phase 54 core lanes plus 7 Phase 56 core lanes plus 5 Phase 57 core lanes plus 6
Phase 58 core lanes plus 2 Phase 59 core lanes plus 2 Phase 60 core lanes plus 1
Phase 61 core lane plus 2 Phase 62 core lanes plus 3 Phase 63 cartridge lanes plus 6 SuperChip guest/control lanes plus 7 Phase 64 E0 lanes plus 2 Phase 66 host parity lanes plus 1 release-control lane in the regular mode, 103
installed consumer lanes, and 28 pre-Phase-26 SDL3 host lanes plus one
Phase 26 host lane plus four Phase 42 host lanes plus one Phase 43 host lane plus
five Phase 58 host lanes plus two Phase 67.1 host lanes.
The `33ba3bf` pair is the v0.10 historical qualification: it recorded 220/220
core lanes and 136/136 installed consumer and host lanes for the 220-lane
inventory that predates the five Phase 52 core lanes. The v0.12 pair under "Current paired run" predates
the two Phase 62 timing lanes.

The `pal_diagnostic_timing` lane measures all 16 width/variant pairs from raw
guest output and emits `PAL_DIAGNOSTIC_TIMING_PASS pairs=16`.
`pal_diagnostic_timing_controls` rejects fixed-length and incorrect blank-split
models and emits `PAL_DIAGNOSTIC_TIMING_CONTROLS_PASS`.

## Region and adapter advisory dispositions

These dispositions address the five v0.12 region and adapter advisories.
They describe current checks; earlier release measurements remain historical.

| Advisory | Disposition and evidence |
|---|---|
| Stop-silence counts | Resolved: the 262-line interval and the two resampling ratios derive the 801-frame NTSC and 808-frame PAL stop batches. The PAL presentation row's nominal 312-line frame is a different interval, with 963 samples. The libretro audio lifecycle lanes exercise both stop batches. |
| No-sync capacity | Resolved: compile-time checks use the shared region-specific presentation bounds, pin the 979/1087 sample ceilings and the 1,152-frame accumulator, and bound the chunk scratch. The `audio_output_source_guard` compiles temporary copies with each bound changed and requires the relevant assertion to fail. |
| Stale source comments | Resolved: serialization comments identify both native snapshot formats; audio and video comments describe both regions. The old audit's NTSC-only no-sync and crop comments are in `hosts/libretro/video.c`, rather than the similarly named SDL video module. |
| Cross-region host refusal | Resolved: `installed_sdl3_first_fault` checks both directions, full before/after snapshots, the next native advance against an independently opened matching machine, and exactly one fixed path-free diagnostic. It emits `SDL3_PAL_TO_NTSC_REFUSAL_PASS` for the reverse direction; duplicate-line and changed-state controls were rejected. |
| Core-profile and presentation-row mapping | Deferred until the **next profile or presentation row change**. Both hosts currently select a presentation region and use the shared runtime region-to-profile conversion to select the matching core profile; the reciprocal conversion and profile/presentation checks remain in place. A compile-time shared mapping today would couple the independently built core and presentation layers. At reopening, add compile-time coverage that every supported core profile maps to the intended presentation row, including invalid and newly added rows, without weakening either layer's existing checks. |

## Candidate and unavailable environments

| Target | Status | Evidence needed before claiming support |
|---|---|---|
| Linux with GCC | Executed in CI | The tag release workflow's `release-test` job runs the sanitized canonical check on `ubuntu-24.04` with GCC 13.3.0, and the pinned libretro lane builds with the same toolchain. The paired regular and ASan+UBSan qualification is a Darwin-host observation. |
| Linux with Clang | Candidate; not executed | Fresh canonical and applicable sanitizer runs on a named Linux/Clang target |
| Windows with MSVC | Candidate; not executed | Fresh regular canonical run on a named Windows/MSVC target; applicable sanitizer support must be evaluated separately |
| Windows with MinGW-w64 (UCRT64), SDL3 host off | Executed in the platform gate | The `platform.yml` Windows job runs the canonical check on `windows-2022` with the MSYS2 UCRT64 toolchain and the SDL3 host off. This is a MinGW portability gate, not an MSVC claim; the sanitizer modes and the SDL3 host are not exercised on Windows |
| CMake 3.21 | Design floor; not executed | Configure, build, required tests and relocated consumer under exactly CMake/CTest 3.21 |
| Remote CI | Executed | GitHub Actions runs the canonical check, the pinned libretro lanes, the macOS/Windows platform gate and the tag release workflow; run ids and conclusions are recorded in the Phase 44 evidence section |
| SDL versions other than 3.4.22 | Not run | Fresh canonical runs against each named SDL version, including the minimum claimed |
| Real windows and audio devices | human_observed | A human-observed run on a named desktop with real devices, recorded in the [human observation attestation](human-observation-v0.7.md); the automated lanes use only the dummy drivers |
| Human perception of picture and sound | human_observed | A recorded human review of the picture and sound of the game on a named host, recorded in the [human observation attestation](human-observation-v0.7.md) |
| Other boards and titles | Not run | Evidence for boards beyond the nine explicitly supported boards and for titles beyond the admitted fixtures |
| Physical Atari hardware | Not part of this qualification | Separate hardware capture and comparison; model assumptions remain explicitly labeled |

The C17 floor is based on CMake's [3.21 release notes](https://cmake.org/cmake/help/v3.21/release/3.21.html),
which document C17 support for `C_STANDARD` and compile features. This host run
does not qualify CMake 3.21 itself. Sanitizer flags are private to local build
targets; they do not enter the installed core usage requirements. Clang's
[AddressSanitizer](https://clang.llvm.org/docs/AddressSanitizer.html) and
[UndefinedBehaviorSanitizer](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html)
documentation describes the memory and undefined-behavior classes covered by
those instruments. Passing them does not prove emulator semantics or hardware
accuracy.

## Current paired run

This retained heading precedes the historical v0.12 table. The latest observed
pair is recorded in [preview.3 local qualification](#preview3-local-qualification-2026-12-28).

Command, run in the background with the SDL dummy drivers and no window opened:

    cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake

This historical v0.12 pair is the qualification at base `f9048d7`, which recorded 253 required core lanes, 142 installed consumer and host lanes (103 installed consumer lanes
and 39 SDL3 host lanes), and 121 required libretro lanes, run on the Phase 61
tree that carries the PAL television profile, the PAL snapshot format 7, the
fixed reference-extent libretro lanes and the snapshot-safe PAL diagnostic order
guard with its Windows-portable synthetic history control. It superseded the
81839d60 pair recorded below; that pair's counts and durations remain its own
observation. This Darwin run does not build the Linux libretro module, so the
pinned Linux lane's counts are recorded here as its live fail-closed observation.

The rows below are observed-run evidence appended under the documentation freeze
declared in "Documentation freeze" at the end of this record. No normative
model, limit, inventory or next-fault-group sentence changed.

| Field | Observed value |
|---|---|
| Run token | `d04559b8ce547364bb29b34c`; bound 180 seconds per canonical run |
| Date | 2026-12-24 (UTC) |
| Source identity | Base commit `f9048d7`; source tree SHA-256 `e5e3da4f51d7f8d9d5ed8be5adab868ba2ed0bfca6fe0a1675796736898e529f`, identical in both transcripts |
| Toolchain | CMake/CTest 4.4.3; AppleClang 21.0.0.21000101; Darwin/arm64; SDL 3.4.22 SDK/runtime; Unix Makefiles, Release, C17 |
| Result lines | Both modes: `FULL_HOST_CHECK_PASSED`, retained in each mode's transcript; the outer driver printed `QUALIFICATION_PASSED: regular and ASan+UBSan canonical runs` and exited 0; that output and exit status are not part of the retained per-mode transcripts |
| Regular | 253/253 core lanes (17.19 s CTest) and 142/142 installed consumer and host lanes (12.93 s CTest); relocated consumer build 1.41 s; whole mode 67.97 s, 38% of its bound |
| ASan + UBSan | 253/253 core lanes (40.04 s CTest) and 142/142 installed consumer and host lanes (33.51 s CTest); relocated consumer build 1.61 s; whole mode 137.40 s, 76% of its bound; no sanitizer finding |
| Duration delta | Regular whole mode 67.97 s and ASan+UBSan whole mode 137.40 s against the previous 81839d60 pair's 58.43 s and 136.66 s: +9.54 s and +0.74 s. Regular core CTest 17.19 s and ASan+UBSan core CTest 40.04 s against that pair's 14.63 s and 38.76 s: +2.56 s and +1.28 s |
| Format-7 wire | The paired run covers the 562-byte format-7 PAL wire in `SNAPSHOT_WIRE_PASS` and `SNAPSHOT_DOMAINS_PASS`, both modes: the v7 PAL record round-trips, the v6-with-PAL-wire interim is refused, and a v7 PAL record is refused into an NTSC target |
| Artifact identities | Core archive `b8a8ada273238c871caf97e37b1edaea1dda128d9669c9dfc36d52ee61a6ae97` (regular) and `a73f53482e23393352ea3659ee14e1c47cf2b35a2d324595ca25836d152c862c` (ASan+UBSan); relocated `twx_object_probe_consumer` `9a9c390c537de0479282bdcf77ee05b85aeec6df73ceea1c43278015f6af02ac` / `8cbb75ae3a8e3ba29dbd8e23acc1617dffe17b94184a198a9d00d7da9543cbfd`; host `sdl3/twx_sdl3_pcm` `892239c752ba64ea8c5e03639463bdcdf4fabb63f8c00b9cad5b407920e4fde3` / `a91537c29a8529be35d16bc4e0bf028548affb9c6931db5c783ab39ad5c392dc` and `sdl3/twx_sdl3_object_picture` `91c38aba14672151d762f7b47e1092172492e8dfdd42bb869e587f44c4dd6749` / `1cfd378da14c5fec6939dd75aee45f6088e9f540893403cf0071fdc0460d3f85`; the complete consumer and host set is in the retained transcripts |
| Missingno cross-check | `MISSINGNO_ADMISSION_OK tests=19 selected=19`, `MISSINGNO_SELFTEST_PASS tests=19 selected=19` and `MISSINGNO_VERIFY_SUBSET_OK files=24`; admission and the differential runner remain part of the core CTest total |
| SDL output | SDL SDK/runtime 3.4.22; both video and audio used dummy drivers; `SDL3_DUMMY_READY` confirmed a hidden software renderer |
| Libretro image and toolchain | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`; GCC 13.3.0, CMake/CTest 3.28.3, binutils 2.42, `file` 5.45, glibc 2.39 |
| Libretro lanes | `LIBRETRO_LANE_MODE_PASS: mode=release tests=126` and `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=109`, with no sanitizer finding; `LIBRETRO_INVENTORY_PASS: lanes=121` in both modes; combined `LIBRETRO_LANE_PASS: release=126 sanitized=109`. Both modes report zero failing lanes. This Darwin host runs the lane through `docker run --platform linux/amd64` under qemu emulation; the result is a local observation, and the native-CI tag run remains the green authority |
| Transcripts | `regular.log` and `asan-ubsan.log` under `build/qualification-d04559b8ce547364bb29b34c/` |

### v0.12.0-preview.1 release (2026-12-24)

- The public tag `v0.12.0-preview.1` dereferences to snapshot commit `07011e6d821eb12c276931ec2283eae1b6a5346e`, whose tree equals the qualified HEAD `d0f683b`'s tree.
- Release workflow run `51506340956` (event `push`, resolved by `headSha`) is green across `release-test`, `build-host`, `build-libretro`, the `platform-gate` call (including `changed`, `macos` and `windows`) and `publish`; the release is a public, non-draft prerelease.
- SDL3 archive `9d5b661bf9bdcd0c17d066102454a1ff7692cc4acfdffd5394f1357e274357d5` and libretro archive `d12609c75b6679ce5398090f07337e818dcbb7441b42eeab5db3c1a517232c17`; both were downloaded after publication, both verify against their sibling `.sha256`, and both equal the digests the workflow Package steps printed.
- The libretro archive reaches `RELEASE_ARTIFACT_VERIFIED: archive_sha256=d12609c75b6679ce5398090f07337e818dcbb7441b42eeab5db3c1a517232c17 display_version=v0.12.0-preview.1`.
- The sanitized canonical check on the runner was green on the first attempt; no unchanged re-run was needed, and no bound or lane was edited.

The `81839d60be91e501ba6ab8d2` pair of 2026-12-24 remains historical. At base
commit `bca330b` and source tree SHA-256
`565d9ead73f4d90263f024f318c46149bff370e666afa6ed0e3617cf5a93a1a4`, identical in
both transcripts, it recorded 253/253 core and 142/142 installed consumer and
host lanes with regular whole mode 58.43 s and sanitized whole mode 136.66 s;
those counts and durations remain that run's observation, and its artifact
identities are in its retained transcripts under
`build/qualification-81839d60be91e501ba6ab8d2/`. That tree's synthetic history
control reported `unavailable` on the Windows runner, which is why the current
pair superseded it.

The `0d860bd2f6259ddab4073ebe` pair of 2026-12-24 remains historical. At base
commit `4199a88` and source tree SHA-256
`75d3e277c7ddbd74cbda6f40176bb24014b0a75cc8ae0d62ad8481e84d002bd7`, identical in
both transcripts, it recorded 253/253 core and 142/142 installed consumer and
host lanes with regular whole mode 58.12 s and sanitized whole mode 147.63 s;
those counts and durations remain that run's observation, and its artifact
identities are in its retained transcripts under
`build/qualification-0d860bd2f6259ddab4073ebe/`.

The `c7decddcfe04e0c6d80c1914` pair of 2026-12-22 remains historical. At base
commit `1184202` and source tree SHA-256
`79a56c92622caf2e2fcdd0f671d7c0a21635809c5e22b7a768a5f404c295af32`, identical in
both transcripts, it recorded 230 required core lanes and 137 installed
consumer and host lanes (103 installed consumer lanes and 34 SDL3 host lanes),
and 114 required libretro lanes, run on the Phase 52-54 tree that carries the
open-bus read model, snapshot format 6 and the Phase 54 sweep and counter work;
regular core CTest 9.26 s, regular installed consumer/host CTest 11.25 s,
regular whole mode 48.79 s, sanitized core CTest 35.98 s, sanitized installed
consumer/host CTest 34.12 s and sanitized whole mode 133.38 s; those counts and
durations remain that run's observation, and its artifact identities are in its
retained transcripts under `build/qualification-c7decddcfe04e0c6d80c1914/`.

The `24e7f6bc4417cda1aa2d2216` pair of 2026-12-21 remains historical. At base
commit `e3f8d70` and source tree SHA-256
`d5980d48561f0fc2b2e8ca74585b6d1ffbe09a2746bbdbed936a80bc990c4034`, identical in
both transcripts, it recorded 225/225 core lanes and 136/136 installed consumer
and host lanes (102 installed consumer lanes and 34 SDL3 host lanes) with
regular core CTest 15.54 s, regular installed consumer/host CTest 18.46 s,
regular whole mode 66.90 s, sanitized core CTest 55.96 s, sanitized installed
consumer/host CTest 53.46 s and sanitized whole mode 159.26 s; those counts and
durations remain that run's observation, and its artifact identities are in its
retained transcripts under `build/qualification-24e7f6bc4417cda1aa2d2216/`.

The `d38723d322167cdfebcf64db` pair of 2026-12-20 remains historical. At base
commit `82a3513d88094628b90a41c70ed523f9f26f3a34` and source tree SHA-256
`64625b9f7fc6f47c74e664d8b30e09ea2739f52f18e0b2987f1b4c2c1eb82cbd` it recorded
220/220 core and 136/136 installed consumer/host lanes before the 51-13
portable image-admission and mode-aware consumer-control-bound fixes; those
counts remain that run's observation.

The `11b800daa2803422cc0bcb8c` pair of 2026-12-20 remains historical. At base
commit `2d08de747b5533d8d38edd71d037b63ddf6d2c96` and source tree SHA-256
`33b0268b5b56aa4636499923069a15b384cd9c16f3e758366db9be565bd39d26` it recorded
220/220 core and 136/136 installed consumer/host lanes before the 51-10 CRLF
manifest-parser acceptance; those counts remain that run's observation.

The `2562b481be8afc35d275c18b` pair of 2026-12-20 remains historical. At base
commit `10172f716dff08b1f3f0f1b6552de0be29a42070` and source tree SHA-256
`2cbe18f731280b8fbd26f8ceca1df81820166678ae17dd26324bcc4d18b44d68` it recorded
220/220 core and 136/136 installed consumer/host lanes before the 51-07
Windows-portability and sanitizer-bound fixes; those counts remain that run's
observation.

The `c06797fc8a676393781b989f` pair (commit `357b02b`) remains historical. It
recorded 217/217 core and 136/136 installed consumer/host lanes; those counts
remain that run's observation.

The `8359a224742f9f227ca830cf` pair of 2026-12-18 remains historical. At base
commit `09466461716fd1e7cffe0379d2633842e5e2181b` and source tree SHA-256
`b97d5dc0c40881c45b2621e4856bcbd217ab5b1b69e68350b319f1c52ffaba66` it recorded
217/217 core and 136/136 installed consumer/host lanes before the Phase 50
libretro inventory cascade and the Phase 51 qualification; those counts remain
that run's observation.

The `b34e84034c234e6d23876485` pair of 2026-12-17 remains historical. At base
commit `529d641cf171910c4b80829203b1c356143b3221` and source tree SHA-256
`ee0b77b6756a9e71ee24eceaaaff2f6c8e765954a63ffedabe722a8aeb16bf0c` it recorded
205/205 core and 135/135 installed consumer/host lanes before the twelve Phase 43
core lanes, the one Phase 43 host lane and the three Phase 43 libretro lanes were
added; those counts remain that run's observation.

The `6adaf8b8c3fb4933465f3f2c` pair of 2026-12-16 remains historical. At base
commit `72dad38a2b97458d90c1f9791bb65074c19140f5` and source tree SHA-256
`6c55759862a73aa6a5ea49b21c4b98326f3694da700918736a69cfd471bc9f1d` it recorded
198/198 core and 131/131 installed consumer/host lanes before the three Phase 41
core lanes, the four Phase 42 core lanes and the four Phase 42 host lanes were
added; those counts remain that run's observation.

The `728e0ae234dfa0c70bb81164` pair of 2026-12-16 remains historical. At base
commit `e4af973cbedc3284863ad6a6c679049fbd7202c8` and source tree SHA-256
`36045595af603edfdd5673d6c6078109d84178e2c989f615cc6c6a589c3e6cf3` it recorded
198/198 core and 131/131 installed consumer/host lanes before the 16 Phase 40
libretro lanes were added; those counts remain that run's observation.

The `7c193be5a23e98e5a4170f90` pair of 2026-12-16 remains historical. At base
commit `77264c5a9dcf6c0bb6e8b1cfd380dafd6618a800` and source tree SHA-256
`ea9b4b9b99f08f7ff8f06fc1a83508c61068c2ec412750e766429fab4bd46e0c` it recorded
190/190 core and 131/131 installed consumer/host lanes before the eight Phase 39
core lanes were added; those counts remain that run's observation.

The `2892550bc95af3a168e47cd4` pair of 2026-12-11 remains historical. At base
commit `ed6912fb2e11365ee434a713a4d0c0eeb045fbbb` and source tree SHA-256
`f80896372e6e5fbaaad9da7dd06b1f9392f4296c24f97365514a21d9fc74efda` it recorded
186/186 core and 131/131 installed consumer/host lanes before the four Phase 38
core lanes were added; those counts remain that run's observation.

The `1337e84033d03aae7e56b4aa` pair of 2026-12-10 remains historical. At base
commit `59e287f8c63491e3b718b128b4e2a3df9dd2c97c` and source tree SHA-256
`9af716317a5142979165e08e731c4251e8223a6b6c3c65a2f92c82e713212131` it recorded
172/172 core and 129/129 installed consumer/host lanes (102 consumer and 27 SDL3
host lanes) with SDL SDK/runtime 3.4.10, before the Phase 25 owner-launch lane
and the Phase 26 diagnostics lanes were added; its counts and SDL version remain
that run's observation.

The earlier `686bbf692e6611272a1af2ff` pair remains historical too. That sanitized
run emitted a recoverable UBSan shift diagnostic from `playfield_pixel` when a
test-only machine skipped `twx_tia_restart`; the current source guards the decode
at HBLANK and initializes that observer machine, and the current sanitized
transcript contains no runtime-error line.


The pair ran in the same Darwin/arm64 environment with one fresh core build and
one relocated consumer build per mode. Each transcript records the same source
base and source tree digest. The exact Beacon model, F6/F4 core routes, native
consumer routes and mutations, the Phase 24 object-probe and SDL3 object-picture
lanes with their controls, the missingno admission and differential lanes, and
the SDL3 positive routes and controls passed in both modes. Both Beacon receipts
report `boundary_controls=pass`: duplicate publication generations are rejected,
complete PCM intervals at the cue start and exact end are included, and intervals
crossing either boundary are excluded. The raster checker rejects unknown model
colors, checks sample coordinates before readback, and requires each positive
board receipt. Positive SDL routes run through a bounded wrapper that requires
exit 0, exact board-specific stdout, and empty stderr; its classifier control
rejects a nonzero exit even when stdout contains the matching success receipt.
Automated host evidence uses synthetic input and dummy software picture/audio
output; it does not measure physical devices or subjective output.

### Earlier stage breakdown (historical)

The per-stage table below belongs to the superseded `686bbf692e6611272a1af2ff`
run. The current run's per-stage timings are in its retained transcripts.

| Observed qualification stage, seconds | Regular | ASan+UBSan |
|---|---:|---:|
| Fresh DASM provisioning and adversarial controls | 1.91755 | 0.944391 |
| 2048 fixture admission | 0.142454 | 0.11076 |
| Finite scenario admission | 0.175856 | 0.131219 |
| F8 game admission | 0.0943687 | 0.0647793 |
| Beacon F6/16K admission | 0.230576 | 0.174975 |
| Beacon F4/32K admission | 0.309886 | 0.252117 |
| 25 core probe fixture generations, combined | 0.05482391 | 0.03739641 |
| Core configure / build / CTest | 0.573266 / 10.4475 / 8.39039 | 0.565338 / 10.8712 / 25.1048 |
| Core install / install relocation | 0.0283588 / 0.00596704 | 0.0258282 / 0.00501079 |
| External source, oracle and admitted fixture/image copies, six stages combined | 0.06208142 | 0.04941769 |
| External consumer configure / build / CTest | 0.626232 / 11.8092 / 11.4764 | 0.549052 / 14.0929 / 31.2469 |
| Complete mode | 50.1384 | 87.2431 |

These are qualification pipeline costs, not emulator throughput. Per-mode
totals include setup, compilation, checks and cleanup, and stayed below the
existing 180-second cap.

The snapshot-specific coverage below is the v0.4 qualification record and used
format-1 snapshots at 372 bytes. Current saves use formats 8/9 at 692 bytes; the
historical totals and timings remain tied to the recorded v0.4 binary. The
2026-12-04 receipt below predates format 3; the historical v0.12 pair above
included its then-current state-file qualification lane.

The snapshot-specific coverage adds nine core identities and twelve installed
consumer/host identities over the v0.3 inventory of 131 core and 82
consumer/host lanes. The core set is snapshot_identity, snapshot_contract,
snapshot_save_refusal, snapshot_restore_refusal,
snapshot_restore_preservation_control, snapshot_allocation,
snapshot_wire, snapshot_domains and sha256_known_answer. The installed
set is ten profile/board continuation pairs, installed_snapshot_continue_skip_restore
and installed_sdl3_state_files. installed_sdl3_events keeps its existing
identity but also verifies that refused F7 leaves the current machine and
session intact and able to continue.

The controls assert concrete failure behavior. Save refusal preserves caller
canaries and reports written=0. Restore refusal rejects malformed framing or
wrong cartridge identity while preserving live state and future output; the
separate comparator control confirms that a valid divergent restore is detected.
The skip-restore consumer control catches its intentionally divergent branch.
The UNIX-only state-file lane injects partial/zero writes, close failures and
replacement failures and confirms the previous complete bytes remain. The SDL
F7 event lane checks refusal preservation and continued guest execution. The
state-file lane is required on UNIX; other platforms were not observed here.
The existing SDL performance-control lane also ran exact snapshot report
parser controls; it passed in 0.64 s regular and 1.30 s sanitized. Those
historical parser assertions required the unique PASS status and an exact
372-byte extent on one anchored report line, and rejected split-line,
wrong-size, failure, PASS-prefix and duplicate-status reports. The current lane uses 692 bytes.
They extend an existing lane and are not included among
the 21 new snapshot-specific test identities.

Added lane cost, as reported by CTest (not emulator throughput):

| Group | Lanes | Regular | ASan + UBSan |
|---|---:|---:|---:|
| Snapshot API, wire, domain and hash checks (core) | 9 | 0.00 s | 0.45 s |
| Installed profile/board continuation and skip-restore | 11 | 0.00 s | 0.55 s |
| Transactional SDL state-file behavior (host) | 1 | 0.01 s | 0.06 s |
| Total snapshot-specific additions | 21 | 0.01 s | 1.06 s |

CTest prints each test duration to two decimal places. These are sums of the
reported per-test values, so the regular sub-hundredth values do not imply zero
execution cost. The expanded F7 preservation assertions share the pre-existing
installed_sdl3_events identity and are part of its full lane duration, rather
than a separately attributable row.

The whole canonical route was 26.08 s regular and 54.92 s sanitized, compared
with recorded v0.3 values of 27.98 s and 66.00 s. These differences include
fixture work, compiler/build variation and host load; they do not show that the
new snapshot lanes reduced route cost and are not emulator performance. Named
stage timings from the two retained transcripts are shown below, in seconds
(regular / ASan+UBSan). The 24 fixture-generation commands are summed; the
external-consumer copy rows retain the three distinct setup steps.

| Stage | Regular | ASan + UBSan |
|---|---:|---:|
| DASM provisioning and adversarial controls | 0.817 | 0.813 |
| 2048 / finite-scenario / F8 content admission | 0.078 / 0.097 / 0.052 | 0.079 / 0.105 / 0.055 |
| Core configure / build | 0.321 / 5.162 | 0.436 / 7.027 |
| Boot, input, console, RIOT, timing, audio, stack, edge and F-series fixture generation (24 steps) | 0.031 | 0.032 |
| Core CTest | 3.627 | 17.480 |
| Core install / relocation | 0.019 / 0.004 | 0.024 / 0.005 |
| External consumer source / oracle-fixture / admitted-fixture copy | 0.006 / 0.006 / 0.006 | 0.010 / 0.008 / 0.007 |
| Relocated consumer configure / build | 0.354 / 6.805 | 0.476 / 9.991 |
| Consumer and host CTest | 7.018 | 16.704 |
| Whole canonical mode (outer timer) | 26.077 | 54.918 |

Each mode provisioned the assembler once, admitted each fixture once, and built
the core and relocated consumer once. The regular and sanitized builds are
separate because their evidence requires distinct configurations. The
sanitized route used 31% of its 180-second bound, below the project's 80%
trigger. No matrix or timeout change was needed. The separate Release receipt
(sdl3-performance.md) reports save, restore and normal-advance observations
without treating qualification time as runtime cost.

Not run: the minimum supported CMake version, physical Atari hardware, and any
board or title beyond those named above. Remote CI is recorded as executed in
the Phase 44 evidence section, and the release workflow builds the Linux host
against the pinned SDL3 3.2.8 while the local paired runs use SDL 3.4.22. Real windows and audio devices
and human perception of picture and sound are recorded as `human_observed` in the
[human observation attestation](human-observation-v0.7.md); they are never
recorded as `passed`.
Selected-cut continuation agreement establishes within-build model consistency;
it does not establish original hardware accuracy, broader title/platform
compatibility or cross-build gameplay identity. This record is limited to the
two local configurations.

## Phase 25 owner-observed playable proof

The real-window, default-audio result is owned by the human observation
attestation in [human-observation-v0.7.md](human-observation-v0.7.md). The
current-commit build and launch commands are in the
[owner playable proof guide](owner-playable-proof.md): one
`cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/build-owner-proof.cmake`
build command and the `scripts/launch-beacon-relay.sh` F6/F4 launches. The host lane
`installed_sdl3_owner_launch_controls` proves only the isolation control: the
real probe under forced dummy drivers reports `video=dummy audio=dummy`, and the
copied launcher refuses dummy, offscreen or empty drivers. Automated lanes
remain dummy-driver-only and cannot contribute to the human result. The human
result is recorded only as `pending_human_observation` or `human_observed`;
it is never recorded as `passed`.

## Earlier run evidence (core-only inventory, historical)

| Run field | Value |
|---|---|
| Command | `cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/qualify.cmake` |
| Transcript directory | Each invocation prints its own local `build/qualification-<run-id>/`; transcripts are not distributed. |
| Source identity | Exact file SHA-256 values are listed below. |
| DASM source archive | SHA-256 `7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`; supplied locally, no fetch performed. The provisioner applies one documented portability patch (`REPLOOP.seek` widened to `uintptr_t` for 64-bit Windows); the archive digest and source revision are unchanged and every pinned output digest proves no assembled byte changes |

| Source file | SHA-256 |
|---|---|
| `CMakeLists.txt` | `69618bb6caaa8509d6b09f583c39c16c2e1c8eb88bf61835608cf68eb2af6279` |
| `scripts/check.cmake` | `0681fd2ba0e24b3700e665e7cb74c494918ebc59b346885eaac639dc9eeb64be` |
| `scripts/qualify.cmake` | `7f21802644ab991520ef66723e009a72d367812d51081d97558eb589e37bfd1d` |
| `scripts/provision-dasm.cmake` | `830b737c9a832e439c0e53e9144acc0d04fdbf957d0de0661e66b295d8cf1ff3` |
| `tests/provision_dasm_controls.cmake` | `b23e5fd2b202449df8cb0bf013655be17ed3d2bec1dc9a102f7e66542490bb76` |
| `tests/negative_controls.cmake` | `2eb3579abbb479e07232a3a61361e40016796c40848ed9f3eb55da5071e1dba5` |
| `tests/required-tests.cmake` | `4db383dd9709249578f43bff9dc23825ad076fd48ed57ebcec84e6b197c4f2a6` |
| `tests/fixtures/game2048/admission.cmake` | `80695e951d12a60f0be9d7639606bba713f3b8463d0af3110b17042ec56ac324` |
| `tests/fixtures/game2048/NOTICE.md` | `8ffac06dd05137eb85028d3e20b557e20c14743f97c1c4c0b9121ff2bd7e24ec` |
| `tests/fixtures/PROVENANCE.md` | `53dfbe7ccb930b12d6dda8645b7083acce567b65e7221ba9d09cea7a71bac842` |
| `tests/consumer/CMakeLists.txt` | `567dc52dda1687e9b25425a1f927b618bef5806b754cfc797cc77015193982ed` |
| `tests/CMakeLists.txt` | `f9870538c5233688d9cb99236465653fd03c68daedb4504caa575c4c07827aa5` |
| `tests/perf/diagnostic_perf.c` | `26731e283de565950439179dbcc5054c9fbeb7575d28f1947c7b439a76f3f10f` |
| `scripts/perf.cmake` | `163615b9ab59814fd4d71978f518ee513fde4c7495c0497aac4ce6afeff878b5` |

| Configuration | Required core tests | Required consumer tests | Canonical duration | Core archive SHA-256 | Consumer executable SHA-256 |
|---|---:|---:|---:|---|---|
| Regular | 30/30 passed | 15/15 passed | 23.8689 s | `86e2ff508f01c4583624f113932bd6bd251f69c2ecfbf83e7b804ed9b49bbd7e` | `60ca5955856b8ba37f26a1df8f96befadd0368f066e562f1428c8beeb77cb73b` |
| ASan + UBSan | 30/30 passed | 15/15 passed | 32.0558 s | `411cb966e4ffb084c91f6093871553c203ebb6c1819efb35c3653a3b54c65be2` | `96edb98e38c8b5126407637d1cfd7e487c30667213441db9c9ec832189e43016` |

The check confirmed the public core, measurement target and installed consumer
use C17. The measurement target uses the existing private sanitizer helper; in
the instrumented configuration its build uses ASan/UBSan, and the check found
the expected flags in core compile commands and in the single relocated
consumer's compile and link commands. The installed core export contained no
sanitizer flags. Both runs rebuilt DASM from a fresh unique extraction, ran the
required poisoned-cache and unsafe-path controls, and admitted the fixed
2,048-byte image. The fresh provisioning/control stage took 1.7045 seconds in
regular mode and 1.7263 seconds under sanitizers; one image-admission stage
(two clean assemblies compared for reproducibility) took about 0.506 seconds in each run. Existing cached source, Makefile and
binary were not executed or changed. Both runs rebuilt fourteen source-authored
4 KiB images and matched every identity in fixture provenance. Each run used a
single independent relocated consumer build; no downloads or runtime
dependencies were used. Per-stage timings and complete CTest results are in
the retained transcripts.

| Fixture | SHA-256 |
|---|---|
| `boot` | `2da56629c20efecec88758f6dad0a5632f0eccb96d4e5b0852789a6803ac969b` |
| `boot-variant` | `15bfebb95d36ba38baf5581525724a78dac03e43283c523e66bf3651fdfb1e10` |
| `input` | `98bde91e82e75eb77dbb09fee0e3eee0e68a0f8219f260171e1c307f67d66ed3` |
| `input-variant` | `3d0199985c15bd4b1a15479787ad89bd4d491608ea3df3f4bbcc0c9032f0e4d9` |
| `console` | `04cc237655b8c08e5e55269306e7cb019f35510cc0e4b1d60a1c2e50abc0c488` |
| `console-variant` | `8c2205c2c39cf9c676f99f58affd0234c7521dc8023d5b5e200f04ddd706c24e` |
| `riot-ports` | `b0cb7a2f0fc98aca6413306f053952b866f0a7904a5015658b708243f1fd8561` |
| `riot-ports-variant` | `cd35366abcb75da57e03fb59d7540587a1dd23bd52a01fd5f6611de1977742b5` |
| `riot-timer` | `9ecef00d09e2330327e378ed784b40aa740a9b74a58469fdcde064d5937a729a` |
| `riot-timer-variant` | `0676a7f30fdaa0f802d031b2d50998c32c43f0b2bce235a8506bae113a0ad516` |
| `timed-wsync` | `ba3552a6ac7ed773625cc5c86cdfbb05e5254c4ad97b31912f5b30073b8d9976` |
| `timed-wsync-variant` | `1ddb76a52fb4d848cc667dbeb752be91fe7d655f65522228ae6585d3fef222bb` |
| `audio` | `414e6e6017dc34a5cecb3ec8f0dc57fa3d6adaba13e729debedf3bacad3097dd` |
| `audio-variant` | `eef326e832ca7486b23d070954d1a5bafc2adb2ea9c220af34c455867cce7eb2` |

The canonical stage totals include the regular/instrumented core configure,
build, fixture generation, 30 core tests, package install/relocation, one
consumer configure/build and 15 consumer tests. The regular and instrumented
runs are intentionally separate configurations, not duplicate builds of the
same evidence. This host run is the only executed target in the support matrix.

## Earlier inventory review follow-up

After adding rejection of CTest `WILL_FAIL` on required lanes and its failing-direction control, both complete qualification routes passed again on the same host/toolchain: regular 12.9877 seconds and ASan/UBSan 21.37 seconds, each nineteen core and thirteen relocated-consumer tests. Raw transcripts are retained under ignored `build/qualification-<run-id>/`. These are local check costs, not emulator throughput. The updated inventory helper SHA-256 is `c4ca8d72eed5b8145d3753b88ea57080a2623e7f57c742e792cb4bba2dd23a5d`. All fourteen fixture identities are unchanged.

## Complete external fixture isolation

A final integration review found that Phase 2 probes still used the project check directory. The canonical harness now copies all fourteen admitted probe images outside the project and moves the original probe directory before running the relocated consumer. The external consumer receives only the copied probe directory. Both complete qualification routes passed with that original path absent. No emulation or fixture bytes changed.

Historical v0.1 check-script SHA-256: `46e8491f4dac0881a99e79a4b14f92457e1685589e4abeec7d44733733adb195`. The following historical run superseded v0.1 harness isolation evidence; it predates the current Phase 4 source/artifact tables above. Transcripts: ignored `build/qualification-<run-id>/`.

| Configuration | Required lanes | Canonical duration | Core archive SHA-256 | Consumer SHA-256 |
|---|---|---|---|---|
| regular | 19 + 13 passed | 7.92098 s | `04a10704bce9eaf64e93b1fffec4500f17ce86094833eb15f6021b520aba0494` | `d6ef4dda1e56f77c094617115e14fe81d25adbed9f0d7ccf3b863393934d3768` |
| asan-ubsan | 19 + 13 passed | 14.4145 s | `b073df62ab2822d658739330b2494484f12d6efcc8868f3cd9d8d3d7de17a25c` | `347090217150a23995cfd2756eecbb324d6a6b8fc1bfe92cdb986fa1c80da59f` |

## Board inventory coverage

The index names the required CTest lane as its evidence reference; host entries
name their required marker. Linux libretro is a separate inventory, independent
of whether a particular run enables it. Counts are core, consumer, host,
combined consumer and host, then libretro.

| Exact identity | Required suite | Expected receipt or diagnostic |
|---|---|---|
| `e0_guest` | `core` | `E0_GUEST_PASS board=e0-8k clocks=300 fetches=27 hotspot_data=3` |
| `e0_control_startup` | `core` | `CTest e0_control_startup` |
| `e0_control_neighbor` | `core` | `CTest e0_control_neighbor` |
| `e0_control_fixed` | `core` | `CTest e0_control_fixed` |
| `superchip_f8sc` | `core` | `SC_GUEST_PASS board=f8sc` |
| `superchip_f6sc` | `core` | `SC_GUEST_PASS board=f6sc` |
| `superchip_f4sc` | `core` | `SC_GUEST_PASS board=f4sc` |
| `superchip_control_window_not_modelled` | `core` | `SC_CONTROL_PASS model=window_not_modelled field=80` |
| `superchip_control_write_port_reads_rom` | `core` | `SC_CONTROL_PASS model=write_port_reads_rom field=82` |
| `superchip_control_single_port_mirror` | `core` | `SC_CONTROL_PASS model=single_port_mirror field=81` |
| `perf_baseline_controls` | `core` | `CTest perf_baseline_controls` |
| `game2048_content` | `core` | `CTest game2048_content` |
| `f8game_oracle` | `core` | `CTest f8game_oracle` |
| `f8game_oracle_wrong_expectation` | `core` | `CTest f8game_oracle_wrong_expectation` |
| `f8game_oracle_wrong_picture` | `core` | `CTest f8game_oracle_wrong_picture` |
| `f8game_content` | `core` | `CTest f8game_content` |
| `f8game_content_controls` | `core` | `CTest f8game_content_controls` |
| `game2048_content_controls` | `core` | `CTest game2048_content_controls` |
| `provision_dasm_controls` | `core` | `CTest provision_dasm_controls` |
| `cartridge_banked_tracer` | `core` | `CTest cartridge_banked_tracer` |
| `cartridge_banked_e0_tracer` | `core` | `CTest cartridge_banked_e0_tracer` |
| `cartridge_banked_e0_matrix` | `core` | `CTest cartridge_banked_e0_matrix` |
| `cartridge_banked_e0_snapshot` | `core` | `CTest cartridge_banked_e0_snapshot` |
| `cartridge_banked_sc_ports` | `core` | `CTest cartridge_banked_sc_ports` |
| `cartridge_banked_sc_snapshot` | `core` | `CTest cartridge_banked_sc_snapshot` |
| `cartridge_banked_sc_lifecycle` | `core` | `CTest cartridge_banked_sc_lifecycle` |
| `cartridge_banked_info` | `core` | `CTest cartridge_banked_info` |
| `cartridge_banked_extents` | `core` | `CTest cartridge_banked_extents` |
| `cartridge_banked_hotspots` | `core` | `CTest cartridge_banked_hotspots` |
| `cartridge_banked_policy` | `core` | `CTest cartridge_banked_policy` |
| `cartridge_banked_wrong_hotspot_bound_high` | `core` | `CTest cartridge_banked_wrong_hotspot_bound_high` |
| `cartridge_banked_wrong_hotspot_bound_low` | `core` | `CTest cartridge_banked_wrong_hotspot_bound_low` |
| `cartridge_banked_wrong_initial_bank` | `core` | `CTest cartridge_banked_wrong_initial_bank` |
| `cartridge_banked_cpu_access` | `core` | `CTest cartridge_banked_cpu_access` |
| `cartridge_banked_inspection` | `core` | `CTest cartridge_banked_inspection` |
| `cartridge_banked_cycle_value` | `core` | `CTest cartridge_banked_cycle_value` |
| `cartridge_banked_refusal_bank` | `core` | `CTest cartridge_banked_refusal_bank` |
| `cartridge_banked_wrong_cpu_expectation` | `core` | `CTest cartridge_banked_wrong_cpu_expectation` |
| `cartridge_banked_wrong_inspection_switch` | `core` | `CTest cartridge_banked_wrong_inspection_switch` |
| `cartridge_banked_wrong_cycle_value` | `core` | `CTest cartridge_banked_wrong_cycle_value` |
| `cartridge_banked_wrong_refusal_bank_reset` | `core` | `CTest cartridge_banked_wrong_refusal_bank_reset` |
| `cartridge_banked_wrong_size_inference` | `core` | `CTest cartridge_banked_wrong_size_inference` |
| `cartridge_banked_wrong_no_tail_zero` | `core` | `CTest cartridge_banked_wrong_no_tail_zero` |
| `cartridge_banked_wrong_commit_before_validate` | `core` | `CTest cartridge_banked_wrong_commit_before_validate` |
| `fseries_fixture_layout` | `core` | `CTest fseries_fixture_layout` |
| `fseries_fixture_layout_wrong_expectation` | `core` | `CTest fseries_fixture_layout_wrong_expectation` |
| `snapshot_identity` | `core` | `CTest snapshot_identity` |
| `snapshot_contract` | `core` | `CTest snapshot_contract` |
| `snapshot_save_refusal` | `core` | `CTest snapshot_save_refusal` |
| `snapshot_restore_refusal` | `core` | `CTest snapshot_restore_refusal` |
| `snapshot_restore_preservation_control` | `core` | `CTest snapshot_restore_preservation_control` |
| `snapshot_allocation` | `core` | `CTest snapshot_allocation` |
| `snapshot_wire` | `core` | `CTest snapshot_wire` |
| `snapshot_domains` | `core` | `CTest snapshot_domains` |
| `contract_documentation` | `core` | `CTest contract_documentation` |
| `required_inventory` | `core` | `CTest required_inventory` |
| `installed_snapshot_continue_diag_2k` | `consumer` | `CTest installed_snapshot_continue_diag_2k` |
| `installed_snapshot_continue_diag_4k` | `consumer` | `CTest installed_snapshot_continue_diag_4k` |
| `installed_snapshot_continue_diag_f8` | `consumer` | `CTest installed_snapshot_continue_diag_f8` |
| `installed_snapshot_continue_diag_f6` | `consumer` | `CTest installed_snapshot_continue_diag_f6` |
| `installed_snapshot_continue_diag_f4` | `consumer` | `CTest installed_snapshot_continue_diag_f4` |
| `installed_snapshot_continue_color_2k` | `consumer` | `CTest installed_snapshot_continue_color_2k` |
| `installed_snapshot_continue_color_4k` | `consumer` | `CTest installed_snapshot_continue_color_4k` |
| `installed_snapshot_continue_color_f8` | `consumer` | `CTest installed_snapshot_continue_color_f8` |
| `installed_snapshot_continue_color_f6` | `consumer` | `CTest installed_snapshot_continue_color_f6` |
| `installed_snapshot_continue_color_f4` | `consumer` | `CTest installed_snapshot_continue_color_f4` |
| `installed_snapshot_continue_skip_restore` | `consumer` | `CTest installed_snapshot_continue_skip_restore` |
| `installed_fseries_f8_reset_any` | `consumer` | `CTest installed_fseries_f8_reset_any` |
| `installed_fseries_f8_reset_any_wrong_expectation` | `consumer` | `CTest installed_fseries_f8_reset_any_wrong_expectation` |
| `installed_fseries_f8_main` | `consumer` | `CTest installed_fseries_f8_main` |
| `installed_fseries_f8_main_wrong_expectation` | `consumer` | `CTest installed_fseries_f8_main_wrong_expectation` |
| `installed_fseries_f8_main_no_progress` | `consumer` | `CTest installed_fseries_f8_main_no_progress` |
| `installed_fseries_f8_main_unsupported_stop` | `consumer` | `CTest installed_fseries_f8_main_unsupported_stop` |
| `installed_fseries_f8_main_wrong_board` | `consumer` | `CTest installed_fseries_f8_main_wrong_board` |
| `installed_fseries_f8_main_bank0_vector` | `consumer` | `CTest installed_fseries_f8_main_bank0_vector` |
| `installed_fseries_f6_reset_any` | `consumer` | `CTest installed_fseries_f6_reset_any` |
| `installed_fseries_f6_reset_any_wrong_expectation` | `consumer` | `CTest installed_fseries_f6_reset_any_wrong_expectation` |
| `installed_fseries_f6_main` | `consumer` | `CTest installed_fseries_f6_main` |
| `installed_fseries_f6_main_wrong_expectation` | `consumer` | `CTest installed_fseries_f6_main_wrong_expectation` |
| `installed_fseries_f6_main_no_progress` | `consumer` | `CTest installed_fseries_f6_main_no_progress` |
| `installed_fseries_f6_main_unsupported_stop` | `consumer` | `CTest installed_fseries_f6_main_unsupported_stop` |
| `installed_fseries_f6_main_wrong_board` | `consumer` | `CTest installed_fseries_f6_main_wrong_board` |
| `installed_fseries_f6_main_bank0_vector` | `consumer` | `CTest installed_fseries_f6_main_bank0_vector` |
| `installed_fseries_f4_reset_any` | `consumer` | `CTest installed_fseries_f4_reset_any` |
| `installed_fseries_f4_reset_any_wrong_expectation` | `consumer` | `CTest installed_fseries_f4_reset_any_wrong_expectation` |
| `installed_fseries_f4_main` | `consumer` | `CTest installed_fseries_f4_main` |
| `installed_fseries_f4_main_wrong_expectation` | `consumer` | `CTest installed_fseries_f4_main_wrong_expectation` |
| `installed_fseries_f4_main_no_progress` | `consumer` | `CTest installed_fseries_f4_main_no_progress` |
| `installed_fseries_f4_main_unsupported_stop` | `consumer` | `CTest installed_fseries_f4_main_unsupported_stop` |
| `installed_fseries_f4_main_wrong_board` | `consumer` | `CTest installed_fseries_f4_main_wrong_board` |
| `installed_fseries_f4_main_bank0_vector` | `consumer` | `CTest installed_fseries_f4_main_bank0_vector` |
| `installed_fseries_replace` | `consumer` | `CTest installed_fseries_replace` |
| `installed_fseries_replace_wrong_expectation` | `consumer` | `CTest installed_fseries_replace_wrong_expectation` |
| `installed_f8game_boot` | `consumer` | `CTest installed_f8game_boot` |
| `installed_f8game_boot_no_switch` | `consumer` | `CTest installed_f8game_boot_no_switch` |
| `installed_f8game_frames` | `consumer` | `CTest installed_f8game_frames` |
| `installed_f8game_frames_wrong_expectation` | `consumer` | `CTest installed_f8game_frames_wrong_expectation` |
| `installed_f8game_replay` | `consumer` | `CTest installed_f8game_replay` |
| `installed_f8game_replay_wrong_expectation` | `consumer` | `CTest installed_f8game_replay_wrong_expectation` |
| `installed_f8game_replay_no_progress` | `consumer` | `CTest installed_f8game_replay_no_progress` |
| `installed_f8game_replay_unsupported_stop` | `consumer` | `CTest installed_f8game_replay_unsupported_stop` |
| `installed_f8game_replay_no_switch` | `consumer` | `CTest installed_f8game_replay_no_switch` |
| `installed_f8game_replay_missing_output` | `consumer` | `CTest installed_f8game_replay_missing_output` |
| `installed_f8game_replay_wrong_pixel` | `consumer` | `CTest installed_f8game_replay_wrong_pixel` |
| `installed_f8game_replay_wrong_audio` | `consumer` | `CTest installed_f8game_replay_wrong_audio` |
| `profile_board_orthogonality` | `core` | `CTest profile_board_orthogonality` |
| `host_board_parity` | `core` | `CTest host_board_parity` |
| `host_board_parity_controls` | `core` | `CTest host_board_parity_controls` |
| `installed_sdl3_files` | `host` | `SDL3_FILES_PASS` |
| `installed_sdl3_events` | `host` | `SDL3_EVENTS_PASS` |
| `installed_sdl3_perf_controls` | `host` | `PERF_CONTROLS_PASS` |
| `installed_sdl3_f8game` | `host` | `SDL3_F8GAME_PASS` |
| `libretro_mapper_options` | `libretro` | `CTest libretro_mapper_options` |
| `libretro_mapper_options_auto_present` | `libretro` | `CTest libretro_mapper_options_auto_present` |
| `libretro_mapper_options_accepted_wrong_size` | `libretro` | `CTest libretro_mapper_options_accepted_wrong_size` |
| `libretro_mapper_options_applied_live_change` | `libretro` | `CTest libretro_mapper_options_applied_live_change` |
| `libretro_savestate` | `libretro` | `CTest libretro_savestate` |
| `libretro_savestate_refusal` | `libretro` | `CTest libretro_savestate_refusal` |
| `libretro_savestate_legacy_extents` | `libretro` | `CTest libretro_savestate_legacy_extents` |
| `libretro_savestate_legacy_refusal` | `libretro` | `CTest libretro_savestate_legacy_refusal` |
| `libretro_savestate_context` | `libretro` | `CTest libretro_savestate_context` |
| `libretro_savestate_preservation` | `libretro` | `CTest libretro_savestate_preservation` |
| `libretro_savestate_pcm_control` | `libretro` | `CTest libretro_savestate_pcm_control` |

| Platform | Required totals |
|---|---|
| `UNIX` | `274/103/41/144/124` |
| `non-UNIX` | `267/103/36/139/124` |

## Control matrix for banked cartridges, the F8 game and host selection

Each claim below is defended by a registered lane that is expected to fail for
its own intended reason. The lane passes only when the guarded program prints
the diagnostic in the third column, so a control that fails for a harness error,
a crash or a different check does not count. Every lane named here is in the
fail-closed required inventory (`tests/required-tests.cmake`); the documentation
gate in `scripts/check.cmake` fails with `INVENTORY_MATRIX_MISSING` naming any
lane that is absent from this section or from that inventory. The cartridge
case names (`hotspots`, `extents`, `policy`, `inspection`, `cpu_access`,
`cycle_value`, `refusal_bank`) are those of the in-tree banked cartridge test.
Each SuperChip control runs against F8SC, F6SC and F4SC and must reject its
named alternative for every board. The positive guests are `superchip_f8sc`,
`superchip_f6sc` and `superchip_f4sc`. Each control reports the rejection per
board and emits its required `SC_CONTROL_PASS` marker only after all three pass;
an explicit guest or control failure also fails the CTest lane.

| Claim | Inventoried lane or lanes | Required diagnostic |
|---|---|---|
| Current snapshot reset model | `snapshot_wire` | `SNAPSHOT65_GOLDEN_PASS boards=9 profiles=3 cases=27` |
| Historical snapshot domain and defaults | `snapshot_domains` | `SNAPSHOT_LEGACY_PASS rows=7 boards=5 profiles=3 accepted=90` |
| Five-board current-to-historical projection | `cartridge_banked_tracer` | `SNAPSHOT65_PARITY_PASS projected=15 current=692` |
| Snapshot refusal and preservation | `cartridge_banked_sc_snapshot` | `SNAPSHOT65_REFUSAL_PASS legacy=7 impossible=4 cross_board=both` |
| New-board guest continuation | `cartridge_banked_sc_snapshot` | `SNAPSHOT65_CONTINUE_PASS boards=4 profiles=3 fixed=12` |
| E0 startup and reset | `cartridge_banked_e0_tracer` | `E0_TRACER_PASS startup=456 fixed=7 reset=456` |
| E0 selectors, aliases and read/write | `cartridge_banked_e0_matrix` | `E0_MATRIX_PASS aliases=8 banks=8 selectors=3 directions=2` |
| E0 snapshot refusal and continuation | `cartridge_banked_e0_snapshot` | `E0_SNAPSHOT_PASS profiles=3 legacy=1-7 continuation=96` |
| E0 fixed-bank guest | `e0_guest` | `E0_GUEST_PASS board=e0-8k clocks=300 fetches=27 hotspot_data=3` |
| E0 alternate startup rejected | `e0_control_startup` | `E0_CONTROL_REJECTED model=startup field=80` |
| E0 expanded neighbor rejected | `e0_control_neighbor` | `E0_CONTROL_REJECTED model=neighbor field=8A` |
| E0 moved fixed bank rejected | `e0_control_fixed` | `E0_CONTROL_REJECTED model=fixed field=8B` |
| SuperChip missing window | `superchip_control_window_not_modelled` | `SC_CONTROL_PASS model=window_not_modelled field=80` |
| SuperChip write-port read returns ROM | `superchip_control_write_port_reads_rom` | `SC_CONTROL_PASS model=write_port_reads_rom field=82` |
| SuperChip mirrored write ports | `superchip_control_single_port_mirror` | `SC_CONTROL_PASS model=single_port_mirror field=81` |
| Bound removal: the hotspot range bound | `cartridge_banked_wrong_hotspot_bound_high`, `cartridge_banked_wrong_hotspot_bound_low` | `ORACLE_MISMATCH: hotspots field=neighbor_above`; `ORACLE_MISMATCH: hotspots field=neighbor_below` |
| Bound removal: the host file read cap | `installed_sdl3_files` (host) | the lane requires a read total of extent plus one, no write past the 32769-byte buffer, and an extent error for an oversized file; the pass line is `SDL3_FILES_PASS:` |
| Commit before validate | `cartridge_banked_wrong_commit_before_validate` | `ORACLE_MISMATCH: extents field=image` |
| Side-effecting inspection | `cartridge_banked_wrong_inspection_switch` | `ORACLE_MISMATCH: inspection field=bank` |
| Size inference reintroduced (core) | `cartridge_banked_wrong_size_inference` | `ORACLE_MISMATCH: extents field=status` |
| Size inference reintroduced (installed wrong board) | `installed_fseries_f8_main_wrong_board`, `installed_fseries_f6_main_wrong_board`, `installed_fseries_f4_main_wrong_board` | `ORACLE_MISMATCH: load status` |
| No tail zeroing | `cartridge_banked_wrong_no_tail_zero` | `ORACLE_MISMATCH: extents field=tail` |
| Wrong initial bank (core) | `cartridge_banked_wrong_initial_bank` | `ORACLE_MISMATCH: policy field=bank` |
| Wrong initial bank (installed bank 0 vector) | `installed_fseries_f8_main_bank0_vector`, `installed_fseries_f6_main_bank0_vector`, `installed_fseries_f4_main_bank0_vector` | `ORACLE_MISMATCH: starting bank marker expected 0xa5 actual 0xee` |
| Wrong expectation: core cartridge, cycle, refusal and layout | `cartridge_banked_wrong_cpu_expectation`, `cartridge_banked_wrong_cycle_value`, `cartridge_banked_wrong_refusal_bank_reset`, `fseries_fixture_layout_wrong_expectation` | `ORACLE_MISMATCH: cpu_access field=ram`; `ORACLE_MISMATCH: cycle_value field=value`; `ORACLE_MISMATCH: refusal_bank field=bank`; `ORACLE_MISMATCH: fseries layout` |
| Wrong expectation: installed F-series boards | `installed_fseries_f8_reset_any_wrong_expectation`, `installed_fseries_f6_reset_any_wrong_expectation`, `installed_fseries_f4_reset_any_wrong_expectation`, `installed_fseries_f8_main_wrong_expectation`, `installed_fseries_f6_main_wrong_expectation`, `installed_fseries_f4_main_wrong_expectation`, `installed_fseries_replace_wrong_expectation` | `ORACLE_MISMATCH: RAM offset` |
| No progress and unsupported stop: installed F-series boards | `installed_fseries_f8_main_no_progress`, `installed_fseries_f6_main_no_progress`, `installed_fseries_f4_main_no_progress`, `installed_fseries_f8_main_unsupported_stop`, `installed_fseries_f6_main_unsupported_stop`, `installed_fseries_f4_main_unsupported_stop` | `ORACLE_MISMATCH: no progress`; `ORACLE_MISMATCH: unsupported stop` |
| Wrong expectation: the game oracle | `f8game_oracle_wrong_expectation`, `f8game_oracle_wrong_picture` | `ORACLE_MISMATCH: f8game anchor`; `ORACLE_MISMATCH: f8game picture` |
| Wrong expectation: the game replay and early frame lengths | `installed_f8game_frames`, `installed_f8game_replay_wrong_expectation`, `installed_f8game_frames_wrong_expectation` | `ORACLE_MISMATCH: RAM cell`; `ORACLE_MISMATCH: frame length call 0` |
| Wrong expectation: the content lanes | `f8game_content_controls`, `game2048_content_controls` | every rejected case must print its own diagnostic kind and no other (layout kinds size, vector, common, signature, stub, hotspot, filler and symbol for the game image) |
| No progress, unsupported stop and no bank switch: the game | `installed_f8game_replay_no_progress`, `installed_f8game_replay_unsupported_stop`, `installed_f8game_replay_no_switch`, `installed_f8game_boot_no_switch` | `ORACLE_MISMATCH: no progress`; `ORACLE_MISMATCH: unsupported stop`; `ORACLE_MISMATCH: bank signature LOGICBANK expected 0xb0 actual 0x00` (both no-switch lanes) |
| Missing output, wrong pixel and wrong audio: the game replay | `installed_f8game_replay_missing_output`, `installed_f8game_replay_wrong_pixel`, `installed_f8game_replay_wrong_audio` | `MISSING_OUTPUT: full raw A/V prefix required`; `PIXEL_MISMATCH: frame`; `AUDIO_MISMATCH: frame` |
| Host game lane perturbations | `installed_sdl3_f8game` (host) | five pixel perturbations (position, score, shift, color, band) must each fail, an empty presentation must be reported missing, and a wrong score must fail the RAM comparison; the pass line is `SDL3_F8GAME_PASS:` with `controls=7` |
| Admission and layout poison cases | `f8game_content`, `f8game_content_controls`, `game2048_content`, `game2048_content_controls`, `provision_dasm_controls` | each poisoned input must be refused with its named admission or layout diagnostic; accepting it, or refusing it for a different reason, fails the lane |
| Baseline preparer refusals that do not need git history | `perf_baseline_controls`, `installed_sdl3_perf_controls` (host) | `PERF_BASELINE_CONTROLS_PASS cases=` in default mode; the history-dependent refusals and the positive extraction belong to the preparer's history mode, recorded in the performance record, and are not part of the canonical inventory |
| Documentation gates for the performance record and the oracle provenance | `contract_documentation`, `required_inventory` | `DOCUMENTATION_FIELD_MISSING`, `DOCUMENTATION_PRIVATE_PATH` or an inventory classification for a missing, disabled or skipped lane |

A control must fail for its own diagnostic, not for a harness error: each
registration pins its diagnostic with a required output pattern, and the
positive lane for the same subject must pass first. A claim with no failing lane
is a gap, not a pass.

## Beacon Relay route and control matrix

Each exact identity below is registered in the required core, installed
consumer, or SDL3 host suite. Negative controls pass only for their listed
diagnostic; the named lane receipt is emitted after its bounded wrapper checks
the child exit and output. The inventory and documentation gate independently
check this complete set. Frame and PCM sample indices vary with the observed
checkpoint; their surrounding diagnostic fields are fixed.

| Exact identity | Required suite | Expected receipt or diagnostic |
|---|---|---|
| `beacon_relay_model` | core | `BEACON_MODEL_PASS: f6-16k and f4-32k routes, raster and PCM anchors` |
| `beacon_relay_model_wrong_state` | core | `ORACLE_MISMATCH: beacon state field=cursor` |
| `beacon_relay_model_wrong_raster` | core | `ORACLE_MISMATCH: beacon raster field=first_collection_pixel` |
| `beacon_relay_model_wrong_pcm` | core | `ORACLE_MISMATCH: beacon pcm field=row140_sample` |
| `beacon_relay_f6_route` | core | `BEACON_ROUTE_PASS` |
| `beacon_relay_f4_route` | core | `BEACON_ROUTE_PASS` |
| `beacon_relay_layout_controls` | core | `BEACON_LAYOUT_CONTROLS_PASS` |
| `beacon_relay_content_controls` | core | `BEACON_CONTENT_CONTROLS_PASS` |
| `beacon_route_control_classifier` | core | `BEACON_CONTROL_CLASSIFIER_PASS` |
| `installed_beacon_native_f6_route` | consumer | `BEACON_NATIVE_ROUTE_PASS: board=f6-16k stages=4` |
| `installed_beacon_native_f4_route` | consumer | `BEACON_NATIVE_ROUTE_PASS: board=f4-32k stages=8` |
| `installed_beacon_native_f6_target_bank0` | consumer | `INSTALLED_BEACON_NATIVE_F6_TARGET_BANK0_PASS: TARGET_MISMATCH: board=f6-16k frame=<n> cell=3 expected=0x03 actual=0x04` |
| `installed_beacon_native_f6_target_bank1` | consumer | `INSTALLED_BEACON_NATIVE_F6_TARGET_BANK1_PASS: TARGET_MISMATCH: board=f6-16k frame=<n> cell=3 expected=0x01 actual=0x02` |
| `installed_beacon_native_f6_target_bank2` | consumer | `INSTALLED_BEACON_NATIVE_F6_TARGET_BANK2_PASS: TARGET_MISMATCH: board=f6-16k frame=<n> cell=3 expected=0x09 actual=0x0a` |
| `installed_beacon_native_f6_target_bank3` | consumer | `INSTALLED_BEACON_NATIVE_F6_TARGET_BANK3_PASS: TARGET_MISMATCH: board=f6-16k frame=<n> cell=3 expected=0x0e actual=0x0f` |
| `installed_beacon_native_f4_target_bank0` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK0_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x02 actual=0x03` |
| `installed_beacon_native_f4_target_bank1` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK1_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x01 actual=0x02` |
| `installed_beacon_native_f4_target_bank2` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK2_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x06 actual=0x07` |
| `installed_beacon_native_f4_target_bank3` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK3_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x04 actual=0x05` |
| `installed_beacon_native_f4_target_bank4` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK4_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x0b actual=0x0c` |
| `installed_beacon_native_f4_target_bank5` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK5_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x08 actual=0x09` |
| `installed_beacon_native_f4_target_bank6` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK6_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x0d actual=0x0e` |
| `installed_beacon_native_f4_target_bank7` | consumer | `INSTALLED_BEACON_NATIVE_F4_TARGET_BANK7_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x07 actual=0x08` |
| `installed_beacon_native_f6_transition_redirect` | consumer | `INSTALLED_BEACON_NATIVE_F6_TRANSITION_REDIRECT_PASS: BANK_MISMATCH: board=f6-16k frame=<n> cell=4 expected=0x61 actual=0x62` |
| `installed_beacon_native_f6_transition_missing` | consumer | `INSTALLED_BEACON_NATIVE_F6_TRANSITION_MISSING_PASS: BANK_MISMATCH: board=f6-16k frame=<n> cell=4 expected=0x61 actual=0x60` |
| `installed_beacon_native_f4_transition_redirect` | consumer | `INSTALLED_BEACON_NATIVE_F4_TRANSITION_REDIRECT_PASS: BANK_MISMATCH: board=f4-32k frame=<n> cell=4 expected=0x41 actual=0x42` |
| `installed_beacon_native_f4_transition_missing` | consumer | `INSTALLED_BEACON_NATIVE_F4_TRANSITION_MISSING_PASS: BANK_MISMATCH: board=f4-32k frame=<n> cell=4 expected=0x41 actual=0x40` |
| `installed_sdl3_beacon_f6_route` | SDL3 host | `SDL3_BEACON_F6_PASS: board=f6-16k stages=4` |
| `installed_sdl3_beacon_f4_route` | SDL3 host | `SDL3_BEACON_F4_PASS: board=f4-32k stages=8` |
| `installed_sdl3_beacon_stalled_progress` | SDL3 host | `INSTALLED_SDL3_BEACON_STALLED_PROGRESS_PASS: NO_PROGRESS: board=f6-16k checkpoint=title idle inverse rational host clock did not drain exactly the requested chunk` |
| `installed_sdl3_beacon_wrong_state` | SDL3 host | `INSTALLED_SDL3_BEACON_WRONG_STATE_PASS: STATE_MISMATCH: board=f6-16k checkpoint=fresh title start frame=<n> cell=1 expected=0x01 actual=0x00` |
| `installed_sdl3_beacon_wrong_picture` | SDL3 host | `INSTALLED_SDL3_BEACON_WRONG_PICTURE_PASS: PICTURE_MISMATCH: board=f6-16k checkpoint=active stage 1 fresh full-crop readback differs at source pixel (74,35)` |
| `installed_sdl3_beacon_wrong_audio` | SDL3 host | `INSTALLED_SDL3_BEACON_WRONG_AUDIO_PASS: PCM_MISMATCH: board=f6-16k checkpoint=fourth-frame cue submitted sample index=<n> differs from independent interval/filter model` |
| `installed_sdl3_beacon_missing_picture` | SDL3 host | `INSTALLED_SDL3_BEACON_MISSING_PICTURE_PASS: MISSING_OUTPUT: board=f4-32k checkpoint=active stage 1 checkpoint did not perform one fresh readback and real present` |
| `installed_sdl3_beacon_missing_audio` | SDL3 host | `INSTALLED_SDL3_BEACON_MISSING_AUDIO_PASS: MISSING_OUTPUT: board=f4-32k checkpoint=collection cue bounded cue PCM was not captured contiguously before SDL submission` |

The two F4 `MISSING_OUTPUT` cases are separate witnesses: active-stage
picture readback plus real presentation, and collection-cue PCM capture before
submission. The F6 picture, submitted-PCM and stalled-progress controls retain
their distinct `PICTURE_MISMATCH`, `PCM_MISMATCH` and `NO_PROGRESS` results.

## Phase 24 installed evidence and external cross-check matrix

Each exact identity below is registered in the required core, installed consumer
or SDL3 host suite and in `tests/required-tests.cmake`. A negative control passes
only for its own diagnostic; the positive lane for the same subject must pass
first. The documentation gate in `scripts/check.cmake` fails with
`INVENTORY_MATRIX_MISSING` naming any lane absent from this section or from the
fail-closed required inventory. The object-picture and missingno counts are
pinned; only the Beacon `frame=<n>`/`sample index=<n>` indices and the
object-probe `0x..` values remain run-dependent placeholders.

| Exact lane | Expected receipt or diagnostic |
|---|---|
| `installed_object_probe` | `OBJECT_PROBE_PASS` |
| `installed_object_probe_wrong_expectation` | `ORACLE_MISMATCH: RAM offset 0x.. expected 0x.. actual 0x..` |
| `installed_object_probe_no_progress` | `ORACLE_MISMATCH: no progress` |
| `installed_object_probe_unsupported_stop` | `ORACLE_MISMATCH: unsupported stop` |
| `installed_object_probe_wrong_sample` | `ORACLE_MISMATCH: raw sample clock=.. expected color=.. flags=.. actual color=.. flags=..` |
| `installed_sdl3_object_picture` | `SDL3_OBJECT_PICTURE_PASS: frame=0 pixels=30720 controls=3 synthetic input software picture` |
| `installed_sdl3_object_picture_wrong_pixel` | `SDL3_OBJECT_PICTURE_WRONG_PIXEL_PASS: PICTURE_MISMATCH: source pixel (74,35)` |
| `installed_sdl3_object_picture_missing_readback` | `SDL3_OBJECT_PICTURE_MISSING_READBACK_PASS: MISSING_OUTPUT: no fresh readback and present` |
| `installed_sdl3_object_picture_stale_frame` | `SDL3_OBJECT_PICTURE_STALE_FRAME_PASS: STATE_MISMATCH: stale publication` |
| `missingno_manifest_verify` | `MISSINGNO_VERIFY_SUBSET_OK files=24` |
| `missingno_admission` | `MISSINGNO_ADMISSION_OK tests=19 selected=19` |
| `missingno_selftest` | `MISSINGNO_SELFTEST_PASS tests=19 selected=19` |
| `missingno_manifest_wrong_digest` | `MISSINGNO_MANIFEST_DIGEST` |
| `missingno_manifest_missing_file` | `MISSINGNO_MANIFEST_MISSING` |
| `missingno_manifest_extra_file` | `MISSINGNO_MANIFEST_EXTRA` |
| `missingno_license_altered` | `MISSINGNO_LICENSE_ALTERED` |
| `missingno_notice_missing` | `MISSINGNO_NOTICE_MISSING` |
| `missingno_notice_private` | `MISSINGNO_NOTICE_PRIVATE` |
| `missingno_screenshot_rejected` | `MISSINGNO_SCREENSHOT_REJECTED` |
| `missingno_selftest_wrong_verdict` | `ORACLE_MISMATCH: missingno verdict` |
| `missingno_selftest_missing_image` | `CONTENT_INPUT_FAILURE: missingno image missing` |
| `missingno_selftest_bad_digest` | `CONTENT_INPUT_FAILURE: missingno image digest` |
| `missingno_selftest_no_progress` | `ORACLE_MISMATCH: no progress` |
| `missingno_selftest_unsupported_stop` | `ORACLE_MISMATCH: unsupported stop` |

The `installed_object_probe` positive lane drives the authored object-probe guest
through the installed public API only and compares literal RIOT RAM cells and raw
A/V samples; its four controls perturb one expectation, the progress path, the
stop classification and one raw sample. The SDL3 lane publishes the same guest's
picture through the production host under the dummy drivers and compares the
hidden software readback; its controls force a wrong pixel, a missing fresh
readback and a stale publication. The missingno lanes verify the committed MIT
source subset offline, assemble the selected RAM-verdict tests once per mode, and
run them in one bounded differential runner; no screenshot or emulator-output
expectation is used.

## Phase 26 first-fault diagnostics matrix

Each exact identity below is registered in the required core suite or the SDL3
host suite and in `tests/required-tests.cmake`. The documentation gate in
`scripts/check.cmake` fails with `INVENTORY_MATRIX_MISSING` naming any lane
absent from this section or from the fail-closed required inventory. The ten
core lanes prove the append-only public record layout, the capture timing and
PC semantics, and the named negative controls; the host lane proves the bounded
fixed-text surfacing. Diagnostics never appear in a snapshot and do not change
machine output when absent.

| Exact lane | Expected receipt or diagnostic |
|---|---|
| `diagnostics_api_layout` | `DIAGNOSTICS_API_LAYOUT_PASS` |
| `diagnostics_first_fault` | `DIAGNOSTICS_FIRST_FAULT_PASS` |
| `diagnostics_wrong_stop_site` | `DIAGNOSTICS_WRONG_STOP_SITE_PASS` |
| `diagnostics_missing_capture` | `DIAGNOSTICS_MISSING_CAPTURE_PASS` |
| `diagnostics_ring_wrap` | `DIAGNOSTICS_RING_WRAP_PASS` |
| `diagnostics_overflow_sequence` | `DIAGNOSTICS_OVERFLOW_SEQUENCE_PASS` |
| `diagnostics_canary_bounds` | `DIAGNOSTICS_CANARY_BOUNDS_PASS` |
| `diagnostics_bit_identity` | `DIAGNOSTICS_BIT_IDENTITY_PASS` |
| `diagnostics_snapshot_isolation` | `DIAGNOSTICS_SNAPSHOT_ISOLATION_PASS` |
| `diagnostics_no_allocation` | `DIAGNOSTICS_NO_ALLOCATION_PASS` |
| `installed_sdl3_first_fault` | `SDL3_FIRST_FAULT_PASS: FIRST_FAULT: pc=<hex> opcode=<hex> stage=<stage> clock=<n> reason=<reason> domain=<domain> seq=<n>` |

The `diagnostics_wrong_stop_site` control fails if capture moves after the stop
bookkeeping is overwritten; `diagnostics_missing_capture` proves a detached or
absent ring stays empty; `diagnostics_ring_wrap` and
`diagnostics_overflow_sequence` prove oldest-event eviction, the overwrite count
and a monotonic sequence; `diagnostics_canary_bounds` proves a mismatched
ownership canary sets the corrupt flag instead of writing; and
`diagnostics_bit_identity`, `diagnostics_snapshot_isolation` and
`diagnostics_no_allocation` prove unchanged output, snapshot isolation and zero
core allocation after setup. The host lane captures real stderr and requires
exactly one bounded, path-free `FIRST_FAULT` line with the listed fields.

## Phase 25-28 lane registration and v0.7 control matrix

The ten Phase 26 diagnostics core lanes and `installed_sdl3_first_fault` are
enumerated in the [Phase 26 first-fault diagnostics matrix](#phase-26-first-fault-diagnostics-matrix)
and are not duplicated here. This section records the remaining v0.7 lane delta
and the one deliberate exclusion. The documentation gate in `scripts/check.cmake`
extracts this section, cross-checks each named lane against
`tests/required-tests.cmake`, and fails with `INVENTORY_MATRIX_MISSING` or
`INVENTORY_EXCLUSION_VIOLATION` when a lane is missing, extra or wrongly
registered.

| Lane | Phase | Registration and named control |
|---|---|---|
| `installed_sdl3_owner_launch_controls` | 25 | Required SDL3 host lane on UNIX only: the copied launcher is POSIX `sh`, so non-UNIX hosts record this row but correctly omit the lane from the required inventory. The owner-launch isolation control proves the real probe under forced dummy reports `video=dummy audio=dummy`, the copied launcher refuses forced dummy and a comma-list containing dummy, the parser matrix refuses dummy/offscreen/empty/null-sentinel/malformed lines plus traversal and absolute manifest paths, and the `--check` preflight reports readiness without execing the host. |
| `snapshot_domains` | 27 | Phase 27 added no new lane. The existing required core lane `snapshot_domains` already covers the domain partition; the Phase 27 work registers no additional identity. |
| `installed_sdl3_pacing` | 28 | Required SDL3 host lane. The deterministic pacing control covers integer entitlement and debt, reversal and overflow, four bounded chunks, event and sleep handling, and truthful stop prefixes without wall-clock measurement. |

The v0.7 delta is 12 required lanes: the 10 Phase 26 diagnostics core lanes plus
2 host lanes (`installed_sdl3_first_fault` and
`installed_sdl3_owner_launch_controls`). Phase 27 added no lane.

Two Phase 28 lanes, `opt_in_sdl3_paced_lane` and
`opt_in_sdl3_paced_starve_control`, are deliberately excluded from the
fail-closed inventory under PACE-04 because the canonical check must stay
deterministic and load-insensitive. They remain opt-in host lanes registered
outside the required manifest, so the v0.7 delta is 2 excluded lanes rather than
every new lane being registered.

The exact arithmetic is 12 required lanes (10 core plus 2 host), 2 excluded
lanes, 186 core lanes (172 pre-Phase-26 plus 10 Phase 26 plus 4 Phase 30), 29 SDL3 host lanes
(27 pre-Phase-25 plus one Phase 25 lane plus one Phase 26 lane), and 131
installed lanes (102 installed consumer lanes plus 29 SDL3 host lanes).

## Phase 30 libretro build lane and control matrix

Phase 30 adds an opt-in Linux x86_64 libretro core and an offline lane that
qualifies it. The four `libretro_include_guard*` lanes are platform-independent
core lanes registered in `tests/required-tests.cmake`; `libretro_inventory` is a
Linux-only lane registered with the libretro target in
`hosts/libretro/CMakeLists.txt`, and the remaining fourteen Linux-only lanes are
registered only when `TWX_BUILD_LIBRETRO` is configured on Linux x86_64 and are
listed in `TWX_REQUIRED_LIBRETRO_TESTS`. The fail-closed inventory subtracts the
four include-guard lanes and `libretro_inventory` itself from the registered
`libretro_*` names and requires the remaining set to equal the fourteen
Linux-only lanes exactly. The lane toolchain is the
`twx-libretro-build:ubuntu24.04` image with GCC 13.3.0, CMake 3.28.3, binutils
2.42, `file` 5.45 and glibc 2.39. The Dockerfile pins `ubuntu:24.04` by digest;
`check-libretro.sh` records the image ID and asserts it against the recorded
value when it reuses an existing image (or when `TWX_LIBRETRO_IMAGE_ID` is
supplied); `--provision-only` and a fresh build report the new ID for recording
before the assertion, and the in-container lane fails closed if any of those
five tool versions drift.

| Lane | Phase | Registration and named control |
|---|---|---|
| `libretro_api_contract` | 30 | Release artifact contract: ELF64 x86-64 DYN, exactly the 25 API v1 exports, libc-only `NEEDED`, no `SONAME`/`RPATH`/`RUNPATH`/`TEXTREL`, no `twx_`/SDL dynamic symbol and a glibc floor at or below 2.39. Marker `LIBRETRO_API_CONTRACT_PASS`. |
| `libretro_api_contract_missing_export` | 30 | Named control: a fixture missing one required export is rejected with its own diagnostic. |
| `libretro_api_contract_extra_export` | 30 | Named control: a fixture with one extra export is rejected with its own diagnostic. |
| `libretro_api_contract_forbidden_needed` | 30 | Named control: a fixture linking a non-libc library is rejected with its own diagnostic. |
| `libretro_api_contract_forbidden_dynamic_entry` | 30 | Named control: a fixture carrying a forbidden dynamic entry is rejected with its own diagnostic. |
| `libretro_api_contract_wrong_class` | 30 | Named control: a wrong ELF class is rejected with its own diagnostic. |
| `libretro_api_contract_wrong_machine` | 30 | Named control: a wrong ELF machine is rejected with its own diagnostic. |
| `libretro_api_contract_glibc_too_new` | 30 | Named control: a glibc requirement above the ceiling is rejected with its own diagnostic. |
| `libretro_dlopen_lifecycle` | 30 | The real module is dlopened with `RTLD_NOW` and driven through three init/load/run/unload/deinit/dlclose/reload cycles; all 25 names resolve, the stubs are exercised, callbacks never fire after unload, and each cycle passes a LeakSanitizer check. Marker `LIBRETRO_DLOPEN_LIFECYCLE_PASS`. |
| `libretro_dlopen_lifecycle_wrong_expectation` | 30 | Oracle control: an inverted expectation must be rejected. |
| `libretro_mapper_options` | 30 | `twx_mapper` registers through v2/v1/v0 with exactly five values and the `unbanked-4k` default, wrong-size content is refused for all five boards before any machine exists, and a post-load change reports a restart requirement without applying it. Marker `LIBRETRO_MAPPER_OPTIONS_PASS`. |
| `libretro_mapper_options_auto_present` | 30 | Named control: an `auto` value must be rejected. |
| `libretro_mapper_options_accepted_wrong_size` | 30 | Named control: accepting wrong-size content must be rejected. |
| `libretro_mapper_options_applied_live_change` | 30 | Named control: applying a live mapper change must be rejected. |
| `libretro_include_guard` | 30 | Every adapter translation unit includes only `libretro.h`, its internal headers (`instance.h`, `video.h`), the SDL-free `presentation.h`, the public native header or an allowlisted C standard header, and every file under `src/`, `include/` and `hosts/sdl3/` matches the recorded SHA-256 baseline. Marker `LIBRETRO_INCLUDE_GUARD_PASS`. |
| `libretro_include_guard_forbidden_include` | 30 | Named control: a forbidden include must be rejected. |
| `libretro_include_guard_baseline_drift` | 30 | Named control: a flipped protected-tree hash must be rejected. |
| `libretro_include_guard_baseline_missing_file` | 30 | Named control: a removed protected-tree file must be rejected. |
| `libretro_inventory` | 30 | Fail-closed Linux-only lane inventory: every required lane is registered exactly once and neither disabled, skipped nor inverted, and every excluded name is itself registered. Marker `LIBRETRO_INVENTORY_PASS`. |

The arithmetic is 19 Phase 30 lanes: 15 Linux-only libretro lanes (eight
artifact-contract lanes including the seven controls, two lifecycle lanes, four
mapper lanes, plus the `libretro_inventory` lane) and four platform-independent
core lanes (the four include-guard lanes). The four include-guard lanes are part
of the 186 required core lanes (172 pre-Phase-26 plus 10 Phase 26 plus 4 Phase
30); the fifteen Linux-only lanes are tracked separately by the libretro
inventory and do not change the 102 installed consumer lanes or the 29 SDL3 host
lanes. The Linux x86_64 lane is build and qualification evidence only and is
never performance evidence. The sanitized module is never loaded into RetroArch.

### Phase 30 measured evidence

The paired run was made on one commit with the release-plus-sanitized libretro
lane and the Darwin canonical check. The table below is the re-run at
`17163463a1e8495505abb51e70583c3b267b12e3`, after the CR-01 and WR-01..WR-06
review fixes. The release artifact hash differs from the earlier `43f4263` run
because WR-01 changed `hosts/libretro/instance.h`, `libretro.c` and `mapper.c`;
every value below is this run's observation.

| Field | Observed value |
|---|---|
| Source commit | `17163463a1e8495505abb51e70583c3b267b12e3` |
| Base image | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`, Ubuntu 24.04.5 LTS |
| Lane toolchain | GCC 13.3.0, CMake 3.28.3, GNU ld (binutils) 2.42, `file` 5.45, glibc 2.39 |
| Release artifact | `twx_libretro.so` SHA-256 `6227eea893fd4c1b8b045ce8df787b51c538b80381d3ea8d7bcf9612e66c9ab1` |
| Artifact identity | ELF64 x86-64 DYN; 25 `retro_` exports; `NEEDED` = `libc.so.6`; maximum required symbol version `GLIBC_2.14` |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=19`; the release artifact contract reported `exports=25 needed=libc.so.6 elf=x86-64 glibc=GLIBC_2.14` |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=11`; no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=19 sanitized=11`, exit 0 |
| Include guard | `LIBRETRO_INCLUDE_GUARD_PASS: adapter_tus=4 protected_files=28` |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=14` |
| Canonical check | `FULL_HOST_CHECK_PASSED`, exit 0; 186/186 core lanes and 131/131 installed consumer/host lanes passed |

The lane ran against the previously provisioned `twx-libretro-build:ubuntu24.04`
image; this run did not rebuild the image, so the pinned base digest was not
exercised here. A freshly built image cannot reproduce the recorded config
digest, so the recorded ID is asserted only when an existing image is reused or
`TWX_LIBRETRO_IMAGE_ID` is supplied, and the in-container lane still fails
closed on any of the five recorded tool-version drifts.

The sanitized lifecycle ran the real module through the three-cycle
load/unload/reload harness with no AddressSanitizer `dlclose` limitation
observed, so the subprocess-per-cycle fallback was not used. The Linux x86_64
lane is build and qualification evidence only and is never performance
evidence, and the sanitized module is never loaded into RetroArch.

## Phase 31 video frame and bounded retro_run matrix

Phase 31 turns the Phase 30 skeleton's `retro_run` into a real frame producer
without touching `src/`, `include/` or `hosts/sdl3/`. Each call advances the
native machine in one-line 228-color-clock chunks, feeds the raw samples to the
same SDL-free `hosts/sdl3/presentation.c` the SDL3 host uses, stops at the first new
complete frame or frame boundary, and submits at most one stable 160x192 frame
per call. The eight Phase 31 lanes are Linux-only libretro lanes registered only
when `TWX_BUILD_LIBRETRO` is configured on Linux x86_64 and listed in
`TWX_REQUIRED_LIBRETRO_TESTS`; the fail-closed inventory counts them like every
other Linux-only lane. The `libretro_video_frame` family dlopens the real module
and links the static core plus the presentation source as an independent
reference oracle, so the picture is proven against a live computation rather
than a stored golden.

| Lane | Phase | Registration and named control |
|---|---|---|
| `libretro_video_frame` | 31 | The real module loads the authored `frame-probe` guest and drives four `retro_run` calls: a zero-geometry NULL first call, two publications of the stable 160x192 XRGB8888 buffer at pitch 640, and a resubmission after a non-full reset. Every row matches the independently derived run list, the FNV-1a 64 hash matches the live lockstep reference, and `av_info` is exactly 160x192, 4:3, 59.922743 fps and 48000 Hz. Marker `LIBRETRO_VIDEO_FRAME_PASS`. |
| `libretro_video_frame_partial` | 31 | Named control: a partial frame with the final row cleared must be rejected as parity. Marker `LIBRETRO_VIDEO_FRAME_PARTIAL_PASS`. |
| `libretro_video_frame_two_frames` | 31 | Named control: the Phase 31 control measured two frames within its 32-chunk cap while the real adapter emitted one video callback. The current control spans two 320-line frame budgets below the 352-chunk cap and still emits one video callback. Marker `LIBRETRO_VIDEO_FRAME_TWO_FRAMES_PASS`. |
| `libretro_video_frame_wrong_hash` | 31 | Named control: a single flipped pixel must be rejected as parity. Marker `LIBRETRO_VIDEO_FRAME_WRONG_HASH_PASS`. |
| `libretro_video_rgb565` | 31 | An RGB565-only frontend refuses XRGB8888, receives the documented high-bit-truncation conversion at pitch 320, and every `uint16_t` pixel matches the live reference through the same formula with the five palette literals as a channel-order cross-check. Marker `LIBRETRO_VIDEO_RGB565_PASS requests=2 pitch=320`. |
| `libretro_video_rgb565_wrong_truncation` | 31 | Named control: a red/blue-swapped conversion must disagree with the module frame. Marker `LIBRETRO_VIDEO_RGB565_WRONG_TRUNCATION_PASS`. |
| `libretro_video_fallback` | 31 | The real module loads the authored never-VSYNC `frame-stall` guest and drives five bounded `retro_run` calls. The first ends at the 353-chunk cap with a zero-geometry NULL frame, no audio and no diagnostic. The presentation's own startup no-sync refusal stops the second call, which submits one zero-geometry NULL frame; no non-NULL frame is ever published, exactly one post-load bounded path-free diagnostic is emitted with numeric counters, and calls 3-5 return immediately while polling input once each. A second harness-authored guest qualifies VSYNC falls but never completes a frame; the adapter stops it (`reason=6`) on the fourth call, with no publication: the first boundary only anchors and the next three publish nothing. Both guests are then restored once from their own state and run on without further restores: they still stop, the first with `reason=4` on its second call and the second with `reason=6` on its fourth, reporting `native_boundaries=4` counted from the restore. The second is also restored from a mid-line native state, which resets and re-feeds the presentation, with the same result. Marker `LIBRETRO_VIDEO_FALLBACK_PASS chunk=601 clocks=137028 native_boundaries=0 published_frames=0 messages=1`. |
| `libretro_video_fallback_unbounded` | 31 | Named control: a harness-side model loop that ignores the consume refusal advances 1024 chunks and 4,194,304 color clocks, proving the real adapter's bound is load-bearing. A model that also stopped would fail with `LIBRETRO_HARNESS_MISMATCH`. Marker `LIBRETRO_VIDEO_FALLBACK_UNBOUNDED_PASS model_chunks=1024 model_clocks=4194304`. |

The no-pacing proof is recorded inside the platform-independent
`libretro_include_guard` lane: a comment-aware token scan over every
`hosts/libretro/*.c` source and `hosts/sdl3/presentation.c` prints
`LIBRETRO_NO_PACING_PASS: files=5`, its injected-call and comment-only control
prints `LIBRETRO_NO_PACING_CONTROL_PASS`, and the terminal
`LIBRETRO_INCLUDE_GUARD_ALL_PASS` is printed only when the include guard, the
scan and the control all pass.

The Phase 31 measurement recorded the presentation's own 72,960-color-clock
no-sync refusal firing at chunk 18, with the 32-chunk cap (131,072 color
clocks) then the outer safety bound. The Phase 31 fallback lane observed the
refusal at chunk 18 after 73,728 consumed color clocks, with
`native_boundaries=0` and `published_frames=0`, so
`native_boundaries - published_frames <= 1` held at zero. The Phase 40 one-line
chunk (228 color clocks) moves the current refusal to chunk 321 after 72,960
color clocks, the current outer cap to 352 chunks, and the unbounded model loop
to 1024 chunks and 233,472 color clocks. The same Phase 31 lane then loads a
harness-authored guest that qualifies VSYNC
falls but never completes a 160x192 frame; the adapter stops it on the fourth
call with `reason=6`, `native_boundaries=4` and `published_frames=0`. The stop
comes after more than two boundaries in a row that publish nothing, not
counting the first after a reset, which only anchors, or the first after a
restore, so one or two short frames do not stop a guest. A restore keeps the
presentation and restarts the boundary counters and that count from it; if the
presentation refuses the first chunk after the restore, it is reset once and fed
the same samples again. Under continuous rewind the count restarts on every call, so this
stop may not fire; each call stays bounded. The
`libretro_restore_continuity` lane covers the restore and short-frame cases.
Phase 67.1 also lengthens the no-sync bound before the first frame boundary, to
600 lines NTSC and 632 PAL, and restarts it on restore; the bound after a
boundary stays 320 and 352 lines. A never-VSYNC guest now ends its first call at
the 353-chunk cap and is refused on chunk 601, after 137,028 color clocks, in its
second. The unbounded model loop's 233,472 clocks still exceed that bound. The
same lane runs authored NTSC and PAL guests whose first VSYNC comes on line 438
and line 470: they publish from the third call on.
The diagnostic carries the numeric `native_boundaries=` and
`published_frames=` fields, contains no path separator, and never echoes a
frontend-supplied `game.path`; the message baseline is captured after load so
the load-time mapper warning is excluded. The release artifact keeps
`NEEDED libc.so.6` as its only library entry, has no `libm` entry, and exports
exactly 25 symbols.

The arithmetic is 8 Phase 31 lanes, all Linux-only libretro lanes tracked by the
fail-closed inventory; they do not change the 186 required core lanes, the 102
installed consumer lanes, the 29 SDL3 host lanes or the 131 installed consumer
and host lanes. The Linux x86_64 lane is build and qualification evidence only
and is never performance evidence.

SC3's input half is met by substitution, not claimed as the Beacon Relay path:
this phase drives the authored `frame-probe` and `frame-stall` guests with
all-zero logical input, RetroPad descriptors and input mapping are Phase 33, and
the Beacon Relay harness is Phase 34, so the same scripted Beacon Relay input is
not claimed here.

### Phase 31 measured evidence

The paired run was made on one commit with the full release-plus-sanitized
libretro lane and the full Darwin canonical check.

| Field | Observed value |
|---|---|
| Source commit | `b248660` (the final measured libretro sources after the review fixes); the release lane, fallback lane and canonical check were re-run at this tree |
| Lane toolchain | Ubuntu 24.04.5 LTS; GCC 13.3.0, CMake/CTest 3.28.3, GNU ld 2.42, `file` 5.45, glibc 2.39 |
| Release artifact | SHA-256 not retained in this record; the artifact-contract observation below is this run's recorded identity |
| Transcripts | Not retained; `scripts/check-libretro.sh` removes its token-owned output directory after the run |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=27`; the release artifact contract reported `exports=25 needed=libc.so.6 elf=x86-64 glibc=GLIBC_2.14` |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=19`; no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=27 sanitized=19`, exit 0 |
| Fallback lane | `LIBRETRO_VIDEO_FALLBACK_PASS chunk=18 clocks=73728 native_boundaries=0 published_frames=0 messages=1` |
| Unbounded control | `LIBRETRO_VIDEO_FALLBACK_UNBOUNDED_PASS model_chunks=1024 model_clocks=4194304` |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=22` |
| Canonical check | `FULL_HOST_CHECK_PASSED`, exit 0; 186/186 core lanes and 131/131 installed consumer/host lanes passed |

The release artifact hash and lane counts in this table are this run's
observation; the Linux x86_64 lane is build and qualification evidence only and
is never performance evidence, and the sanitized module is never loaded into
RetroArch.

## Phase 32 48 kHz stereo audio matrix

Phase 32 makes every publishing `retro_run` submit the 48 kHz interleaved int16
stereo audio its frame produced, without touching `src/`, `include/` or
`hosts/sdl3/`. The adapter accumulates the presentation's mono float output
across the chunks of one call and converts once at publication, so each
publishing call submits exactly one `audio_batch_cb` batch and a non-publishing
call submits none. Each mono sample is duplicated into the left and right
interleaved channels, so `frames` equals the mono sample count and the buffer
holds `2 * frames` int16 values. The conversion is libm-free (`value * 32767`
with round-to-nearest and an int32 clamp), which maps the native 0.5 peak to
16384. The adapter's conversion is math-header-free, and the release artifact
has no `libm` `NEEDED` entry (its only library entry is `libc.so.6`). A stop
that publishes no frame submits exactly one 801-frame
all-zero batch and later stopped calls submit none, and reset, unload and reload
clear the presentation PCM state plus the adapter accumulator.

The ten Phase 32 lanes are Linux-only libretro lanes registered only when
`TWX_BUILD_LIBRETRO` is configured on Linux x86_64 and listed in
`TWX_REQUIRED_LIBRETRO_TESTS`; the fail-closed inventory counts them like every
other Linux-only lane. The `libretro_audio_frame` family dlopens the real module
and compares the submitted stream with a live lockstep reference and an
independent model, so the PCM is proven against a computation rather than a
stored golden.

| Lane | Phase | Registration and named control |
|---|---|---|
| `libretro_audio_frame` | 32 | The real module loads the authored `audio-probe` guest and drives calls until 64 publications. Every publishing call submits exactly one batch whose frame count equals the live reference's per-call mono count, the anchor call submits none, every left value equals its right, the concatenated stream equals both the SDL3 presentation conversion and the independent mode-4 model exactly, the scale literals are 16384, -16384 and 0, and the 64-call mean is within 1.5 of 801.031314. Marker `LIBRETRO_AUDIO_FRAME_PASS`. |
| `libretro_audio_frame_duplicated_swap` | 32 | Named control: a left-mono/right-zero stream must be rejected. Marker `LIBRETRO_AUDIO_FRAME_DUPLICATED_SWAP_PASS`. |
| `libretro_audio_frame_wrong_scale` | 32 | Named control: a doubled `value * 65535` scale must be rejected. Marker `LIBRETRO_AUDIO_FRAME_WRONG_SCALE_PASS`. |
| `libretro_audio_frame_dropped_sample` | 32 | Named control: a chunk-boundary sample loss must be rejected. Marker `LIBRETRO_AUDIO_FRAME_DROPPED_SAMPLE_PASS`. |
| `libretro_audio_frame_duplicated_sample` | 32 | Named control: a chunk-boundary sample repeat must be rejected. Marker `LIBRETRO_AUDIO_FRAME_DUPLICATED_SAMPLE_PASS`. |
| `libretro_audio_frame_state_reset` | 32 | Named control: a per-call reset of the DC blocker and resampler state must be rejected. Marker `LIBRETRO_AUDIO_FRAME_STATE_RESET_PASS`. |
| `libretro_audio_lifecycle` | 32 | A non-full reset, an unload and a reload each clear the presentation and accumulator state: the first post-reset and post-reload publishing batch equals a freshly created reference exactly. The authored `frame-stall` guest's first call submits no audio batch; its second call stops and submits exactly one 801-frame all-zero batch, and three later stopped calls submit none. Marker `LIBRETRO_AUDIO_LIFECYCLE_PASS`. |
| `libretro_audio_lifecycle_missing_stop_silence` | 32 | Named control: a stop with no silent batch must be rejected. Marker `LIBRETRO_AUDIO_LIFECYCLE_MISSING_STOP_SILENCE_PASS`. |
| `libretro_audio_lifecycle_audio_after_stop` | 32 | Named control: a repeated silent batch on later stopped calls must be rejected. Marker `LIBRETRO_AUDIO_LIFECYCLE_AUDIO_AFTER_STOP_PASS`. |
| `libretro_audio_lifecycle_null_callback` | 32 | A NULL `audio_batch_cb` is skipped without a crash, without a batch and without the single-sample fallback while video still publishes. Marker `LIBRETRO_AUDIO_LIFECYCLE_NULL_CALLBACK_PASS`. |

The post-reset no-audio assertion — a `retro_run` after `retro_reset()` submits
no batch — is made by `libretro_video_frame` (its call 4), not by
`libretro_audio_frame`.

The arithmetic is 262 lines times 228 color clocks, which equals 59,736 color
clocks per NTSC frame. 59,736 times 528,000 divided by 39,375,000 equals
801.031314 samples per frame and leaves a 1,233,000-unit resampler remainder
that carries into the next frame. The Phase 32 measurement recorded a publishing
call consuming 14 or 15 chunks and a batch of 768-824 samples with a nominal
average of 801.03; that count and range remain the Phase 32 observation. On the
Phase 40 one-line chunk a publishing call consumes 262 228-clock chunks and
yields a per-call batch near 801 samples. The 801-frame stop silence is the
nominal per-frame count, not a literal per-call constant.

The no-pacing proof is recorded inside the platform-independent
`libretro_include_guard` lane: the same comment-aware token scan now covers
every `hosts/libretro/*.c` source and `hosts/sdl3/presentation.c`, prints
`LIBRETRO_NO_PACING_PASS: files=6` after `audio.c` joins the glob, and its
injected-call and comment-only control prints `LIBRETRO_NO_PACING_CONTROL_PASS`.
The adapter source set is pinned to an explicit manifest (`adapter_tus=8`), so a
removed, renamed or added adapter file fails the lane closed instead of
silently shrinking the scan; its removed-and-extra-file control prints
`LIBRETRO_ADAPTER_MANIFEST_CONTROL_PASS`. The terminal
`LIBRETRO_INCLUDE_GUARD_ALL_PASS` is printed only when the include guard, the
scan and both controls all pass. The quoted-include allowlist
admits `audio.h` beside `video.h`, and the release artifact keeps
`NEEDED libc.so.6` as its only library entry, exports exactly 25 symbols and has
no `libm` entry.

The arithmetic is 10 Phase 32 lanes, all Linux-only libretro lanes tracked by
the fail-closed inventory; they do not change the 186 required core lanes, the
102 installed consumer lanes, the 29 SDL3 host lanes or the 131 installed
consumer and host lanes. The Linux x86_64 lane is build and qualification
evidence only and is never performance evidence.

### Phase 32 measured evidence

The paired run was made on one commit with the release-plus-sanitized libretro
lane, and the Darwin canonical check was run at the same tree after the review
fixes.

| Field | Observed value |
|---|---|
| Source commit | `96397c4` (the final measured libretro sources after the review fixes); the Darwin canonical check ran on `931370a`, whose only difference is the include-guard documentation note |
| Base image | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`, Ubuntu 24.04.5 LTS |
| Lane toolchain | GCC 13.3.0, CMake/CTest 3.28.3, GNU ld (binutils) 2.42, `file` 5.45, glibc 2.39 |
| Release artifact | SHA-256 not retained in this record; the artifact-contract observation below is this run's recorded identity |
| Artifact identity | ELF64 x86-64 DYN; 25 `retro_` exports; `NEEDED` = `libc.so.6`; maximum required symbol version `GLIBC_2.14` |
| Focused lanes | `LIBRETRO_LANE_MODE_PASS: mode=release tests=14` for `^libretro_(audio|include_guard)` |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=37`; the artifact contract reported `exports=25 needed=libc.so.6 elf=x86-64 glibc=GLIBC_2.14` |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=29`; no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=37 sanitized=29`, exit 0 |
| Include guard | `LIBRETRO_INCLUDE_GUARD_PASS: adapter_tus=8 protected_files=28`; `LIBRETRO_NO_PACING_PASS: files=6`; `LIBRETRO_NO_PACING_CONTROL_PASS`; `LIBRETRO_ADAPTER_MANIFEST_CONTROL_PASS` |
| Audio frame | `LIBRETRO_AUDIO_FRAME_PASS publications=64 dropped=54 submitted=51246 mean=800.718750 first=769 last=824` |
| Audio lifecycle | `LIBRETRO_AUDIO_LIFECYCLE_PASS reset_frames=769 reload_frames=769 stop_frames=801` |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=32` |
| Canonical check | `FULL_HOST_CHECK_PASSED`, exit 0; 186/186 core lanes and 131/131 installed consumer/host lanes passed |

The macOS run recorded in the review report is corroborating only: it observed
the same `mean=800.718750`, first 769 and last 824 markers and the same passing
lanes, but it is not the project's qualification evidence. The Linux x86_64
lane is build and qualification evidence only and is never performance
evidence, and the sanitized module is never loaded into RetroArch.

## Phase 33 RetroPad input matrix

Phase 33 makes the libretro adapter's input contract explicit without touching
`src/`, `include/` or `hosts/sdl3/`. Every `retro_run` polls exactly once,
samples the seven fixed port-0 RetroPad IDs after the poll, builds one
`twx_input` snapshot, and passes that same pointer unchanged to every
228-color-clock advance chunk, so a guest that samples the switches twice in
one frame observes the same seven booleans. The adapter declares seven
`retro_input_descriptor` entries and one port-0 joypad `retro_controller_info`
entry; `retro_set_controller_port_device` accepts only `RETRO_DEVICE_JOYPAD` and
`RETRO_DEVICE_NONE` on port 0 and ignores subclasses and other ports. START
drives only the guest console Reset switch, and `retro_reset` remains the sole
path to the native hard reset. The authored `input-probe` guest packs the seven
active-low observations into one code, paints a four-region frame and re-enters
its sample block every frame, and each lane compares the published frame
forward through the pinned palette against a live lockstep reference rather
than a stored screenshot.

The ten Phase 33 lanes are Linux-only libretro lanes registered only when
`TWX_BUILD_LIBRETRO` is configured on Linux x86_64 and listed in
`TWX_REQUIRED_LIBRETRO_TESTS`; the fail-closed inventory counts them like every
other Linux-only lane. The `libretro_input_contract` family proves the
declaration, the port-0 device rule, the seven-control mapping, the held
snapshot, continuous movement with release, and the named wrong-model controls.
The `libretro_input_reset` family proves the START-versus-`retro_reset`
boundary and rejects the adapter model that reboots the guest on START.

| Lane | Phase | Registration and named control |
|---|---|---|
| `libretro_input_contract` | 33 | The real module loads the authored `input-probe` guest and drives the seven scripted controls. Seven port-0 JOYPAD descriptors plus one controller-info entry are declared; port 0 accepts JOYPAD and NONE only; each non-stopped call polls exactly once and reads exactly seven fixed IDs after the poll; the held snapshot paints its packed code in both sample regions; D-Pad Right advances the guest position by one per call while release or D-Pad Left leaves it constant; every frame equals a live lockstep reference. Marker `LIBRETRO_INPUT_CONTRACT_PASS`. |
| `libretro_input_contract_swapped_reset_select` | 33 | Named control: a mapping that swaps START and SELECT must be rejected. The concrete wrong frame repaints the first sample region with SELECT's `0x7B`, so the module's START code cannot match it. Marker `LIBRETRO_INPUT_CONTRACT_SWAPPED_RESET_SELECT_PASS`. |
| `libretro_input_contract_extra_descriptor` | 33 | Named control: an eight-entry descriptor model must be rejected while the count captured at `retro_set_environment` is exactly seven. Marker `LIBRETRO_INPUT_CONTRACT_EXTRA_DESCRIPTOR_PASS`. |
| `libretro_input_contract_missing_descriptor` | 33 | Named control: a six-entry descriptor model must be rejected while the captured count is exactly seven. Marker `LIBRETRO_INPUT_CONTRACT_MISSING_DESCRIPTOR_PASS`. |
| `libretro_input_contract_polled_twice` | 33 | Named control: a two-poll-per-call model must be rejected; every non-stopped call polls exactly once. Marker `LIBRETRO_INPUT_CONTRACT_POLLED_TWICE_PASS`. |
| `libretro_input_contract_mid_frame_change` | 33 | Named control: a mid-frame re-read must be rejected; with divergence beyond seven state reads enabled, both sample regions paint SELECT's code. Marker `LIBRETRO_INPUT_CONTRACT_MID_FRAME_CHANGE_PASS`. |
| `libretro_input_contract_missing_callbacks` | 33 | A NULL input-poll/state frontend runs without a crash, performs zero state reads and paints the released code. Marker `LIBRETRO_INPUT_CONTRACT_MISSING_CALLBACKS_PASS`. |
| `libretro_input_contract_none_device` | 33 | A `RETRO_DEVICE_NONE` port-0 device polls exactly once, performs zero state reads and paints the released code. Marker `LIBRETRO_INPUT_CONTRACT_NONE_DEVICE_PASS`. |
| `libretro_input_reset` | 33 | START is a guest console switch: it paints the Reset code `0x7D`, keeps the `$8B` frame counter rising, and matches the never-reset reference frame (a reboot would restart the counter and change region 4). `retro_reset` is the native hard reset: all 128 RIOT RAM bytes are zero immediately after the mirrored reset (after a non-vacuous nonzero pre-reset snapshot), the reset vector re-runs, and the module frame equals the reset live reference. Marker `LIBRETRO_INPUT_RESET_PASS`. |
| `libretro_input_reset_start_reboots` | 33 | Named control: the model that resets the guest whenever START is pressed must be rejected. The module paints the START code, so the control cannot pass on an unrelated frame. Marker `LIBRETRO_INPUT_RESET_START_REBOOTS_PASS`. |

The seven controls are sampled in one fixed order from port 0 and mapped to the
native active-low lines. The `expected_order` arrays in both harnesses are the
normative order; this table mirrors them:

| RetroPad control | RetroPad ID | Native line | Packed bit |
|---|---|---|---|
| D-Pad Up | `RETRO_DEVICE_ID_JOYPAD_UP` | `SWCHA` D4 | 3 |
| D-Pad Down | `RETRO_DEVICE_ID_JOYPAD_DOWN` | `SWCHA` D5 | 4 |
| D-Pad Left | `RETRO_DEVICE_ID_JOYPAD_LEFT` | `SWCHA` D6 | 5 |
| D-Pad Right | `RETRO_DEVICE_ID_JOYPAD_RIGHT` | `SWCHA` D7 | 6 |
| Fire | `RETRO_DEVICE_ID_JOYPAD_B` | `INPT4` D7 | 0 |
| Select | `RETRO_DEVICE_ID_JOYPAD_SELECT` | `SWCHB` D1 | 2 |
| Reset (START) | `RETRO_DEVICE_ID_JOYPAD_START` | `SWCHB` D0 | 1 |

The guest packs the seven observations as
`code = (((SWCHA >> 4) & 0x0F) << 3 | ((SWCHB & 0x03) << 1) | ((INPT4 >> 7) & 1))`
and paints each region with `code << 1` because the TIA publishes `COLUBK >> 1`,
so the published seven-bit code is the raw packed value. The D-Pad Right
observation pulls `SWCHA` D7 low and therefore paints `0x3F`; released paints
`0x7F`, and each of the other controls clears exactly its own packed bit.

The no-pacing proof is unchanged: `libretro_include_guard` still pins the
adapter source set to `adapter_tus=8`, prints `LIBRETRO_NO_PACING_PASS: files=6`
and its injected-call control prints `LIBRETRO_NO_PACING_CONTROL_PASS`. The
arithmetic is 10 Phase 33 lanes, all Linux-only libretro lanes tracked by the
fail-closed inventory; they do not change the 186 required core lanes, the 102
installed consumer lanes, the 29 SDL3 host lanes or the 131 installed consumer
and host lanes. The Linux x86_64 lane is build and qualification evidence only
and is never performance evidence.

### Phase 33 measured evidence

The paired run was made on one commit with the release-plus-sanitized libretro
lane, and the Darwin canonical check ran at the same tree.

| Field | Observed value |
|---|---|
| Source commit | `46d9d12` (the Phase 33 matrix and gate commit); the paired libretro lane and the canonical check both ran at this tree |
| Base image | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d` (the same pinned identity recorded in Phase 32) |
| Lane toolchain | GCC 13.3.0, CMake/CTest 3.28.3, GNU ld (binutils) 2.42, `file` 5.45, glibc 2.39 |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=47`; 100% passed out of 47 |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=39`; 100% passed out of 39, with no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=47 sanitized=39`, exit 0 |
| Input contract | `LIBRETRO_INPUT_CONTRACT_PASS released=0x7f up=0x77 down=0x6f left=0x5f right=0x3f fire=0x7e start=0x7d select=0x7b right_calls=5`; all seven named controls print their `LIBRETRO_INPUT_CONTRACT_*_PASS` markers |
| Input reset | `LIBRETRO_INPUT_RESET_PASS pre_reset=16 post_reset=2`; `LIBRETRO_INPUT_RESET_START_REBOOTS_PASS` |
| Include guard | `LIBRETRO_INCLUDE_GUARD_PASS: adapter_tus=8 protected_files=28`; `LIBRETRO_NO_PACING_PASS: files=6`; `LIBRETRO_NO_PACING_CONTROL_PASS`; `LIBRETRO_ADAPTER_MANIFEST_CONTROL_PASS` |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=42` |
| Canonical check | `FULL_HOST_CHECK_PASSED`, exit 0; 186/186 core lanes and 131/131 installed consumer/host lanes passed |

The counts and markers in this table are this run's observation. The Linux
x86_64 lane is build and qualification evidence only and is never performance
evidence, and the sanitized module is never loaded into RetroArch.

## Phase 34 headless Beacon Relay route matrix

Phase 34 drives the real `twx_libretro.so` through the authored Beacon Relay F6
and F4 routes without linking the adapter. Each lane `dlopen`s the module,
answers the `twx_mapper` core option, and builds the admitted F6/F4 images
in-lane from the verified DASM archive under the existing fixture admission
manifest, so no prebuilt image is committed and no new content rights are
introduced. The lane then drives the authored route over the public libretro ABI
only: `retro_load_game` with the selected mapper, scripted input per route leg,
one `retro_run` per frame, and the published video and audio callbacks as the
observation surface. Expected rows and leg transitions come from the independent
`route_model.h` model, the same oracle the SDL3 host and native consumer lanes
use, and every published picture is compared forward through the pinned palette
against that model and a live native reference rather than against a stored
golden.

The route schedule is title idle, a fresh title start, a per-leg press plus a
neutral release, a five-frame cue tail after the first collection, five terminal
held-control frames and a terminal START guest Reset. The authored frame-aligned
model produces exactly 49 F6 frames and 75 F4 frames; the live lane drives 50 F6
and 76 F4 calls because one neutral settle call lets the fresh-start transition
land after the mid-Logic split.

| Lane | Phase | Registration and named control |
|---|---|---|
| `libretro_beacon_f6_route` | 34 | The real module answers `f6-16k`, loads the in-lane-built F6 image, and drives the 50-call route; published frames carry the model's expected rows, every publishing call submits exactly one audio batch matching the reference's per-call PCM, and `native_boundaries - published_frames <= 1` holds throughout. Marker `LIBRETRO_BEACON_F6_PASS frames=50 checkpoints=4 board=f6-16k`. |
| `libretro_beacon_f4_route` | 34 | The F4 sibling: the real module answers `f4-32k`, loads the in-lane-built F4 image, and drives the 76-call route with the same per-call audio and frame-boundary evidence. Marker `LIBRETRO_BEACON_F4_PASS frames=76 checkpoints=8 board=f4-32k`. |
| `libretro_beacon_wrong_mapper_f6` | 34 | Named control: the F6 image loaded under `f4-32k` is refused with the exact cross-size message, the `game.path` canary never appears and the message contains no `/`; the same image then completes the F6 route as its positive sibling in the same invocation. Marker `LIBRETRO_BEACON_WRONG_MAPPER_F6_PASS`. |
| `libretro_beacon_wrong_mapper_f4` | 34 | Named control: the F4 image loaded under `f6-16k` is refused with the exact cross-size message and the path canary stays absent; the same image then completes the F4 route as its positive sibling. Marker `LIBRETRO_BEACON_WRONG_MAPPER_F4_PASS`. |
| `libretro_beacon_missing_image` | 34 | Named control: a NULL game pointer and three absent/empty content variants are refused path-free while the core stays loadable; the full F6 route runs as the positive sibling. Marker `LIBRETRO_BEACON_MISSING_IMAGE_PASS variants=4`. |
| `libretro_beacon_bad_input_mapping_f6` | 34 | Named control: a model-only stall precheck proves the swapped or omitted leg never completes the F6 route before any module call, the module then stalls at the expected leg, and a fresh unload-and-reload sibling completes the correct schedule. Marker `LIBRETRO_BEACON_BAD_INPUT_F6_PASS`. |
| `libretro_beacon_bad_input_mapping_f4` | 34 | Named control: the same model-only stall precheck and fresh unload-and-reload sibling for the 76-call F4 route. Marker `LIBRETRO_BEACON_BAD_INPUT_F4_PASS`. |

The arithmetic is 7 Phase 34 lanes, all Linux-only libretro lanes tracked by the
fail-closed inventory, which counted 49 required libretro lanes when Phase 34
closed. They do not change the 186 required core lanes or the 131 installed
consumer and host lanes.
The paired run measured `release=54` and `sanitized=46` at an inventory count of
49. The no-pacing proof is unchanged: `libretro_include_guard` still pins the
adapter source set to `adapter_tus=8` and prints `LIBRETRO_NO_PACING_PASS:
files=6`. The Linux x86_64 lane is build and qualification evidence only and is
never performance evidence, and the sanitized module is never loaded into
RetroArch.

### Phase 34 measured evidence

The paired run was made on one commit with the release-plus-sanitized libretro
lane. The Darwin canonical check was re-run on the tree that contains the Phase
34 documentation gate code, so it exercises that gate rather than a tree from
before the gate existed. This document's own text was then re-checked by the
documentation-only gate at the commit that records these results.

| Field | Observed value |
|---|---|
| Source commit | `0f17840d18361f2925c7f517ebd5543ac8297505` for the paired libretro lane; the Darwin canonical check ran at `dc056c631edbb768b344e4d66c25572a0fb65c1f`, the tree containing the Phase 34 documentation gate code; the documentation-only gate re-checked this document at the commit that records these results |
| Base image | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d` |
| Lane toolchain | GCC 13.3.0, CMake/CTest 3.28.3, GNU ld (binutils) 2.42, `file` 5.45, glibc 2.39 |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=54`; 100% passed out of 54 |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=46`; 100% passed out of 46, with no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=54 sanitized=46`, exit 0 |
| F6 route | `LIBRETRO_BEACON_F6_PASS frames=49 checkpoints=4 board=f6-16k video_calls=50 call_pcm=824 audio_batches=50 native_boundaries=51 published_frames=50 hash=2d37aeec284129e5` |
| F4 route | `LIBRETRO_BEACON_F4_PASS frames=75 checkpoints=8 board=f4-32k video_calls=76 call_pcm=824 audio_batches=76 native_boundaries=77 published_frames=76 hash=f9e91f1fabb80ae5` |
| Wrong-mapper controls | `LIBRETRO_BEACON_WRONG_MAPPER_F6_PASS board=f6-16k wrong_mapper=f4-32k route_frames=49 checkpoints=4`; `LIBRETRO_BEACON_WRONG_MAPPER_F4_PASS board=f4-32k wrong_mapper=f6-16k route_frames=75 checkpoints=8` |
| Missing-image control | `LIBRETRO_BEACON_MISSING_IMAGE_PASS variants=4 board=f6-16k route_frames=49 checkpoints=4` |
| Bad-input controls | `LIBRETRO_BEACON_BAD_INPUT_F6_PASS board=f6-16k stalled_collected=1 route_frames=49 checkpoints=4`; `LIBRETRO_BEACON_BAD_INPUT_F4_PASS board=f4-32k stalled_collected=1 route_frames=75 checkpoints=8` |
| Image guard | `LIBRETRO_BEACON_IMAGE_GUARD_PASS: omitted=TWX_BEACON_F4_IMAGE` (the negative configure fails with `BEACON_IMAGE_REQUIRED`) |
| Beacon F6 image SHA-256 | `70db77fd1ccc9af857e315f94af1bf35d264c6c16a6e55116a547ae50ffdbd43` |
| Beacon F4 image SHA-256 | `e44f26cddc7a2ceb651c228c9a87b944ffa1b99e3c0e73094d589887f57154f4` |
| Include guard | `LIBRETRO_INCLUDE_GUARD_PASS: adapter_tus=8 protected_files=28`; `LIBRETRO_NO_PACING_PASS: files=6` |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=49` (both modes) |
| Canonical check | `FULL_HOST_CHECK_PASSED`, exit 0 at `dc056c6`; 186/186 core lanes (including the `contract_documentation` gate) and 131/131 installed consumer/host lanes passed |

The counts and markers in this table are this run's observation. The Linux
x86_64 lane is build and qualification evidence only and is never performance
evidence, and the sanitized module is never loaded into RetroArch.

## Phase 35 packaging and prerelease publication matrix

Phase 35 ships the prerelease packaging surface: a basename-matched
`twx_libretro.info` that RetroArch reads beside `twx_libretro.so`, a
deterministic SHA-256-checksummed release archive built from the exact tagged
commit, a one-publisher `v*` release workflow that publishes the SDL3 host and
the libretro core together, and the owner's ES-DE → RetroArch hands-on route.
The `.info` is parsed strictly and cross-checked against the live adapter, so
its declared extensions, fullpath requirement, savestate stub, geometry, frame
rate and sample rate cannot drift from the core the archive ships.

| Lane | Phase | Registration and named control |
|---|---|---|
| `libretro_core_info_contract` | 35 | The real `.info` parses strictly, its basename matches `twx_libretro.so`, every required key is present, and its extension, fullpath, savestate and A/V values agree with the live adapter. Marker `LIBRETRO_INFO_PASS: basename=twx_libretro license=Apache-2.0 core_options=2.0 display_version=0.8.0 geometry=160x192 fps=59.922743 sample_rate=48000`. |
| `libretro_core_info_contract_wrong_basename` | 35 | Named control: an `.info` whose basename does not match the `.so` fails with the basename diagnostic. Marker `LIBRETRO_INFO_CONTROL_WRONG_BASENAME_PASS`. |
| `libretro_core_info_contract_missing_field` | 35 | Named control: a required key removed from a matched `.info` fails with the missing-key diagnostic. Marker `LIBRETRO_INFO_CONTROL_MISSING_FIELD_PASS`. |
| `libretro_core_info_contract_wrong_license` | 35 | Named control: a non-Apache-2.0 `license` value fails with the license diagnostic. Marker `LIBRETRO_INFO_CONTROL_WRONG_LICENSE_PASS`. |
| `libretro_core_info_contract_wrong_core_options_version` | 35 | Named control: a `core_options_version` other than `2.0` fails with the core-options diagnostic. Marker `LIBRETRO_INFO_CONTROL_WRONG_CORE_OPTIONS_VERSION_PASS`. |
| `libretro_core_info_contract_wrong_savestate` | 35 | Named control: `savestate` that claims support fails against the adapter's zero serialize size. Marker `LIBRETRO_INFO_CONTROL_WRONG_SAVESTATE_PASS`. |
| `libretro_core_info_contract_duplicate_key` | 35 | Named control: a duplicated key fails the exactly-one-line parser. Marker `LIBRETRO_INFO_CONTROL_DUPLICATE_KEY_PASS`. |
| `libretro_core_info_contract_unquoted_value` | 35 | Named control: an unquoted value fails the strict quoting parser. Marker `LIBRETRO_INFO_CONTROL_UNQUOTED_VALUE_PASS`. |
| `libretro_core_info_contract_adapter_drift` | 35 | Named control: an `.info` extension list that disagrees with the live adapter fails with the adapter-drift diagnostic, so the cross-check cannot pass vacuously. Marker `LIBRETRO_INFO_CONTROL_ADAPTER_DRIFT_PASS`. |
| `libretro_packaging_contract` | 35 | Two packaging runs from identical inputs produce byte-identical tarballs and `.sha256` files; the member set is exact; both checksum levels verify; and the extracted `.so` and `.info` pass the artifact and metadata contracts. Marker `LIBRETRO_PACKAGING_PASS: members=8 deterministic=sha256:<digest> display_version=v0.8.0-preview.1`. |
| `libretro_packaging_contract_missing_version` | 35 | Named control: an unset `TWX_VERSION` is refused before staging. Marker `LIBRETRO_PACKAGING_CONTROL_MISSING_VERSION_PASS`. |
| `libretro_packaging_contract_missing_commit` | 35 | Named control: an unset `TWX_SOURCE_COMMIT` is refused before staging. Marker `LIBRETRO_PACKAGING_CONTROL_MISSING_COMMIT_PASS`. |
| `libretro_packaging_contract_bad_epoch` | 35 | Named control: a non-integer `SOURCE_DATE_EPOCH` is refused. Marker `LIBRETRO_PACKAGING_CONTROL_BAD_EPOCH_PASS`. |
| `libretro_packaging_contract_bad_commit` | 35 | Named control: a commit that is not 40 lowercase hex characters is refused. Marker `LIBRETRO_PACKAGING_CONTROL_BAD_COMMIT_PASS`. |
| `libretro_packaging_contract_bad_version` | 35 | Named control: a present-but-malicious `TWX_VERSION` (a path-traversal form or a bare `..` segment) is refused before it reaches a path or the `.info` rewrite. Marker `LIBRETRO_PACKAGING_CONTROL_BAD_VERSION_PASS`. |
| `libretro_packaging_contract_changed_epoch` | 35 | Named control: a changed epoch changes the measured archive SHA-256, proving the epoch is actually used. Marker `LIBRETRO_PACKAGING_CONTROL_CHANGED_EPOCH_PASS: sha256_a=<digest> sha256_b=<digest>`. |
| `libretro_packaging_contract_tampered_member` | 35 | Named control: a mutated member fails `sha256sum -c SHA256SUMS`. Marker `LIBRETRO_PACKAGING_CONTROL_TAMPERED_MEMBER_PASS`. |
| `libretro_packaging_contract_extra_member` | 35 | Named control: an extra archive member is reported by name as unexpected. Marker `LIBRETRO_PACKAGING_CONTROL_EXTRA_MEMBER_PASS`. |
| `libretro_release_workflow` | 35 | The tracked `v*` workflow has exactly five jobs (`release-test`, `platform-gate`, `build-host`, `build-libretro`, `publish`), both build jobs only upload artifacts, and one tag-guarded publish job depends on the test and platform gates plus both builds and creates or uploads the release once under a tag-keyed concurrency group. Marker `LIBRETRO_RELEASE_WORKFLOW_PASS: jobs=5 publishers=1 tag_guard=1 concurrency=1`. |
| `libretro_release_workflow_two_publishers` | 35 | Named control: a second publisher is rejected. Marker `LIBRETRO_RELEASE_WORKFLOW_CONTROL_TWO_PUBLISHERS_PASS`. |
| `libretro_release_workflow_missing_needs` | 35 | Named control: a publish job without `needs` is rejected. Marker `LIBRETRO_RELEASE_WORKFLOW_CONTROL_MISSING_NEEDS_PASS`. |
| `libretro_release_workflow_missing_tag_guard` | 35 | Named control: a publish job without the tag guard is rejected. Marker `LIBRETRO_RELEASE_WORKFLOW_CONTROL_MISSING_TAG_GUARD_PASS`. |
| `libretro_release_workflow_missing_concurrency` | 35 | Named control: a publish job without the tag-keyed concurrency group is rejected. Marker `LIBRETRO_RELEASE_WORKFLOW_CONTROL_MISSING_CONCURRENCY_PASS`. |
| `libretro_release_workflow_missing_file_tool` | 35 | Named control: a libretro build job without the `file` tool is rejected. Marker `LIBRETRO_RELEASE_WORKFLOW_CONTROL_MISSING_FILE_TOOL_PASS`. |
| `libretro_release_workflow_missing_package_step` | 35 | Named control: a libretro build job without the packaging step is rejected. Marker `LIBRETRO_RELEASE_WORKFLOW_CONTROL_MISSING_PACKAGE_STEP_PASS`. |

The arithmetic is 25 Phase 35 lanes: nine `libretro_core_info_contract` lanes, nine `libretro_packaging_contract` lanes and seven `libretro_release_workflow` lanes. The fail-closed inventory now counts 74 required libretro lanes (the 49 Phase 34 lanes plus these 25). They do not change the 186 required core lanes or the 131 installed consumer and host lanes. The Linux x86_64 lane is build and qualification evidence only and is never performance evidence, and the sanitized module is never loaded into RetroArch.

The prerelease is `v0.8.0-preview.1`. Its libretro archive stages
`twx_libretro.so` beside the basename-matched `twx_libretro.info`, a
`SHA256SUMS` member list, `ES-DE-COMMAND.txt`, `README.txt`, `LICENSE` and
`NOTICE`; the outer `.sha256` covers the tarball. The archive is Apache-2.0,
contains no game content, and is built from the tagged commit with a fixed
member order, commit epoch, ownership and modes. The positive lanes print
`LIBRETRO_INFO_PASS`, `LIBRETRO_PACKAGING_PASS` and
`LIBRETRO_RELEASE_WORKFLOW_PASS`.

### Phase 35 measured evidence

The paired run, the canonical check and the documentation-only gate are made on
the exact tested tree; the public-mirror release is published from the tagged
commit.

| Field | Observed value |
|---|---|
| Source commit | `89dbdbc` (the review-fix tree) for the paired libretro lane and the Darwin canonical check; the documentation-only gate re-checked this document at the commit that records these results, whose only delta from the tested tree is this evidence table |
| Base image | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d` |
| Lane toolchain | GCC 13.3.0, CMake/CTest 3.28.3, GNU ld (binutils) 2.42, `file` 5.45, glibc 2.39 |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=79`; 100% passed out of 79 |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=62`; 100% passed out of 62, with no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=79 sanitized=62`, exit 0 |
| Core info lane | `LIBRETRO_INFO_PASS: basename=twx_libretro license=Apache-2.0 core_options=2.0 display_version=0.8.0 geometry=160x192 fps=59.922743 sample_rate=48000` on the repository `.info`; the packaged `.info` reports `display_version=v0.8.0-preview.1` |
| Packaging lane | `LIBRETRO_PACKAGING_PASS: members=8 deterministic=sha256:b76a446e473c3565dc0e5a60989304fb1c993294a14466474b54ba05d00089b4 display_version=v0.8.0-preview.1` |
| Workflow lane | `LIBRETRO_RELEASE_WORKFLOW_PASS: jobs=5 publishers=1 tag_guard=1 concurrency=1` |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=74` (both modes) |
| Canonical check | `FULL_HOST_CHECK_PASSED`, exit 0; 186/186 core lanes and 131/131 installed consumer/host lanes passed |
| Published release | `v0.8.0-preview.1` (GitHub prerelease) published by the `release-linux-x86_64` workflow from the public snapshot commit `ceac9b2cf923ee592433e784decd48bcf81b7f44`, built by the review-fixed workflow; run `49392920144` passed all three jobs |
| Libretro archive SHA-256 | `1df12698fcfc7a6548d00248477c84efb3cc73863dc0b5f947b20366204a7c41` for the published `twentysixhundo-libretro-linux-x86_64-v0.8.0-preview.1.tar.gz`; verified with `shasum -a 256 -c` after download |
| Published .info display_version | The published libretro archive carries `twx_libretro.info` with `display_version = "v0.8.0-preview.1"` and the seven other expected members |

The counts and markers in this table are this run's observation. The Linux
x86_64 lane is build and qualification evidence only and is never performance
evidence, and the sanitized module is never loaded into RetroArch. The release
was later republished from the Phase 36 audio-fix tree; the Phase 36 rows
record the final published identities.

## Phase 36 deck repro triage matrix

Phase 36 classifies the carried Deck repros through the libretro path in
`docs/deck-repro-triage.md`. A fail-closed shell lane parses that record,
asserts the required sections (including the owner Deck human-check), the three
evidence classes, the section-scoped mapper tokens and each title's
`Evidence needed` bullet, and cross-checks the record's per-title extent and
refusal claims against the exact board-to-extent rows and the adapter's emitted
message format, so a derived claim cannot outrun its source. The lane also
asserts the section-scoped measured pacing literals and cross-checks the
audio-frame harness and the adapter `av_info`, so a rounded or stale value fails
closed.

| Lane | Phase | Registration and named control |
|---|---|---|
| `libretro_triage_contract` | 36 | The record carries every required section (including the owner Deck human-check), all three evidence classes, the section-scoped mapper tokens, each title's `Evidence needed` bullet, the per-title extent and refusal claims, the AUDC classification and the measured pacing table; the mapper, cartridge, audio-frame, av_info and TIA sources still hold the cited literals and the exact board-to-extent rows. Marker `LIBRETRO_TRIAGE_PASS: sections=8 evidence_classes=3 mappers=f8-8k,unbanked-4k`. |
| `libretro_triage_contract_missing_field` | 36 | Named control: a record missing a required section heading fails with the missing-heading diagnostic. Marker `LIBRETRO_TRIAGE_CONTROL_MISSING_FIELD_PASS`. |
| `libretro_triage_contract_private_path` | 36 | Named control: an appended private machine path fails with the private-path diagnostic. Marker `LIBRETRO_TRIAGE_CONTROL_PRIVATE_PATH_PASS`. |
| `libretro_triage_contract_wrong_mapper` | 36 | Named control: a section-scoped mapper token replaced with the wrong board fails with the section mapper diagnostic, proving the token is section-scoped. Marker `LIBRETRO_TRIAGE_CONTROL_WRONG_MAPPER_PASS`. |
| `libretro_triage_contract_missing_evidence_class` | 36 | Named control: removing the `derived` class fails with the missing-evidence-class diagnostic. Marker `LIBRETRO_TRIAGE_CONTROL_MISSING_EVIDENCE_CLASS_PASS`. |
| `libretro_triage_contract_missing_citation` | 36 | Named control: removing the canonical-cartridge-list citation fails with the missing-citation diagnostic. Marker `LIBRETRO_TRIAGE_CONTROL_MISSING_CITATION_PASS`. |
| `libretro_triage_contract_stale_pacing` | 36 | Named control: replacing the nominal mean `801.031314` with the rounded `801.0` fails with the pacing diagnostic, proving the exact-literal check is non-vacuous. Marker `LIBRETRO_TRIAGE_CONTROL_STALE_PACING_PASS`. |

The arithmetic is 7 Phase 36 lanes: one positive `libretro_triage_contract` and
six named controls. The fail-closed inventory now counts 81 required libretro lanes
(the 74 Phase 35 lanes plus these seven). They do not change the 186 required core lanes
or the 131 installed consumer and host lanes. The record's measured pacing literals
are `59.922743` fps, `48000` Hz, a `4096`-clock chunk, a `32`-chunk outer bound,
`768` to `824` samples per publishing call and the nominal mean `801.031314`, each
attributed to its source file. Every claim in the record carries one of the three
evidence classes `owner-observed`, `measured` or `derived`, and a derived claim is
never presented as observed. The Linux x86_64 lane is build and qualification
evidence only and is never performance evidence.

### Phase 36 measured evidence

The paired libretro lane, the focused Phase 36 lane, the Darwin canonical check
and the documentation-only gate were run on the tree that carries the Phase 36
gates. The rows below record the measured result of that run.

| Field | Observed value |
|---|---|
| Source commit | `1369413` (the zero-volume audio-fix tree) for the focused and paired libretro lanes and the Darwin canonical check; the documentation gate re-checked this document at the commit that records these results |
| Focused Phase 36 lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=7` from `scripts/check-libretro.sh --release-only --tests '^libretro_triage'`; all seven Phase 36 lanes passed |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=86`; 100% passed out of 86 |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=69`; 100% passed out of 69, with no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=86 sanitized=69`, exit 0 |
| Triage lane (Phase 36 observation) | `LIBRETRO_TRIAGE_PASS: sections=7 evidence_classes=3 mappers=f8-8k,unbanked-4k` |
| Stale-pacing control | `LIBRETRO_TRIAGE_CONTROL_STALE_PACING_PASS` |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=81` (both modes) |
| Canonical check | `FULL_HOST_CHECK_PASSED`, exit 0; 186/186 core lanes and 131/131 installed consumer and host lanes passed |
| Final release republish | `v0.8.0-preview.1` republished from the public snapshot commit `e7e0a34e666864ff7b904fda1752562ba1dacd98`; that tree's `src/tia.c` blob equals the local audio-fix tree, and workflow run `49696039136` passed `build-host`, `build-libretro` and `publish` |
| Final release state | Public, non-draft GitHub prerelease with four assets; the tag `v0.8.0-preview.1` dereferences to `e7e0a34` |
| Final archive identities | libretro `b7a041f902122f9b9ad08a7ba2c693a05913bf0d5d7b3b79bf0334c082f46ae6` and SDL3 `e42112a1e818409594d936b4d9f6340f692970ce55a64dd8754fdc09d9bb8b9b`, each verified with `shasum -a 256 -c` against its published `.sha256` after an anonymous download |

The counts and markers in this table are filled from the Phase 36 run. The
`sections=7` triage marker in that table is the Phase 36 observation; Phase 41
adds the eighth record section and the current marker is `sections=8`. The
review-fix adds the `missing_citation` lane and the record-extent and owner
human-check gates; the focused and inventory rows reflect the post-fix
registered lane set, and the paired release and sanitized counts were
re-measured on the audio-fix tree. The Linux
x86_64 lane is build and qualification evidence only and is never performance
evidence.

## Phase 39 band-limited audio output stage matrix

Phase 39 moves the output stage into the core as a 64-phase/16-tap Q23
band-limited resampler with a Q30 DC blocker, then makes both hosts consume the
same int16 accessor. At that point the inventory was 201 required core lanes and 131
installed consumer and host lanes (102 consumer and 29 SDL3 host) plus 101
required libretro lanes. The Phase 39 additions are eight core lanes and two
libretro lanes, and no existing lane changed meaning; Phase 40 later raised the
libretro list from 83 to 99, and Phase 41 raised it from 99 to 101 and the core
list from 198 to 201.

| Lane | Kind | Registration and named control |
|---|---|---|
| `audio_output_resampler` | core | Accessor refusals (null machine/out/written, short capacity with an untouched buffer), the pre-advance zero count, the exact 54-sample 4,096-clock count, the 268-sample 20,000-clock count and zero capture channels. Marker `AUDIO_OUTPUT_RESAMPLER_PASS`. |
| `audio_output_coefficients` | core | Every frozen and runtime row sums exactly to Q23 (`8,388,608`), and the canonical little-endian int32 table digest equals `8fdfc75effc7565eff4996b71ad966f4c0d327909ede230d052dc58bc239d66e`. Marker `AUDIO_OUTPUT_COEFFICIENTS_PASS: rows=64 digest=...`. |
| `audio_output_continuity` | core | Split and whole advances produce byte-identical PCM and identical persistent stage state. Marker `AUDIO_OUTPUT_CONTINUITY_PASS`. |
| `audio_output_blocker` | core | The Q30 DC-blocker output decays monotonically after the input transition with no persistent-state reset. Marker `AUDIO_OUTPUT_BLOCKER_PASS`. |
| `audio_output_clip_control` | core | A synthetic level 60 moves `preclamp_peak` above `32767` and increments `preclamp_clip_count`. Marker `AUDIO_OUTPUT_CLIP_CONTROL_PASS`. |
| `audio_output_source_guard` | core | The core output-stage source includes no math or host header and contains no float or double token. Marker `AUDIO_OUTPUT_SOURCE_GUARD_PASS`. |
| `audio_output_spectral` | core | A 65,536-sample Blackman-Harris/Goertzel judge over every alias fold strictly below 16,000 Hz at the documented `-80 dB` limit; measured worst case `-95.049 dB` at 1005.973 Hz, and the injected spur is rejected at `-69.459 dB`. Marker `AUDIO_OUTPUT_SPECTRAL_PASS`. |
| `audio_output_spectral_bypass` | core | The nearest-sample bypass is rejected by the same judge at `-30.371 dB` at 15004.194 Hz. Marker `AUDIO_OUTPUT_SPECTRAL_BYPASS_PASS`. |
| `libretro_audio_parity` | libretro | One combined lane drives the real SDL3 host source and the real dlopened module from the same frames and compares the int16 PCM sample-exact (64 publications, 54 dropped anchor samples, 51,246 samples). Marker `LIBRETRO_AUDIO_PARITY_PASS`. |
| `libretro_audio_parity_wrong_sample` | libretro | A perturbed expected sample is rejected with the first differing index and both values (`index=25623 sdl3=4439 libretro=4438`). Marker `LIBRETRO_AUDIO_PARITY_WRONG_SAMPLE_PASS`. |

The arithmetic is eight Phase 39 core lanes (the six 39-01 stage lanes,
including the source guard, plus the two 39-06 spectral lanes) and two libretro
lanes. They raise the core inventory from 190 to 198 and the libretro inventory
from 81 to 83; the installed consumer and host inventory stays at 131. The then-current
fail-closed lists were 201/201 core, 131/131 installed consumer and
host, and 101/101 libretro; at the Phase 39 close the libretro list was 83/83, and
that count remains the Phase 39 observation. Every Phase 39 lane is registered
exactly once in the fail-closed inventory, and the canonical check rejects a
missing, extra, duplicated, disabled, skipped or inverted lane.

The 39-06 parity lane compiles the real SDL3 host sources against a test-only
SDL3 shim because the pinned Linux libretro image has no SDL3 development
package. The shim supplies only file-lifecycle and scancode names, no
audio-path behavior, and the compared audio path is the real host accessor
copy. The Linux x86_64 lane is build and qualification evidence only and is
never performance evidence, and the sanitized module is never loaded into
RetroArch.

### Phase 39 measured evidence

The paired regular and ASan+UBSan canonical runs below are the final Phase 39
tree. The documentation-only gate re-checked this record at the commit that
records these results, whose only delta from the tested tree is this evidence
text.

| Field | Observed value |
|---|---|
| Run token | `728e0ae234dfa0c70bb81164` |
| Source commit | `e4af973` (the relocated-fixture staging fix); source tree SHA-256 `36045595af603edfdd5673d6c6078109d84178e2c989f615cc6c6a589c3e6cf3`, identical in both transcripts |
| Regular | `FULL_HOST_CHECK_PASSED`; 198/198 core lanes (5.60 s CTest) and 131/131 installed consumer/host lanes (10.88 s CTest); relocated consumer build 8.6245 s; whole mode 36.5755 s |
| ASan + UBSan | `FULL_HOST_CHECK_PASSED`; 198/198 core lanes (21.18 s CTest) and 131/131 installed consumer/host lanes (28.06 s CTest); relocated consumer build 11.9381 s; whole mode 75.4873 s; no sanitizer finding |
| Paired completion | The outer driver printed `QUALIFICATION_PASSED: regular and ASan+UBSan canonical runs` and exited 0; both modes stayed inside the 180-second bound |
| Phase 39 core lanes | All eight pass in both modes, including `audio_output_spectral` at the measured `-95.049 dB` worst case against the documented `-80 dB` limit and `audio_output_spectral_bypass` rejecting the nearest-sample bypass at `-30.371 dB` |
| Libretro lanes | This Darwin run does not build the Linux libretro module. The two Phase 39 libretro lanes were measured in the pinned Linux x86_64 release lane: `LIBRETRO_AUDIO_PARITY_PASS: publications=64 dropped=54 samples=51246` and `LIBRETRO_AUDIO_PARITY_WRONG_SAMPLE_PASS` with the first differing index; the sanitized parity lane is part of the paired libretro lane run, not this Darwin pair |
| Transcripts | `build/qualification-728e0ae234dfa0c70bb81164/regular.log` and `asan-ubsan.log`; per-mode build roots were removed by the driver |

## Phase 40 libretro savestate, run-ahead and latency matrix

The matrix below preserves its historical 562-byte assertions and measured
receipts. Current lanes use 692-byte formats 8/9; current execution coverage
and measured results are recorded separately from the historical run.

Phase 40 replaces the v0.8 stub savestates with the real 561-byte native
format-5 snapshot and proves run-ahead determinism, the four broken-host
controls and same-call latency. At that point the inventory was 201 required core
lanes, 131 installed consumer and host lanes and 101 required libretro lanes.
Phase 40 adds 16 libretro lanes: four savestate, two core-info controls, three
latency, three run-ahead depths and four run-ahead controls. The then-current
fail-closed lists were 201/201 core, 131/131 installed consumer and
host, and 101/101 libretro. Phase 41 later raised the core list from 198 to 201
and the libretro list from 99 to 101. The savestate PCM-vacuity control and
the Phase 42 and Phase 43 lanes are later required lanes,
so the libretro inventory was 112 at that point (the current inventory is 124).

| Lane | Kind | Registration and named control |
|---|---|---|
| `libretro_savestate` | libretro | `retro_serialize_size` is 0 with no content and 562 after load; the serialized prefix is byte-equal to a direct native save, a 16-byte canary past it is untouched, and a re-save after restore is byte-identical. Marker `LIBRETRO_SAVESTATE_PASS`. |
| `libretro_savestate_refusal` | libretro | Named control: short buffers, wrong-size payloads and malformed payloads are refused with the live machine and caller buffer unchanged. Marker `LIBRETRO_SAVESTATE_REFUSAL_PASS`. |
| `libretro_savestate_context` | libretro | Contexts 0, 1, 2 and 4 are accepted; netplay rollback (3) and unknown values are refused with one fixed path-free literal before the machine is touched. Marker `LIBRETRO_SAVESTATE_CONTEXT_PASS`. |
| `libretro_savestate_preservation` | libretro | Named control: a restored payload's machine-equivalent publishes the same frame, and every refusal leaves the machine unchanged. Marker `LIBRETRO_SAVESTATE_PRESERVATION_PASS`. |
| `libretro_savestate_pcm_control` | libretro | Named control: the savestate PCM predicate accepts the unperturbed restored batch stream and rejects a one-sample perturbation, so a comparison that stopped looking at samples cannot pass vacuously. Marker `LIBRETRO_SAVESTATE_PCM_CONTROL_PASS samples=<n>`. |
| `libretro_core_info_contract_missing_savestate_features` | libretro | Named control: the metadata contract rejects a missing `savestate_features`. Marker `LIBRETRO_INFO_CONTROL_MISSING_SAVESTATE_FEATURES_PASS`. |
| `libretro_core_info_contract_wrong_savestate_features` | libretro | Named control: the metadata contract rejects a non-`deterministic` `savestate_features` value. Marker `LIBRETRO_INFO_CONTROL_WRONG_SAVESTATE_FEATURES_PASS`. |
| `libretro_latency` | libretro | The authored `latency-probe` guest samples the switches on the raster line after the VSYNC fall; the first guest sample change and the first changed output frame occur on the press call, measured at `first_guest_clock=60648` and `first_changed_clock=120384`. Marker `LIBRETRO_LATENCY_PASS`. |
| `libretro_latency_neutral` | libretro | Named control: with no press the sampled byte and the published released code never change. Marker `LIBRETRO_LATENCY_NEUTRAL_PASS released=0x7f`. |
| `libretro_latency_one_frame_late` | libretro | Named control: a press applied one call later first changes the sample and the frame on C+1. Marker `LIBRETRO_LATENCY_ONE_FRAME_LATE_PASS first_changed_call=3`. |
| `libretro_runahead_depth1` | libretro | The RetroArch single-instance model at depth 1: save, one speculative call, restore, real call; the real call's frame, audio batch and 562-byte state equal an uninterrupted reference and a second rollback reproduces them. Marker `LIBRETRO_RUNAHEAD_DEPTH1_PASS calls=8 video=bc81b1be1eee8065 audio_frames=807 state=e1420c85765ff672`. |
| `libretro_runahead_depth2` | libretro | The same model at depth 2; the speculative depth does not leak into the real call. Marker `LIBRETRO_RUNAHEAD_DEPTH2_PASS`. |
| `libretro_runahead_depth3` | libretro | The same model at depth 3; the speculative depth does not leak into the real call. Marker `LIBRETRO_RUNAHEAD_DEPTH3_PASS`. |
| `libretro_runahead_omitted_load` | libretro | Named broken host: the restore after the speculative frame is omitted, so the real call runs from the post-speculative state; the frame and 562-byte state must differ from the reference, and the correct depth-1 model must match. Marker `LIBRETRO_RUNAHEAD_OMITTED_LOAD_PASS`. |
| `libretro_runahead_stale_load` | libretro | Named broken host: the previous call's snapshot is restored for the current real call; the frame and state must differ, and the current-snapshot model must match. Marker `LIBRETRO_RUNAHEAD_STALE_LOAD_PASS`. |
| `libretro_runahead_late_input` | libretro | Named broken host: the previous call's released snapshot is applied to the press call; the frame and state must differ, and the on-time model must match. Marker `LIBRETRO_RUNAHEAD_LATE_INPUT_PASS`. |
| `libretro_runahead_leaked_audio` | libretro | Named broken host: the anchor call's accumulated PCM is prepended to the next publishing batch; the lane's own audio comparison must reject that batch while accepting the correct model's batch, and the discarded model must match the reference frame and state. The input-probe's audio is silent, so the count, not the sample values, is the discriminator. Marker `LIBRETRO_RUNAHEAD_LEAKED_AUDIO_PASS`. |

The three state-model controls reject on the published frame and the 562-byte
state, never on the silent fixture's audio stream. The leaked-audio control
builds the leak explicitly, with the anchor call's PCM prepended to the real
batch, and requires the lane's audio comparison to reject it, so the control
proves the comparison is sensitive rather than restating the positive model.
Every control carries the correct model at the same depth as its positive
sibling, so a control cannot pass by asserting only that some output exists.
The Linux x86_64 lane is build and qualification evidence only and is never
performance evidence, and the sanitized module is never loaded into RetroArch.

## Phase 41 playable-title unblocks matrix

Phase 41 adds the bounded title-replay machinery: an opt-in PC ring trace, a
silent-loop classifier over the retained ring tail, a bounded path-free replay
manifest reader, the libretro-path control-12 proof, and the triage record's
cartridge-byte control. The first three are core lanes; the last two are
Linux-only libretro lanes. At that point the inventory was 201 required core lanes,
131 installed consumer and host lanes and 101 required libretro lanes.

| Lane | Kind | Registration and named control |
|---|---|---|
| `title_pc_trace` | core | The opt-in PC ring records a bounded oldest-to-newest window with read and write coverage, saturates at capacity by overwriting the oldest entry, refuses out-of-range indices, and exposes a bounded snapshot; the trace compiles out unless `TWX_ENABLE_PC_TRACE` is set. Marker `TITLE_PC_TRACE_PASS: records=<n>`. |
| `title_silent_loop_classifier` | core | The classifier labels a write-bearing ring tail as a logic loop and a read-only tail as a wait loop, and labels an empty ring, a frame-bearing run and a single-write tail separately. Markers `TITLE_SILENT_LOOP_LOGIC_PASS`, `TITLE_SILENT_LOOP_WAIT_PASS`, `TITLE_SILENT_LOOP_EMPTY_PASS`, `TITLE_SILENT_LOOP_SYNCING_PASS` and `TITLE_SILENT_LOOP_SINGLE_WRITE_PASS`. |
| `title_replay_manifest` | core | The bounded manifest reader admits a valid field and input schedule and refuses every malformed, path-bearing, duplicated and oversized manifest with a path-free diagnostic and an untouched output buffer. Markers `TITLE_REPLAY_MANIFEST_PASS: fields=7 inputs=2` and `TITLE_REPLAY_MANIFEST_REFUSALS_PASS: cases=<n>`. |
| `libretro_title_control_12` | libretro | The real dlopened module drives an authored guest that latches control 12 at volume 8; one anchor call precedes eight counted calls, each publishing exactly one complete frame with one nonzero audio batch and no adapter diagnostic. Marker `LIBRETRO_TITLE_CONTROL_12_PASS: anchor=1 calls=8 frames=8 audio_batches=8`. |
| `libretro_triage_contract_content_byte` | libretro | Named control: appending a six-or-more-pair hex byte run to a copy of the record is rejected with the cartridge-byte diagnostic for both the uppercase and lowercase shapes, proving the byte-run rule fires; the precondition and postcheck prove each fixture carried the run. Marker `LIBRETRO_TRIAGE_CONTROL_CONTENT_BYTE_PASS`. |

The arithmetic is three Phase 41 core lanes and two libretro lanes. They raise
the core inventory from 198 to 201 and the libretro inventory from 99 to 101;
the installed consumer and host inventory stays at 131. The live fail-closed
lists are therefore 201/201 core, 131/131 installed consumer and host, and
101/101 libretro. The record contract now reports
`LIBRETRO_TRIAGE_PASS: sections=8 evidence_classes=3 mappers=f8-8k,unbanked-4k`.
Every Phase 41 lane is registered exactly once in the fail-closed inventory, and
the canonical check rejects a missing, extra, duplicated, disabled, skipped or
inverted lane.

The private replay driver and its receipts are not part of the CTest inventory;
they run only against an owner-supplied private fixture directory and write
path-free receipts under the ignored local build tree. The Linux x86_64 lane is
build and qualification evidence only and is never performance evidence, and the
sanitized module is never loaded into RetroArch.

## Phase 42 video presentation matrix

Phase 42 replaces the hand-authored presentation palette with the documented
128-entry project-authored palette, hashes the native palette-index plane
before host conversion, declares the exact video rationals and exposes a
presentation-only Palette core option. The Phase 42 additions are four core
doc-gate lanes, four host lanes and three libretro lanes. The current inventory
is 274 required core lanes, 144 installed consumer and host lanes (103
installed consumer lanes and 41 SDL3 host lanes) and
124 required libretro lanes. Each lane below is registered exactly once in the
fail-closed inventory.

| Lane | Kind | Registration and named control |
|---|---|---|
| `palette_doc_check` | core | The documented 128-entry block must match the independent expected header exactly; dropping an entry, changing the count or mutating one RGB value fails closed with `PALETTE_DOC_COUNT`, `PALETTE_DOC_DRIFT` or `PALETTE_DOC_PRIVATE_PATH`. Marker `PALETTE_DOC_OK entries=128`. |
| `palette_doc_drift_entry` | core | Named control: removing one documented entry breaks the contiguous block and is rejected. Marker `PALETTE_DOC_DRIFT`. |
| `palette_doc_drift_count` | core | Named control: a claimed count that disagrees with the documented block is rejected. Marker `PALETTE_DOC_COUNT`. |
| `palette_doc_drift_rgb` | core | Named control: a changed documented RGB value is rejected with the code first. Marker `PALETTE_DOC_DRIFT`. |
| `installed_sdl3_palette` | host | The 160x192 color-chart card publishes one frame, every entry matches the independent expected table, the native-index hash is printed, and the selection survives `twx_presentation_reset`. Marker `SDL3_PALETTE_PASS: entries=128 card=160x192 native-hash=<hash> reset-preserved`. |
| `installed_sdl3_palette_drift` | host | Named control: a mutated expected entry 42 makes the runtime comparison reject. Marker `SDL3_PALETTE_DRIFT_PASS`. |
| `installed_sdl3_palette_native_index` | host | Named control: the positive lane's native-index comparison must reject a mutated expected card code at (0,0) after the real plane passes, so a comparison that stopped looking at codes cannot pass vacuously. Marker `SDL3_PALETTE_NATIVE_INDEX_PASS`. |
| `installed_sdl3_palette_machine_unchanged` | host | Named control: the alternate palette leaves codes, frames and boundaries byte-identical while presented pixels differ. Marker `SDL3_PALETTE_MACHINE_UNCHANGED_PASS`. |
| `libretro_palette_option` | libretro | The registered `twx_palette` option exposes exactly one value (`ntsc`) in the v2/v1/v0 shapes, defaults to `ntsc`, and changes no machine state. Because the public option cannot request a second value, a presentation reference also drives `ntsc` and the test-only alternate selection over identical machines and asserts the 562-byte snapshot, frame boundaries and native-index plane stay identical while only presented RGB differs. Marker `LIBRETRO_PALETTE_OPTION_PASS: v2 v1 v0 ntsc-only no-machine-change`. |
| `libretro_palette_option_pal_value` | libretro | Named control: a PAL value is refused by the one-value validator. Marker `LIBRETRO_PALETTE_CONTROL_PAL_VALUE_PASS`. |
| `libretro_palette_option_machine_changed` | libretro | Named control: a one-byte mutation of the 562-byte snapshot is detected by the machine-state comparison. Marker `LIBRETRO_PALETTE_CONTROL_MACHINE_CHANGED_PASS`. |

The arithmetic is four Phase 42 core doc-gate lanes, four Phase 42 host lanes
and three Phase 42 libretro lanes. They raise the required core inventory from
201 to 205, the installed consumer and host inventory from 131 to 135 (102
installed consumer lanes and 33 SDL3 host lanes) and the required libretro
inventory from 101 to 104. The savestate PCM-vacuity control is a later
required lane, and Phase 43 adds three more,
so the libretro inventory was 112 at that point (the current inventory is 124). Every Phase 42 lane is
registered exactly once in the fail-closed inventory, and the canonical check
rejects a missing, extra, duplicated, disabled, skipped or inverted lane.

## Phase 43 determinism, work and pacing matrix

Phase 43 adds twelve core lanes, one host lane and three libretro lanes. They
raise the required core inventory from 205 to 217, the installed consumer and
host inventory from 135 to 136 (102 consumer and 34 SDL3 host) and the required
libretro inventory from 105 to 108. The current inventory is
274 required core lanes, 144 installed consumer and host lanes and
124 required libretro lanes. Each lane below is registered exactly once in the
fail-closed inventory.

| Lane | Kind | Registration and named control |
|---|---|---|
| `determinism_lint` | core | The uninstrumented `twx_determinism_core` archive passes the eleven-member determinism lint and reports the instruction total. Marker `DETERMINISM_LINT_PASS: members=11 instructions=<n>`. |
| `determinism_lint_host_symbol` | core | Named control: a reference to a host symbol in the linted archive is rejected. Marker `DETERMINISM_LINT_CONTROL_HOST_PASS`. |
| `determinism_lint_writable_global` | core | Named control: a writable global in the linted archive is rejected. Marker `DETERMINISM_LINT_CONTROL_GLOBAL_PASS`. |
| `determinism_lint_floating_point` | core | Named control: a floating-point instruction in the linted archive is rejected, with `fmov` explicitly allowed because `sha256.c.o` contains an integer bit-move through a vector register. Marker `DETERMINISM_LINT_CONTROL_FLOAT_PASS`. |
| `determinism_lint_symbols` | core | Named control: an undefined symbol is rejected without the entry-point guard, and the refusal control exercises that guard directly. Marker `DETERMINISM_LINT_CONTROL_SYMBOLS_PASS`. |
| `determinism_lint_refusals` | core | Named control: the refusal cases reject missing, duplicate and unknown lint inputs with fixed diagnostics. Marker `DETERMINISM_LINT_CONTROL_REFUSALS_PASS: cases=<n>`. |
| `zero_allocation_advance` | core | The advance path allocates nothing across the measured frames, asserted by the allocation-delta predicate. Marker `ZERO_ALLOCATION_ADVANCE_PASS`. |
| `zero_allocation_injection` | core | Named control: an injected allocation is detected by the same allocation-delta predicate the positive lane uses. Marker `ZERO_ALLOCATION_INJECTION_PASS`. |
| `work_ratchet` | core | The frame-probe workload matches the committed deterministic work baseline for color clocks, CPU cycles and bus accesses. Marker `WORK_RATCHET_PASS`. |
| `work_ratchet_observe` | core | The observe mode prints the measured counters without gating. Marker `WORK_RATCHET_OBSERVE`. |
| `work_ratchet_raise` | core | Named control: an in-memory baseline of one more bus access is accepted after a genuine improvement while the fixed color-clock and CPU-cycle extents still hold. Marker `WORK_RATCHET_RAISE_PASS`. |
| `work_ratchet_refuse` | core | Named control: malformed, duplicate, unknown and missing workloads are refused by the strict parser. Marker `WORK_RATCHET_REFUSE_PASS: cases=<n>`. |
| `libretro_zero_allocation` | libretro | The adapter's `retro_run` path allocates nothing across sixty frames. Marker `LIBRETRO_ZERO_ALLOCATION_PASS: frames=60`. |
| `libretro_zero_allocation_injection` | libretro | Named control: an injected allocation in the adapter path is detected by the same predicate. Marker `LIBRETRO_ZERO_ALLOCATION_INJECTION_PASS`. |
| `libretro_zero_allocation_no_progress` | libretro | Named control: an allocation-free call that makes no progress is still rejected. Marker `LIBRETRO_ZERO_ALLOCATION_NO_PROGRESS_PASS`. |
| `installed_sdl3_pacing_starved_clock` | host | The pinned fake clock that never advances increments the underflow counter and fails the pacing gate predicate. Marker `SDL3_PACING_STARVED_CLOCK_PASS`. |

Every Phase 43 lane is registered exactly once in the fail-closed inventory and
no lane is exempted. The Linux x86_64 lane is build and qualification evidence
only and is never performance evidence.

## Phase 45 compatibility sweep matrix

Phase 45 adds one core lane, the pure ladder classifier. It is a test-only,
allocation-free reduction over receipt-shaped evidence: the classifier returns
exactly one ladder class and one static first-fault token, separate from the
core stop decision. The lane feeds synthetic evidence for every rung and
requires each rung's evidence to classify as exactly its own class, so an
answer one rung up (a wrong class) fails the lane; it also runs fault-priority
controls and real authored guests
through the capture fold. The frozen authored expected-rung table is
independent data with a static row-count assertion. The source reading is the
authority and no row is copied from a run's self-report: the Plan 03 observe
run was only a cross-check that flagged one authored value (latency-probe) for
correction from the source before the first strict run. The current inventory
is 274 required core lanes,
144 installed consumer and host lanes and 124 required libretro lanes. The
Phase 45 lane is registered exactly once in the fail-closed inventory.

| Lane | Kind | Registration and named control |
|---|---|---|
| `title_sweep_classifier` | core | The monotone ladder `refused < admitted < video < non-uniform < audio < responds < playable` returns one class and one static fault token for every rung. Every rung's evidence must classify as exactly its own class, so a wrong-class answer fails; the lane also exercises the fault-token priority, and proves the sparse write log survives ring eviction and truncates above 256 writes while keeping the register aggregate's last clock/value, the pending-clear epoch leaves a non-empty post-boundary window and keeps the whole-run VSYNC count, the read histogram names the polled register, an empty ring is unclassified with no fault, and the progress delta is true only for differing evidence. Markers `TITLE_SWEEP_CLASSIFIER_PASS`, `TITLE_SWEEP_TABLE_PASS`, `TITLE_SWEEP_CAPTURE_EVICTION_PASS`, `TITLE_SWEEP_EPOCH_PASS`, `TITLE_SWEEP_WRITE_TRUNCATION_PASS`, `TITLE_SWEEP_EMPTY_RING_PASS` and `TITLE_SWEEP_PROGRESS_DELTA_PASS`. |
| Sweep stage | check stage | The canonical check configures a dedicated `TWX_BUILD_TITLE_REPLAY_HARNESS=ON` driver build with the SDL3 host off, authors the fourteen-guest roster into a caller-owned fixture directory, and runs the planted, planted-rows, zero, drop, expected, timeout, sentinel, nonzero-exit, invalid-receipt and no-row controls. The marked stages assert `SWEEP_CONTROLS_PASSED` and `SWEEP_PASSED`, so a sweep that silently did not run cannot pass. The report is counts-only with a denominator on every count. |

The sweep stage is check evidence, not a CTest lane, so it does not change the
225/136/112 inventory arithmetic as it stood then (the current inventory is
274/144/124). Its dedicated build keeps the harness out of
the SDL-free core build, and the core compile metadata is asserted harness-free.

The arithmetic is one Phase 45 core lane, which raises the required core
inventory from 217 to 218; the installed consumer and host inventory stays at
136 and the required libretro inventory stays at 108. The lane is registered
exactly once in the fail-closed inventory, and the canonical check rejects a
missing, extra, duplicated, disabled, skipped or inverted lane.

## Phase 45 authored compatibility sweep baseline

The canonical check runs the authored sweep over the fourteen project-generated
authored guests and records this run's observation. Every count is written as
count/total against the fourteen-program denominator, so no count stands without
its denominator.

```text
SWEEP_REPORT: mode=authored programs=14 ran=14
RUNG: refused=0/14 admitted=2/14 video=1/14 non-uniform=9/14 audio=2/14 responds=0/14 playable=0/14
FAULT: call_cap=12/14
FAULT: presentation_refused:vsync_writes_0=2/14
LARGEST_FAULT: call_cap=12/14
```

The largest fault group is `call_cap=12/14`. The authored set is a distribution
over fourteen project-generated fixtures; it is not a compatibility rate and says
nothing about any program outside those fixtures. The private baseline is
owner-held, local-only, recorded in the private planning sidecar, and is not
part of the public record. No private title, path, receipt, image digest or
cartridge byte appears in this record.

### Phase 55 next fault group

The next fault-group candidate from the measured authored report is
`call_cap=12/14`. The evidence class is authored measurement, over the
denominator of fourteen authored guests. The group has twelve members:
`frame-probe`, `audio-probe`, `input-probe`, `latency-probe`, `openbus-frame`,
`openbus-input`, `openbus-rmw-frame`, `openbus-audio`, `openbus-read-mask`,
`openbus-alias`, `openbus-riot-decode` and `openbus-cart-chain`.

`call_cap` is the neutral run-to-cap group, not a defect: every member runs its
authored program to the 400-call bound and publishes a non-refused ladder rung.
It is named only because it is the largest measured group. The only other
measured group is `presentation_refused:vsync_writes_0=2/14`, whose two members
(`frame-stall` and `console`) are authored to never write VSYNC, so that refusal
is their source-derived expectation and not a gap. The authored report therefore
supports no measured defect group beyond these two.

The open-bus read model behind these guests is deterministic policy, not a
silicon measurement; its normative statement and every named limit live in
[docs/hardware-timing.md](hardware-timing.md).

The private distribution was not re-measured in this environment because the
fixtures are owner-held. The keyed class-rank ratchet mechanism is in place and
the owner re-run is pending, so no rise is claimed and no compatibility rate is
implied.

The reopening triggers are:

- a new permitted workload widens the authored roster or changes a frozen rung;
- the owner supplies the private fixture directory and the measured private
  distribution changes the largest group;
- a new board or title exercises a group that the authored ladder does not
  reach.

Each reopening trigger requires a fresh measured report; no group is named ahead
of the measurement that supports it.

## Phase 44 qualification and release evidence

The paired canonical qualification, the pinned Linux x86_64 libretro release and
sanitized lanes, the macOS/Windows platform gate, and the published release were
run on the tree that carries the Phase 44 documentation, version and
Windows-portability changes. Every value below is this run's observation.

| Field | Observed value |
|---|---|
| Source commit | The release was published from tested tree `c7e5d3fc088b6143c96a99bb74ac347ee00167f8`; the tag dereferences to snapshot commit `e5749e2c595c073e3d2f4518f5f174848201b561`, whose tree equals that tree. A post-review pass then changed only release-gate scripts, tests and records (no core or libretro source); the final paired qualification ran on that tree at commit `0946646`. The record commit's delta is documentation only |
| Toolchain | Local paired run: Darwin/arm64; CMake/CTest 4.4.3; AppleClang 21.0.0.21000101; Unix Makefiles, Release, C17; SDL SDK/runtime 3.4.22. The tag release workflow builds the Linux host against the pinned SDL3 3.2.8 |
| Paired driver | `QUALIFICATION_PASSED: regular and ASan+UBSan canonical runs`, exit 0 (token `8359a224742f9f227ca830cf`); both mode transcripts end with `FULL_HOST_CHECK_PASSED` |
| Regular lane counts and duration | 217/217 core lanes and 136/136 installed consumer and host lanes; core CTest 11.40 s, consumer/host CTest 13.12 s, relocated consumer build 1.88 s, whole mode 40.77 s |
| ASan + UBSan lane counts and duration | 217/217 core lanes and 136/136 installed consumer and host lanes; core CTest 37.18 s, consumer/host CTest 36.91 s, relocated consumer build 1.55 s, whole mode 88.63 s; no AddressSanitizer, LeakSanitizer or UBSan finding |
| Retained transcripts | `build/qualification-8359a224742f9f227ca830cf/regular.log` and `build/qualification-8359a224742f9f227ca830cf/asan-ubsan.log` |
| Platform gate | `platform.yml` run `50218530765` green on macOS and Windows (MinGW-w64 UCRT64, SDL3 host off) for the tested tree; the tag release workflow's `platform-gate` call was green on the same tree |
| Libretro image ID and toolchain | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`; GCC 13.3.0, CMake/CTest 3.28.3, binutils 2.42, `file` 5.45, glibc 2.39 |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=113` |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=96`; no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=113 sanitized=96`, exit 0 |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=108` in both modes |
| Canonical check | `FULL_HOST_CHECK_PASSED`; 217/217 core and 136/136 installed consumer and host lanes |
| Published release | `v0.9.0-preview.1`; public, non-draft prerelease at <https://github.com/szTheory/twentysixhundo/releases/tag/v0.9.0-preview.1>; workflow run `50219242589`; snapshot commit `e5749e2c595c073e3d2f4518f5f174848201b561` |
| Libretro archive SHA-256 | `3cfd5bc301f554bca3fc50f4c37a82b44f54ee811c8245d5d8f387e2f27533d1`; downloaded after publication, verified with `shasum -a 256 -c`, and `RELEASE_ARTIFACT_VERIFIED` with the same digest and `display_version=v0.9.0-preview.1` |
| Published `.info` display_version | `v0.9.0-preview.1` (`LIBRETRO_INFO_PASS` on the extracted published archive) |
| SDL3 archive SHA-256 | `5977f7715246bbd4443a63a898995e82c86baa287cb9a93de755e56949458898`; downloaded after publication and verified with `shasum -a 256 -c` |
| Digest parity | The `build-libretro` packaging step printed `3cfd5bc301f554bca3fc50f4c37a82b44f54ee811c8245d5d8f387e2f27533d1` and the `build-host` packaging step printed `5977f7715246bbd4443a63a898995e82c86baa287cb9a93de755e56949458898`; both equal the downloaded archive digests and their published `.sha256` files |
| Tag identity | `v0.9.0-preview.1` dereferences to snapshot commit `e5749e2c595c073e3d2f4518f5f174848201b561`, whose tree equals the tested HEAD tree `c7e5d3fc088b6143c96a99bb74ac347ee00167f8` |

These counts and markers are this run's observation. The published libretro
archive was independently downloaded after publication and re-verified: its
published `.sha256` verifies, the artifact and core-info contracts pass on its
extracted members, and its digest equals the digest printed by the gate
workflow's packaging step. The Linux x86_64 lane is build and qualification
evidence only and is never performance evidence, and no portable wall-clock
threshold is recorded.

## Phase 47 external oracle re-admission and format-1 seeding

The canonical check ran on 2026-12-18 (UTC) against the tree that re-admits the
pinned missingno `tia-render/vertical-delay` self-test and corrects the
format-1 Color legacy seed. Every value below is this run's observation.

| Field | Observed value |
|---|---|
| Source base | Commit `e443f3401d1b37c7aeb30645d58fbc2d7b6ad248`; source tree SHA-256 `e328aac8f423875f1b1a6a9c84230738bc42dc3c44f1cbf4213070d14195cdab` |
| Canonical command | `cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/check.cmake` |
| Result | `FULL_HOST_CHECK_PASSED`, exit 0; 218 required core lanes and 136 installed consumer and host lanes, all required lanes executed and passed; the 108-lane libretro inventory is unchanged and measured in the pinned Linux lane |
| Missingno fixture | `MISSINGNO_VERIFY_SUBSET_OK files=20`; `MISSINGNO_ADMISSION_OK tests=15 selected=15`; `MISSINGNO_SELFTEST_PASS tests=15 selected=15` |
| Missingno controls | Runner: `ORACLE_MISMATCH: missingno verdict`, `CONTENT_INPUT_FAILURE: missingno image missing`, `CONTENT_INPUT_FAILURE: missingno image digest`, `ORACLE_MISMATCH: no progress`, `ORACLE_MISMATCH: unsupported stop`. Manifest: `MISSINGNO_CONTROL_OK` for manifest-wrong-digest, manifest-missing-file, manifest-extra-file, license-altered, notice-missing, notice-private and screenshot-rejected |
| Re-admitted source | `tests/fixtures/missingno/roms/tia-render/vertical-delay.asm`; 5,661 bytes; source SHA-256 `9b9ac424c1cf5143df22f134befb1d9fa37244cf427f27b99e60dfd6682e855d`; upstream blob `122bc89025b2342fd8b51c26838bb248bfffdbc4`; image SHA-256 `8a5afecb2f01467c4e872a74ac7bb62ed4d38d396d1b458ff61fd740e685df80` from two independent pinned-DASM assemblies |
| Format-1 seeding | The Color old latch now seeds from the captured delayed byte unconditionally; `SNAPSHOT_DOMAINS_PASS`, including the dedicated delayed-not-equal-GRP case; `SNAPSHOT_WIRE_PASS`; the 561-byte extent and continuation lanes are unchanged |

The oracle agreement is differential conformance against the pinned source, not
original-hardware proof. The upstream suite states that it was verified on one
real PAL console; this record makes no compatibility claim for any program or
title. The re-admitted case exercises the P0 new/old cross-load (a GRP1 write
loads P0 old) and the P0 pixel-time VDELP0 select; P1's latches participate
only as the cross-load source and are not displayed. It does not broaden the
external coverage beyond that.

The interim stale-doc state: `docs/vdel-disposition.md` (including its seeding
row) and `docs/hardware-timing.md` still describe the pre-Phase 46 gated rule.
That rewrite is Phase 48 (TIA-DOC-01) work. This record does not claim a paired
ASan/UBSan run; that is Phase 51 (TIA-QUAL-01).

## Phase 48 missile copies, RESMP and corrected documentation

The canonical check ran on 2026-12-19 (UTC) against the tree that shares the
NUSIZ D2:D0 copy decode between the player and missile, adds the RESMP 1-to-0
release, re-admits the two pinned missingno missile self-tests and corrects the
public model and provenance records. Every value below is this run's observation.

| Field | Observed value |
|---|---|
| Source base | Commit `7f22b4f18bd8cace2353691d215be58f953d8842`; SOURCE_TREE_SHA256 `ad14a04d52d98d9aa2438c8de86256e78160c9d0652e284e4675f9c4117eb31a` |
| Canonical command | `cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/check.cmake` |
| Result | `FULL_HOST_CHECK_PASSED`, exit 0; 218 required core lanes and 136 installed consumer and host lanes, all required lanes executed and passed; the 108-lane libretro inventory is unchanged and measured in the pinned Linux lane |
| Missingno fixture | `MISSINGNO_VERIFY_SUBSET_OK files=22`; `MISSINGNO_ADMISSION_OK tests=17 selected=17`; `MISSINGNO_SELFTEST_PASS tests=17 selected=17` |
| Missingno controls | Runner: `ORACLE_MISMATCH: missingno verdict`, `CONTENT_INPUT_FAILURE: missingno image missing`, `CONTENT_INPUT_FAILURE: missingno image digest`, `ORACLE_MISMATCH: no progress`, `ORACLE_MISMATCH: unsupported stop`. Manifest: `MISSINGNO_CONTROL_OK` for manifest-wrong-digest, manifest-missing-file, manifest-extra-file, license-altered, notice-missing, notice-private and screenshot-rejected |
| Re-admitted sources | `tests/fixtures/missingno/roms/tia-render/missile-copies.asm`; 9254 bytes; source SHA-256 `3ff8e739a6c7fe893908281102dacf5803e0d55b719c54b7febbcd49dd12c7df`; image SHA-256 `a9c5feb5830572c9e6c58b5dad6f5199e14a7a003784956ad0344226f2e48256`. `tests/fixtures/missingno/roms/tia-render/missile-reset-lock.asm`; 6132 bytes; source SHA-256 `79a205837f34ab7f78e11a67f2cd962edacee37bbd2226f9b7246873ba6f2dc1`; image SHA-256 `1318b81d7bf14ef4802a5d578e10f52b7ed5592f376d62e6efb3eb9f275a1b95`; both from two independent pinned-DASM assemblies |
| Frozen missile lanes | `TIA_OBJECT_MODEL_PASS: scenarios=101 anchors=101`; `TIA_OBJECT_COMPOSITOR_PASS: scenarios=97`; `installed_object_probe` and `installed_sdl3_object_picture` both passed |
| Snapshot | `SNAPSHOT_WIRE_PASS`; `SNAPSHOT_DOMAINS_PASS`; the 561-byte extent, format-1 seeding and continuation lanes are unchanged |

The oracle agreement is differential conformance against the pinned source,
not original-hardware proof. The upstream suite states that it was verified on
one real PAL console; this record makes no compatibility claim for any program
or title. The two re-admitted cases exercise the NUSIZ D2:D0 missile copies,
the NUSIZ D5:D4 missile width and the RESMP hide/lock with the 1-to-0 release
at player-first-pixel +4/+6/+10.

## Phase 49 largest-fault-group diagnosis

The canonical check ran on 2026-12-19 (UTC) against the tree that splits the
presentation-refusal token on the observed frame-boundary count, resolves a
`.bin` image through its manifest, powers the RIOT interval timer on
deterministically, records the unmodeled TIA read as an evidenced limit, and
compares class rank in the no-lost-pass ratchet. Every value below is this run's
observation.

| Field | Observed value |
|---|---|
| Source base | Commit `12a37cd9d204f8e5bbd353d0d6f76aa94a98b5b5`; SOURCE_TREE_SHA256 `f39b0c466ae963c2711d34868d2286da02a3bfa1e332168194d9b3c4704fd1c8` |
| Canonical command | `cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/check.cmake` |
| Result | `FULL_HOST_CHECK_PASSED`, exit 0; 218 required core lanes and 136 installed consumer and host lanes, all required lanes executed and passed; the 108-lane libretro inventory is unchanged |
| Authored sweep | `SWEEP_REPORT: mode=authored programs=6 ran=6`; refused `0/6`, admitted `2/6`, video `1/6`, non-uniform `2/6`, audio `1/6`, responds `0/6`, playable `0/6` |
| Authored faults | `call_cap=4/6`; `presentation_refused:vsync_writes_0=2/6`; `LARGEST_FAULT: call_cap=4/6` |
| Ratchet | `SWEEP_RATCHET_DROP` fails in strict mode on a class-rank drop; `SWEEP_RATCHET_RISE` passes on a class-rank rise; an equal-rank class-and-fault mismatch still fails with `SWEEP_EXPECTED_MISMATCH`; `SWEEP_CONTROLS_PASSED` |

The largest private first-fault group from the Phase 45 baseline is not
homogeneous: its members have different named causes. One member never asserted
VSYNC and stalls in a `LDY $0284; BPL` wait loop because the interval timer was
not running at power-on; the other synced and then stalled in an out-of-range
table scan that reads an unmodeled TIA address. The private set is an
owner-held three-program distribution, not a compatibility rate; its exact
counts and classes stay in the private sidecar and are not combined with the
authored denominator.

The corrected token rule keys the presentation-refusal token on the observed
frame-boundary count: a value-0 VSYNC write is a deassert, not a sync, so a
program that never asserted a sync is no longer promoted into the
`vsync_writes_gt0` group.

The RIOT interval-timer power-on state is a deterministic model policy, not a
claimed hardware value: value `$FF`, divide-by-64 prescale, phase 1, running.
The R6532 does not specify a power-on value, so the machine chooses a fixed
tuple that lets a guest's first-read wait loop terminate and that round-trips
through the unchanged 562-byte snapshot wire.

The unmodeled TIA read stays `0xFF` in v0.10 as an evidenced limit: the real
data bus is open or floating at such an address and has no single
hardware-correct constant. The next-milestone candidate is a documented
open-bus model that returns a value as a function of the last driven bus value,
with its own authored controls; it is not implemented in this milestone. No
member of the diagnosed group requires a new cartridge board or television
profile.

The no-lost-pass ratchet compares the class rank of the ladder
(`refused` < `admitted` < `video` < `non-uniform` < `audio` < `responds` <
`playable`) against the frozen authored table: a drop fails with
`SWEEP_RATCHET_DROP`, a rise passes with `SWEEP_RATCHET_RISE`, and an
equal-rank fault mismatch still fails. The drop and rise controls run in the
guarded parent invocation, so `SWEEP_CONTROLS_PASSED` proves the gate in both
directions and a timeout cannot be read as a pass.

No private title, path, image digest or receipt appears in this record.

## Phase 51 qualification and release evidence

The paired canonical qualification and the pinned Linux x86_64 libretro release
and sanitized lanes ran on the tree that carries the v0.10 version and release
changes, the two 51-07 release-gate fixes, the 51-10 CRLF manifest-parser
acceptance and the two 51-13 portability and consumer-bound fixes. Every value
below is this run's observation.

| Field | Observed value |
|---|---|
| Source base | Commit `33ba3bf92c83ed0180e5bd3e9dea177f90e89baa`; SOURCE_TREE_SHA256 `02df22b9468eb18be56eeb2f576816ea8261c81da6f65045c9490610bc933026`, identical in both transcripts |
| Canonical command | `cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake` |
| Paired driver | `QUALIFICATION_PASSED: regular and ASan+UBSan canonical runs`, exit 0 (token `ab06dbfee80f6ca0c6fba8e6`); both mode transcripts end with `FULL_HOST_CHECK_PASSED` |
| Toolchain | CMake/CTest 4.4.3; AppleClang 21.0.0.21000101; Darwin/arm64; SDL 3.4.22 SDK/runtime; Unix Makefiles, Release, C17 |
| Regular lane counts and duration | 220/220 core lanes (11.49 s CTest) and 136/136 installed consumer and host lanes (14.40 s CTest); relocated consumer build 1.35 s; whole mode 54.93 s, 31% of its 180-second bound |
| ASan + UBSan lane counts and duration | 220/220 core lanes (41.63 s CTest) and 136/136 installed consumer and host lanes (48.14 s CTest); relocated consumer build 2.07 s; whole mode 132.97 s, 74% of its 180-second bound; no AddressSanitizer, LeakSanitizer or UBSan finding |
| Resolved sweep bounds | `SWEEP_TIMEOUT_BOUND: 10 mode=OFF` in the regular transcript and `SWEEP_TIMEOUT_BOUND: 60 mode=ON` in the sanitized transcript, each with `SWEEP_PASSED: mode=authored programs=6 ran=6` and `SWEEP_CONTROLS_PASSED` |
| Release-gate fixes | 51-07 routed every Windows-compiled stat site through a platform-guarded helper (POSIX keeps `lstat` plus symlink rejection) and made the authored-sweep liveness bound sanitizer-aware (10 s regular, 60 s sanitized); 51-10 accepts a CRLF line ending in the title manifest parser, admitting a carriage return only immediately before a line feed and stripping one trailing CR per line, because CMake has no reliable binary-write primitive and its `file(WRITE)` emits CRLF on Windows; 51-13 made title image admission portable so the authored sweep runs on Windows, routing every stat through the shared helper while POSIX keeps the `lstat` symlink refusal and `_WIN32` uses the matching `stat` predicates, and split the game2048 control-subprocess bounds so the deliberately timing-out control keeps 2 s and every semantic control takes a mode-aware 2 s regular / 20 s sanitized execution bound threaded explicitly from the sanitizer setting; none changed a refusal literal, the NUL/semicolon/final-newline rejection or a control-flow branch |
| Retained transcripts | `build/qualification-ab06dbfee80f6ca0c6fba8e6/regular.log` and `build/qualification-ab06dbfee80f6ca0c6fba8e6/asan-ubsan.log` |
| Libretro image ID and toolchain | `twx-libretro-build:ubuntu24.04`, image ID `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`; GCC 13.3.0 |
| Release lane | `LIBRETRO_LANE_MODE_PASS: mode=release tests=117` (72.92 s CTest) |
| Sanitized lane | `LIBRETRO_LANE_MODE_PASS: mode=sanitized tests=100` (112.05 s CTest); no AddressSanitizer, LeakSanitizer or UBSan report |
| Combined lane | `LIBRETRO_LANE_PASS: release=117 sanitized=100`, exit 0 |
| Inventory | `LIBRETRO_INVENTORY_PASS: lanes=112` in both modes |
| Snapshot extents | `SNAPSHOT_WIRE_PASS` (test 108) and `SNAPSHOT_DOMAINS_PASS` (test 109) in both transcripts; the 372/374/386/393/561-byte ladder is unchanged and format 5 is written at 561 |
| Published release | `v0.10.0-preview.1`; public, non-draft prerelease at <https://github.com/szTheory/twentysixhundo/releases/tag/v0.10.0-preview.1>; workflow run `50599795050`; snapshot commit `4f95c831efb7c8fe92f79a8b68ca82a147c36631`; the five jobs `release-test`, `build-host`, `build-libretro`, `publish` and the `platform-gate` call are green, including `platform-gate / windows`, which is green because the 51-13 portable title image admission lets the authored sweep run on Windows and the 51-13 mode-aware consumer control bound lets the sanitized canonical check complete |
| SDL3 archive SHA-256 | `42ee5feca899a93e367c103ed25630769669841b8da056e1c84812ab046658a5`; downloaded after publication and verified with `shasum -a 256 -c` |
| Libretro archive SHA-256 | `f115c6c8e641b18a7a0fe5ace2c73cc07d772a1372c52ab40222d45e730c2264`; downloaded after publication, verified with `shasum -a 256 -c`, and `RELEASE_ARTIFACT_VERIFIED` with the same digest |
| Digest parity | The `build-host` `Package` step printed `42ee5feca899a93e367c103ed25630769669841b8da056e1c84812ab046658a5` and the `build-libretro` `Package the libretro core` step printed `f115c6c8e641b18a7a0fe5ace2c73cc07d772a1372c52ab40222d45e730c2264`; both equal the downloaded archive digests and their published `.sha256` files |
| Published `.info` display_version | `v0.10.0-preview.1` |
| Tag identity | `v0.10.0-preview.1` dereferences to snapshot commit `4f95c831efb7c8fe92f79a8b68ca82a147c36631` |

The paired driver ran on the fixed tree without a load-induced timeout: the
regular mode finished at 54.93 s and the sanitized mode at 132.97 s, both inside
the unchanged 180-second bound. The Linux x86_64 lane is build and qualification
evidence only and is never performance evidence. The published archives were
independently downloaded after publication and re-verified: their published
`.sha256` files verify, the artifact and core-info contracts pass on the
extracted members, and their digests equal the digests printed by the gate
workflow's packaging steps. No private title, path, image digest or receipt
appears in this record.

## Phase 55 platform gate evidence

The platform gate (`.github/workflows/platform.yml`) was dispatched on public
`main` at the exact Phase 52 and Phase 53 snapshot trees. Each run was matched
to its snapshot commit by `headSha`, and the run id and observed conclusion are
recorded below. Both observations were made on 2026-12-21 (UTC) and precede the
release digest freeze.

PLATFORM_RUN_PASS: phase=52 sha=0c9a6b04bb4e02d3d011eff00a424860fb1b9c6e run=50862065252 conclusion=success

PLATFORM_RUN_PASS: phase=53 sha=666b5373beba16a0202fd37f2d09b7f45868481e run=50863547477 conclusion=success

## Phase 63 SuperChip baseline

Before SuperChip implementation or fixture authoring, the paired full-host
qualification completed on 2026-12-24 at source commit `fd1872dccfd44cc5656ebf30ca55ce25964e9d95`,
with identical `SOURCE_TREE_SHA256` values of
`eb635716a1c12caaeb04c4a06dd3035195c7b4ad353e17b2991f644454cbb1f5`.
The pinned DASM archive SHA-256 was
`7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`.
The driver reported success for both modes and exited successfully; each mode
reported `FULL_HOST_CHECK_PASSED` with 255 core and 142 installed-host tests
passing. The build used Darwin arm64, AppleClang 21, CMake 4.4.3, Unix
Makefiles, Release configuration, and the full SDL3 host.

| Measurement | Regular | ASan+UBSan |
|---|---:|---:|
| Whole mode, 180 s bound | 59.7829 s | 132.203 s |
| Core CTest | 16.78 s | 44.38 s |
| Installed-host CTest | 13.36 s | 36.87 s |
| Authored sweep | 6.0815 s | 22.7364 s |
| Sweep controls | 2.01747 s | 4.35497 s |
| External consumer build | 1.45845 s | 1.74695 s |

The measured sanitized baseline B is **132.203 s**, below the 144 s
planning threshold. This is a baseline, not a projection of the added guest
lanes. Two earlier attempts on the prior tree timed out at the sanitized
180-second limit after the core suite; neither is a completed baseline.
The subsequent scripts-only optimization avoids repeating the 14 authored
guest runs for the keyed round trip while retaining receipt validation,
the other controls, and the original mode bound. Historical runs elsewhere
in this document are separate observations.

### Representative F8SC measurement and expansion decision

The paired full-host driver completed on 2026-12-24 at source commit
`6e3ca48d246c71b2c33b37da41f8702cc7bb7424`; both modes recorded source-tree
SHA-256 `3701982b1d4ab673ff2270f3c53d5d5528e1c6e43cfc763e1d3a31a1151451bd`.
Both reported `FULL_HOST_CHECK_PASSED` and `QUALIFICATION_PASSED`, with all
262 core and 142 installed-host lanes passing. The same Darwin arm64 host,
AppleClang 21, CMake 4.4.3, Release configuration, pinned DASM archive and
SDL3 dummy drivers were used as for baseline B. Each mode retained the 180 s
bound. The representative fixture revision is
`1afc1fb20523b1e5d3475c06d74ebc41d1298959`.

| Measurement | Regular | ASan+UBSan |
|---|---:|---:|
| Whole mode | 55.5774 s | 123.533 s |
| Core CTest | 15.724 s | 40.9753 s |
| Installed-host CTest | 12.8448 s | 34.0714 s |
| Authored sweep | 5.57021 s | 21.2082 s |
| Sweep controls | 1.93291 s | 4.11139 s |
| External consumer build | 1.27439 s | 1.8204 s |
| F8SC guest | 0.00 s | 0.06 s |
| Window, write-port and mirrored-port controls | 0.00 / 0.00 / 0.00 s | 0.05 / 0.05 / 0.06 s |
| SuperChip port, snapshot and lifecycle lanes | 0.00 / 0.01 / 0.01 s | 0.06 / 0.06 / 0.06 s |

The sanitized baseline B was 132.203 s and the representative run R was
123.533 s, so R minus B is **-8.670 s**. Whole-run variation makes that
difference unsuitable as an isolated cost attribution. The sanitized verbose
CTest record gives the F8SC lane L as **0.06 s** at its printed precision.
R already includes the three controls and the three core SuperChip lanes.
Only the two pending positive guest lanes are added to the projection: scaling
L by the 2x and 4x image sizes gives 0.12 s for F6SC and 0.24 s for F4SC.
This deliberately scales each full process and setup cost with image size and
assumes two, four and eight banks respectively; timing noise, scheduling,
future code changes and the rounded lane timing make it an estimate, not a
guarantee. Existing control lanes remain included in R.

The projected sanitized whole mode is **123.893 s**, or **68.83%** of the
180 s bound, and **20.107 s below** the 144 s planning threshold. Keep the
SuperChip guests in the canonical paired set; no separate opt-in set is
indicated by this measurement. Phase 67 must revisit the decision if the final
observed or projected cost exceeds 144 s, while preserving mandatory paired
coverage and the 180 s bound.

After that projection, the three existing control lanes were expanded to run
on all three boards. Their additional work was not included in the estimate;
the final paired measurement must account for it before confirming the decision.

## Phase 63 final SuperChip qualification

The paired full-host run on source commit `ac05bf1f10968a837daabbb7ce15f1a698e96427`
completed both modes with source tree SHA-256
`8706ed84d23a842072d737cf3d3b8ff7474ded88641165a38b6605f0e03bd341`.
Each mode passed all 264 core and 142 installed consumer and host lanes, with no
skips. The 180-second limit per mode was unchanged.

| Stage | Regular | ASan+UBSan |
| --- | ---: | ---: |
| Whole mode | 52.7535 s | 119.418 s |
| Core CTest | 15.1017 s | 40.7778 s |
| Installed consumer and host CTest | 12.2048 s | 33.2526 s |
| Authored sweep | 5.37625 s | 20.092 s |
| Sweep controls | 1.87432 s | 3.92605 s |
| F8SC / F6SC / F4SC guest | 0.00 / 0.00 / 0.00 s | 0.05 / 0.05 / 0.05 s |
| Missing-window / ROM-read / mirrored-port controls | 0.00 / 0.00 / 0.00 s | 0.05 / 0.05 / 0.05 s |
| Port / snapshot / lifecycle lanes | 0.00 / 0.01 / 0.01 s | 0.06 / 0.07 / 0.06 s |

The sanitized whole mode is 12.785 s below baseline B (132.203 s), 4.115 s
below representative R (123.533 s), and 4.475 s below the pre-expansion
projection (123.893 s). It is 24.582 s below the 144 s planning threshold and
60.582 s below the 180 s limit. This observed run includes the two added
guests and all three controls running on all three boards. The rounded lane
times and whole-run variation do not isolate their incremental cost; a lower
total does not prove that expansion reduced runtime. The largest measured
stages were core and installed-host CTest and the authored sweep. Their totals
include different coverage, so this measurement alone does not justify removing
or narrowing any of them. Keep the guests and controls in the mandatory paired
set; Phase 67 should reassess if its projected or observed cost exceeds 144 s.
These observations qualify the documented emulator policy, not physical
hardware fidelity.

### Phase 63 review rerun

The reviewed runner reports control success only after all three boards pass.
Separate injected failures on F6SC and F4SC failed their CTest lanes without
an aggregate success marker. The paired rerun at
`a1ef52caf8e8367af56f83e99e9933f73cd94a55` passed 264 core and 142 installed
consumer and host lanes in each mode on source tree SHA-256
`0e6aa579954a553de2451dd42acad9ebd94b9e7988bfb407c546838923a1132a`.
Regular took 58.4617 s and ASan+UBSan took 122.449 s, 21.551 s below the
planning threshold. All nine SuperChip lanes remain required.

## Phase 64 E0 paired qualification

On 2026-12-24 the full-host paired driver passed on committed source revision
`954096831545a067c54b8958a8d3d87e1c26e84d`. Both modes reported the same
`SOURCE_TREE_SHA256` of
`ca2269dbed2cafb476b333737d74d720722c9875629d5c587525c38c0e26d566`;
their complete 357-file source inventories matched each other and the final
source inputs. Each mode passed all 271 required core and 142 installed
consumer and host lanes exactly once, including the seven E0 receipts above,
legacy parity and SuperChip controls. There were no skips or sanitizer
findings. The 121 libretro lanes are a separate Linux inventory, not part of
this local full-host count. Both `FULL_HOST_CHECK_PASSED` markers, the two
`QUALIFICATION_PASSED` mode markers and the paired marker were present.
The verified local DASM archive was used with SDL3 dummy drivers; no physical
hardware or real audio/video device is covered by this run.

| Measurement | Regular | ASan+UBSan |
|---|---:|---:|
| Whole mode | 76.5653 s | 122.648 s |
| Core CTest | 25.35 s | 41.78 s |
| Installed consumer and host CTest | 14.20 s | 33.75 s |
| Core build | 2.137 s | 2.377 s |
| External consumer build | 1.376 s | 2.063 s |
| Authored compatibility sweep | 5.909 s | 20.597 s |
| Sweep controls | 1.989 s | 3.979 s |

The individual E0 guest and startup/neighbor controls each took 0.00 s regular
and 0.06 s sanitized; the fixed control took 0.01/0.06 s. The tracer, matrix
and snapshot cases took 0.01/0.06, 0.01/0.07 and 0.00/0.06 s respectively
(CTest's displayed precision). The 122.648 s sanitized result is 0.199 s above
the Phase 63 review rerun's 122.449 s and 21.352 s below the 144 s planning
threshold; ordinary run-to-run variation prevents attributing that delta to
E0. Both modes remain below the unchanged 180 s limit. The two CTest stages
and authored sweep dominate the measured cost. Build and fixture setup are
separate for each mode to preserve sanitizer and installed-consumer coverage;
no removal is justified by these measurements. There is no CI queue time in
this local run. Phase 67 should reassess if projected or observed sanitized
cost exceeds 144 s, without dropping required coverage.

The pair describes the exact source identity above. A later review change to
any hashed input requires a new paired run and replacement of this observation;
a documentation-only follow-up must pass the documentation gate and preserve
the recorded source hashes. E0 startup, endpoint and switching-read behavior
are model policy rather than physical cartridge measurements.

## Phase 66 host selection matrix

These are required evidence lanes, not a claim that a new qualification run has
already passed. Native metadata, real host selection and independent mutations
jointly cover all nine boards and explicit same-size selection.

| Exact identity | Required suite | Expected receipt or diagnostic |
|---|---|---|
| `cartridge_banked_info` | core | `ok 1 - info` |
| `installed_sdl3_files` | SDL3 host | `SDL3_FILES_PASS` |
| `installed_sdl3_events` | SDL3 host | `SDL3_EVENTS_PASS` |
| `libretro_mapper_options` | libretro | `LIBRETRO_MAPPER_OPTIONS_PASS` |
| `libretro_mapper_options_auto_present` | libretro | `LIBRETRO_MAPPER_CONTROL_AUTO_PRESENT_PASS` |
| `libretro_mapper_options_accepted_wrong_size` | libretro | `LIBRETRO_MAPPER_CONTROL_ACCEPTED_WRONG_SIZE_PASS` |
| `libretro_mapper_options_applied_live_change` | libretro | `LIBRETRO_MAPPER_CONTROL_APPLIED_LIVE_CHANGE_PASS` |
| `host_board_parity` | core | `HOST_BOARD_PARITY_PASS boards=9 surfaces=19` |
| `host_board_parity_controls` | core | `HOST_BOARD_PARITY_CONTROLS_PASS surfaces=19` |

## Phase 65 snapshot qualification

On 2026-12-24 the reviewed source at commit `a836bdb6965f6453cb94979d22c3f5c6a2a08dd6` passed the paired full-host driver on Darwin arm64 with SDL3 dummy drivers. Both modes reported source identity `31e2316a8e209d2fbbad6001ddb812704a157f4fadf09a31f20be7740fcf18df`; all 358 recorded source-file digests were checked against the reviewed tree. Each mode passed 271 core and 142 installed consumer and host tests, including the SDL3 current and legacy wire-resume and real-event receipts. The driver reported both full-host markers and its final paired marker. No tests were skipped and no sanitizer finding was reported.

| Measurement | Regular | ASan+UBSan |
|---|---:|---:|
| Whole mode | 64.2702 s | 172.843 s |
| Core CTest | 18.36 s | 65.72 s |
| Installed consumer and host CTest | 13.36 s | 43.23 s |

Both modes remained below the then-current 180-second limit. The sanitized result exceeded the 144-second reassessment threshold by 28.843 seconds and had 7.157 seconds of headroom. The current policy above records the subsequent mode-aware assessment. Core and installed CTest accounted for 108.95 seconds of the sanitized mode; this local run had no CI queue. The measurement does not establish which individual change caused the increase, and it does not justify removing checks.

The pinned Linux x86_64 libretro driver passed its release and sanitized modes in 300.881 seconds wall time. CTest passed 126 release tests in 43.45 seconds and 109 sanitized tests in 91.55 seconds; each applicable inventory verified 121 required names. These included the 692-byte savestate, preservation and refusal cases, legacy extents and PAL legacy wire receipt, lifecycle, region, palette, info and run-ahead controls. The image identity was `sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`; the DASM archive digest was `7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`. Linux x86_64 under emulation is build and qualification evidence, not performance evidence.

An earlier libretro attempt exposed a stale literal F8-row triage check. The corrected check and its controls passed before the final paired and libretro runs; the earlier paired result is historical because the correction changed a hashed input. These results do not cover physical hardware, real audio or video devices, remote CI, Windows MSVC, or the CMake 3.21 minimum-version lane. The local results qualify the tested tree, not a release.

## Documentation freeze

The documentation freeze was declared on 2026-12-21 (UTC) before the final
Phase 55 verification pass. The normative model, limit, inventory and
next-fault-group statements in this record and in
[docs/hardware-timing.md](hardware-timing.md) are final. After this declaration,
only observed-run evidence rows and non-normative record rows (such as the
current paired-run table) may change; the normative statements stay fixed.

The final canonical check on the frozen tree ran at base commit `14aa02f`, the
commit that records the observed qualification rows, with the SDL3 host on and
exited 0 with `FULL_HOST_CHECK_PASSED`: 230/230 core lanes and 137/137 installed
consumer and host lanes. It reported
`SOURCE_TREE_SHA256: 79a56c92622caf2e2fcdd0f671d7c0a21635809c5e22b7a768a5f404c295af32`,
identical to the paired qualification's source identity. Documentation is
outside that identity, so the freeze moved no qualified source byte; this
paragraph's own commit changes documentation only. The check is retained at
`build/55-04-final.log`.

## Phase 66 host parity qualification

On 2026-12-24, the independently reviewed integration at commit
`0a808378238aaebeae642334a810dd49f1296a68` passed the paired full-host
qualification on Darwin arm64 with SDL3 dummy drivers. Both modes reported
`SOURCE_TREE_SHA256: cc3d2020c52ff449ee4e732842f78753174a86f59cf3ff8964ebc49d451f9595`;
their ordered 360-file manifests matched, and every listed file was checked
against the reviewed tree. Documentation is outside this source identity.
The run used `cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz
-DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake`. Each mode passed 273 core
and 142 installed consumer and host tests without skips or sanitizer findings.
The parity and mutation controls covered nine boards across 19 surfaces; SDL3
reported ten cross-board restore and 62 wrong-size refusals, CLI lists and
legacy/current wire resume. Independent review corrections added unsupported
choice and duplicate mapper controls, isolated control scratch directories, and
corrected the current SDL3 snapshot-size statement.

The regular and ASan+UBSan modes took 75.3333 and 156.392 seconds respectively,
within the unchanged 180-second per-mode bound. Sanitized time exceeded the
144-second reassessment threshold by 12.392 seconds, leaving 23.608 seconds of
headroom. This historical run retained the then-current bound and lane set;
the current policy above records the subsequent assessment. Regular and sanitized core CTest took 21.89 and 53.42 seconds;
installed CTest took 13.87 and 40.21 seconds; the authored sweep took 7.52 and
28.29 seconds, and core builds took 3.37 and 4.36 seconds. The slowest
sanitized individual lanes were `sst_manifest_verify` (9.50 seconds) and
`installed_sdl3_events` (5.66 seconds). These are local timings without a CI
queue, and do not establish an individual change as the cause.

Two earlier paired attempts timed out at the 180-second sanitizer limit: the
first stopped during core tests, the second after 273 core passes during
installed tests. Neither is a completed pair. A separate full sanitized
diagnostic passed in 186.283 seconds on the same manifest, outside the paired
driver and its deadline; it is timing evidence, not paired qualification.
The high host load observed during the timeouts is consistent with contention,
but does not isolate the cause. A 240-second mode-specific ceiling was noted
as an option at the time; the current policy above records its adoption.

The unfiltered pinned libretro driver (`sh scripts/check-libretro.sh
--dasm-archive build/inputs/dasm-v2.20.18.tar.gz`) passed 126 release and 109
sanitized tests; both modes verified 121 required inventory names. The sanitized
selection excludes release-only artifact and packaging checks. Both modes
reported the nine-board, ten cross-restore, 62 wrong-size and restart receipts,
their negative controls, and adapter version `0.13.0`. The pinned image was
`sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d`,
and the DASM archive was
`7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`.
CTest took 73.18 seconds release and 170.39 seconds sanitized; inventory was the
slowest selected lane at 15.61 and 19.94 seconds. The combined driver took
approximately 531 seconds by file timestamps. Linux x86_64 ran under emulation
on this Darwin host: this is build and qualification evidence, not native Linux
performance or physical Atari hardware evidence. Release qualification remains
for Phase 67.

