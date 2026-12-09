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

## Executed run

| Field | Value |
|---|---|
| Command | `cmake -P scripts/perf.cmake` |
| Host / compiler | macOS arm64 / Apple Clang 21.0.0.21000101 |
| Build / language | Release / C17, required, extensions disabled |
| Profile | `NTSC_DIAGNOSTIC` |
| Timer | `mach_absolute_time`, converted to nanoseconds with the host timebase |
| Peak process RSS | 1,671,168 bytes, `getrusage(RUSAGE_SELF)` |
| Semantic gate | Independent checks passed before and after measurements; two audio instances also passed 10 interleaved 1,500-clock steps each |
| Wrong-expectation control | Exited 3 with `ORACLE_MISMATCH`; no `PERF_REPORT` was emitted |
| Raw transcript | Retained in ignored local `build/performance-runs/` output |
| Runner SHA-256 | `26731e283de565950439179dbcc5054c9fbeb7575d28f1947c7b439a76f3f10f` |
| Driver SHA-256 | `163615b9ab59814fd4d71978f518ee513fde4c7495c0497aac4ce6afeff878b5` |

The independent checks compare authored guest RAM values, raw raster color and
blank flags, audio levels and transitions, and scheduled logical input. The
before/after snapshot is only a within-run comparison; expected values come
from the source-authored expectation table, not from emulator output.

| Workload | Budget (clocks/call) | Throughput, capture (clocks/s) | Throughput, no capture (clocks/s) | Capture median / p95 (ns) | No-capture median / p95 (ns) |
|---|---:|---:|---:|---:|---:|
| `boot` | 100 | 248,725,283 | 352,920,416 | 375 / 500 | 250 / 292 |
| `boot-variant` | 100 | 277,430,989 | 377,928,949 | 334 / 375 | 250 / 292 |
| `input` | 240 | 231,325,301 | 318,217,979 | 1,041 / 1,084 | 750 / 792 |
| `input-variant` | 240 | 231,794,476 | 315,623,356 | 1,000 / 1,208 | 709 / 916 |
| `audio` | 15,000 | 301,028,313 | 445,131,596 | 50,792 / 51,959 | 33,333 / 34,875 |
| `audio-variant` | 15,000 | 345,025,877 | 394,304,663 | 43,292 / 44,042 | 37,791 / 41,958 |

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

The fresh regular canonical run inside the final `cmake -P
scripts/qualify.cmake` passed all 19 core and 13 relocated-consumer lanes on the
same host. Its existing timed stages reported:

| Stage | Elapsed |
|---|---:|
| Regular canonical check total | 11.191 s |
| Core configure | 0.445 s |
| Core build, including `diagnostic_perf` | 3.547 s |
| Core CTest (19/19) | 5.464 s |
| Core install and relocation | 0.033 s |
| External consumer configure/build | 0.756 s |
| Relocated-consumer CTest (13/13) | 0.345 s |
| Named-stage sum, including fixture generation and setup | 10.844 s |

These are CMake's existing `twx_run_timed_stage` measurements. The 19 + 13
inventory remains intact. The separate clean regular and ASan/UBSan
qualification, including the instrumented installed consumer, is recorded in
[`qualification.md`](qualification.md). Linux, Windows, CMake 3.21 execution,
remote CI and physical hardware remain unmeasured; see the
[qualification matrix](qualification.md#candidate-and-unavailable-environments).

The v0.3 before-and-after comparison against the unmodified v0.2 core is in
[`performance-v0.3.md`](performance-v0.3.md); the measurements here retain their original scope.
