# Installed 2048 host and snapshot performance observations

This page retains the v0.7 observation, the earlier host baseline and the v0.4
Release observation. None is a timing gate or evidence of realtime or
physical-device quality. The [diagnostic receipt](performance.md) has a
separate workload.

The dated v0.7 receipt below measured the 393-byte format-4 record that was
current at the time of that receipt. The
earlier v0.4 receipt measured format-1 snapshots at 372 bytes; that is
historical evidence for its recorded binary, and its timings have not been
rerun against format 4.

## v0.7 receipt (2026-12-11; current HEAD)

The installed, uninstrumented Release run used source commit
`91ea332bda5005c06da16004eddc08b147bc697a` with source-tree identity
`4c568cdd346ee7330550458895d480d59d2bd8fd39c8ae9ef6614d6dac45d197` on
Darwin/arm64 with AppleClang 21.0.0.21000101, CMake/CTest 4.4.3 and SDL 3.4.10.
Later Phase 29 commits changed only `scripts/check.cmake` (the documentation
gate) and records; the measured host path is unchanged. The final paired
qualification identity is `f80896372e6e5fbaaad9da7dd06b1f9392f4296c24f97365514a21d9fc74efda`
with SDL 3.4.22.
The hidden SDL3 host used dummy video and audio drivers. The regular canonical
check for this HEAD passed 182 core and 131 installed consumer/host lanes. The
code-review fixes after the earlier same-day receipt changed the paced-lane test
source, so this refresh re-measures the current tree.

The shared host was not reserved for this observation and may have run
unrelated concurrent work, so the throughput and latency values below are not a
quiet-host baseline.

Snapshot save and restore were timed separately from normal advance. Each
operation ran in 20 batches of 256 calls. The timer covered the batch loop and
per-call result capture; return statuses, written extents, resulting bytes and
canaries were checked after the timed batch. Restore batches began after a
one-color-clock divergence, then restored the same matching saved state for all
256 calls. Percentiles and ranges below are computed from the 20 batch-average
durations. No timing threshold is imposed.

| Observation | Save | Restore |
|---|---:|---:|
| Encoded snapshot size | 393 bytes | 393 bytes |
| Calls | 20 × 256 | 20 × 256 |
| p50 batch average, ns/call | 22.62 | 37.93 |
| p95 batch average, ns/call | 22.79 | 38.73 |
| Minimum batch average, ns/call | 22.62 | 37.76 |
| Maximum batch average, ns/call | 22.95 | 40.85 |
| p50 / p95 batch duration, ns | 5,792 / 5,834 | 9,709 / 9,916 |

The separate normal-advance workload consumed the same 600 frames and
35,841,600 guest color clocks in each mode:

| Observation | Capture none | Raw video + audio |
|---|---:|---:|
| Core advance throughput, clocks/s | 132,399,047 | 77,421,532 |
| p50 call latency, ns | 31,959 | 52,042 |
| Nearest-rank p95 call latency, ns | 36,875 | 61,208 |
| Maximum call latency, ns | 59,667 | 145,834 |

Only `twx_machine_advance` lies inside those core-call spans. The snapshot
measurements are separate batched observations and include loop/result-capture
work; they do not establish exact isolated API instruction cost. The run and
the fresh canonical check passed 182/182 core tests and 131/131 installed
consumer/host tests. Continuation checks establish within-build model
consistency for the selected cuts, not Atari hardware accuracy, other-title
compatibility or identical gameplay across emulator builds.

