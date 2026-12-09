# SingleStepTests full-archive qualification record

This file records one on-request run of the full upstream vectors for every
opcode the CPU executed at the time of each run. It is evidence of differential agreement
with one conforming implementation's recorded behavior. It is not proof of
original-hardware behavior.

## Run 1: 86 implemented opcodes

- date: 2026-12-01
- pinned upstream commit: `2f6980a2d95757486c7bee24355c360e40e2a224`
  (SingleStepTests/65x02, `6502/v1`)
- source tree: the commit immediately before this file was added, which holds
  the CPU and runner exactly as built (the commit titled "remaining (zp),Y
  instructions match the oracle")
- compiler line: Apple clang version 21.0.0 (clang-2100.1.1.101), C, Release
  build, `build/dev`

### Archive verification

Before the run the provisioned archive was checked against the committed
manifest:

```
cmake -DTWX_SST_MODE=archive \
  -DTWX_SST_MANIFEST=tests/fixtures/sst6502/manifest.cmake \
  -DTWX_SST_ARCHIVE=build/inputs/sst6502-2f6980a \
  -DTWX_SST_VECTOR_DIR=tests/fixtures/sst6502/vectors \
  -DTWX_SST_SUBSET_TOOL=build/dev/tests/oracle/sst_subset \
  -P scripts/sst-verify.cmake
```

Result: `SST_VERIFY_ARCHIVE_OK files=151`, exit 0.

### Full-lane run

```
build/dev/tests/oracle/sst_runner --vectors build/inputs/sst6502-2f6980a \
  --group all --expect-per-opcode 10000
```

Result, exit 0:

```
SST_ORACLE_PASS group=all opcodes=86 tests=860000 cycles=3085131
```

## Run 2: 151 documented opcodes

- date: 2026-12-01
- pinned upstream commit: `2f6980a2d95757486c7bee24355c360e40e2a224`
  (SingleStepTests/65x02, `6502/v1`)
- source tree: repository commit `274dd6adabf9dfd201d375cdfbfda001857cef9f`,
  with no uncommitted changes under `src/`, `tests/oracle/` or
  `tests/fixtures/sst6502/vectors/`
- compiler line: Apple clang version 21.0.0 (clang-2100.1.1.101), C, Release
  build, `build/dev`

### Archive verification

Same command as Run 1 (archive mode against the committed manifest).
Result: `SST_VERIFY_ARCHIVE_OK files=151`, exit 0.

### Full-lane run

```
build/dev/tests/oracle/sst_runner --vectors build/inputs/sst6502-2f6980a \
  --group all --expect-per-opcode 10000
```

Result, exit 0:

```
SST_ORACLE_PASS group=all opcodes=151 tests=1510000 cycles=6054858
```

Wall time was about one second on the build machine (sanity check only; no
performance claim is made here).

### Refusal check

```
build/dev/tests/oracle/sst_runner --refusal
```

Result, exit 0: `SST_REFUSAL_PASS supported=151 refused=105 jam=refused`

### Sanitizer and canonical check

The `sst_` tests, the edge vector lane, the opcode documentation lane and the
legacy CPU lanes (77 tests) ran under ASan and UBSan (Debug,
`TWX_ENABLE_SANITIZERS=ON`) with no sanitizer output. The canonical check
passed on the same tree (`CHECK PASSED`: 101 of 101 core required tests and 28 of 28 installed-consumer
lane required tests, including the installed stack and edge guest lanes; the
core count is the inventory size at that run).

This is differential agreement with one conforming implementation's recorded
behavior, not original-hardware proof.

## Scope

- Documented opcodes implemented: 151 of 151.
- The other 105 opcode bytes, including `0x02`, stay refused; the refusal
  count is pinned by `sst_oracle_refusal` (`supported=151 refused=105`).
- The 105 undocumented-opcode files are not pinned and not run.

## Process note

The canonical check never fetches or runs the full lane. It runs only the
committed 32-vector-per-opcode subset (`sst_oracle_*` tests). The full lane is
run on request, after a CPU change that adds opcodes, and each run is recorded
here.
