# Human observation attestation — v0.7

---
status: human_observed
---

This is the owner-observed record for the twentysixhundo v0.7 playable proof.
It starts as `pending_human_observation`. After the observation the owner fills
the identity values and checklist outcomes and changes the status to
`human_observed`. The only accepted status values are `pending_human_observation`
and `human_observed`; the human result is never recorded as `passed`.

## Identity

| Field | Value |
|---|---|
| Observation date (UTC) | 2026-12-10 |
| Source commit | `d9fb0dae61891f5e164edff45661092c6a5a0808` |
| Host SHA-256 | `9a4f230e257709b93516a3208ef70ea4edf34d613a047b20368e3efe14038c4a` |
| Beacon Relay F6 image SHA-256 | `70db77fd1ccc9af857e315f94af1bf35d264c6c16a6e55116a547ae50ffdbd43` |
| Beacon Relay F4 image SHA-256 | `e44f26cddc7a2ceb651c228c9a87b944ffa1b99e3c0e73094d589887f57154f4` |
| Operating system / architecture | macOS 26.6.2 / arm64 |
| SDL version | 3.4.10 |
| Build command | `cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/build-owner-proof.cmake` |
| Launch command (F6) | `scripts/launch-beacon-relay.sh f6` |
| Launch command (F4) | `scripts/launch-beacon-relay.sh f4` |
| Observed video driver | `cocoa` |
| Observed audio driver | `coreaudio` |

The identity values are copied from `build/owner-proof/<commit>/identities.txt`
for the exact commit named above. The host SHA-256 is the identity of the built
artifact; only the Beacon Relay images are assembled twice and checked for
byte-identical output.

## Human observation scope

On 2026-12-10 the owner launched the F6 route on the named host with the real
`cocoa` video driver and real `coreaudio` audio driver. The owner pressed Space
to start and moved left and right; the real window, title, picture, start and
movement responded as expected. The owner did not separately exercise or judge
collection, completion, pause/focus, reset or audio audibility in that smoke.
Those items are covered by the named automated lanes and by the real coreaudio
device open and PCM submission, and are recorded as automated evidence rather
than as separate human observations. This is the smallest human action that
exercises the real window and input path; the mechanical evidence is automated
per the project shift-left policy.

The owner also reported hearing the audio cue when the pink target moved, and
accepted the named automated lanes for collection, completion, pause/focus and
reset rather than a separate manual play-through; those rows are recorded as
automated evidence, not as separate human observations. The title picture is
covered by the named `installed_sdl3_beacon_f6_route` lane, which compares every
published crop pixel against the independent model.

The owner also reported that the title font looked unusual. The real window was
then compared against the independent title model with the correct 4:3 raster
mapping: both the `BEACON RELAY` and `SPACE: START` rows matched with 0
mismatched pixels of 2880 each. The look is the game's authored stylized 3×5
block font, not a rendering defect. It is accepted for v0.7 and a cleaner-font
redesign with re-derived model and route evidence is tracked for a future
milestone. A later presentation-only integer-scaling change (commit
`0c2b84e90b9d1e68ec020eaa236639fc5b3951f9`) keeps the same pixels crisp at any
window size and was verified automatically against the same model; it does not
claim a new human result.

## Observation checklist

Each row records `observed` only where the owner saw the behavior in the real
window. Rows marked `automated` are covered by the named fail-closed lanes and
were not separately judged by the owner.

| Check | What to observe | Result |
|---|---|---|
| window | Window opens | observed (owner) |
| title | Title shows `twentysixhundo — Running` | observed (owner + captured window, title pixels match the independent model 0/2880 via `installed_sdl3_beacon_f6_route`) |
| start | Start begins play | observed (owner pressed Space) |
| movement | Movement moves one cell per fresh press | observed (owner moved left and right) |
| readout | Readout shows `n/N` at raster x=74–84, y=35–39 | automated (installed SDL route/readout lane) |
| collection | Collection advances the route | automated (Beacon Relay F6 route lane) |
| completion | Completion finishes four F6 stages and eight F4 stages | automated (Beacon Relay F6/F4 route lanes) |
| audio cue | audio cue is audible | observed (owner heard the cue when the pink target moved) + automated (real coreaudio device open and PCM submission) |
| pause/focus | Pause/focus pauses and stays paused after focus gain | automated (installed SDL event lane) |
| reset | Reset returns the guest to title | automated (installed SDL event lane) |
| exit | Exit returns the terminal | observed (owner run exited) + automated (clean exit lane) |

## Evidence limits

This record is not hardware proof. It is not other-platform proof, not a
performance claim and not independent-oracle proof. It records one dated run on
the named macOS host and does not establish analog picture or sound, physical
input devices, or behavior outside the measured configuration. The stylized
title font is the game's authored design; its legibility is a content concern,
not a rendering-accuracy claim.

An optional cropped window-only capture may be attached. It is not required.
Any capture must show only the emulator window and must contain no absolute
path, hostname or desktop content.
