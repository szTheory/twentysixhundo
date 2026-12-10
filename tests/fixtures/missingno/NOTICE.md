# missingno Atari 2600 self-test fixture notice

## Source and pin

The selected files in `roms/` and `include/`, plus the verbatim `LICENSE`, are
copied byte for byte from the missingno VCS test suite:

- repository: <https://github.com/ajoneil/missingno-vcs-tests>
- pinned commit: `891c079976a2f68033ca4af2fe2fd85aaf1906c9`
- commit date: 2026-08-09
- upstream license: MIT, `Copyright (c) 2026 Andrew O'Neil`

The source was fetched once at authoring time from the pinned commit into an
isolated work directory outside this repository. The canonical check never downloads
anything: it verifies the committed bytes, their digests and the
license offline.

## Selection rule

A target-directory `.asm` is a screenshot test if and only if a same-stem
`_<region>.png` exists in the pinned tree; otherwise it is a RAM self-test. Only
RAM-verdict self-tests are selected. Screenshot PNGs are never committed, never
used as an oracle and never read by the verifier. The same rule excludes every
`_pal_capture.png` real-console capture.

Selected RAM-verdict self-tests (14):

- `roms/tia-render/`: `player-reflect`, `playfield-reflect`, `players`,
  `positioning`
- `roms/tia-timing/`: `hmove-apply`, `hmove-walk`, `hmove-line-aligned`,
  `wsync`, `wsync-line-end`
- `roms/collision/`: `all-pairs`, `latches`, `per-pixel`, `onset-sweep`,
  `hmove-edge`

Selected shared includes (5): `include/result.h`, `include/region.h`,
`include/frame.asm`, `include/result_screen.asm`, `include/hexfont.asm`.
`result_screen.asm` includes `region.h` and `hexfont.asm`; `frame.asm` includes
`region.h`.

## Excluded screenshot-only tests

These 26 `.asm` files in the three target directories have a same-stem
`_<region>.png` and are therefore screenshot tests. None is committed and none
is selected:

- `roms/tia-render/`: `colors`, `draw-delay`, `object-priority`, `pf-priority`,
  `score-mode`
- `roms/tia-timing/`: `hmove-comb`, `hmove-late`, `hmove-line-end`,
  `hmove-live-reach`, `hmove-live-seam`, `hmove-rewrite-race`,
  `hmove-strobe-line`, `hmove-stuck-grid`, `hmove-stuck-latch`,
  `hmove-stuck-player`, `hmove-stuck-release`, `hmove-stuck-straddle`,
  `hmove-stuck-stretch`, `hmove-stuck-widths`, `hmove-values`, `midline-color`,
  `midline-grp`, `midline-pf`, `midline-resp`, `midline-vblank`, `nusiz-draw`
- `roms/collision/`: none

Because priority, mid-line write and early-HMOVE comb tests are screenshot-only
upstream, this fixture cannot cross-check those claims. They remain covered by
the frozen model, compositor and authored-route lanes.

## RAM self-tests not selected

The remaining RAM self-tests in the three directories are excluded for named
model limits, not for test defects. Phase 24 adds no emulator behavior.

| Upstream test(s) | Reason |
|---|---|
| `tia-render/nusiz`, `tia-render/playfield`, `tia-render/missiles-ball` | These probe-based profiles are measured from the hardware RESP/RESM first-pixel latency, which the model freezes as its own `RESP first pixel` policy. The model's probe lands a few color clocks earlier, so the 16-step profiles rotate at the boundaries even though the rendered objects match the documented decode. |
| `tia-render/vertical-delay` | The upstream test relies on the hardware's unconditional GRP new-to-old cross-load. The frozen model gates that copy on the opposite VDEL flag (`docs/hardware-timing.md`, `Players`), so a VDELP0 flip after a same-player write shows the last written latch rather than the value latched by the last GRP1 write. This is a documented model behavior difference, not a tuned expectation. |
| `tia-render/missile-copies` | Missile copy scaling is not modeled; NUSIZ D5:D4 selects width only. |
| `tia-render/missile-reset-lock` | RESMP lock-on release repositioning is not modeled. |
| `collision/blank-gating` | The model gates all collisions through HBLANK, not VBLANK alone. |
| `tia-timing/reset-same-line`, `collision/blanked-reset`, `collision/reset-phase`, `collision/copy-adjacency`, `collision/latency-swallow` | Sub-cycle reset re-phasing and the later-of-two-arms landing rule are not modeled. |
| `tia-timing/resp-restrobe` | Serial restrobe and copy-in-flight delivery are not modeled. |
| `tia-timing/hmove-reset-merge` | Reset/HMOVE merge behavior is not modeled. |
| `collision/merge-delivery`, `collision/merge-delivery-replant`, `collision/merge-delivery-stretch`, `collision/merge-delivery-train`, `collision/resbl-kill`, `collision/stuck-drift` | Serialiser merge and visible-line HMOVE distortion are not modeled. |
| `tia-timing/rsync` | RSYNC is not implemented. |

