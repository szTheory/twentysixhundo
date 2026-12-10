# Local qualification record

This record separates executed local evidence from candidate environments. The
selected target is qualified only by a fresh successful run of
`cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake`
(without the host flag the same driver runs the SDL-free inventory),
which runs the full canonical check once with the regular C17 configuration
and once with AddressSanitizer plus UBSan. Each
configuration uses a new marked build root and the same required core and
relocated-consumer inventory. The script retains the transcripts under the
ignored local `build/qualification-<run-id>/` directory after the check removes
its marked build and external-consumer roots. It records toolchain identity,
artifact hashes and the admitted fixture hashes before cleanup.

## Executed target

| Field | Observed value |
|---|---|
| Operating system / architecture | macOS 26.6.2 / arm64 |
| C compiler and exact version | AppleClang 21.0.0.21000101 (`cc`) |
| CMake / CTest | 4.4.3 / 4.4.3 |
| Generator / configuration | Unix Makefiles / Release |
| Language mode | C17, required, extensions disabled; core and installed consumer compile commands checked |
| Regular canonical inventory | Required inventory for the next paired run (not yet observed): 182 required core lanes and 131 installed consumer and host lanes: 172 pre-Phase-26 core lanes plus 10 Phase 26 core lanes; 102 installed consumer lanes; 29 SDL3 host lanes (28 pre-Phase-26 plus one Phase 26 host lane); all required lanes must execute and pass |
| Sanitized canonical inventory | Same required inventory for the next paired run (182 core lanes and 131 installed consumer and host lanes), with the relocated consumers and host instrumented too |
| Fixture inventory | The 23 authored probe images (the fourteen original 4 KiB images, the stack, edge and object-probe guests, and the F8, F6 and F4 probe images with their reset-any variants), the admitted 2048 image, the two finite scenario images, the admitted 8 KiB F8 game image, and the pinned missingno MIT source subset with its 14 assembled RAM-verdict self-test images; the authored probes and admitted images are checked against `tests/fixtures/PROVENANCE.md` and the missingno subset against its manifest |
| Host runtime | SDL SDK and runtime 3.4.10 with the dummy video and audio drivers; no window or audio device |
| Core runtime dependencies | None |

The core and installed additions are registered exactly once in the fail-closed inventory:
the exact 182 core, 102 consumer and 29 SDL3 host entries match the committed
manifest, no required lane is disabled, skipped or `WILL_FAIL`, and every host
lane is matched to its own numbered marker row. The canonical check rejects a
missing, extra, duplicated, disabled, skipped or inverted required lane before
acceptance.

The current exact run is recorded under "Current paired run" below. Sections
after it that carry older artifact hashes and lane counts remain historical. The
supported statement is limited to the current run and these local configurations.
The 2026-12-08 paired run predates the fifteen Phase 24 core lanes and the
nine Phase 24 installed lanes; its recorded 149/120 counts remain that run's
observation. The 2026-12-10 pair predates the Phase 25 owner-launch host lane
and the Phase 26 diagnostics lanes; its recorded 172/129 counts remain that
run's observation (102 consumer and 27 SDL3 host lanes). The exact current
inventory is 182 required core lanes and 131
installed consumer and host lanes: 172 pre-Phase-26 core lanes plus 10 Phase 26
core lanes, 102 installed consumer lanes unchanged, and 28 pre-Phase-26 SDL3
host lanes plus one Phase 26 host lane.

## Candidate and unavailable environments

| Target | Status | Evidence needed before claiming support |
|---|---|---|
| Linux with GCC | Candidate; not executed | Fresh canonical and applicable sanitizer runs on a named Linux/GCC target |
| Linux with Clang | Candidate; not executed | Fresh canonical and applicable sanitizer runs on a named Linux/Clang target |
| Windows with MSVC | Candidate; not executed | Fresh regular canonical run on a named Windows/MSVC target; applicable sanitizer support must be evaluated separately |
| CMake 3.21 | Design floor; not executed | Configure, build, required tests and relocated consumer under exactly CMake/CTest 3.21 |
| Remote CI | Unavailable; not configured or run | An authorized provider and an actual run of the same canonical command |
| SDL versions other than 3.4.10 | Not run | Fresh canonical runs against each named SDL version, including the minimum claimed |
| Real windows and audio devices | human_observed | A human-observed run on a named desktop with real devices, recorded in the [human observation attestation](human-observation-v0.7.md); the automated lanes use only the dummy drivers |
| Human perception of picture and sound | human_observed | A recorded human review of the picture and sound of the game on a named host, recorded in the [human observation attestation](human-observation-v0.7.md) |
| Other boards and titles | Not run | Evidence for any board or title beyond the unbanked 2 KiB and 4 KiB, F8, F6 and F4 images and the two admitted games |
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

Command, run in the background with the SDL dummy drivers and no window opened:

    cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake

