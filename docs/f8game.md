# F8 game

The F8 game is a small original two-bank Atari 2600 program. It exists to
demonstrate and test banked-cartridge support through a host and through the
native API. It is not a commercial title and makes no compatibility claim about
any.

## Rules and controls

The game has a title screen and a play screen.

- Title: a colored background. Press Fire to start.
- Play: a black background with three bands. The top band shows the score as
  a row of 16 playfield cells holding its low eight bits in binary (score 1
  lights only the rightmost of the eight score cells). The middle band shows the
  player as one lit cell out of 16, and the lower band shows the target as one
  lit cell.
- Right and Left move the player one cell, never past either end. After a move
  the player waits a number of frames before it can move again. Up, Down and
  Fire do nothing in play.
- Reaching the target scores one point, plays a short tone for six frames and
  picks a new target. The new target is never the player's cell.
- The console Select switch toggles the wait between two values (a fast and a
  slow move rate). The console Reset switch returns to the title and clears the
  score.

In the SDL3 host the keys are the arrows (movement), Space (Fire), S (guest
Select) and R (guest Reset). The host guide lists the rest of the controls.

## Bank structure

The cartridge is 8192 bytes: two 4096-byte banks selected by the F8 hotspots
(`$1FF8` selects bank 0, `$1FF9` selects bank 1; see
[the hotspot semantics](hardware-timing.md#banked-cartridge-hotspot-access-semantics)).

- A common region at the start of the window is byte-identical in both banks.
  It holds the reset code and trampolines that select a bank, call into it and
  select the previous bank again on return.
- Bank 0 holds the game logic, which runs once per frame through a trampoline.
- Bank 1 holds the display kernel and the target-pick routine.
- Each routine's address holds a return stub in the bank where its code is not
  present, so a call made with the wrong bank selected returns harmlessly.
- Each bank carries a signature byte at `$1FF7` (`$B0` in bank 0, `$B1` in
  bank 1). The routines copy the signature they read into guest RAM, so a
  host or test can observe which bank ran each routine without any native bank
  query.

The cartridge starts in the last bank. That starting bank is emulator model
policy, not a statement about physical power-on behavior.

## Build and launch

The image is assembled from the tracked source with a pinned DASM, which the
build verifies before use. From a verified local copy of the assembler source
archive and a work directory that does not yet exist:

```sh
cmake -DTWX_DASM_ARCHIVE=<verified-local-archive> \
  -DTWX_F8GAME_WORK_DIR=<new-directory> \
  -P scripts/build-f8game.cmake
```

The script writes `f8game.bin` (exactly 8192 bytes), a listing and a symbol file
into the work directory, and requires two clean assemblies to agree byte for
byte. Nothing is downloaded. The canonical check runs the same script.

Launch it with the optional SDL3 host, built as described in the
[host guide](../hosts/sdl3/README.md):

```sh
build/sdl3/twx_sdl3_host --rom <new-directory>/f8game.bin --board f8-8k
```

This command can open a real window and audio device. Every automated check
forces the SDL dummy drivers before initialization instead.

## How it is verified

- The expected behavior comes from a hand-derived contract header: the rules,
  the frame and picture layout, a hand-counted cycle budget, an input script,
  expected states and picture and audio anchors. It was derived from the
  public instruction and register references, not from emulator output.
- An independently written reference model replays the contract. The model is
  validated against the hand-derived anchors, and a disagreement is resolved
  from the derivation, never by copying machine output.
- An installed consumer replays the scripted input on the installed library and
  compares guest RAM, which bank ran each routine, the raw picture and the raw
  audio with the reference model at every checkpoint, with controls that must
  fail for a wrong expectation, a stalled run, an unsupported stop, a missing
  bank switch, a missing output and a wrong picture or audio value.
- A host lane plays the game under the SDL dummy drivers with synthetic key
  events pushed through the host's production handler, and checks the published
  picture against the model. It also checks that an F5 reboot and a same-board
  file replacement each restart guest time from zero.
- Content and layout admission gates pin the source, the generated image, the
  listing and the symbol file by digest and check the image size and bank
  layout. The guest uses only documented opcodes, and the core refuses any
  other byte, so a stray one would stop the replay.
- The pins are only as strong as the checkout that holds them: the manifest and
  the build script are not themselves pinned, so a change that edits them
  together with the pins is caught by review, not by these gates.

What this does not establish: nothing here is a physical-hardware or perception
claim (how it looks or sounds on a television, or on real cartridge hardware),
and the starting bank is model policy. The frame-time budget and the colors
follow the project's documented model; the colors are the host's authored
approximation.

## Rights

The source is original work written for this repository. No third-party code,
graphics or binary is included, and the register offsets are public hardware
facts. The generated image, listing and symbol file are derived solely from
that source. In this repository redistribution is not granted, because no repository license has
been chosen. This document makes no repository-wide license claim.

## Update procedure

The update procedure when the game changes:

1. Edit the contract header first and re-derive the affected anchors by hand
   from the rules and the instruction cycle counts.
2. Update the reference model to match the contract.
3. Change the guest source to satisfy the contract.
4. Rebuild with the command above; refresh the admission pins (image, listing
   and symbol digests) and the fixture provenance record.
5. Rerun the canonical check.