## Verdict convention

Every selected self-test computes its own verdict and writes it to a fixed RIOT
RAM block. A runner reads the block through the public RAM copy:

| Address | Meaning |
|---|---|
| `$80` RESULT | `$00` running, `$A5` pass, `$5A` fail |
| `$81` CODE | failed sub-check code, `$00` on pass |
| `$82` OBSERVED | observed value |
| `$83` EXPECTED | expected value |

A self-test stops at its first failing check, so a single code does not describe
later checks. A missing verdict is a failure, never a pass.

## Build

The fixture is assembled with the project's already-provisioned DASM 2.20.18
source archive, SHA-256
`7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`. DASM
provisioning stages only the executable, so admission extracts the Atari 2600
headers `machines/atari2600/vcs.h` and `machines/atari2600/macro.h` from that
same verified archive. No system include path is used and no DASM header is
committed.

Per selected test, NTSC only, with no `-DPAL` or `-DSECAM`:

```sh
dasm <fixture>/roms/<subsystem>/<test>.asm \
  -f3 -DNO_ILLEGAL_OPCODES \
  -DTIA_BASE_READ_ADDRESS=$30 \
  -I<fixture>/include -I<dasm-extract>/machines/atari2600 \
  -o<out>.bin
```

`-DNO_ILLEGAL_OPCODES` is required. Every test begins with DASM `macro.h`
`CLEAN_START`, whose default branch executes `lxa #0`, an undocumented opcode
that the emulator refuses. The define selects the documented `ldx #0; txa`
branch and preserves the clear-all semantics.

`-DTIA_BASE_READ_ADDRESS=$30` is required. DASM's `vcs.h` defaults the read
registers to `TIA_BASE_ADDRESS` (`$00`), which would make `CXM1P` resolve to a
write register. The selected model selects a TIA register by A5-A0, so the
collision reads must use the documented read addresses `$30-$3D`; otherwise
every collision read returns the documented unmodeled-read `$FF` and no
collision test can exercise the latches. This is a build correction, not a
change to any test expectation.

Each selected test must assemble twice in separate work directories to
byte-identical output of exactly 4096 bytes, the `TWX_CART_UNBANKED_4K` extent,
with its reset vector inside `$F000`. The manifest records the expected image
extent and the per-test image SHA-256.

## Rights

The upstream repository states the MIT license with the copyright line
`Copyright (c) 2026 Andrew O'Neil`. The complete license text is in `LICENSE`,
shipped verbatim as the license requires. Its SHA-256 is
`01fa4a27b1c83c343b3fedaafc79d922bf7f1282a81641aef80b12ccdc74e214` and is
recorded in `manifest.cmake` and checked. The redistribution basis is the
upstream MIT license only. That reading of the license for this source subset is
this project's, and it is not legal advice.

## What agreement means

Agreement is differential. The upstream suite was developed alongside the
missingno VCS core and states it was verified on one real PAL console. A pass
shows that this project's TIA agrees with that suite on the selected RAM-verdict
cases; it is not original-hardware proof, and it does not cover the
screenshot-only or excluded families above. No emulator output is used to
produce an expectation.

## Verification and reproduction

The canonical check verifies the committed set offline: the exact file set,
per-file sizes and SHA-256 digests, the license digest and MIT phrases, this
notice and path hygiene. It creates no files in the fixture tree and performs no
network access. The failure codes are `MISSINGNO_MANIFEST_INVALID`,
`MISSINGNO_MANIFEST_MISSING`, `MISSINGNO_MANIFEST_DIGEST`,
`MISSINGNO_MANIFEST_EXTRA`, `MISSINGNO_LICENSE_ALTERED`,
`MISSINGNO_NOTICE_MISSING`, `MISSINGNO_NOTICE_PRIVATE` and
`MISSINGNO_SCREENSHOT_REJECTED`. A clean tree
prints `MISSINGNO_VERIFY_SUBSET_OK files=19`.

## Update burden

Moving the pin is deliberate work. The refresh procedure is, in order:

1. Review the new upstream commit, its license text and its README, including
   any change to the verdict convention.
2. Re-classify every `.asm` in the three target directories by the same-stem
   PNG rule, and re-select only RAM-verdict tests whose headers match the
   documented model.
3. Re-copy the selected sources and includes, regenerate every per-file size and
   SHA-256 in `manifest.cmake` from the committed bytes, and update the pinned
   commit, date and license digest in this notice and the manifest.
4. Re-assemble every selected test twice with the pinned DASM archive, the
   `-DNO_ILLEGAL_OPCODES` flag and the `-DTIA_BASE_READ_ADDRESS=$30` read base,
   require byte-identical 4096-byte images, and update the recorded image
   digests.
5. Run the offline verifier and its negative controls, then the admission run
   and the differential runner before registering any lane.

A license change, a new undocumented opcode in `CLEAN_START`, a changed verdict
address or an upstream reclassification is an admission failure until reviewed
and recorded here.