The retained receipt is `build/local-sdl3/93053974c7ed7ee9961f12e4/`;
`performance.log` and `source-identities.txt` contain the full transcript and
input identities. Run the complete installed Release measurement from the
repository root with:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -P scripts/perf-game2048.cmake
```

| Retained artifact | SHA-256 |
|---|---|
| Product host | `940cdcca515710e9e36be9bdb219e653d8417abb198f6fb8b09576c16597c9b8` |
| Installed static core | `4822d9a0e056f41d5eabc0561b19986fc903dc484767420b91e565f8288f3ffd` |
| Uninstrumented performance executable | `d74a3fec8ba89bc7f1ca32b8519f1c0372902878f03db0e6157f99e1a27ecc5f` |
| Admitted generated ROM | `eab50b6c4376868884a22399a32ffab0c676740c7a7efce1655240a44759bb97` |
| Private allocation probe | `bc2ea37cd0c83263392c3ce70fc21e0806059d192df8d3cb1a9fbd96d695eaec` |
| System SDL3 runtime | `b46093185bd05c483676af186dc3432a0e9db98e727755bde54e68e0cc8e2ba7` |

These are observations, not thresholds. They describe one build on one named
host and make no other-host, remote or physical-display claim.

### Paced-lane observation

The opt-in wall-clock lane is behind the default-OFF `TWX_ENABLE_PACED_LANE`
option. It drives the production turn loop with real SDL clock, sleep, event and
audio operations over 600 complete frames, records three runs, and evaluates the
full gate on every run, reporting the fastest run that passes all five bounds.
Build and run it from the repository root against the retained installed and
admitted inputs with:

```sh
cmake -S hosts/sdl3 -B build/paced/current -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON -DTWX_ENABLE_PACED_LANE=ON \
  -DTWX_PACKAGE_PREFIX="$PWD/build/local-sdl3/93053974c7ed7ee9961f12e4/artifacts/install-relocated" \
  -DTWX_GAME2048_IMAGE="$PWD/build/local-sdl3/93053974c7ed7ee9961f12e4/artifacts/game2048.bin" \
  -DTWX_F8GAME_IMAGE=<admitted-f8game.bin>
