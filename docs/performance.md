# Diagnostic performance record

The later [installed 2048 host observation](sdl3-performance.md) uses a distinct
source-correct sustained workload, separate private allocation probe and retained
local host. The diagnostic measurements below retain their original scope.

This is a bounded local API measurement for the named NTSC diagnostic
workloads. It is not a frame-rate, realtime, broad-compatibility, or hardware
claim. Reproduce it with:

```sh
cmake -P scripts/perf.cmake
```

The driver makes a clean Release build of the C17 public core and measurement
runner, generates six admitted 4096-byte fixtures from `diagnostic_recipe`,
checks their SHA-256 values against `tests/fixtures/PROVENANCE.md`, and retains
the raw transcript under ignored `build/performance-runs/<run-id>/`. Its
configure/build/run stages have 90-second watchdogs; fixture generation and
the negative control have 10-second watchdogs. The driver uses argument-based
process launches and deletes only its marker-verified temporary build tree.

For each fixture and each capture mode, the runner creates a fresh machine,
performs three untimed warm-ups, then measures 20 `twx_machine_advance` calls
at the stated exact guest-clock budget. Reported throughput is consumed guest
color clocks divided by the aggregate elapsed time across those 20 API calls;
per-call latency is measured separately. Capture requests video and both raw
audio channels. No-capture passes a null sample span and zero capacity. The
fixed capture buffer is 60,000 bytes; the no-capture call supplies none. The
runner observes process peak RSS through `getrusage(RUSAGE_SELF).ru_maxrss`
(bytes on macOS; KiB converted to bytes on Linux) and uses a monotonic host
counter. The measurements are observations from this run, not thresholds.

The refresh below was measured on 2026-12-11 from source commit
`91ea332bda5005c06da16004eddc08b147bc697a` with source-tree identity
`4c568cdd346ee7330550458895d480d59d2bd8fd39c8ae9ef6614d6dac45d197`. The
source-tree identity covers source, hosts, scripts and tests; it does not cover
this record, so a later record-only commit does not change it.
Later Phase 29 commits changed only `scripts/check.cmake` (the documentation
gate) and records; the measured performance path is unchanged. The final paired
qualification identity is `f80896372e6e5fbaaad9da7dd06b1f9392f4296c24f97365514a21d9fc74efda`. The code-review
fixes after the earlier receipt changed the paced-lane test source, so this
refresh re-measures the current tree; the diagnostic runner and driver bytes
are unchanged.

## Executed run

| Field | Value |
|---|---|
| Command | `cmake -P scripts/perf.cmake` |
| Host / compiler | macOS arm64 / Apple Clang 21.0.0.21000101 |
| Build / language | Release / C17, required, extensions disabled |
| Profile | `NTSC_DIAGNOSTIC` |
| Timer | `mach_absolute_time`, converted to nanoseconds with the host timebase |
| Peak process RSS | 1,802,240 bytes, `getrusage(RUSAGE_SELF)` |
| Semantic gate | Independent checks passed before and after measurements; two audio instances also passed 10 interleaved 1,500-clock steps each |
| Wrong-expectation control | Exited 3 with `ORACLE_MISMATCH`; no `PERF_REPORT` was emitted |
| Raw transcript | Retained in ignored local `build/performance-runs/cbe859be383515f9407dd8aa/performance.log` |
| Runner SHA-256 | `26731e283de565950439179dbcc5054c9fbeb7575d28f1947c7b439a76f3f10f` |
| Driver SHA-256 | `163615b9ab59814fd4d71978f518ee513fde4c7495c0497aac4ce6afeff878b5` |

The independent checks compare authored guest RAM values, raw raster color and
blank flags, audio levels and transitions, and scheduled logical input. The
before/after snapshot is only a within-run comparison; expected values come
from the source-authored expectation table, not from emulator output.

| Workload | Budget (clocks/call) | Throughput, capture (clocks/s) | Throughput, no capture (clocks/s) | Capture median / p95 (ns) | No-capture median / p95 (ns) |
|---|---:|---:|---:|---:|---:|
| `boot` | 100 | 231,884,058 | 358,230,342 | 417 / 458 | 250 / 292 |
| `boot-variant` | 100 | 242,424,242 | 372,093,023 | 417 / 417 | 250 / 292 |
| `input` | 240 | 204,988,042 | 313,050,284 | 1,166 / 1,209 | 750 / 792 |
| `input-variant` | 240 | 208,315,250 | 326,330,818 | 1,125 / 1,209 | 709 / 750 |
| `audio` | 15,000 | 255,183,413 | 386,888,603 | 57,875 / 59,167 | 38,959 / 39,834 |
| `audio-variant` | 15,000 | 273,110,123 | 399,600,400 | 54,625 / 56,041 | 37,334 / 38,542 |

Latency uses the nearest-rank p95 across 20 calls. Small boot and input
budgets are included to exercise those semantics; their per-call throughput
should not be extrapolated to longer guest runs. The harness excludes machine
creation and cartridge loading from the timed interval.

| Fixture | SHA-256 |
|---|---|
| `boot` | `2da56629c20efecec88758f6dad0a5632f0eccb96d4e5b0852789a6803ac969b` |
| `boot-variant` | `15bfebb95d36ba38baf5581525724a78dac03e43283c523e66bf3651fdfb1e10` |
| `input` | `98bde91e82e75eb77dbb09fee0e3eee0e68a0f8219f260171e1c307f67d66ed3` |
| `input-variant` | `3d0199985c15bd4b1a15479787ad89bd4d491608ea3df3f4bbcc0c9032f0e4d9` |
| `audio` | `414e6e6017dc34a5cecb3ec8f0dc57fa3d6adaba13e729debedf3bacad3097dd` |
| `audio-variant` | `eef326e832ca7486b23d070954d1a5bafc2adb2ea9c220af34c455867cce7eb2` |

## Canonical check cost

The regular canonical check run for this record passed all 182 core and 131
installed consumer/host lanes on the same host. Its existing timed stages
reported:

| Stage | Elapsed |
|---|---:|
| Regular canonical check total | 36.5 s |
| Core configure | 0.334 s |
| Core build, including `diagnostic_perf` | 6.659 s |
| Core CTest (182/182) | 5.149 s |
| Core install and relocation | 0.023 s |
| External consumer configure/build | 9.746 s |
| Relocated-consumer CTest (131/131) | 10.675 s |
| Named-stage sum, including fixture generation and setup | 33.874 s |

These are CMake's existing `twx_run_timed_stage` measurements. The 182 + 131
inventory remains intact. The separate clean regular and ASan/UBSan
qualification, including the instrumented installed consumer, is recorded in
[`qualification.md`](qualification.md). Linux, Windows, CMake 3.21 execution,
remote CI and physical hardware remain unmeasured; see the
[qualification matrix](qualification.md#candidate-and-unavailable-environments).

The v0.3 before-and-after comparison against the unmodified v0.2 core is in
[`performance-v0.3.md`](performance-v0.3.md); the measurements here retain their original scope.