| Field | Observed value |
|---|---|
| Run token | `1337e84033d03aae7e56b4aa`; bound 180 seconds per canonical run |
| Date | 2026-12-10 (UTC) |
| Source identity | Base commit `59e287f8c63491e3b718b128b4e2a3df9dd2c97c`; source tree SHA-256 `9af716317a5142979165e08e731c4251e8223a6b6c3c65a2f92c82e713212131`, identical in both transcripts |
| Toolchain | CMake/CTest 4.4.3; AppleClang 21.0.0.21000101; Darwin/arm64; SDL 3.4.10 SDK/runtime; Unix Makefiles, Release, C17 |
| Result lines | Both modes: `FULL_HOST_CHECK_PASSED`; outer driver: `QUALIFICATION_PASSED: regular and ASan+UBSan canonical runs`; exit status 0 |
| Regular | 172/172 core lanes (5.34 s CTest) and 129/129 installed consumer/host lanes (10.93 s CTest); relocated consumer build 11.5211 s; whole mode 39.5831 s, 22% of its bound |
| ASan + UBSan | 172/172 core lanes (35.46 s CTest) and 129/129 installed consumer/host lanes (31.90 s CTest); relocated consumer build 15.012 s; whole mode 105.052 s, 58% of its bound; no sanitizer finding |
| Artifact identities | Core archive `f427ad2a130a5e4c149ff4c6f4074bb29e05569a8b6c96b14834bf9783f3fcfe` (regular) and `3c29d2c0aa2fec955a7f467adc629e75dc10b47f650fa9e0c78d03e5fdc25b2c` (ASan+UBSan); relocated `twx_object_probe_consumer` `4c3447048dd0f84f666ef636ff187b34ec33e71ed34353c31ecba618dda57285` / `99ba6d60ed55f3cfd151a8ece32a866b4683bd7b958147b2fab6ae70adf3b6ba`; host `sdl3/twx_sdl3_object_picture` `5c04c5ce51a18850876440261f70d91d73333f2d85e52cdf8b5a25326b7acf61` / `0f076431ff4120e66532b85b078bb9538b85e7c036b27075e4c2c18855e69187`; the complete consumer and host set is in the retained transcripts |
| Missingno cross-check | Admission and differential runner remain part of the core CTest total; all 14 selected RAM-verdict tests assembled twice offline and reached their own `$A5` verdict |
| SDL output | SDL SDK/runtime 3.4.10; both video and audio used dummy drivers; `SDL3_DUMMY_READY` confirmed a hidden software renderer |
| Transcripts | `regular.log` and `asan-ubsan.log` under `build/qualification-1337e84033d03aae7e56b4aa/`; per-mode build roots were removed by the driver |

This run supersedes the `686bbf692e6611272a1af2ff` pair. That earlier sanitized run
emitted a recoverable UBSan shift diagnostic from `playfield_pixel` when a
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
format-1 snapshots at 372 bytes. Current saves use format 4 at 393 bytes; the
historical totals and timings remain tied to the recorded v0.4 binary. The
2026-12-04 receipt below predates format 3; the current pair above includes the
current state-file qualification lane.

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
wrong-size, failure, PASS-prefix and duplicate-status reports. The current lane uses 393 bytes.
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

Not run: other operating systems and compilers, the minimum supported CMake
version, remote CI, physical Atari hardware, SDL versions other than 3.4.10,
and any board or title beyond those named above. Real windows and audio devices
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
| DASM source archive | SHA-256 `7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`; supplied locally, no fetch performed |

| Source file | SHA-256 |
|---|---|
| `CMakeLists.txt` | `69618bb6caaa8509d6b09f583c39c16c2e1c8eb88bf61835608cf68eb2af6279` |
| `scripts/check.cmake` | `2923bb8a552c806ec776795f547c49e3cebba8e39cd809c17e25352990163b9f` |
| `scripts/qualify.cmake` | `16454d903f4ee76555a84f7e0266c11f045925a897e364426182a70d6158c467` |
| `scripts/provision-dasm.cmake` | `33f79c27295292cd4f0e0e0e4975a5e530e61c94a34cf440f7f4d8924158dcb2` |
| `tests/provision_dasm_controls.cmake` | `b23e5fd2b202449df8cb0bf013655be17ed3d2bec1dc9a102f7e66542490bb76` |
| `tests/negative_controls.cmake` | `6e17a92ec77cfc9774f5378734d7e67575b7378b6aa71eeff49c2a33ce05e5bf` |
| `tests/required-tests.cmake` | `4db383dd9709249578f43bff9dc23825ad076fd48ed57ebcec84e6b197c4f2a6` |
| `tests/fixtures/game2048/admission.cmake` | `dd6c60e59838537caead6fb19b6bbb278b1ff9bc218ed85c6444f6f483da3b28` |
| `tests/fixtures/game2048/NOTICE.md` | `8ffac06dd05137eb85028d3e20b557e20c14743f97c1c4c0b9121ff2bd7e24ec` |
| `tests/fixtures/PROVENANCE.md` | `4b83d4531b76abb606abdab74da03254bdf83bbfd4d48a15ba43b759d124d102` |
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

| Claim | Inventoried lane or lanes | Required diagnostic |
|---|---|---|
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
| `missingno_manifest_verify` | `MISSINGNO_VERIFY_SUBSET_OK files=19` |
| `missingno_admission` | `MISSINGNO_ADMISSION_OK tests=14 selected=14` |
| `missingno_selftest` | `MISSINGNO_SELFTEST_PASS tests=14 selected=14` |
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