cmake --build build/paced/current --target twx_sdl3_paced_lane
ctest --test-dir build/paced/current -R "^opt_in_sdl3_paced" --verbose
```

The host configure also requires an admitted `TWX_F8GAME_IMAGE` because
`BUILD_TESTING` is on by default and another installed lane checks it; the
canonical check provisions that image. The recorded host is an Apple M5 Pro on
macOS 26.6.2 with AppleClang 21.0.0.21000101, CMake/CTest 4.4.3 and SDL 3.4.10.
The lane is a single-host, load-sensitive observation. These runs were taken on
the shared host, which was not reserved and may have run unrelated concurrent
work.

| Run | fps | Color clocks/s | PCM samples/s | Overruns | Input p99 (ns) |
|---|---:|---:|---:|---:|---:|
| 1 (chosen: fastest passing) | 59.93 | 3,579,553 | 48,000 | 0 | 1,667 |
| 2 | 59.93 | 3,579,753 | 48,003 | 0 | 2,459 |
| 3 | 59.93 | 3,579,683 | 48,002 | 0 | 2,917 |

The starved-clock control completed the same 600 frames with only the injected
host clock scaled to half speed: 29.96 fps, 1,789,729 color clocks/s and 23,999
PCM samples/s, failing the fps, color-clock and PCM rate bounds while overruns
and input p99 stayed inside their bounds. That expected failure is the evidence
that the gate is not vacuous. The lane is not part of the canonical check, is
not a threshold, and makes no other-host or physical-display claim.

### CPU-time observation (2026-12-17)

The fake-clock pacing lane wraps its bounded positive turn-loop workload in
`clock()` and prints `PACING_CPU_TIME_OBSERVATION` before its pass marker. The
workload is two host turns over the injected fake clock: one zero-elapsed turn
that requests the clamped 4 ms deadline sleep, then one 5 ms wake that consumes
four 4096-clock chunks (16,384 guest color clocks) and records one wakeup. The
recorded run measured `cpu_ns=78000` (0.078 ms); five consecutive samples on the
same host ranged 76,000-93,000 ns.

The recorded host is an Apple M5 Pro on macOS 26.6.2 with AppleClang
21.0.0.21000101, CMake/CTest 4.4.3 and SDL 3.4.10, the same shared host named in
the paced-lane observation above. The host was not reserved, so the value is
load-sensitive. These are observations, not thresholds. The lane imposes
no portable wall-clock threshold, makes no real-time claim and makes no
other-host or physical-display claim.
## v0.4 receipt (2026-12-04; historical)

The installed, uninstrumented Release run used source commit
`df4ce7cb97f7c11bdf94720ff05912e7e866a30c` on
Darwin/arm64 with AppleClang 21.0.0.21000101, CMake/CTest 4.4.3 and SDL 3.4.10.
The hidden SDL3 host used dummy video and audio drivers. The full 94-lane
installed consumer/host inventory and all six short performance controls passed
before timing. The admitted 2048 guest reached the same settled source-model
state used by the earlier workload.

Snapshot save and restore were timed separately from normal advance. Each
operation ran in 20 batches of 256 calls. The timer covered the batch loop and
per-call result capture; return statuses, written extents, resulting bytes and
canaries were checked after the timed batch. Restore batches began after a
one-color-clock divergence, then restored the same matching saved state for all
256 calls. Percentiles and ranges below are computed from the 20 batch-average
durations. No timing threshold is imposed.

| Observation | Save | Restore |
|---|---:|---:|
| Encoded snapshot size | 372 bytes | 372 bytes |
| Calls | 20 × 256 | 20 × 256 |
| p50 batch average, ns/call | 20.34 | 32.23 |
| p95 batch average, ns/call | 25.23 | 32.55 |
| Minimum batch average, ns/call | 18.88 | 32.06 |
| Maximum batch average, ns/call | 25.72 | 32.55 |
| p50 / p95 batch duration, ns | 5,208 / 6,459 | 8,250 / 8,333 |

The separate normal-advance workload consumed the same 600 frames and
35,841,600 guest color clocks in each mode:

| Observation | Capture none | Raw video + audio |
|---|---:|---:|
| Core advance throughput, clocks/s | 289,001,597 | 150,557,373 |
| p50 call latency, ns | 14,125 | 27,584 |
| Nearest-rank p95 call latency, ns | 18,667 | 31,000 |
| Maximum call latency, ns | 35,625 | 134,333 |

Only `twx_machine_advance` lies inside those core-call spans. The snapshot
measurements are separate batched observations and include loop/result-capture
work; they do not establish exact isolated API instruction cost. The entire
run and the fresh qualification pair passed 140/140 core tests and 94/94
installed consumer/host tests; see the [qualification record](qualification.md)
for sanitizer results and stage costs. Continuation checks establish
within-build model consistency for the selected cuts, not Atari hardware
accuracy, other-title compatibility or identical gameplay across emulator
builds.

The retained receipt is
`build/local-sdl3/b9a2ea38b84776946020552b/`; `performance.log` and
`source-identities.txt` contain the full transcript and input identities. Run
the complete installed Release measurement from the repository root with:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -P scripts/perf-game2048.cmake
```

## Earlier 2026-11-11 host baseline (historical)

The baseline observation held guest correctness constant while measuring the
installed native core and production SDL3 conversions. It remains useful for
historical comparison, but the current v0.4 receipt is above.

The earlier [diagnostic receipt](performance.md) remains separate.

