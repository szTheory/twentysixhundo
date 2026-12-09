# Banked-core performance record

This record compares the unmodified v0.2 core with the current core on the
existing workloads, on one host, with correctness held constant.
This is not a realtime result. It makes no frame-rate claim, there is no hardware or
silicon-speed claim, and it measures one shared computer on one day. No pass
or fail threshold is set by this record.

## What is and is not claimed

- Claimed: the guest clocks per core second, call latencies and allocation
  figures printed below, as observed on the named host and toolchain, for the
  two source trees named below.
- Not a realtime claim: a guest-clock rate above or below the television
  clock says nothing about frame pacing in a host.
- No hardware claim: the Atari 2600 hardware speed is not measured or implied.
- Not generalized: other hosts, compilers, operating systems and load levels
  are unmeasured.

## Baseline identity

| Field | Value |
|---|---|
| Baseline commit | `92e06c2ca03fb5bfc500b5386a64f22996fb0f79` (the v0.2 core tree) |
| `src/cpu6507.c` blob at that commit | `ff8d8922a91a19ecad4cc53259a8919626097572` |
| `src` tree id at that commit | `d08507008377069f62d4d99da53eb1acc7a0a19f` |
| `include` tree id at that commit | `2ccc0abd27ced3993cbb42baf7ac41bd375c5c59` |
| Current commit measured | `07b925b0a012f58e55f9783a310e751ba5fa00e1` (working tree clean apart from this record's own files) |
| Current `src` / `include` tree ids | `ddde76fab2ea4dd8565a5b5358e4868a29288f09` / `1a93f4716b5d572ee9a9bae9a7a87265d5bc3f22` |

The baseline is the whole unmodified v0.2 tree, obtained with `git archive` of
the commit above into a new, unique directory under the ignored `build`
directory. No network was used. The preparer verifies the full commit id, the
`src/cpu6507.c` blob before extraction and again after it, that the
extraction holds no `.git` entry or symlink, and that the public header does
not yet contain the F8 board enumerator; it refuses an existing destination, a
symlink, a destination outside `build` and malformed inputs. Its refusals that
need no repository history are an inventoried CTest lane
(`perf_baseline_controls`); the history-dependent refusals (unknown commit,
blob mismatch, tree mismatch) and one positive extraction passed in a separate
history-mode run recorded with these measurements (13 cases).

```sh
cmake -P scripts/perf-baseline.cmake
cmake -DTWX_PROJECT_ROOT="$PWD" -DTWX_PERF_BASELINE_SCRIPT="$PWD/scripts/perf-baseline.cmake" \
  -DTWX_PERF_BASELINE_CONTROL_ROOT="$PWD/build/pbc-history" -DTWX_PERF_BASELINE_HISTORY=ON \
  -P tests/perf_baseline_controls.cmake
```

## Runner identity

Each tree ran its own scripts. The timed runner and its oracle are the same
bytes in both trees: `tests/perf/game2048_perf.c`,
`tests/perf/allocation_probe.c`, `tests/perf/launch_probe.c`,
`tests/perf/diagnostic_perf.c`, the 2048 and diagnostic expectation headers,
`scripts/perf.cmake`, `scripts/perf-game2048.cmake` and `scripts/perf-paths.cmake`
are unchanged between the two commits (`git diff --stat` is empty for them).
The diagnostic fixture generator source grew new variants after v0.2, but the
six fixture images it generates for the diagnostic workloads were compared byte
for byte between the two trees and are identical.

The host sources linked into the timed SDL3 executable do differ, in ways that
lie outside the timed `twx_machine_advance` interval: the board table and the
bounded 32769-byte read buffer in `hosts/sdl3/rom.c` and `rom.h`, messages and
argument parsing in `app.c`, `host.c` and `main.c`, and the exact package
version request (0.2.0 versus 0.3.0) in `hosts/sdl3/CMakeLists.txt`. The
source-revision lines in the baseline logs name the enclosing repository, not
the baseline; the baseline identity is the commit, blob and tree ids above.

## Host and toolchain

| Field | Value |
|---|---|
| Machine | Apple M5 Pro, 18 logical CPUs, 64 GiB, arm64 |
| Operating system | macOS 26.6.2 (25G83) |
| C compiler | AppleClang 21.0.0.21000101, C17, extensions off |
| CMake | 4.4.3 |
| SDL | SDL3 3.4.10 (shared, dummy video and audio drivers; no window) |
| Build | Release, `-O3 -DNDEBUG`, uninstrumented installed static core |
| Other load | The computer was shared. Unrelated processes (a virtual machine, other compile and sweep jobs and desktop services) kept the one-minute load average between about 15 and 25 during the measurements; the numbers below include that interference. |

## Commands

From the repository root for the current tree and from `<baseline>/tree` for
the baseline tree (each tree's own scripts, the existing archive as the only
input):

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/perf-game2048.cmake
cmake -P scripts/perf.cmake
```

The `perf-game2048.cmake` invocation is Run 1. Runs 2 and 3 launch the retained
`twx_sdl3_perf game2048.bin --measure` executable again from the retained
artifacts (same bytes, fresh process). The diagnostic Runs are three separate
`scripts/perf.cmake` invocations. Invocation order alternated baseline and
current. 2048: baseline Run 1, current Run 1, current Run 2, baseline Run 2,
baseline Run 3, current Run 3. Diagnostic: baseline, current, current,
baseline, baseline, current.

## Correctness held constant

Both trees passed the same short semantic controls and independent oracle
checks before any figure was kept: the identity and artifact audits
(`PERF_IDENTITY_PASS`, `PERF_ARTIFACT_AUDIT_PASS`, `PERF_ALLOCATION_AUDIT_PASS`),
the board, score, RNG, progress, pixel and audio rejection controls
(`PERF_CONTROLS_PASS`), the installed consumer CTest inventory of each tree
(baseline 36, 33 and 33 tests; current 131, 82 and 82 tests, all passed), and
the per-batch semantic check. The 2048 batch lines (RNG, score, animation,
state and board) are identical in all runs of both trees, and the final capture
fold `2060895886628863232` with 480619 PCM frames is identical in both trees.
Each diagnostic invocation of both trees reported `semantic_before=PASS`,
`semantic_after=PASS` and `semantic_same=yes` for six fixtures.

## Allocation

| Figure | Baseline | Current |
|---|---:|---:|
| Machine extent of one instance (bytes) | 102784 | 131464 |
| Growth per instance (bytes) | 0 | 28680 |
| Private-probe attempts / successes | 3 / 2 | 3 / 2 |
| Requested bytes | 308352 | 394392 |
| Peak live bytes | 205568 | 262928 |
| Live bytes at teardown | 0 | 0 |
| Allocations after creation | 0 | 0 |
| Process RSS high-water, sustained replay (bytes) | 12533760 | 12582912 |

The machine extent is the figure printed by the private allocation probe in
each tree (before, v0.2: 102784 bytes; after, current: 131464 bytes). Their
difference, 131464 minus 102784, is the per-instance growth of 28680 bytes,
which the banked-info case also prints (`previous_cartridge_bytes=4096`,
`cartridge_bytes=32768`, `cart_state_bytes=8`, `growth_bytes=28680`).

## Measurements

All figures are copied from retained logs. Guest clocks per core second is the
guest clock count divided by the summed core time inside `twx_machine_advance`;
modes are `none` (no raw capture) and `av` (raw video and audio capture).
Latencies are per core call.

#### 2048 sustained replay, baseline tree, Run 1

| Mode | Summed core time (ns) | Guest clocks per core second | p50 call (ns) | p95 call (ns) | Max call (ns) |
|---|---:|---:|---:|---:|---:|
| none | 120,951,499 | 296,330,350 | 14,333 | 15,792 | 93,500 |
| av | 239,284,076 | 149,786,817 | 27,375 | 32,000 | 89,375 |

#### 2048 sustained replay, baseline tree, Run 2

| Mode | Summed core time (ns) | Guest clocks per core second | p50 call (ns) | p95 call (ns) | Max call (ns) |
|---|---:|---:|---:|---:|---:|
| none | 139,208,582 | 257,466,885 | 16,334 | 17,833 | 77,750 |
| av | 298,115,749 | 120,227,127 | 34,000 | 40,792 | 174,500 |

#### 2048 sustained replay, baseline tree, Run 3

| Mode | Summed core time (ns) | Guest clocks per core second | p50 call (ns) | p95 call (ns) | Max call (ns) |
|---|---:|---:|---:|---:|---:|
| none | 142,250,445 | 251,961,250 | 16,708 | 18,166 | 82,958 |
| av | 260,470,921 | 137,603,076 | 29,875 | 33,958 | 122,250 |

#### 2048 sustained replay, current tree, Run 1

| Mode | Summed core time (ns) | Guest clocks per core second | p50 call (ns) | p95 call (ns) | Max call (ns) |
|---|---:|---:|---:|---:|---:|
| none | 170,107,377 | 210,699,857 | 19,709 | 22,833 | 107,333 |
| av | 318,291,512 | 112,606,207 | 35,209 | 47,042 | 392,125 |

#### 2048 sustained replay, current tree, Run 2

| Mode | Summed core time (ns) | Guest clocks per core second | p50 call (ns) | p95 call (ns) | Max call (ns) |
|---|---:|---:|---:|---:|---:|
| none | 146,044,643 | 245,415,369 | 17,167 | 18,500 | 71,000 |
| av | 288,655,814 | 124,167,255 | 33,167 | 37,542 | 118,834 |

#### 2048 sustained replay, current tree, Run 3

| Mode | Summed core time (ns) | Guest clocks per core second | p50 call (ns) | p95 call (ns) | Max call (ns) |
|---|---:|---:|---:|---:|---:|
| none | 129,602,393 | 276,550,449 | 15,291 | 16,834 | 58,250 |
| av | 255,672,595 | 140,185,537 | 29,333 | 33,000 | 135,625 |

#### Medians and ratios, 2048 sustained replay (three runs each)

| Mode | Metric | Baseline median | Current median | Current / baseline | Baseline spread | Current spread |
|---|---|---:|---:|---:|---:|---:|
| none | core time (ns) | 139,208,582 | 146,044,643 | 1.049 | 15% | 28% |
| none | guest clocks per core second | 257,466,885 | 245,415,369 | 0.953 | 17% | 27% |
| none | p50 call (ns) | 16,334 | 17,167 | 1.051 | 15% | 26% |
| none | p95 call (ns) | 17,833 | 18,500 | 1.037 | 13% | 32% |
| none | max call (ns) | 82,958 | 71,000 | 0.856 | 19% | 69% |
| av | core time (ns) | 260,470,921 | 288,655,814 | 1.108 | 23% | 22% |
| av | guest clocks per core second | 137,603,076 | 124,167,255 | 0.902 | 21% | 22% |
| av | p50 call (ns) | 29,875 | 33,167 | 1.110 | 22% | 18% |
| av | p95 call (ns) | 33,958 | 37,542 | 1.106 | 26% | 37% |
| av | max call (ns) | 122,250 | 135,625 | 1.109 | 70% | 202% |

#### Twelve additional alternating pairs of the retained executables

| Mode | Metric | Baseline median (min to max) | Current median (min to max) | Current / baseline |
|---|---|---:|---:|---:|
| none | guest clocks per core second | 285,276,622 (263,274,379 to 292,976,167) | 291,813,093 (220,972,440 to 297,572,006) | 1.023 |
| none | p50 call (ns) | 14,730 (14,458 to 15,750) | 14,458 (14,208 to 15,375) | 0.982 |
| none | p95 call (ns) | 16,500 (16,083 to 18,042) | 16,208 (15,708 to 17,750) | 0.982 |
| av | guest clocks per core second | 146,512,093 (139,861,398 to 151,361,556) | 147,787,064 (100,407,102 to 152,863,605) | 1.009 |
| av | p50 call (ns) | 28,000 (27,291 to 28,917) | 27,896 (27,000 to 29,958) | 0.996 |
| av | p95 call (ns) | 32,562 (31,084 to 35,459) | 32,021 (30,750 to 37,250) | 0.983 |

#### Diagnostic workloads, baseline tree, Run 1

| Workload | Capture | Guest clocks per second (millions) | Median call latency (ns) |
|---|---|---:|---:|
| audio | none | 416.4 | 36,000 |
| audio | video+audio | 264.9 | 59,250 |
| audio-variant | none | 399.9 | 34,667 |
| audio-variant | video+audio | 291.8 | 52,041 |
| boot | none | 324.4 | 292 |
| boot | video+audio | 216.2 | 417 |
| boot-variant | none | 363.6 | 250 |
| boot-variant | video+audio | 235.3 | 416 |
| input | none | 291.7 | 792 |
| input | video+audio | 191.0 | 1,250 |
| input-variant | none | 296.9 | 792 |
| input-variant | video+audio | 194.9 | 1,208 |

#### Diagnostic workloads, baseline tree, Run 2

| Workload | Capture | Guest clocks per second (millions) | Median call latency (ns) |
|---|---|---:|---:|
| audio | none | 424.7 | 35,292 |
| audio | video+audio | 262.1 | 60,708 |
| audio-variant | none | 425.5 | 35,250 |
| audio-variant | video+audio | 285.8 | 50,958 |
| boot | none | 338.0 | 291 |
| boot | video+audio | 217.2 | 417 |
| boot-variant | none | 360.9 | 250 |
| boot-variant | video+audio | 226.4 | 417 |
| input | none | 293.9 | 792 |
| input | video+audio | 187.3 | 1,250 |
| input-variant | none | 294.6 | 792 |
| input-variant | video+audio | 192.3 | 1,250 |

#### Diagnostic workloads, baseline tree, Run 3

| Workload | Capture | Guest clocks per second (millions) | Median call latency (ns) |
|---|---|---:|---:|
| audio | none | 333.1 | 36,709 |
| audio | video+audio | 253.5 | 55,625 |
| audio-variant | none | 289.8 | 41,750 |
| audio-variant | video+audio | 268.1 | 52,875 |
| boot | none | 340.4 | 291 |
| boot | video+audio | 215.2 | 458 |
| boot-variant | none | 347.8 | 291 |
| boot-variant | video+audio | 224.3 | 417 |
| input | none | 287.3 | 792 |
| input | video+audio | 185.8 | 1,291 |
| input-variant | none | 293.1 | 792 |
| input-variant | video+audio | 192.6 | 1,250 |

#### Diagnostic workloads, current tree, Run 1

| Workload | Capture | Guest clocks per second (millions) | Median call latency (ns) |
|---|---|---:|---:|
| audio | none | 351.0 | 41,666 |
| audio | video+audio | 254.1 | 58,333 |
| audio-variant | none | 307.3 | 46,667 |
| audio-variant | video+audio | 236.7 | 60,959 |
| boot | none | 328.7 | 292 |
| boot | video+audio | 221.2 | 417 |
| boot-variant | none | 335.6 | 292 |
| boot-variant | video+audio | 237.6 | 417 |
| input | none | 304.8 | 792 |
| input | video+audio | 200.0 | 1,208 |
| input-variant | none | 300.8 | 791 |
| input-variant | video+audio | 212.5 | 1,125 |

#### Diagnostic workloads, current tree, Run 2

| Workload | Capture | Guest clocks per second (millions) | Median call latency (ns) |
|---|---|---:|---:|
| audio | none | 401.6 | 37,041 |
| audio | video+audio | 238.4 | 62,916 |
| audio-variant | none | 381.7 | 39,125 |
| audio-variant | video+audio | 262.0 | 55,041 |
| boot | none | 305.8 | 292 |
| boot | video+audio | 213.3 | 458 |
| boot-variant | none | 322.2 | 292 |
| boot-variant | video+audio | 221.2 | 458 |
| input | none | 275.6 | 875 |
| input | video+audio | 188.2 | 1,250 |
| input-variant | none | 281.0 | 834 |
| input-variant | video+audio | 195.6 | 1,208 |

#### Diagnostic workloads, current tree, Run 3

| Workload | Capture | Guest clocks per second (millions) | Median call latency (ns) |
|---|---|---:|---:|
| audio | none | 319.7 | 48,958 |
| audio | video+audio | 229.4 | 64,958 |
| audio-variant | none | 402.3 | 37,042 |
| audio-variant | video+audio | 247.0 | 60,708 |
| boot | none | 300.0 | 333 |
| boot | video+audio | 210.5 | 458 |
| boot-variant | none | 311.7 | 292 |
| boot-variant | video+audio | 220.2 | 458 |
| input | none | 276.3 | 834 |
| input | video+audio | 183.4 | 1,292 |
| input-variant | none | 282.4 | 833 |
| input-variant | video+audio | 189.8 | 1,250 |

#### Medians and ratios, diagnostic workloads (three runs each)

| Workload | Capture | Baseline median (M clocks/s) | Current median (M clocks/s) | Current / baseline |
|---|---|---:|---:|---:|
| audio | none | 416.4 | 351.0 | 0.843 |
| audio | video+audio | 262.1 | 238.4 | 0.909 |
| audio-variant | none | 399.9 | 381.7 | 0.955 |
| audio-variant | video+audio | 285.8 | 247.0 | 0.864 |
| boot | none | 338.0 | 305.8 | 0.905 |
| boot | video+audio | 216.2 | 213.3 | 0.987 |
| boot-variant | none | 360.9 | 322.2 | 0.893 |
| boot-variant | video+audio | 226.4 | 221.2 | 0.977 |
| input | none | 291.7 | 276.3 | 0.947 |
| input | video+audio | 187.3 | 188.2 | 1.005 |
| input-variant | none | 294.6 | 282.4 | 0.958 |
| input-variant | video+audio | 192.6 | 195.6 | 1.015 |

#### Twenty rotating rounds of separately built diagnostic executables

| Workload | Capture | Baseline | Table-driven CPU (4f39889) | Board table (83ad797) | Hotspot compare (9fb5213) | Current | Current / baseline |
|---|---|---:|---:|---:|---:|---:|---:|
| audio | none | 418.7 | 438.0 | 424.1 | 430.1 | 437.0 | 1.044 |
| audio | video+audio | 274.5 | 267.3 | 276.2 | 275.1 | 271.5 | 0.989 |
| audio-variant | none | 428.5 | 436.2 | 431.1 | 430.9 | 431.4 | 1.007 |
| audio-variant | video+audio | 280.3 | 291.3 | 293.2 | 283.2 | 288.7 | 1.030 |
| boot | none | 350.4 | 350.4 | 359.6 | 344.1 | 347.8 | 0.993 |
| boot | video+audio | 234.2 | 235.9 | 237.6 | 239.4 | 235.3 | 1.005 |
| boot-variant | none | 361.0 | 356.9 | 372.1 | 363.6 | 356.9 | 0.989 |
| boot-variant | video+audio | 246.8 | 247.4 | 252.0 | 251.3 | 247.4 | 1.003 |
| input | none | 310.9 | 307.6 | 319.6 | 313.0 | 310.5 | 0.999 |
| input | video+audio | 207.6 | 209.5 | 212.7 | 211.0 | 211.8 | 1.020 |
| input-variant | none | 317.8 | 314.8 | 332.0 | 318.2 | 317.8 | 1.000 |
| input-variant | video+audio | 220.3 | 218.2 | 222.8 | 219.9 | 219.0 | 0.994 |

## Explanation

Per metric, against the first three runs per tree:

- 2048, no capture: the median guest clocks per core second is 0.953 of
  baseline, with run-to-run spread of 17% (baseline) and 27% (current). The
  current Run 1 (210.7 million) is the lowest of all six; the load average was above 20 when it started. This is
  within the spread, but it exceeds the 3% line, so it was investigated.
- 2048, raw capture: the median is 0.902 of baseline, spread 22% for both. Also
  within spread, also above 3%, so also investigated.
- Diagnostic workloads: with three short runs, several no-capture and audio
  workloads showed current medians 4% to 16% lower than baseline. Run lengths
  are 20 iterations of microseconds to milliseconds, so one scheduler
  interruption is a large share of a sample.

Investigation, by measurement and in this order:

1. Repeat the 2048 pair in alternating order. Twelve additional alternating
   pairs of the same retained executables gave medians of 285.3 million
   (baseline) and 291.8 million (current) clocks per second with no capture
   (ratio 1.023), and 146.5 million and 147.8 million with raw capture (ratio
   1.009). Median p50 and p95 call latencies were at or slightly below
   baseline (ratios 0.982 to 0.996). The apparent 5% to 10% slowdown did not
   persist; the single low current Run 1 is the outlier, and the minimum of the
   twelve current runs (221.0 million, no capture) shows the same kind of
   outlier on a busy computer.
2. Repeat the diagnostic comparison with twenty rotating rounds of separately
   built diagnostic executables (the same Release configuration as
   `scripts/perf.cmake`) for the baseline, the table-driven CPU commit
   `4f39889`, the board-table commit `83ad797`, the hotspot-compare commit
   `9fb5213` and the current tree, with identical fixtures. The geometric mean
   of the median guest clocks per second across the six no-capture workloads is
   361.8 million (baseline) and 363.6 million (current), ratio 1.005; with
   capture 242.5 and 244.1 million, ratio 1.007. No workload is more than 4.4%
   different from baseline in the repeat, and the sign varies by workload.
   The intermediate trees are within about 2.5% of the baseline in the same
   geometric mean (no capture 363.7, 370.7 and 363.6 million for the three
   intermediate commits), so neither the table-driven CPU nor the hotspot
   compare shows a measurable cost here; the largest between-tree swing among
   the intermediate trees is not ordered by commit, which points to noise
   rather than a cause.

Conclusion for the explanation field: no regression above 3% persisted under
repeated alternating measurement. The first-three-run medians that looked
slower (up to 10% on the 2048 workload with capture and up to 16% on short
diagnostic workloads) fall inside the observed run-to-run spread of 15% to 28%
on a heavily loaded shared computer and were not reproduced by the repeats.
This is an inference from the repeats, not proof of equality: the current core
is at parity with v0.2 within the noise of this host, and the 28680-byte growth
per instance is the measured memory cost of the larger cartridge state. Any
speed difference smaller than the spread cannot be excluded. These are not a
realtime result and there is no hardware claim, and no threshold was applied.
