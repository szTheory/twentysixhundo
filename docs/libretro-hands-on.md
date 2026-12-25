# twentysixhundo libretro hands-on route

This route installs the published core, selects the cartridge mapper, confirms
the controls and quits normally. The owner supplies the Steam Deck observation;
no game content is bundled and every path here uses `~`.

## Install

Copy `twx_libretro.so` and `twx_libretro.info` together into one RetroArch cores
directory. The basenames must match, so the `.info` is found only when it sits
beside the core under the same name.

On a Steam Deck the RetroArch Flatpak reads this directory first:

```
~/.var/app/org.libretro.RetroArch/config/retroarch/cores
```

A native RetroArch install reads:

```
~/.config/retroarch/cores
```

ES-DE uses the first core directory that exists, so install into the one your
RetroArch build actually reads.

## ES-DE command

ES-DE resolves the core path through `%CORE_RETROARCH%`. The Atari 2600 entry
uses:

```
%EMULATOR_RETROARCH% -L %CORE_RETROARCH%/twx_libretro.so %ROM%
```

For a quick shell check, launch a native RetroArch:

```sh
retroarch -L ~/.config/retroarch/cores/twx_libretro.so /path/to/game.a26
```

Or launch the Flatpak RetroArch on a Deck:

```sh
flatpak run org.libretro.RetroArch -L ~/.var/app/org.libretro.RetroArch/config/retroarch/cores/twx_libretro.so /path/to/game.a26
```

## Mapper

Open RetroArch Quick Menu -> Core Options -> `twx_mapper`. The board is always
explicit and is never inferred from the image size. The nine explicit values are
`unbanked-4k` (the default), `unbanked-2k`, `f8-8k`, `f6-16k`, `f4-32k`,
`f8sc-8k`, `f6sc-16k`, `f4sc-32k` and `e0-8k`. F8, F8SC and E0 all accept
8192 bytes: an equal-sized image loads as the selected board, even if authored
for another, and the choice can change execution.
A load whose size does not match the selected board is refused before any
machine state exists, with a bounded, path-free message naming the board and
both sizes.

## Controls

- D-pad directions move the guest.
- B fires.
- START is the guest Reset switch.
- SELECT is the guest Select switch.

`retro_reset` is the distinct frontend hard reset; START never triggers it.

## Savestates and run-ahead

The core saves and restores the native 692-byte snapshot (format 8 for NTSC,
format 9 for PAL); the payload is the frozen native wire, not a libretro-specific header, version or audio
blob. `retro_serialize_size` reports 0 before content loads and exactly 692
after. Formats 1–5 restore on either timing domain with matching profile and
cartridge identity. Format 6 requires NTSC and format 7 requires PAL. A new
save uses the loaded region's current format. The shipped `.info` advertises `savestate = "true"` and
`savestate_features = "deterministic"`, so RetroArch may use the state for
run-ahead and rewind where the frontend enables them. A short buffer, a
wrong-size payload, a malformed payload or an unsupported savestate context is
refused without changing the live machine or the caller's buffer.

To use run-ahead, enable Settings -> Latency -> Run-Ahead and set Run-Ahead
Frames to 1, 2 or 3. The core advances one 228-color-clock raster line per
chunk, so the presentation phase is invariant at each call boundary and the
machine-only snapshot is sufficient: the frontend saves, runs the configured
number of speculative frames, restores and runs the real frame. The Linux
x86_64 lanes prove that the real call's published frame, submitted audio batch
and 692-byte state equal an uninterrupted call at depths 1-3, and that an
omitted restore, a stale restore, a one-frame-late input and leaked speculative
audio each fail closed. The leaked-audio control builds the leaked batch (the
anchor call's PCM prepended to the real batch) and requires the lane's own
audio comparison to reject it while accepting the correct model's batch. These
are lane results, not a Deck observation: the
Linux x86_64 lane is build and qualification evidence only, it is never
performance evidence, and this route makes no hardware claim.

## Palette option

The core registers three core options: `twx_mapper`, `twx_region`, and
`twx_palette`. The palette option has `region` (the default), `ntsc`, and
`pal` values. The option is presentation-only: it selects the project-authored
palette that turns the raw color plane into host RGB, and it changes no machine
state, frame boundary or native-index plane. A change takes effect at load, so
reload the content after changing it.

## Input latency

The first guest sample change and the first changed output frame occur on the
same retro_run call that polls the input, so the adapter adds no extra frame of
input latency. This is a lane result rather than a host display-latency claim:
the Linux x86_64 lanes are build and qualification evidence only and make no
hardware or Deck claim.

## Expected log

The log prefix varies by RetroArch version, so match the fields, not the
prefix. A loaded core reports:

```
Geometry: 160x192, Aspect: 1.333, FPS: 59.92, Sample rate: 48000.00 Hz
```

## Failure signatures

- A missing `retro_*` symbol, or an `undefined symbol` load error, means the
  core and RetroArch are incompatible.
- A `GLIBC_2.xx not found` error means the core needs a newer C library than the
  frontend provides.
- A wrong-mapper refusal means the image size does not match `twx_mapper`.
- The no-content case means ES-DE or RetroArch launched without a cartridge.

## Quit

Quit through RetroArch's normal path and return to ES-DE. The core does not
self-exit.

## Evidence limits

The observation is the owner's Deck run. No game content is bundled; use
content you are entitled to run. The core is Apache-2.0. The Linux x86_64 lane
is build and qualification evidence only and is never performance evidence.
This route makes no hardware or other-platform claim.