Reproduce from the repository root using the already admitted DASM archive:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -DTWX_PERF_CONTROLS_ONLY=ON -P scripts/perf-game2048.cmake
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -DTWX_PERF_ALLOCATION_ONLY=ON -P scripts/perf-game2048.cmake
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -P scripts/perf-game2048.cmake
```

The steps reuse one admitted tool/fixture set, public core build/install and
external consumer build through an owned, data-only handoff. A public-source
fingerprint, installed archive identity, pinned ROM, Release flags and link
audits reject stale or instrumented timing inputs. Trace-only source changes
do not invalidate an identical nontrace translation unit. Each launched stage
has a 90-second bound; short semantic controls have 15-second child bounds.
The complete run retains artifacts and removes only its marked work roots.
Run reuse requires the exact token owner marker, resolved containment, bounded
single-link regular markers/pointers and safe single-link output leaves. Symlink,
directory, FIFO and hard-link controls preserve foreign runs and outside canaries; each artifact
tree starts absent. Work-tree links may resolve only inside their owned root.
These checks cover pre-existing poisoned layouts, not concurrent hostile mutation.
Another complete invocation creates another run; timing does not run in the
ordinary short `installed_sdl3_perf_controls` lane.

The observed host was macOS arm64, Apple Clang 21.0.0.21000101, C17 Release,
CMake 4.4.3 and system SDL 3.4.10. The native package was 0.2.0/API1 when this was observed; it is now 0.3.0 with API layout 1 unchanged, and the canonical check reruns the lanes against the current package.
Timing uses `mach_absolute_time` converted through its host timebase; the
Linux implementation uses `CLOCK_MONOTONIC`, but Linux was not run.

For each capture mode, a fresh machine loads the admitted 2048-byte cartridge
once, executes source Fire/Right/Up replay, and advances the independent source
model through frame39 to settle merging/spawn and reach score000004. The timed
work then consumes 600 neutral frames in five120-frame batches: 35,841,600
guest color clocks and600 native boundaries per mode. Calls are at most4096
clocks; each mode made8755 measured calls. Every batch compares all source
board cells/sentinels, P0/P1 packed-BCD score, RNG, animation and game state;
the five final RNG values were161,25,145,9,129, animation11/state3.
Every call checks exact progress/output extents and unwritten canaries.

| Observation | Capture none | Raw video + audio |
|---|---:|---:|
| Sum of core-call time, ns | 121,116,635 | 237,381,693 |
| Guest color clocks / summed core seconds | 295,926,319 | 150,987,212 |
| p50 call latency, ns | 14,417 | 27,292 |
| Nearest-rank p95, ns | 15,833 | 31,209 |
| Maximum call latency, ns | 41,375 | 173,625 |
| Production raster + PCM conversion, ns | 0 | 123,721,151 |
| Separate production PCM-only conversion, ns | 0 | 50,933,919 |
| Output/semantic oracle processing, ns | 34,069,742 | 88,470,949 |
| Raw sample prefix consumed | 0 | 35,841,600 |
| Measured PCM frames submitted | 0 | 480,619 |

Only `twx_machine_advance` lies inside core-call timing. Input preparation,
extents, conversion, output folding, queue submission and oracle work lie
outside it. Raster+PCM is the combined production routine; PCM-only is a
separate conversion pass, not an additive decomposition of that combined time.
Setup/replay/settling and timer-call overhead are not subtracted or extrapolated.
The PCM count is independently computed from the rational528000/39375000
units per color clock/output sample. Source tile glyphs/positions and blank
masks check792000 raw tile pixels, all35,841,600 settled silent raw audio
samples, and converted P0/P1/board pixels at each batch. Output folds keep work
observable but never serve as the expected-result oracle.

Wrong board, score, RNG, suppressed Fire progress, pixel and audio expectations
each failed with their intended diagnostic before a performance report. A crash,
timeout, missing marker or wrong failure category is a harness failure.
The complete installed run passed the20 predecessor consumer lanes and13
host lanes, including the new short control lane. Full paired current-source
qualification remains a separate completion step.

Production pacing observed through a fake clock accumulated357954 color clocks
of lag, then counted two debt/jump overruns and rebased debt to zero without
advancing guest time. The deterministic fake sink reached exactly19200 input
bytes, then cleared stale input on one overflow while submitting two frames.
The actual dummy stream reached19196 input bytes, counted102 overflows and
accepted512721 PCM frames including untimed replay. Dummy draining depends on
host scheduling; these are queue observations, not device latency or audibility.

The **separate private allocation probe** linked `twx_test_core`, not the timed
installed library. Its actual machine extent was102784 bytes, including the
pre-existing test trace buffer; this is **not production machine size**. Two
interleaved successful allocations plus one injected failed attempt yielded
three attempts, two successes,308352 cumulative requested bytes,205568 peak
live bytes and zero live bytes after teardown. Requested bytes include failed
attempts; live/peak include successes only. Load, normal scoring replay,
advance, native reset, replacement and refusal added no project allocations;
null destroy, failed-create output preservation and live-reset refusal passed.
Counters add no machine fields or public exports. Nontrace preprocessing of
all seven core translation units matched the source used for the public build.
Process-wide peak RSS was12,320,768 bytes and includes runtime, SDL and harness;
it is distinct from project allocation accounting and from physical RAM usage.

The retained run is
`build/local-sdl3/fb7cb8cb734d87f48a13691f/`. Its `performance.log` and
`source-identities.txt` contain the detailed transcript, tool/compiler/source
identities and artifact hashes. The exact tested local owner-launch command is:

Historical performance evidence (not the current owner path); see docs/owner-playable-proof.md for the current build and launch commands.

```sh
build/local-sdl3/fb7cb8cb734d87f48a13691f/artifacts/twx_sdl3_host \
  --rom build/local-sdl3/fb7cb8cb734d87f48a13691f/artifacts/game2048.bin \
  --board unbanked-2k
