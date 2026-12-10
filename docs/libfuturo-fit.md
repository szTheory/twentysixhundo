# LibFuturo fit record

## Inspection record

| Field | Result |
|---|---|
| Inspection date | 2026-11-10 |
| Intended LibFuturo implementation/repository | Not identified in the project records or public-source search results. |
| Exact inspected revision | Unavailable; no attributable source revision could be named. |
| Public source URL | Unavailable; no authoritative API/profile page or repository URL for the intended library was identified. |
| Atari 2600 profile evidence | Unavailable; no revision-pinned 2600 profile description could be inspected. |

Read-only public searches on the inspection date used the terms
`LibFuturo emulator API profile`, `LibFuturo GitHub 2600 Atari emulator`,
`LibFuturo C library`, and exact-name searches restricted to GitHub, GitLab,
and Codeberg repositories. They did not identify an attributable primary
source for the intended package. Search-result pages were not treated as API
documentation. This is an evidence limit, not proof that no LibFuturo library
or profile exists.

No package was installed, cloned, or linked for this assessment. No revision,
profile, behavior, or compatibility claim is inferred from a similarly named
project.

## Required-seam comparison

The native facts below are grounded in the public
[`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h),
[`twx_api.c`](../src/twx_api.c),
[`machine.c`](../src/machine.c), and the executed relocated consumer. The
LibFuturo column reports only what could be verified from an attributable
revision; each unavailable cell remains unknown.

| Required seam | Implemented native contract | LibFuturo evidence |
|---|---|---|
| Machine/profile identity | One named `2600-ntsc-linear4k-joystick-p0` diagnostic profile; one linear unbanked 4 KiB cartridge scheme. It is a partial model, not a broad 2600 compatibility claim. | No exact public revision or 2600 profile was available to inspect. Identity and cartridge behavior are unknown. |
| Logical input schedule | Each accepted advance copies all seven `twx_input` fields into per-instance state. P0 directions drive active-low SWCHA D7-D4; P0 fire drives INPT4 bit 7 when VBLANK D6 latching is disabled. P1 is disconnected. `console_reset` drives active-low SWCHB D0 and `console_select` drives active-low SWCHB D1; these guest switch inputs do not invoke `twx_machine_reset`. | No profile or call contract was available to establish input sampling or switch semantics. |
| Bounded guest time | `twx_machine_advance` accepts positive budgets up to 65,536 color clocks, stops exactly at the budget, preserves split-call CPU phase, and reports a truthful partial prefix on unsupported execution. | Budget unit, cap, exactness, partial-stop behavior, and clock ownership are unknown. |
| Output ownership and extents | Caller owns sample storage. Requested video/audio capture needs capacity for the full budget and writes only the consumed prefix. Zero-channel advances make progress without output storage. Diagnostic raw audio supports mode 4 and silent mode-0 startup; Color also supports modes 1 and 8 with deterministic per-channel polynomial seeds. Other controls stop at the next reference edge. | Buffer lifetime, extent, channel semantics, and refusal behavior are unknown. |
| Failed-operation preservation | Invalid profile/create/load/advance/read requests have documented status and output/state postconditions. Cartridge load copies the accepted image; refused replacement preserves the prior session. | Error classes and preservation guarantees are unknown. |
| Reset and replacement | Host reset retains the loaded image and reapplies named seeds, including a released logical-input snapshot. Successful replacement copies a new 4096-byte image and starts its reset-vector boot. Guest Reset/Select drive active-low SWCHB D0/D1 and do not invoke native reset or cartridge replacement. | Reset ownership, cartridge replacement, and guest-versus-host controls are unknown. |
| Installed-consumer requirements | A separate C project links only `twentysixhundo::core` from a moved install. Its source, build, and install live outside the repository; registries are disabled and installed metadata/compile/link paths are audited. | No attributable package target, public-header contract, or installed 2600 consumer evidence was available. |

## Decision and reopening condition

**Decision:** Keep the native C API as the accepted machine route for this
milestone. The local run on 2026-11-10 observed CMake 4.4.3 and Apple Clang
21.0.0.21000101 on Darwin/arm64. The canonical check passed all 13 registered
core CTest tests (8 required core lanes) and both external consumer lanes,
including boot and boot-variant. This
is one local host result; it does not establish CMake 3.21 minimum-version
support, another operating system, hardware accuracy, audio, or implemented
joystick input.

LibFuturo adoption can be reopened when an attributable current public source
provides an exact revision and profile that can be checked against every seam
above, and a relocated installed consumer demonstrates the same ownership,
bounded-time, output, refusal, reset, and replacement guarantees without
weakening the native API. Until then, there is no adapter or compatibility
claim to maintain.

## Addendum: banked boards

| Field | Result |
|---|---|
| Addendum inspection date | 2026-12-01 |
| Evidence | An unattributable local checkout: no revision could be named and no public source URL was available, so the observations below are not citable and no claim about any published revision is made. |
| Method | The inspection was read only: files were listed and searched, nothing was built, run, installed, modified or copied, and no tool of the checkout was run. |

**Observed.**

- The public header and the profile documents describe profiles for a
  synthetic conformance fixture, an NES core, an Atari 7800 core (NTSC and PAL
  selections) and a Game Boy core (DMG and CGB selections). No 2600 profile was
  found: a search of the header, the profile documents and the README for 2600
  and Atari 2600 terms found none. TIA appears in the Atari 7800 fixture
  documents, but a shared chip name is not a 2600 machine profile and is not
  treated as one. One installed-consumer test feeds a 2048-byte zero buffer
  labelled as 2600 content to the 7800 profile and expects an unsupported
  result; that is a refusal control, not a profile.
- The header selects a profile by id and an optional configuration id (a null
  configuration selects the profile's default) and reports an effective
  configuration. A profile's media extent is a static number or zero, meaning the
  loaded content determines it and the loaded extent is reported after a
  successful load; a separate field bounds content size.
- Mapper-bearing boards are handled as exact, enumerated cases. The Game Boy
  documents qualify named MBC1 and MBC5 battery cartridge tuples with a stated
  ROM size and RAM size and state that other mapper or bank geometries are not
  claimed. The NES documents limit battery snapshot eligibility to one
  generated fixture identity and state that a mapper and save-RAM extent alone
  do not qualify content.

**Inferences** (drawn from the observations, not observed directly): a later
2600 profile would most likely express each banked board as its own
configuration of one profile, with its own exact content extent, rather than as
a size-detected mapper. The observed documents describe qualification per exact
tuple, which matches this project's refusal to infer a board from an image size.

**Consequences for this project.**

- Banked ROM does not close the fit gap recorded above. With no 2600 profile
  found, every seam in the table remains unverified against any LibFuturo
  evidence for the banked boards as it was for the unbanked board; the five
  native boards add enumerated content extents (2048, 4096, 8192, 16384 and
  32768 bytes) that a future profile would have to carry per configuration.
- This project's board ids are appended enumerators queried through
  `twx_cartridge_get_info`, so a later profile can map one configuration per
  board without changing the native contract. The ids stay data-driven: no
  document or host here hard-codes a mapping to any library's identifiers.
- The decision is unchanged: adoption deferred, with the reopening condition in
  the section above unchanged. No adapter is provided and no compatibility
  claim is made.
- Nothing in the inspected checkout was built, run, installed, modified or
  copied; the inspection was read only.

## 2026-12-09 attributable re-inspection

A later read-only inspection identified the intended implementation at the
owner's sibling `libfuturo` checkout, revision
`b5bf6bdf294cafdf980d1aa677959648406752f0` (2026-12-09), and read its public
`include/libfuturo/libfuturo.h`. This supersedes the earlier unattributable
addendum's evidence status for the header facts below; the earlier conclusions
are unchanged.

Observed at that revision:

- Profiles are `synthetic-v1`, `gabbaboy-dmg-v1`/`gabbaboy-cgb-v1` and their
  battery configurations, `nesturbator-ntsc-v1`, and `muhtari-ntsc-v1`/
  `muhtari-ntsc-v2` (Atari 7800). There is still no Atari 2600 profile.
- Input is one `uint32_t buttons` mask sampled at advance start
  (`LF_INPUT_AT_ADVANCE_START`); Muhtari uses a profile-specific bit layout,
  including console Reset/Select bits.
- Video formats are `LF_VIDEO_GRAY8`, `LF_VIDEO_RGB24` and `LF_VIDEO_INDEX8`
  with profile-fixed dimensions; audio is interleaved `LF_AUDIO_S16_NATIVE`.
- Time units are `LF_TIME_SYNTHETIC_STEP`, `LF_TIME_FRAME` and
  `LF_TIME_NES_HALF_MASTER_TICK`; there is no color-clock unit.
- Content is one borrowed/owned span per load; media copy/import covers
  profile-defined persistent media. Snapshots are opaque, caller-owned spans
  valid by default only for the same live instance, profile/configuration,
  build and native state format, with narrow named fresh-process exceptions.

Consequences for a future 2600 adapter (not authorized or started here): a
`twentysixhundo-ntsc-v1` profile would need to enumerate the five board
configurations with their exact extents, define a 2600 input bit layout for both
ports plus Reset/Select, choose frame or synthetic-step time, rasterize the raw
TIA color clocks to a supported video format, and map the fixed format-4
snapshot to the opaque span. The native API already exposes the needed
board/profile/input/snapshot operations, so no core change is implied by this
fit record. Adoption remains deferred pending an attributable 2600 profile and
a real installed consumer; this record makes no compatibility claim.
