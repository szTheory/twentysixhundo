# Installed SDL3 host local qualification

The optional C17 SDL3 host consumes the relocated twentysixhundo 0.3.0 native
package, API1. Local automated evidence covers bounded digital presentation,
synthetic input, lifecycle, file admission, pacing, PCM and dummy SDL resources.
The paired qualification recorded below ran against its package and the hidden
SDL drivers. It does not establish hardware accuracy, behavior on other host
platforms, or identical gameplay across emulator builds. Earlier measurements
against the 0.2.0 package remain labeled as historical; the canonical check
reruns the required lanes against the current package.

The 2026-12-04 paired receipt predates native snapshot format 2 and format 3
and records format-1 state files at 372 bytes. It remains historical evidence
for that exact package and test set. The current state-file lane checks
692-byte formats 8 and 9; the v0.12 table below is historical.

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

Run from the repository root with the admitted offline DASM archive:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -DTWX_ENABLE_SDL3_HOST=ON -P scripts/check.cmake
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake
```

Full mode requires installed SDL3 CONFIG discovery and all 274 required core lanes
plus 144 installed consumer and host lanes: 103 installed consumer lanes and
41 SDL3 host lanes. On non-UNIX platforms the core inventory is 267 lanes,
because six determinism lint lanes are UNIX-only; the installed set is 139
(103 consumers and 36 host lanes). The UNIX inventory is 172 pre-Phase-26 core lanes plus 10 Phase 26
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
The canonical check's Phase 45 sweep stage is core check evidence only: it builds
the dedicated title-replay driver with `TWX_BUILD_TITLE_REPLAY_HARNESS=ON` and
the SDL3 host off, runs the authored roster and the planted, zero, drop,
expected, timeout, sentinel, nonzero-exit and invalid-receipt controls, and
asserts the `SWEEP_CONTROLS_PASSED` and `SWEEP_PASSED` markers. It adds no SDL3
host lane.
The required libretro inventory is 124 lanes. Only this route emits `FULL_HOST_CHECK_PASSED`. The paired driver
requires that completion marker independently in fresh regular and ASan+UBSan
runs and retains both transcripts under
`build/qualification-<run-id>/{regular.log,asan-ubsan.log}`. Every mode uses one
pinned tool provision, one admitted baseline/scenario set, one core build and
one relocated external consumer build. It never installs or downloads SDL.

The core inventory includes `pal_diagnostic_timing`
(`PAL_DIAGNOSTIC_TIMING_PASS pairs=16`) and `pal_diagnostic_timing_controls`
(`PAL_DIAGNOSTIC_TIMING_CONTROLS_PASS`). They were added after the v0.12 pair
and do not change that run's recorded totals.

Omitting the flag, or explicitly passing `OFF`, retains the SDL-free 274 core
and 103 consumer headless check and its `CHECK PASSED` marker. `ON` and `OFF` are the only
accepted spellings. Full mode rejects focused, documentation, control and
performance-handoff selectors; paired qualification owns both sanitizer modes.
Focused checks remain development evidence and cannot satisfy full acceptance.
The two Phase 28 wall-clock lanes `opt_in_sdl3_paced_lane` and
`opt_in_sdl3_paced_starve_control` are opt-in, are not registered in the
fail-closed inventory, and are excluded from the canonical and paired routes
under PACE-04 because the canonical check must stay deterministic and
load-insensitive.

| Required external host lane | Owning evidence and intended controls |
|---|---|
| `installed_sdl3_tracer` | Complete frame, bounded PCM submission, dummy drivers and cleanup |
| `installed_sdl3_build_controls` | Exact package/version, missing SDL refusal, SDL-free root, interleaved contexts, retained-path ownership/FIFO/symlink/hard-link/canary controls and owned cleanup |
| `installed_sdl3_presentation` | Containing-line/pending-edge parser, complete buffers, crop, palette literals, extents and canaries; startup and running no-sync bounds, the restore mark, and late-first-VSYNC guests across reboot, save and resume |
| `installed_sdl3_palette` | The 160x192 color-chart card publishes one frame; every entry matches the independent expected table, the native-index hash is printed, and the selection survives `twx_presentation_reset`; pass line `SDL3_PALETTE_PASS:` with `entries=128` and `reset-preserved` |
| `installed_sdl3_palette_drift` | Named control: a mutated expected entry 42 makes the runtime comparison reject (`SDL3_PALETTE_DRIFT_PASS`) |
| `installed_sdl3_palette_native_index` | Named control: a mutated expected card code makes the published native-index plane reject at (0,0), after the real plane is compared first (`SDL3_PALETTE_NATIVE_INDEX_PASS`) |
| `installed_sdl3_palette_machine_unchanged` | Named control: the alternate palette leaves codes, frames and boundaries byte-identical while presented pixels differ (`SDL3_PALETTE_MACHINE_UNCHANGED_PASS`) |
| `installed_sdl3_source_pixels` | Independently derived P0/P1 score and all board-row glyph/pixel positions |
| `installed_sdl3_video` | Hidden software upload/readback, nearest 4:3 bars, zero/minimized/resize bounds and resource failures |
| `installed_sdl3_files` | All nine board rows (spelling and extent agree with native metadata), exact extents and extent ±1, equal-size explicit board identity, wrong-board snapshot refusal, oversized bounded reads, regular-file/FIFO-safe opened-handle reads and refused replacement preservation |
| `installed_sdl3_state_files` | Current-format bounded state admission and transactional write failures; interleaved replacement publishes complete snapshots. The 2026-12-04 historical receipt covered format-1 372-byte states |
| `installed_sdl3_controls` | Guest snapshots, repeats, pause/focus/fresh presses, guest switches versus native lifecycle |
| `installed_sdl3_events` | Help, usage and recovery name all nine choices; the four added boards launch, and unknown choices and wrong sizes cause zero initialization/window attempts. Also covers bounded borrowed-drop/init recovery, pushed-event failures, bounded drain and partial cleanup; refused F7 preserves the current machine/session and continued guest execution |
| `installed_sdl3_pcm` | The core int16 accessor count and exact `sample / 32768.0f` scale, the first nonzero window, split continuity, short-output refusal and the rate/mix/sample/missing wrong-result controls. Phase 39 removed the host-side float filter; the presentation module is video-only |
| `installed_sdl3_pacing` | Integer entitlement/debt, reversal/overflow, four bounded chunks, event/sleep and truthful stop prefixes |
| `installed_sdl3_audio_queue` | Exact 19200-byte cap ±1, fake queue failures, real dummy copied submission, clear and teardown |
| `installed_sdl3_perf_controls` | Six short board/score/RNG/progress/pixel/audio wrong-expectation cases plus exact snapshot-report parsing controls; no sustained timing |
| `installed_sdl3_f8game` | The F8 game played for 90 calls through synthetic SDL key events handled by the production handler under the dummy drivers: RAM cells, hand-derived anchors, every crop pixel of each published frame and PCM against the model, plus seven perturbation controls (pixel position, score, one-row shift, color, band swap, empty presentation reported missing, wrong score in the RAM comparison); pass line `SDL3_F8GAME_PASS:` with `controls=7` |
| `installed_sdl3_inventory_controls` | Empty/missing/duplicate/disabled/skipped/inverted/zero/aliased/tail results, wrong suite and missing markers; reversed/permuted success |
| `installed_sdl3_object_picture` | The production host publishes the authored object-probe frame under the dummy drivers, toggles logical presentation for a full-target software readback and compares every literal ARGB source row; the wrong-pixel, missing-readback and stale-frame controls each fail with their own diagnostic; pass line `SDL3_OBJECT_PICTURE_PASS:` with `controls=3` |
| `installed_sdl3_owner_launch_controls` | The named owner-launch isolation control: the real probe under forced dummy reports `video=dummy audio=dummy`, the copied launcher refuses forced dummy and a comma-list containing dummy, the parser matrix refuses dummy/offscreen/empty/null-sentinel/malformed probe lines plus traversal/absolute manifest paths, missing-manifest, invalid-current and host-hash-mismatch inputs, the `--check` preflight applies the same refusals and reports readiness without execing the host, and the real-driver accept path reaches a stub host with `--rom` and `--board f6-16k`; pass line `SDL3_OWNER_LAUNCH_CONTROLS_PASS:` with `16` cases |
| `installed_sdl3_first_fault` | The production host owns a bounded 32-event diagnostics ring, attaches it for the session under the dummy drivers and prints exactly one fixed-text `FIRST_FAULT` line on a guest fault or unsupported stop. The lane captures real stderr and proves the listed field values, an under-160-byte path-free line, clock-failure suppression, F5 clearing and cartridge-replacement clearing; pass line `SDL3_FIRST_FAULT_PASS:` |

The exact Beacon Relay route and control identities, receipts, and expected
diagnostics are listed in the [Beacon Relay qualification matrix](qualification.md#beacon-relay-route-and-control-matrix).

Registration discovery is CTest JSON data. Acceptance matches unique exact
suite/name identities and numeric result IDs, independent of row order. Each
host result needs its own numbered semantic output marker; a neighboring lane,
name prefix, repeated ID or aggregate count cannot supply it. Synthetic controls
exercise the same classifier with finite JSON/results and reject incompatible
profile selectors before build work. They never rebuild the canonical pipeline
per mutation or evaluate imported executable report code. The predecessor 27
metadata rejection/canary cases and bounded 8 KiB finite ordered parser remain
mandatory, alongside guest failure, timeout and harness controls.

All staged executables are enumerated from CMake targets and hashed. Compile
metadata verifies C17, relocated public headers, actual system SDL include
directories and matching sanitizer flags; link metadata verifies the relocated
core and SDL. The portable terminal-signal process guard is separately audited
for C17/sanitizers: it intentionally uses neither core nor SDL APIs. The native
core compile metadata, public header and installed export remain SDL-free;
private sanitizer flags and source paths never enter its exported requirements.

Every automated SDL launch forces both `SDL_VIDEO_DRIVER=dummy` and
`SDL_AUDIO_DRIVER=dummy` before initialization, validates the actual drivers
and requires hidden/software output. Wrong requested automation backends fail
without desktop/audio fallback. Processes run in the background on the shared
computer. Queue bytes describe stream input, never device latency.

## Changed board-state lanes (2026-12-28)

`installed_sdl3_board_state` saves changed SuperChip RAM and changed E0
selectors with F6, resumes in a fresh host with F7 and requires the pictures and
the final snapshot to equal the uninterrupted run.
`installed_sdl3_board_state_skipped_restore` leaves out F7 and passes only when
both differ. Both are UNIX only, because they use state files. The libretro
counterparts and their limits are in
[qualification](qualification.md#changed-board-state-lanes-2026-12-28).

## Preview.3 paired qualification (2026-12-28)

Reviewed base `c7f5803b9cd97520b14cb02f3cbca0a20bc30610`, token
`4ddc8e68bc3a1fa082fe5c7a` and ordered 362-file manifest SHA-256
`020b7acdab9b85bf84a46291a82768e459105fd3dfa59e87d27353e0be950d37`
identify both passing modes. Darwin arm64 dummy-driver runs passed 273 core and
142 installed lanes per mode, including 39 SDL3 host lanes, with full-host and
paired identity markers and no skips or sanitizer findings. Regular took
83.875 s of 180 s; sanitized took 195.150 s of 240 s, above the 192 s
reassessment threshold. A first attempt timed out in regular mode under heavy
unrelated host load. See
[the core record](qualification.md#preview3-local-qualification-2026-12-28)
for the reassessment and limits. No post-record check or publication is
asserted.

## Preview.2 paired qualification (2026-12-24)

Reviewed base `fd6e6d2dc8de84562d56dedc1728bf47077246de`, token
`64e8ac25b35b552a369e1ead` and ordered 362-file manifest SHA-256
`bd84a0e923d6472b2945273ac393926f7fb57d499a8b8777589c8b42d4717027`
identify both passing modes. Darwin arm64 dummy-driver runs passed 273 core and
142 installed lanes per mode, including 39 SDL3 host lanes, with full-host and
paired identity markers and no skips or sanitizer findings. Regular took
110.873 s of 180 s; sanitized took 211.911 s of 240 s. The latter exceeded the
192 s reassessment threshold. Core and installed CTest took 37.73 and 19.73 s
regular, 74.07 and 56.69 s sanitized. Shared-host contention is plausible but
unproven. Keep the limits and distinct coverage; use a quieter window next time.

Both modes verified nine-board selection, ten cross-restores, 62 wrong-size
cases, swapped-ID and changed-state controls, CLI and wire-domain/resume
receipts, inventory and documentation controls. The independent pinned
libretro driver passed 126 release and 109 sanitized tests, with 121 inventory
names per mode; CTest took 71.07 and 111.57 s and the driver 476.677 s. Linux
x86_64 ran under emulation on arm64, not as native performance evidence. See
[the core record](qualification.md#preview2-local-qualification-2026-12-24)
for receipts, reassessment, rights and limits. No preview.2 post-record check or
publication is asserted.

## Preview.4 paired qualification (2026-12-30)

The reviewed base `50f32eeff1622929a60781b50046c3fd5215aac3`, run token
`dcde542030a39ecf8bdd8f42` and ordered 368-file manifest SHA-256
`ad7ef3585c5ed8f4e7af7d646ab9d5f3c42b0fadee4500ebb60bb80f22f0e9d5`
identify both passing modes. On Darwin arm64 with dummy video and audio, each
passed 144 installed lanes (103 consumer and 41 SDL3 host) with no skips or
sanitizer findings. See
[the core record](qualification.md#preview4-local-qualification-2026-12-30) for
counts, timings and limits. No publication result is asserted here.

## Phase 67 paired qualification (2026-12-24)

This preview.1 observation is historical; its publication attempt failed at a
workflow access check, and preview.2 is a separate recovery candidate.

The reviewed base `640858e5554ab362c5813780e0ea8d1419d8f849`, run token
`86dd1f17cfcdf7efceb062e0`, and ordered 362-file manifest SHA-256
`acc68f00c44f6ac3463e22b84157b9f04c2b2a2d38f3583096f2812817a76546`
identify both passing modes. On Darwin arm64 with dummy video and audio, each
passed 273 core and 142 installed lanes (103 consumer and 39 SDL3 host), with
`FULL_HOST_CHECK_PASSED` and no skips or sanitizer findings. The paired driver
verified identity and passed. Regular took 73.3329 s of its 180 s bound;
ASan+UBSan took 150.621 s of its 240 s bound, below the 192 s reassessment
threshold. Core and installed CTest took 29.56 s and 13.08 s regular, 53.57 s
and 42.84 s sanitized; there was no CI queue.

Both modes verified `SDL3_BOARD_PASS boards=9 cross_restore=10 wrong_size=62`,
the swapped-ID and changed-state controls, `SDL3_BOARD_CLI_PASS lists=3 new=4`,
`SDL3_WIRE_DOMAINS_PASS versions=6,7,8,9 directions=2 silent=1` and
`SDL3_WIRE_RESUME_PASS legacy=1-6 current=8`, alongside board parity,
inventory, documentation, public-tree and package-version controls. The
independent pinned libretro driver passed 126 release and 109 sanitized tests,
each checking 121 inventory names; its full elapsed time was 363.295 s, with
CTest at 67.43 s and 89.76 s respectively. Linux x86_64 ran under emulation on
the arm64 host, not as a native performance measurement. See the
[core record](qualification.md#phase-67-local-qualification-2026-12-24) for
receipts, rights and platform limits. No physical-console accuracy, private
LADDER-03 result, post-record check or release publication is inferred.

## Current paired qualification

This retained heading precedes historical observations. The latest pair is
recorded in [preview.3 paired qualification](#preview3-paired-qualification-2026-12-28).

The current required inventory is 274 required core lanes, 144 installed
consumer and host lanes (103 installed consumer lanes and 41 SDL3 host lanes)
and 124 required libretro lanes. The historical Phase 63 full-host pair passed 264 core
and 142 installed consumer and host lanes in each mode on source tree SHA-256
`8706ed84d23a842072d737cf3d3b8ff7474ded88641165a38b6605f0e03bd341`.
Regular took 52.7535 s and ASan+UBSan took 119.418 s, within the unchanged
180 s per-mode limit. See [Phase 63 qualification](qualification.md#phase-63-final-superchip-qualification)
for stage timings and the comparison with the pre-expansion projection.
The table below records the earlier v0.12 paired qualification on the Phase 61
tree at base `f9048d7`; the 81839d60 pair below it is also historical.

| Field | Observed value |
|---|---|
| Run token and UTC date | `d04559b8ce547364bb29b34c`; 2026-12-24 |
| Source identity | Base `f9048d7`; source tree SHA-256 `e5e3da4f51d7f8d9d5ed8be5adab868ba2ed0bfca6fe0a1675796736898e529f`, identical in both transcripts |
| Target and toolchain | Darwin/arm64; CMake/CTest 4.4.3; AppleClang 21.0.0.21000101; Unix Makefiles, Release, C17; SDL SDK/runtime 3.4.22 |
| Automated SDL output | `SDL_VIDEO_DRIVER=dummy`, `SDL_AUDIO_DRIVER=dummy`; `SDL3_DUMMY_READY` reported hidden software rendering |
| Required inventory | 253/253 core and 142/142 installed consumer/host lanes per mode (103 consumer and 39 SDL3 host lanes) plus 121/121 libretro lanes. This Darwin run does not build the Linux libretro module; the libretro count is the live fail-closed inventory measured in the pinned Linux release lane |
| Beacon routes | F6: 49 frames, 4 stages, 6 pictures, 5 cue samples; F4: 75 frames, 8 stages, 10 pictures, 5 cue samples; both receipts include `boundary_controls=pass` |
| Regular | `FULL_HOST_CHECK_PASSED`; 253/253 core (17.19 s CTest) and 142/142 installed consumer/host lanes (12.93 s CTest), complete mode 67.97 s |
| ASan + UBSan | `FULL_HOST_CHECK_PASSED`; 253/253 core (40.04 s CTest) and 142/142 installed consumer/host lanes (33.51 s CTest), complete mode 137.40 s; no sanitizer finding |
| Paired completion | The outer driver printed `QUALIFICATION_PASSED: regular and ASan+UBSan canonical runs` and exited 0; both modes stayed within the 180-second cap. That driver output and exit status were observed at the terminal, not written to the retained per-mode transcripts, whose last check line is `FULL_HOST_CHECK_PASSED` |
| Retained transcripts | `build/qualification-d04559b8ce547364bb29b34c/regular.log` and `build/qualification-d04559b8ce547364bb29b34c/asan-ubsan.log` |

The `81839d60be91e501ba6ab8d2` run of 2026-12-24 recorded 253/253 core and
142/142 installed consumer and host lanes at base commit `bca330b` and source
tree SHA-256 `565d9ead73f4d90263f024f318c46149bff370e666afa6ed0e3617cf5a93a1a4`,
with regular complete mode 58.43 s and sanitized complete mode 136.66 s; those
counts and durations remain that run's observation.

The `0d860bd2f6259ddab4073ebe` run of 2026-12-24 recorded 253/253 core and
142/142 installed consumer and host lanes at base commit `4199a88` and source
tree SHA-256 `75d3e277c7ddbd74cbda6f40176bb24014b0a75cc8ae0d62ad8481e84d002bd7`,
with regular complete mode 58.12 s and sanitized complete mode 147.63 s; those
counts and durations remain that run's observation.

The `c7decddcfe04e0c6d80c1914` run of 2026-12-22 recorded 230/230 core and
137/137 installed consumer and host lanes at base commit `1184202` and source
tree SHA-256 `79a56c92622caf2e2fcdd0f671d7c0a21635809c5e22b7a768a5f404c295af32`,
with regular complete mode 48.79 s and sanitized complete mode 133.38 s; those
counts and durations remain that run's observation.

The `24e7f6bc4417cda1aa2d2216` run of 2026-12-21 recorded 225/225 core and
136/136 installed consumer and host lanes at base commit `e3f8d70` and source
tree SHA-256 `d5980d48561f0fc2b2e8ca74585b6d1ffbe09a2746bbdbed936a80bc990c4034`,
with regular complete mode 66.90 s and sanitized complete mode 159.26 s; those
counts and durations remain that run's observation.

The `d38723d322167cdfebcf64db` run of 2026-12-20 recorded 220/220 core and
136/136 installed consumer and host lanes at base commit
`82a3513d88094628b90a41c70ed523f9f26f3a34` and source tree SHA-256
`64625b9f7fc6f47c74e664d8b30e09ea2739f52f18e0b2987f1b4c2c1eb82cbd`, before the
51-13 portable image-admission and mode-aware consumer-control-bound fixes;
those counts remain that run's observation.

The `11b800daa2803422cc0bcb8c` run of 2026-12-20 recorded 220/220 core and
136/136 installed consumer and host lanes at base commit
`2d08de747b5533d8d38edd71d037b63ddf6d2c96` and source tree SHA-256
`33b0268b5b56aa4636499923069a15b384cd9c16f3e758366db9be565bd39d26`, before the
51-10 CRLF manifest-parser acceptance; those counts remain that run's
observation.

The `2562b481be8afc35d275c18b` run of 2026-12-20 recorded 220/220 core and
136/136 installed consumer and host lanes at base commit
`10172f716dff08b1f3f0f1b6552de0be29a42070` and source tree SHA-256
`2cbe18f731280b8fbd26f8ceca1df81820166678ae17dd26324bcc4d18b44d68`, before the
51-07 Windows-portability and sanitizer-bound fixes; those counts remain that
run's observation.

The `8359a224742f9f227ca830cf` run of 2026-12-18 recorded 217/217 core and
136/136 installed consumer and host lanes at base commit
`09466461716fd1e7cffe0379d2633842e5e2181b` and source tree SHA-256
`b97d5dc0c40881c45b2621e4856bcbd217ab5b1b69e68350b319f1c52ffaba66`, before the
Phase 50 libretro inventory cascade and the Phase 51 qualification; those counts
remain that run's observation.

The `b34e84034c234e6d23876485` run of 2026-12-17 recorded 205/205 core and
135/135 installed consumer and host lanes at base commit
`529d641cf171910c4b80829203b1c356143b3221`, before the Phase 43 lanes were
added; those counts remain that run's observation.

The `728e0ae234dfa0c70bb81164` run recorded 201/201 core and 131/131 installed
consumer and host lanes: 201 required core lanes and
131 installed consumer and host lanes (102 installed consumer lanes and
29 SDL3 host lanes), with 101 required libretro lanes (101/101 libretro).
Those counts remain that run's observation. Phase 42 adds four core lanes,
four host lanes and three libretro lanes; the savestate PCM-vacuity control is
a later required lane, and Phase 43 adds twelve core lanes, one host lane and
three libretro lanes. The current required inventory is 274 required core
lanes, 144 installed consumer and host lanes and 124 required libretro lanes.

The `7c193be5a23e98e5a4170f90` pair of 2026-12-16 remains historical: it
recorded 190/190 core and 131/131 installed consumer/host lanes at base commit
`77264c5a9dcf6c0bb6e8b1cfd380dafd6618a800`, before the eight Phase 39 core
lanes were added; those counts remain that run's observation.

The `2892550bc95af3a168e47cd4` pair of 2026-12-11 remains historical: it
recorded 186/186 core and 131/131 installed consumer/host lanes at base commit
`ed6912fb2e11365ee434a713a4d0c0eeb045fbbb`, before the four Phase 38 core lanes
were added; those counts remain that run's observation.

The `1337e84033d03aae7e56b4aa` pair of 2026-12-10 remains historical: it
recorded 172/129 core and installed lanes (102 consumer and 27 SDL3 host) with
SDL SDK/runtime 3.4.10 at base commit `59e287f8c63491e3b718b128b4e2a3df9dd2c97c`;
those counts and that SDL version remain that run's observation.

The `1337e84033d03aae7e56b4aa` pair superseded the `686bbf692e6611272a1af2ff`
pair. That earlier sanitized run emitted a recoverable UBSan shift diagnostic
from `playfield_pixel` when a test-only machine skipped `twx_tia_restart`; the
current source guards the decode at HBLANK and initializes that observer
machine, and the current sanitized transcript contains no runtime-error line.

The 2026-12-08 pair recorded before this run predates the twenty-three core
lanes added in Phases 19-24 (eight Phase 19-22 lanes and fifteen Phase 24
lanes) and the nine Phase 24 installed lanes; its 149/120 counts remain that
run's observation. The 2026-12-10 pair predates the Phase 25 owner-launch host
lane and the Phase 26 diagnostics lanes; its 172/129 counts remain that run's
observation (102 consumer and 27 SDL3 host). The exact current
inventory is 274 required core lanes and 144 installed consumer and host lanes
(103 consumer and 41 SDL3 host), with 124 required libretro lanes. The eight
Phase 39 core lanes are the six stage/accessor lanes and the two spectral
acceptance lanes; the two Phase 39 libretro lanes are the combined parity lane
and its wrong-sample control. The three Phase 41 core lanes are the PC ring
trace, the silent-loop classifier and the replay-manifest reader; the two
Phase 41 libretro lanes are the control-12 proof and the triage content-byte
control. The four Phase 42 core lanes are the palette doc check and its three
drift controls; the four Phase 42 host lanes are the palette card and its
three controls; the three Phase 42 libretro lanes are the palette option and
its two controls.

Both transcripts include the Beacon model and F6/F4 core routes, installed
native routes and mutation controls, the Phase 24 object-probe consumer and SDL3
object-picture lanes with their controls, SDL3 F6/F4 routes, all six Beacon SDL
controls with distinct expected diagnostics, and the runtime generation/PCM
endpoint boundary controls in both positive route receipts. Each positive SDL route uses
a bounded wrapper that requires exit 0, its exact complete stdout (readiness plus
board receipt), and empty stderr. The classifier control rejects a nonzero exit
that emits the matching success receipt. Automated evidence is bounded to
synthetic input, dummy-driver software picture output and submitted PCM. It does
not establish behavior with physical devices, human perception, other
platforms, toolchains or SDL versions. The human result is recorded only in the
[human observation attestation](human-observation-v0.7.md); the automated lanes
remain dummy-driver-only and cannot contribute to it. The
[qualification record](qualification.md#current-paired-run)
contains the stage timing breakdown and prior dated evidence.

## Historical paired qualification: 2026-12-04

The paired run of 2026-12-04 (token `428179a9df73c59e88218517`, source
commit `df4ce7c`) passed all 140 core and 94 installed consumer/host identities
in both modes, including the ten native profile/board continuation pairs, the
skip-restore control, transactional state-file failures and F7 session
preservation. The existing `installed_sdl3_perf_controls` lane also checked the
historical snapshot report parser: one anchored report line had to contain the
unique `status=PASS` and an exact format-1 372-byte size field. Six malformed
report shapes were rejected. The current lane checks 692-byte snapshots.
Regular and ASan+UBSan canonical runs took 26.08 s and
54.92 s, inside the 180-second bound, with `FULL_HOST_CHECK_PASSED` in both and
no sanitizer finding. Toolchain, whole-route and added-lane costs are in the
[qualification record](qualification.md). The [snapshot API guide](native-api.md),
[wire format](snapshot-format.md) and [Release performance receipt](sdl3-performance.md)
describe the contract and measurement separately. The measurements below are
the earlier host qualification and stay historical.

The previous 2026-12-02 run covered 131 core plus 82 consumer and host lanes;
that inventory is retained only as historical v0.3 qualification evidence.

On 2026-11-11 both fresh full modes passed every required identity and their
completion marker. The measured toolchain was CMake/CTest 4.4.3, AppleClang
21.0.0.21000101, Darwin/arm64 and installed SDL SDK/runtime 3.4.10. The driver
hashes each current source/build/oracle input in sorted relative-path order;
the SHA-256 of those `path:hash` rows was
`3288d9c9f9834c6b76e23410269dc05df34dc2bac75d3edae58155fc4dcecf50`
in both transcripts, at source base `e6cac38a5748ce718b293c49fa836f8b30c7f940`.
The transcripts are retained in `build/qualification-b558fa29619f5ee1a332e759/`.
The default SDL-free check independently passed the exact 36/20 inventory (the inventory at that time)
before the host-only path guard change; its unchanged pipeline/classifier
behavior is reused, with its earlier whole-tree fingerprint kept historical.

| Artifact | Regular SHA-256 | ASan+UBSan SHA-256 |
|---|---|---|
| Fresh static core archive | `28b1629be4f747671059f3650b3ed6910ef0e29d43364c708de8e2e15a160cf0` | `57778c28d9405d069e1cfa2fd9102bfbdf27d93c033c82197f168cd04b123ed0` |
| Product host | `99d5fbb37218c330344ddc0f883745c09e3261ea82c8dfd656751a87e01c77dd` | `37b109063ada8659831ed1d79b0a81206be6d41b0282fc226a6508cfbff5cd4f` |
| Performance/control executable | `2b97917f7ffb160194b30606b0915bcba9e97ff44d38ffa628e169a933705a18` | `8f112af98b4333f2a88e93b028ea5710c57f42151d72ca625d94db6c0fb337c7` |

| Observed qualification stage, seconds | Regular | ASan+UBSan |
|---|---:|---:|
| Pinned tool provisioning and adversarial controls | 1.343 | 1.275 |
| Baseline admission | 0.428 | 0.333 |
| Scenario admission, same tool/baseline | 0.165 | 0.157 |
| Core configure / build | 0.512 / 4.699 | 0.624 / 5.895 |
| Core CTest | 6.85 | 10.62 |
| External consumer configure / build | 0.431 / 7.431 | 0.876 / 10.973 |
| External consumer CTest | 13.61 | 22.38 |
| Complete mode | 36.522 | 54.340 |

These observations measure pipeline cost, not emulator throughput. Most added
host cost lies in the one external build and consumer checks; tool/baseline
reuse is preserved. Finite inventory/profile mutations require no nested core
rebuild. No extra build matrix, cache, dependency or concurrency was introduced.

The separate [performance receipt](sdl3-performance.md) retains the exact tested
uninstrumented Release host and admitted ROM, their hashes and owner launch
command. Qualification builds are fresh correctness evidence, not a replacement
performance measurement. Accepted review fixes changed startup/refusal copy
and strengthened path and test observations. A fresh bounded timing observation
and retained artifact receipt replace the earlier current claim; the earlier
receipt remains historical. The retained product/performance bytes match the
fresh regular build. Installed archive identity is captured after relocation
because installation can update its index timestamp. Source/tool/compiler and
runtime identities remain checked.

The four planning questions received **independent review**, with the scoped
results below and no substitute backstop:

| Question | Owning lanes/receipt |
|---|---|
| A-PRESENTATION | presentation/source_pixels/PCM/pacing/audio_queue and source derivations |
| A-SDL | tracer/video/events/build_controls/audio_queue, actual dummy driver/hidden/resource path |
| A-QUALIFICATION | exact current full regular/sanitizer receipts, installed audits and independent reviews |
| A-MEASUREMENT | retained uninstrumented Release observation, source-correct workload and separate actual-site allocation/RSS receipts |

Independent source, security, UI, validation and integration review is complete.
All identified implementation and test-coverage findings were fixed and reviewed
again, including retained-run symlink, FIFO and hard-link controls. Earlier native
phase reports received SDK-owned compatibility refreshes against final inputs.
The selected digital contracts and measurement distinctions are supported;
physical-device and broader accuracy claims below remain unobserved. Prior
implementation and measurement receipts stay historical; passing tests alone
do not refresh review seals.

Physical display, audibility, keyboard/controller behavior and latency, real
hardware, analog/silicon accuracy, other OS/toolchains, minimum CMake/SDL versions
and remote CI remain unrun. Real windows and audio devices and human perception
of picture and sound are recorded as `human_observed` in the
[human observation attestation](human-observation-v0.7.md); automated lanes
remain dummy-driver-only and the result is never recorded as `passed`. Local SDL SDK/runtime 3.4.22 is an observation, not
a tested minimum-version claim. No publication, bundled SDL, license grant or
later milestone follows from this record.

The admitted cartridge/source/generated-byte rights and exclusions are in the
[fixture notice](../tests/fixtures/game2048/NOTICE.md) and
[provenance index](../tests/fixtures/PROVENANCE.md), grounded in the pinned
[public 2048 source](https://github.com/chesterbr/2048-2600/tree/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761).
The authored integer palette and crop policy are explained in the
[host guide](../hosts/sdl3/README.md) and source expectation header; no third-party
palette is copied and no measured composite/CRT color is claimed. SDL is a
system dependency under its [zlib license](https://github.com/libsdl-org/SDL/blob/release-3.4.22/LICENSE.txt).
Integration follows SDL's official [CMake guide](https://wiki.libsdl.org/SDL3/README-cmake),
[driver environment contract](https://wiki.libsdl.org/SDL3/EnvironmentVariables),
[event injection semantics](https://wiki.libsdl.org/SDL3/SDL_PushEvent),
[borrowed drop data](https://wiki.libsdl.org/SDL3/SDL_DropEvent) and
[queued input-byte contract](https://wiki.libsdl.org/SDL3/SDL_GetAudioStreamQueued).
