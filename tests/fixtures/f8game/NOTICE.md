# Atari 2600 f8game fixture notice

## Source and rights scope

The source of this fixture (`f8game.asm` and `regs.h`) is original work
written for this repository. No third-party code, graphics, binary, or
assembler-distributed header or macro file is included. The register offsets in
`regs.h` are taken from the public register tables of the
[Stella Programmer's Guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
and the R6532 data sheet; they are facts about the hardware, not copied text.
No commercial title or protected content is involved.

The generated 8192-byte cartridge, the DASM listing and the symbol file are
derived solely from that source and carry the same authorship. Redistribution
is not granted, because the repository license has not been chosen. This notice
makes no repository-wide license claim.

## Reproducible recipe

The assembler is DASM 2.20.18 at commit
[`e629d260b92dd8d2b5c2ff11cbbc6265ebb46946`](https://github.com/dasm-assembler/dasm/tree/e629d260b92dd8d2b5c2ff11cbbc6265ebb46946)
(archive SHA-256
`7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1`). It is
used only as the build tool. The archive digest and the built executable are
verified before every assembly, and two clean assemblies must produce identical
bytes, listing and symbols. The image is exactly 8192 bytes.

Standalone build from a verified local archive (nothing is downloaded):

```sh
cmake -DTWX_DASM_ARCHIVE=<verified-local-archive> \
  -DTWX_F8GAME_WORK_DIR=<new-directory> \
  -P scripts/build-f8game.cmake
```

The canonical check runs the same script in its staged stage, using the tool it
has already verified.

## Expected-result sources

The expected game behavior comes from two sources that are independent of the
emulator and of the assembly: a hand-derived contract header that states the
rules, the frame and picture layout, the cycle budget, the input script and the
expected states, and a separately written reference model replayed against that
header. The emulator's output is never used as an expectation.
