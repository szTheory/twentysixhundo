# Beacon Relay

Beacon Relay is a small project-authored Atari 2600 diagnostic game for the
explicit F6 and F4 board routes. It demonstrates a repeatable build-to-play
path and supplies a route whose guest state, raster and audio expectations are
checked independently. It is not a commercial title or a general compatibility
claim.

## Build the fixtures

From the repository root, use the already verified local DASM 2.20.18 source
archive. The commands below create one fresh parent directory and give each
board its own output directory; the builder assembles each image twice and
checks the pinned inputs and layout. It does not download DASM.

```sh
RUN_DIR="$(mktemp -d build/beacon-relay.XXXXXX)"
cmake -DTWX_BEACON_BOARD=f6-16k \
  -DTWX_BEACON_WORK_DIR="$RUN_DIR/f6" \
  -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -P scripts/build-beacon-relay.cmake

cmake -DTWX_BEACON_BOARD=f4-32k \
  -DTWX_BEACON_WORK_DIR="$RUN_DIR/f4" \
  -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -P scripts/build-beacon-relay.cmake
```

Each directory contains `beacon_relay.bin`, a DASM listing, symbols and the
admission report. The F6 image is 16 KiB across four banks; F4 is 32 KiB across
eight banks. The explicit board value is required and must match the image.
The archive, source, independent expectations and generated files are recorded
in the [fixture provenance](../tests/fixtures/PROVENANCE.md#beacon-relay-f6f4-authored-gameplay-fixtures)
and [fixture notice](../tests/fixtures/beacon_relay/NOTICE.md).

## Launch and play

Build the installed SDL3 host using the [host build recipe](../hosts/sdl3/README.md),
then launch the matching image and board from the repository root:

```sh
build/sdl3/twx_sdl3_host --rom "$RUN_DIR/f6/beacon_relay.bin" --board f6-16k
build/sdl3/twx_sdl3_host --rom "$RUN_DIR/f4/beacon_relay.bin" --board f4-32k
```

For the current-commit owner build, the real-window observation sequence and the
attestation template, see the [owner playable proof guide](owner-playable-proof.md).
The owner records the observed result in the
[human observation attestation](human-observation-v0.7.md); automated lanes stay
dummy-driver-only and cannot contribute to it.

The game uses the fixed `2600-ntsc-color-joystick-p0` profile. Press Space to
start. In play, each fresh Left or Right press moves one cell; release the key
before pressing it again to make another move. Reaching a target collects it
and advances the route. F6 has four stages and F4 has eight stages. The active guest
picture shows a compact `n/N` stage readout at raster x=74–84, y=35–39; `n` is
the one-based current stage and the board-specific denominator is 4 or 8.
The completed route has a separate terminal picture. The host README's
[controls](../hosts/sdl3/README.md) section documents guest Reset and the
remaining host keys.

## Rights and evidence limits

The re-derived route-model and readout expectations are recorded in the FIX-09
re-derivation ledger in
[`PROVENANCE.md`](../tests/fixtures/PROVENANCE.md#fix-09-re-derivation-ledger).

The assembly, generated F6/F4 images, independent route expectations, listings
and symbols are original project-authored diagnostic material for local use.
The fixture notice grants no redistribution rights and this guide makes no
repository-wide license claim. DASM is governed by the terms in its pinned
source archive.

The measured host route uses synthetic SDL events, dummy SDL drivers, a
software-rendered picture and submitted PCM. That evidence does not establish
original Atari hardware behavior, physical input, display or audio behavior,
subjective picture or sound, or support outside the measured local
configuration. Other platforms are unmeasured; other compilers, CMake/CTest and
SDL versions are unmeasured. Current paired measurements and their retained
transcripts are recorded in the [core qualification record](qualification.md)
and [SDL3 qualification record](sdl3-qualification.md).
