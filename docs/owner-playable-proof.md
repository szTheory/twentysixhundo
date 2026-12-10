# Owner playable proof

This guide is the owner path to a real-window, default-audio playable result on
the current commit. It uses one build command and two launch commands, all
repo-relative. The observation is recorded in
[`human-observation-v0.7.md`](human-observation-v0.7.md); automated checks stay
on the dummy SDL drivers and cannot contribute to the human result.

## Build

Run the one build command from the repository root:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/build-owner-proof.cmake
```

It produces a Release SDL3 host, the driver probe and the Beacon Relay F6 and
F4 images under `build/owner-proof/<commit>/`. The same directory holds
`identities.txt` with the commit, host SHA-256, driver-probe SHA-256, F6 and F4
image SHA-256, OS and architecture, SDL version and the exact build command. The
build publishes `build/owner-proof/current`, a plain text file naming the full
commit, only after every artifact succeeds.

The build fails closed if tracked source outside planning metadata (the
planning directory) is modified, if the DASM archive is missing or has the
wrong SHA-256, or if the SDL3 CONFIG package is absent. It never downloads DASM
or SDL. The F6 and F4 image hashes equal the pinned admission values; the host
SHA-256 is the identity of the built artifact, not a claim that every rebuild is
byte-identical.

## Launch and observe

Launch the F6 route:

```sh
scripts/launch-beacon-relay.sh f6
```

Launch the F4 route:

```sh
scripts/launch-beacon-relay.sh f4
```

The launcher resolves `build/owner-proof/current`, re-hashes the exact driver
probe, host and image, refuses `dummy`, `offscreen` or empty SDL video and audio
drivers, then `exec`s the host so terminal signals reach it. A real window opens
with default audio. Press Space to start. Each fresh Left or Right press moves one cell;
release the key before pressing it again. Reaching a target collects it and
advances the route. F6 has four stages and F4 has eight.

The preflight and the real launch share the same checks; only the real launch
opens the window and audio stream. Use `--check` first so a manifest, hash or
driver problem fails before the window opens.

## Preflight (automated)

The launcher can perform its entire preflight without opening a window:

```sh
scripts/launch-beacon-relay.sh f6 --check
scripts/launch-beacon-relay.sh f4 --check
```

It resolves the current build, validates the manifest, re-hashes the driver
probe, host and image, and reports the actually selected video and audio drivers. It prints
`OWNER_LAUNCH_READY: commit=… board=… video=… audio=…` and exits without
execing the host. This is the automated part of the human lane; the remaining
manual step is the real window, picture, input, audio and lifecycle smoke.

## Sequence

1. Commit the tooling, this guide and the attestation template first.
2. Build on a clean tracked tree with the one build command above.
3. Run both `--check` preflights and confirm `OWNER_LAUNCH_READY` with the
   expected commit and real drivers.
4. Launch and observe both routes.
5. Fill the identity values and checklist outcomes in
   [`human-observation-v0.7.md`](human-observation-v0.7.md) and set
   `status: human_observed`.
6. Commit the evidence.

A rebuild after the attestation is filled is not required. The dirty-tree gate
exempts only planning metadata (the planning directory), never tracked source,
so filling the attestation after a build is the intended order.

The only accepted status values are `pending_human_observation` and
`human_observed`; the human result is never recorded as `passed`.

## Observation checklist

- window: a real window opens.
- title: the title shows `twentysixhundo — Running`.
- start: Space begins play.
- movement: one cell per fresh Left or Right press.
- readout: `n/N` is visible at raster x=74–84, y=35–39.
- collection: reaching a target collects it and advances the route.
- completion: four F6 stages and eight F4 stages finish.
- audio cue: the completion sound is audible.
- pause/focus: P pauses, and focus gain stays paused.
- reset: R returns the guest to title.
- exit: Esc exits and the terminal returns.

## Evidence limits

The observation is a dated human record on one named macOS host. It is not
hardware proof, not other-platform proof, not a performance claim and not
independent-oracle proof. It does not establish analog picture or sound,
physical input devices, or behavior outside the measured configuration.
Automated SDL lanes remain dummy-driver-only and cannot contribute to the human
result.
