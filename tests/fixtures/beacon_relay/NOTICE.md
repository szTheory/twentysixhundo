# Beacon Relay fixture notice

## Authorship, sources, and rights

`beacon_relay.asm` and `regs.h` are original work written for this repository.
The game source includes no third-party code, art, binary, assembler macro, or
commercial title material. Register addresses and timing facts were checked
against Atari's *Stella Programmer's Guide* (1979): §§3.1–3.3, pp. 4–5 describe
228 color clocks per line and the 3:1 CPU/TIA clock relation; §5.3, pp. 14–15
documents joystick and console-switch inputs; §12.2 documents the TIA input
signals and latching; pp. 43–45 describe the audio control, frequency and
volume fields. The register decode and read/write behavior follow the selected
board model documented in [hardware timing](../../../docs/hardware-timing.md),
which cites the Atari guide, the R6532 data sheet, and the Atari service
manual. The public guide scan is available at the
[AtariCompendium archive](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf).
The F6/F4 bank windows and access rules are the project's explicit model, not
a physical-cartridge claim. Historical references are not measurements of
original hardware.

The independent expected result is authored separately in `route_contract.h`,
`route_model.h`, and `tests/unit/test_beacon_relay_model.c`. Those files freeze
the route, state, raster, and digital-audio expectations before final images
are admitted. The guest, its output, and emulator observations are not inputs
to that model. These expectations are original project-authored work; their
local diagnostic use is based on authorship. No redistribution grant is
asserted.

Rights are scoped by artifact:

- **Assembly source and register definitions:** original project-authored work;
  local use follows authorship. No redistribution grant is asserted.
- **Generated F6/F4 image bytes:** locally assembled only from the authored
  source above; local diagnostic use follows authorship. No redistribution
  grant is asserted.
- **Independent expectations:** original project-authored contract, model,
  and literal test anchors; local use follows authorship. No redistribution
  grant is asserted.
- **DASM build tool:** DASM 2.20.18 from source revision
  `e629d260b92dd8d2b5c2ff11cbbc6265ebb46946`, pinned archive SHA-256
  `7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`.
  DASM is a build-only tool and is governed by the terms in that pinned source
  archive; see the existing DASM entry in
  [`tests/fixtures/PROVENANCE.md`](../PROVENANCE.md). The tool is not copied
  into either cartridge image.
- **Retained DASM listing and symbol files:** generated locally from the same
  authored source and tool invocation. They contain assembly and symbol
  metadata, not third-party game content; local use follows authorship. No
  redistribution grant is asserted.

This notice does not select a repository-wide license and grants no rights
beyond the stated local use.

## Reproducible local commands

From the repository root, supply a verified local DASM source archive and a
new, isolated output directory for each explicit board. No network access or
download is performed:

```sh
cmake -DTWX_BEACON_BOARD=f6-16k \
  -DTWX_BEACON_WORK_DIR=<new-f6-directory> \
  -DTWX_DASM_ARCHIVE=<verified-local-archive> \
  -P scripts/build-beacon-relay.cmake

cmake -DTWX_BEACON_BOARD=f4-32k \
  -DTWX_BEACON_WORK_DIR=<new-f4-directory> \
  -DTWX_DASM_ARCHIVE=<verified-local-archive> \
  -P scripts/build-beacon-relay.cmake
```

The staged form accepts the already-provisioned executable and its
`dasm-provenance.cmake` through `TWX_DASM_EXECUTABLE` and
`TWX_DASM_PROVENANCE`. Both forms verify the tool and all pinned input digests,
assemble each board twice from the same relative input name, compare image,
listing, and symbol digests, check the exact extent and explicit-board layout,
then publish `admission-report.cmake` last. The report identifies the explicit
board, outputs, independent expectations, tool, build platform, recipe, and
layout result. F6 is four 4 KiB banks in a 16 KiB image; F4 is eight 4 KiB
banks in a 32 KiB image. The consumer must select the corresponding explicit
board and NTSC Color profile; image size never selects the board.

The image, listing, symbols, and report are local fixture-build evidence. They
do not establish playability on an original console, physical controller or
display behavior, human-perceived audio/video, or redistribution permission.