```

That command is for owner use and can open a real window/audio device. All
agent tests forced both dummy environment settings before SDL initialization
and verified actual dummy drivers, hidden window and software renderer. The
ordinary product binary automatically keeps selected dummy drivers hidden;
SIGINT/Ctrl-C and SIGTERM leave through normal teardown. Its exact copied
bytes passed help and both clean signal exits after the original external
staging path was retired. The copied tracer separately proved complete-frame
presentation, PCM submission and cleanup. Runtime dependency inspection found
only system SDL and the platform runtime; SDL remains installed, not bundled.

| Retained artifact | SHA-256 |
|---|---|
| Product host | `99d5fbb37218c330344ddc0f883745c09e3261ea82c8dfd656751a87e01c77dd` |
| Installed static core | `f8d1ffa72fa143fb68ad79789ed46af54360ae4d4e4183d3d1fca893ca1dff54` |
| Uninstrumented performance executable | `2b97917f7ffb160194b30606b0915bcba9e97ff44d38ffa628e169a933705a18` |
| Admitted generated ROM | `eab50b6c4376868884a22399a32ffab0c676740c7a7efce1655240a44759bb97` |
| Private allocation probe | `b43e8794c2b7bc325405150ce04440b9839b8476dc4be8cd6587b3b02a1fb05c` |
| System SDL3 runtime | `b46093185bd05c483676af186dc3432a0e9db98e727755bde54e68e0cc8e2ba7` |

The earlier `build/local-sdl3/7024f1aa6116730ed9705a17/` observation remains
unchanged as historical evidence. The current receipt uses the fixed startup
diagnostic and refusal copy. Installation can update an archive index timestamp
with `ranlib`; identity is pinned to the relocated installed bytes actually
linked and retained. The first attempt safely rejected a pre-install identity;
the resumed handoff proved all bytes except that timestamp identical before
recording the installed hash. No semantic or archive identity check was waived.
The later script-only hard-link guard is checked by current qualification;
the retained host, core, workload and measured bytes remain unchanged. The
receipt records the helper version used for that observation.

The independent oracle is based on the pinned [2048 source revision](https://github.com/chesterbr/2048-2600/blob/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761/2048.asm)
and [admitted correction/rights record](../tests/fixtures/game2048/NOTICE.md),
with [source replay derivation](game2048-replay.md). Palette/crop policy and
literal expectations are documented in the [host guide](../hosts/sdl3/README.md)
and [source expectation header](../tests/fixtures/game2048_host_expectations.h).
SDL integration follows the official [CMake guide](https://wiki.libsdl.org/SDL3/README-cmake),
[driver environment contract](https://wiki.libsdl.org/SDL3/EnvironmentVariables)
and [queued-input byte semantics](https://wiki.libsdl.org/SDL3/SDL_GetAudioStreamQueued).
No upstream binary/artwork, project-wide license grant, bundled SDL or
publication is implied. Physical keyboard/display/speaker/controller,
analog/silicon accuracy, minimum tool/SDL versions, other operating systems and
remote CI remain unrun. This single observation cannot establish a distribution
of performance or predict target-device quality.

The v0.3 before-and-after comparison against the unmodified v0.2 core is in
[`performance-v0.3.md`](performance-v0.3.md); this observation retains its original scope.
