# VDEL vertical-delay disposition

## The divergence

The pinned `tia-render/vertical-delay` case is excluded with a named reason: the
upstream test relies on the hardware's unconditional GRP new-to-old cross-load,
while the frozen model gates that copy on the opposite VDEL flag. This project's
own run of the pinned case observed the old-shape high profile where the case
expected the hardware profile. Because the admitted missingno subset does not
include the pinned `tia-render/vertical-delay` source, the specific observed and
expected literals are not reproducible from the repository, so the public record
keeps the divergence qualitative. A VDELP0 flip after a same-player write
therefore shows the last written latch rather than the value latched by the last
GRP1 write. This is a documented model behavior difference, not a tuned
expectation. The reviewed exclusion reason is in the
[missingno notice](../tests/fixtures/missingno/NOTICE.md); the current model is
the `Players` row of [`hardware-timing.md`](hardware-timing.md).

The current v0.7 model says: "A GRP0 write sets the P0 new latch and, when
VDELP0 is clear, the P0 old latch, and copies P1 new to P1 old when VDELP1 is
set. A GRP1 write is symmetric, also copying the ball new enable to the ball old
enable when VDELBL is set." The implementation matches that model in
[`tia.c`](../src/tia.c): GRP0 copies P1 new to P1 old only when VDELP1 is set;
GRP1 copies P0 new to P0 old only when VDELP0 is set; GRP1 copies the ball new
enable to the ball old enable only when VDELBL is set.

## Documented hardware rule and v0.8 target

The documented hardware rule to target in v0.8 is:

1. **Same-player write:** a GRP0 write sets the P0 new latch and, when VDELP0 is
   clear, the P0 old latch; a GRP1 write is symmetric for P1.
2. **Unconditional opposite-GRP cross-load:** a GRP0 write copies P1 new to P1
   old, and a GRP1 write copies P0 new to P0 old, regardless of the opposite
   VDEL bit.
3. **VDEL-clear display:** when the VDEL bit is clear, the same-player write
   updates the old latch so the new value is displayed; when set, the old latch
   retains the previous value until the opposite cross-load supplies it.

The v0.8 target is the documented correction: same-player write, unconditional
opposite-GRP cross-load, VDEL-clear display. The ball-enable cross-load is part
of the same re-derivation and must be checked against the public TIA Hardware
Notes; it is not assumed identical without re-deriving it.

## Re-verification cost

| Cost area | Files or evidence to re-derive | Why it moves |
|---|---|---|
| Frozen model | `tests/fixtures/tia_object_model.h`, `tia_object_anchors.h`, `tia_object_scenarios.h`, `tia_object_model.lock.cmake` | The player new/old latch and cross-load rules are modeled in these headers; the lock digests must be refreshed, not loosened. |
| Model provenance | `tests/fixtures/PROVENANCE.md` frozen-model section and the FIX-09 re-derivation ledger | Every moved expectation needs a new ledger row with old and new literals and a documented derivation rule; no value comes from emulator output. |
| Compositor expectations | `tests/machine/test_tia_compositor.c` (`check_object_latch`, `check_copy_latch`, latch and snapshot tails) | Literal lit sets encode the current gated cross-load; they must be re-derived. |
| Route expectations | `tests/fixtures/beacon_relay/route_model.h` title/start/complete rows and any object-probe or SDL picture expectation that reads a player latch | The Phase 20 ledger row and the authored object-probe and picture literals are downstream of the model. |
| Snapshot seeding | `src/snapshot.c` legacy format 1-3 seeding; `tests/unit/test_snapshot_codec.c`; `docs/snapshot-format-v4.md` and the format 1-3 documents | Formats 1-3 seed missing player latches from GRP/VDEL; the correction changes the seeding rule. The format-4 wire stays 393 bytes, but latch values and goldens may move. |
| Continuation lanes | `tests/consumer/snapshot_continue.c`; `tests/host/*` snapshot lanes; `snapshot_domains`, `snapshot_wire`, `snapshot_contract` | The snapshot goldens and continuation comparisons are downstream of the seeding rule. |
| Missingno re-admission | `tests/fixtures/missingno/manifest.cmake`, `NOTICE.md`, `PROVENANCE.md` | Admitting `tia-render/vertical-delay` changes the selected set from 14 to 15 and adds file and image digests and counts. |
| Paired qualification | `scripts/qualify.cmake` regular and ASan/UBSan | The corrected tree needs fresh evidence; the old run becomes historical. |
| Public docs | `docs/hardware-timing.md` Players row and model limits; `docs/native-api.md` if it describes VDEL; `docs/game2048-replay.md` if affected | The model description and limits must match the corrected behavior. |

## v0.7 decision

**Decision:** There is no v0.7 behavior change. No expectation, runner,
manifest or source file is edited, and the missingno selection stays at 14. The
disposition records the gap and the cost; the correction is a v0.8 phase.
