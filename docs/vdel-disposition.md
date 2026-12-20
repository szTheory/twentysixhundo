# VDEL vertical-delay disposition

## The divergence

At v0.7 the model gated the opposite-GRP cross-load on the opposite VDEL flag.
The pinned `tia-render/vertical-delay` case relies on the hardware's unconditional
GRP new-to-old cross-load, so this project's own run of the pinned case observed
the old-shape high profile where the case expected the hardware profile. The v0.7
record kept the divergence qualitative because the admitted missingno subset did
not include the pinned source. In the v0.7 model, a VDELP0 flip after a
same-player write showed the last written latch rather than the value latched by
the last GRP1 write. This section is retained as history. The reviewed v0.7
exclusion reason is in the [missingno notice](../tests/fixtures/missingno/NOTICE.md);
the current model is the `Players` row of [`hardware-timing.md`](hardware-timing.md).

## Superseded v0.8 target

The v0.8 target was recorded as three points:

1. **Same-player write:** a GRP0 write sets the P0 new latch and, when VDELP0 is
   clear, the P0 old latch; a GRP1 write is symmetric for P1.
2. **Unconditional opposite-GRP cross-load:** a GRP0 write copies P1 new to P1
   old, and a GRP1 write copies P0 new to P0 old, regardless of the opposite
   VDEL bit.
3. **VDEL-clear display:** when the VDEL bit is clear, the same-player write
   updates the old latch so the new value is displayed; when set, the old latch
   retains the previous value until the opposite cross-load supplies it.

The target was insufficient because its same-player write updated the old latch,
so a VDEL flip after that write displayed the new shape in both phases. It could
not distinguish a same-player write from an opposite cross-load. The v0.8 target
is retained here as the superseded target; the corrected rule below replaces it.
The ball-enable cross-load was part of the same re-derivation and was checked
against the public TIA Hardware Notes rather than assumed identical.

## Corrected rule

The corrected rule is:

- A GRP0 or GRP1 write writes target only the new latch; that same-player write
  does not update the same-player old latch.
- GRP0/GRP1 cross-loads are unconditional: a GRP0 write copies P1 new to P1
  old, and a GRP1 write copies P0 new to P0 old and the ball new enable to the
  ball old enable, regardless of the opposite VDEL bit.
- VDELP0/VDELP1/VDELBL select new when clear and old when set at pixel generation.

An ENABL write sets only the ball new latch. The implementation matches this
rule in [`tia.c`](../src/tia.c).

## Discriminating case

The pinned `tia-render/vertical-delay` case is admitted and passing in the
17-test selected set. It exercises a same-player write followed by a VDEL flip,
so it discriminates the pixel-time select from the superseded target. The
reviewed selection is recorded in the
[missingno notice](../tests/fixtures/missingno/NOTICE.md).

## Re-verification cost

| Cost area | Files or evidence to re-derive | Why it moves |
|---|---|---|
| Frozen model | `tests/fixtures/tia_object_model.h`, `tia_object_anchors.h`, `tia_object_scenarios.h`, `tia_object_model.lock.cmake` | The player new/old latch and cross-load rules are modeled in these headers; the lock digests must be refreshed, not loosened. |
| Model provenance | `tests/fixtures/PROVENANCE.md` frozen-model section and the FIX-09 re-derivation ledger | Every moved expectation needs a new ledger row with old and new literals and a documented derivation rule; no value comes from emulator output. |
| Compositor expectations | `tests/machine/test_tia_compositor.c` (`check_object_latch`, `check_copy_latch`, latch and snapshot tails) | Literal lit sets encode the corrected cross-load; they were re-derived. |
| Route expectations | `tests/fixtures/beacon_relay/route_model.h` title/start/complete rows and any object-probe or SDL picture expectation that reads a player latch | The Phase 20 ledger row and the authored object-probe and picture literals are downstream of the model. |
| Snapshot seeding | `src/snapshot.c` legacy format 1-3 seeding; `tests/unit/test_snapshot_codec.c`; `docs/snapshot-format-v4.md` and the format 1-3 documents | Format 1 seeds the new latch from GRP and the old latch from the captured delayed byte unconditionally (Phase 47); formats 2-4 use the stored latch. The format-4 wire stays 393 bytes, but latch values and goldens may move. |
| Continuation lanes | `tests/consumer/snapshot_continue.c`; `tests/host/*` snapshot lanes; `snapshot_domains`, `snapshot_wire`, `snapshot_contract` | The snapshot goldens and continuation comparisons are downstream of the seeding rule. |
| Missingno re-admission | `tests/fixtures/missingno/manifest.cmake`, `NOTICE.md`, `PROVENANCE.md` | The pinned `tia-render/vertical-delay` case is admitted; the selected set is 17 tests and 22 files, with source, file and image digests and counts. |
| Paired qualification | `scripts/qualify.cmake` regular and ASan/UBSan | The corrected tree needs fresh evidence; the old run becomes historical. |
| Public docs | `docs/hardware-timing.md` Players row and model limits; `docs/native-api.md` if it describes VDEL; `docs/game2048-replay.md` if affected | The model description and limits must match the corrected behavior. |

## v0.7 decision

**Decision:** There is no v0.7 behavior change. No expectation, runner,
manifest or source file was edited, and the v0.7 missingno selection was 14
tests. The disposition recorded the gap and the cost; the correction became a
v0.8 phase.
