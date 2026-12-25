# Native C API and qualified local route

This document describes the implemented native C surface. The project is an
experimental emulator slice; neither the `0.3.0` library version nor
`TWX_API_VERSION == 1` promises a stable ABI or a product release. The API is
defined in [`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h).

## Build, install, and consume

The local acceptance command builds the core, runs its required tests, installs
and moves the package, then builds a public-only consumer outside the source,
build, and install trees. It also needs an explicit local copy of the pinned
DASM archive; see the [fixture notice](../tests/fixtures/game2048/NOTICE.md)
for its source and expected digest:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/check.cmake
```

To install the static library yourself:

```sh
cmake -S . -B build -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --prefix "$PWD/stage" --config Release
```

The installed package exports `twentysixhundo::core` and its umbrella header.
An adopter can use CMake config mode and explicitly request the experimental
version:

```cmake
find_package(twentysixhundo 0.3.0 EXACT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE twentysixhundo::core)
```

The layout changes since 0.2.0 are append-only (new enumerators, new records
including the caller-owned diagnostics ring, and new functions), so
`TWX_API_VERSION` stays `1`. Predecessor package versions
are rejected by the exact version check. These commands are retained as
rejection examples and no longer resolve:

```cmake
find_package(twentysixhundo 0.2.0 EXACT CONFIG REQUIRED)
find_package(twentysixhundo 0.1.0 EXACT CONFIG REQUIRED)
```

The package config is generated with CMake's relocatable package helpers, and
the exported include path is relative to the install prefix. The version file
accepts an exact version request only; this avoids promising compatibility
between releases before the ABI is settled. See CMake's [3.21 package config
helpers](https://cmake.org/cmake/help/v3.21/module/CMakePackageConfigHelpers.html),
[importing and exporting guide](https://cmake.org/cmake/help/v3.21/guide/importing-exporting/index.html),
and [`find_package`](https://cmake.org/cmake/help/v3.21/command/find_package.html).

The recipe executable built by the canonical check has this command shape
(append `.exe` on Windows):

```text
diagnostic_recipe <output-file> boot
diagnostic_recipe <output-file> boot-variant
```

It emits one 4096-byte, project-authored image per command. The independent
consumer accepts both image paths and one of its two case names:

```text
twx_installed_consumer <boot-image> <variant-image> --case boot
twx_installed_consumer <boot-image> <variant-image> --case installed
twx_installed_consumer <boot-image> <variant-image> --case audio <audio-image> <audio-variant-image>
```

The generated consumer CTest project disables package registries and searches
only the moved install prefix. It includes the installed public header and an
independent test expectation header; it does not compile emulator source or
include private core headers. Its audio case boots the two additive authored
guests through public calls and verifies raw levels, first transitions, input
observations, and raster output.

The canonical check uses this external configure/build/test shape after copying
the consumer source and fixtures to temporary paths:

```sh
cmake -S "$TWX_CONSUMER_SOURCE" -B "$TWX_CONSUMER_BUILD" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  "-DTWX_PACKAGE_PREFIX=$TWX_RELOCATED_PREFIX" \
  "-DTWX_DIAGNOSTIC_IMAGE=$TWX_BOOT_IMAGE" \
  "-DTWX_DIAGNOSTIC_VARIANT_IMAGE=$TWX_VARIANT_IMAGE" \
  "-DTWX_ORIGINAL_PROJECT_ROOT=$TWX_SOURCE_ROOT" \
  -DCMAKE_FIND_USE_PACKAGE_REGISTRY=FALSE \
  -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=FALSE
cmake --build <external-consumer-build> --config Release
ctest --test-dir <external-consumer-build> --output-on-failure
```

`TWX_ORIGINAL_PROJECT_ROOT` is used only to assert that the copied source and
consumer build are outside the project tree. Package discovery itself is
restricted to `TWX_PACKAGE_PREFIX` by `find_package(... PATHS ...
NO_DEFAULT_PATH)`.

## Admitted 2048 title-prefix consumer

The canonical check also builds `twx_game2048_consumer` from copied C17 source
and links it only to the relocated `twentysixhundo::core` package. The consumer
requests `twentysixhundo 0.3.0 EXACT`, takes the exact admission-gated image as
an input file, and selects `TWX_PROFILE_NTSC_COLOR` and
`TWX_CART_UNBANKED_2K` separately. The profile identifies the modeled NTSC
color console; the board identifies the exact 2,048-byte image and `$07FF`
cartridge mask.

The local image-admission recipe pins DASM 2.20.18 and verifies the source,
notice, tool, listing, symbols, generated image length, and hashes. Provision
the development tool once using the instructions in
[`PROVENANCE.md`](../tests/fixtures/PROVENANCE.md); the canonical check itself
does not fetch or build it. Each canonical run performs admission first, then
copies only that admitted image to the external installed-consumer tree.

The independently rederived boundary is 1,813 CPU cycles, or 5,439 NTSC
color clocks. At that boundary the consumer checks the title table in RIOT RAM,
`GameState == TitleScreen`, the initialized graphics-pointer MSBs, and the
still-zero score slots. It also checks an exact budget-exhausted result, all
5,439 captured samples, and zero complete frame boundaries. Caller-owned image
bytes are zeroed and released after `twx_machine_load_cartridge`, before the
normal host reset and bounded guest run.

This is evidence that the admitted guest reached title initialization through
normal reset-vector execution. It does not establish a composed picture,
audible output, a complete boot, or gameplay. The captured raw A/V extent is
checked without making those claims. The cycle ratio and 2600 reset-cycle basis
are described in the [Atari programmer's guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
and [MOS 6500 programming manual](https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf);
the literal title-table contents come from the [reviewed upstream 2048 source revision](https://github.com/chesterbr/2048-2600/tree/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761)
and the exact admitted listing. They are model and source-derived checks, not
measurements from a physical console.

## Profile and evidence boundary

The following NTSC description covers two of the three implemented profiles:
`TWX_PROFILE_NTSC_DIAGNOSTIC` retains its
predecessor identity and name `2600-ntsc-linear4k-joystick-p0`, and
`TWX_PROFILE_NTSC_COLOR` is named `2600-ntsc-color-joystick-p0`. Both describe
the NTSC color-clock/TIA, P0 joystick, raw-output and deterministic machine
policy. The old diagnostic name is retained for identity compatibility; it
does not select a cartridge board. `TWX_CART_UNBANKED_4K` and
`TWX_CART_UNBANKED_2K` are independently selected by `load_cartridge`, with
exact image lengths of 4096 and 2048 bytes. The 4 KiB board uses a `$0FFF`
cartridge address mask; the 2 KiB board uses `$07FF`, so both halves of its
address window read the same 2 KiB image without duplicating stored bytes.
Both profiles accept either board. The banked boards are described in
[Cartridge boards](#cartridge-boards).

Both profiles use a 3:1 color-clock-to-CPU-cycle ratio and a maximum accepted
advance budget of 65,536 color clocks. The deterministic reset seed is exposed
as profile text: before seven reset bus cycles A/X/Y are `$00`, P is `$24`,
and SP is `$00`; reset then leaves SP `$FD`, clears 128-byte RIOT RAM, RIOT
port latches/direction registers and TIA registers, and sets guest time and CPU
divider phase to zero. These zeroed register/memory values are emulator model
policy, not claims about physical Atari power-on or reset. The guest reset
handler starts only after the normal seven bus cycles and performs its own
startup work. Cartridge load also begins a fresh normal reset-vector boot.

P0 right, left, down, and up apply to SWCHA D7, D6, D5, and D4 as active-low
inputs. P0 fire applies to INPT4 bit 7 when the guest writes VBLANK D6 low to
disable input latching. Guest Reset and Select apply to SWCHB D0 and D1 as
active-low inputs; other console switch lines are held high by this profile's
deterministic policy. P1 direction/fire remain disconnected. At the start of
every accepted `twx_machine_advance`, the machine copies all seven `twx_input`
fields into per-instance state and retains no caller pointer. Guest Reset and
Select only change switch-pin levels. Host `twx_machine_reset` is separate:
it restarts CPU execution, clears all 128 RIOT RAM bytes, RIOT port latches and
direction registers, TIA registers, the held logical snapshot, guest time, and
CPU divider phase, while retaining the cartridge.

Loading a valid replacement cartridge starts the same deterministic session
with the new image. The public consumer compares native reset and replacement
against fresh machines, including all 128 RAM bytes and the externally visible
samples. SWCHA/SWACNT and SWCHB/SWBCNT use the R6532 data/direction behavior;
the selected 2600 board uses SWCHB as console-switch input, while the chip
itself permits configurable outputs. The model's tested Port B output bit is
not assigned a physical console connection.

The model advances exact positive color-clock budgets up to the profile cap.
Budget completion consumes exactly the request, including across split calls;
it does not wait for a frame. The current consumer checks a 100-clock exact
call against a 68+32 split, both boot variants, direction/fire press-hold-release
sequences, and five named adversarial input controls. These are local
deterministic observations, not physical-console or cross-host measurements.

The API reports raw seven-bit color codes and independent HBLANK, VBLANK,
and VSYNC flags. Each `twx_av_sample` contains color code, flags, and two audio
level fields. HBLANK is set for horizontal clocks 0–67; picture clocks are
68–227 of a 228-clock line. Diagnostic color is `COLUBK >> 1`, independent of
blanking. Its software frame observer counts a VSYNC falling edge only after
at least three complete horizontal lines were high. Color returns the selected
compositor's winning seven-bit playfield/player/background code and counts a
VSYNC falling edge after three consecutive high h=0 samples within one
uninterrupted pulse. Neither observer defines a fixed frame duration or produces
a complete framebuffer. The documented 16-control TIA audio generator runs on
both profiles. AUDC and AUDF latch at the documented A phase while AUDV takes
effect immediately; mode 0 is silent at any volume and volume 0 mutes any mode.
A legal AUDC value never stops execution, and `TWX_STOP_UNSUPPORTED_EXECUTION`
remains reserved for CPU faults. The generator state, the A/B epoch, the
restart policy and the sample order are deterministic model policy, not a claim
of hardware accuracy. Video-only samples keep both audio fields zero. The
band-limited output stage consumes those per-color-clock levels; the produced
int16 PCM is read through `twx_machine_audio_read` (below).

For Color video capture, `color_code` is the selected digital TIA compositor's
raw winning seven-bit code; it is not RGB, a palette-converted pixel, or a
complete frame buffer. The qualified playfield/player copies, default priority,
RESP phase, and early HMOVE policy are bounded in
[`hardware-timing.md`](hardware-timing.md). Physical color, late HMOVE and
silicon-specific border behavior remain unqualified. The 128-entry palette,
the native palette-index plane and the presentation-only Palette option are
documented in [`video-presentation.md`](video-presentation.md); the raw
seven-bit code remains machine data and is never replaced by the presented RGB.

The CPU floor checks all 57 opcode/addressing-mode pairs in the admitted
listing, with authored result, status, cycle-count, and ordered bus-trace
expectations for every pair. It separately exercises the six source-used
branch conditions (`BCC`, `BCS`, `BEQ`, `BMI`, `BNE`, and `BPL`) as not taken,
taken on the same page, and taken across a page. The exact pair inventory and
coverage limits are listed in [`hardware-timing.md`](hardware-timing.md).
The CPU executes 151 documented NMOS opcode bytes and refuses the other 105
opcode bytes with `TWX_STOP_UNSUPPORTED_EXECUTION`; the API returns `TWX_OK`
and the valid consumed guest-time/output prefix. Opcode `$02` is the refusal
control. The 57-pair 2048 floor above remains a separate bounded qualification
of that admitted program, not a limit on what the CPU executes. Agreement with
the SingleStepTests oracle is differential evidence, not original-hardware
proof, and not full CPU, TIA, RIOT, cartridge, controller, analog audio, or
television conformance; the CPU is not claimed to run commercial titles. The
exact supported and refused byte lists, the selected board decode and the
remaining limits are in [`hardware-timing.md`](hardware-timing.md). The 68/160 raster split and 3:1 clock ratio
are grounded in the cited historical [Stella Programmer's
Guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf);
the model's exact sample-before-bus-commit point is an explicit tested policy.
The CPU semantics draw on the [MOS MCS6500 Programming
Manual](https://www.bitsavers.org/components/mosTechnology/6500-50A_MCS6500pgmManJan76.pdf).

## Supported object model (Phase 24)

The public machine implements the exact supported object model documented in
[`hardware-timing.md`](hardware-timing.md): player, missile and ball copies;
REFP reflection on D3; the three unconditional new/old cross-loads (P0, P1 and the ball) and the pixel-time VDEL select; player, missile and ball
widths; legal mid-line writes; the normal, PFP and score priority tiers; the
fifteen per-color-clock collision latches; and the documented reset and HMOVE
behavior, including the four-phase counter, W+5/W+6/W+4 reset starts, the
blank-armed starts and the early/late/deferred HMOVE comb.

At Phase 24 this added no API: the then-current two profiles, five boards and
four snapshot formats were unchanged. The object-probe and SDL3 object-picture lanes
exercise this model through public calls only.

## Cartridge boards

Board identity and image size are never inferred. The caller supplies the
explicit `twx_cartridge_id`, bytes and size; the selected board determines the
required extent. Equal-sized bytes load as the selected board even when authored
for another board: F8, F8SC and E0 each accept 8192 bytes, but choosing a
different board can change execution. Ids are explicit, appended and never
renumbered. A refused replacement preserves the existing session, and a snapshot
from a different board is refused without changing the current machine.

| Id | Value | `name` from `twx_cartridge_get_info` | Image size | Granularity | Banks | RAM bytes | Availability |
|---|---|---|---|---|---|---|---|
| `TWX_CART_UNBANKED_4K` | 0 | `unbanked-4k` | 4096 | 4096 | 1 | 0 | loadable |
| `TWX_CART_UNBANKED_2K` | 1 | `unbanked-2k` | 2048 | 2048 | 1 | 0 | loadable |
| `TWX_CART_BANKED_F8_8K` | 2 | `f8-8k` | 8192 | 4096 | 2 | 0 | loadable |
| `TWX_CART_BANKED_F6_16K` | 3 | `f6-16k` | 16384 | 4096 | 4 | 0 | loadable |
| `TWX_CART_BANKED_F4_32K` | 4 | `f4-32k` | 32768 | 4096 | 8 | 0 | loadable |
| `TWX_CART_BANKED_F8SC_8K` | 5 | `f8sc-8k` | 8192 | 4096 | 2 | 128 | loadable |
| `TWX_CART_BANKED_F6SC_16K` | 6 | `f6sc-16k` | 16384 | 4096 | 4 | 128 | loadable |
| `TWX_CART_BANKED_F4SC_32K` | 7 | `f4sc-32k` | 32768 | 4096 | 8 | 128 | loadable |
| `TWX_CART_BANKED_E0_8K` | 8 | `e0-8k` | 8192 | 1024 | 8 | 0 | loadable |

`bank_count` is image size divided by granularity; it is not the number of
independent selectors. The F-series uses one selector; E0 has three. The
[board design](cartridge-board-design.md) records the evidence and policy limits.

`twx_cartridge_get_info(id, info)` copies a `twx_cartridge_info` record: `id`,
`name` (static lifetime), `image_size`, `bank_count` and `ram_bytes`. A null
record gives `TWX_INVALID_ARGUMENT` and an unknown id gives
`TWX_UNSUPPORTED_CARTRIDGE`; both leave the caller's record unchanged. The call
has no machine argument and no side effects. The record is fixed for API
layout 1 and carries no size or version member, so any field change requires a
new layout number; callers pass a pointer to a complete layout-1 record.

Hosts should take each board's image extent from `twx_cartridge_get_info`
rather than hard-coding sizes; the SDL3 host does. The hotspot rules below are
stated with their sources in the
[hotspot access semantics](hardware-timing.md#banked-cartridge-hotspot-access-semantics)
section, and the [F8 game](f8game.md) is the small original two-bank program
used to demonstrate them through a host.

Hotspot rules for the loadable F-series. Each maps one 4096-byte window at a time:
F8 uses $1FF8-$1FF9, F6 $1FF6-$1FF9 and F4 $1FF4-$1FFB. Each starts in
the last bank (1, 3 and 7, respectively).
Guest bus accesses to the first hotspot address select bank 0, the next
selects bank 1, and so on. Reads and writes both switch, including dummy reads,
indexed page-crossing reads and each cycle of a read-modify-write instruction.
Addresses are folded through the 13-bit address, so mirrors above bit 12 reach
the same hotspots, while addresses with A12 clear are not cartridge accesses
and alias to RIOT or TIA as before. The addresses just outside each range and
every other cartridge address never switch banks.

Host API paths never switch banks. Load, reset, RAM copy, board information and
refused calls leave the selected bank alone, except that load, reset and
restart establish the starting bank. There is deliberately no bank query:
evidence for bank state is guest-visible, through signatures a guest reads from
the selected bank.

F-series policy and evidence limits. The starting bank (the last bank) and the byte
returned on the cycle that touches a hotspot (the byte of the newly selected
bank) are emulator model policy, not claims about physical power-on or
gate-level behavior. The hotspot ranges come from historical references (the
Horton Atari 2600 mappers note and the [Stella Programmer's
Guide](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf));
those are source observations, not measurements. The probe accesses used in
tests, including a `BIT` at a hotspot, are model probes of these bus rules and
are not claimed to be hardware-verified. No commercial-title compatibility is
claimed.

E0 has an 8192-byte image, eight 1024-byte banks (shift 10), no RAM and
four windows. Load and reset select 4/5/6 for the first three; the fourth is
fixed at 7 and supplies vectors. Reads and writes at inclusive `$1FE0–$1FE7`,
`$1FE8–$1FEF` and `$1FF0–$1FF7` select A0–A2, including 7, independently
for windows 0, 1 and 2. Addresses fold to 13 bits; neighbors do not switch.
A hotspot read returns the fixed-bank byte and a write drives its supplied byte.
Startup, endpoint and read timing are emulator policies, not hardware measurements.
A refused replacement preserves the entire session and selectors. See the
[board design](cartridge-board-design.md) for sources and control witnesses.

Each SuperChip board shares 128 bytes of cartridge RAM across its banks.
Writes at $1000-$107F store RAM; reads there store and return the previously
driven bus latch. Reads at $1080-$10FF return RAM, and writes there only drive
the bus latch. These addresses fold through 13 bits. A successful load or
replacement clears RAM; reset retains it. This deterministic latch behavior is
an emulator policy, not a claim of measured analog behavior. Cartridge storage
grew by 28672 ROM bytes, 10 selector bytes and 128 RAM bytes (28810 total);
the actual machine allocation also depends on platform layout and alignment.

Refusal postconditions. A refused load (null argument, unknown board, wrong
size) preserves the image, the selected bank or selectors, CPU, RIOT, TIA and the guest
clock, including when the previous session was in a non-initial bank.

## Ownership and operation contract

The opaque `twx_machine` handle owns copied cartridge bytes and its internal
state. Each machine holds up to 32768 bytes of cartridge storage inline
(`TWX_MAX_CARTRIDGE_ROM`) with no allocation after create. Relative to 0.2.0,
per-instance storage grows by 28672 bytes (cartridge storage from 4096 to
32768), plus the 10-byte cartridge state record and 128-byte SuperChip RAM:
28810 bytes in total, printed by the banked cartridge info test. This storage
arithmetic is separate from the actual `sizeof(twx_machine)` allocation,
which is platform-dependent.
The historical 0.3.0 performance measurement used the earlier 28680-byte
storage growth and is retained in [performance evidence](performance.md).
The caller owns every input, result, and output span and may reuse those
objects after a call returns. Profile strings have static process lifetime.
Calls on a single machine handle must be serialized by the caller; separate
machine handles own independent state. The core does not retain caller pointers
or provide internal thread synchronization.

The public record fields and constants are:

- `twx_profile_info`: `id`, `name`, color-clocks-per-CPU-cycle numerator and
  denominator, per-call maximum, board/TIA description, raw-video description,
  frame-observer description, controller topology, and reset-policy text.
- `twx_input`: `joystick_up`, `joystick_down`, `joystick_left`,
  `joystick_right`, `joystick_fire`, `console_reset`, and `console_select`.
  Every accepted advance copies these values together as its input snapshot.
  P0 directions drive active-low SWCHA D7-D4 and P0 fire drives INPT4 bit 7
  while VBLANK D6 latching is disabled. P1 remains disconnected.
  `console_reset` drives active-low SWCHB D0.
  `console_select` drives active-low SWCHB D1.
  These guest switch inputs do not invoke
  `twx_machine_reset`.
- `twx_av_sample`: `color_code`, `video_flags`, `audio_channel_0`, and
  `audio_channel_1`. Video flag bits are `TWX_VIDEO_HBLANK` (`1 << 0`),
  `TWX_VIDEO_VBLANK` (`1 << 1`), and `TWX_VIDEO_VSYNC` (`1 << 2`). Channel
  request bits are `TWX_CAPTURE_VIDEO` (`1`) and `TWX_CAPTURE_AUDIO` (`2`).
- `twx_audio_output_info`: `preclamp_peak`, the running maximum pre-clamp
  magnitude since machine reset, and `preclamp_clip_count`, the running count
  of samples clamped to int16. Both are the persistent format-5 Group B
  counters.
- `twx_output_buffers`: caller-owned `samples`, capacity in color clocks, and
  the requested channel mask.
- `twx_advance_result`: requested clocks, consumed clocks, guest clock after
  the call, stop reason, valid channel mask, samples written, and frame
  boundaries observed during this call.
- `twx_stop_reason`: `TWX_STOP_BUDGET_EXHAUSTED`,
  `TWX_STOP_UNSUPPORTED_EXECUTION`, and reserved `TWX_STOP_GUEST_FAULT`.
- `twx_status`: `TWX_OK`, `TWX_INVALID_ARGUMENT`,
  `TWX_UNSUPPORTED_PROFILE`, `TWX_UNSUPPORTED_CARTRIDGE`,
  `TWX_INVALID_IMAGE_SIZE`, `TWX_NO_CARTRIDGE`, `TWX_ADVANCE_LIMIT`,
  `TWX_OUTPUT_TOO_SMALL`, reserved `TWX_UNSUPPORTED_OUTPUT`, and
  `TWX_OUT_OF_MEMORY`.

| Operation | Successful behavior | Refusal and postcondition |
|---|---|---|
| `twx_profile_get(profile, out)` | Copies the selected profile descriptor; its strings are static. | Null `out` gives `TWX_INVALID_ARGUMENT`; unknown profile gives `TWX_UNSUPPORTED_PROFILE`; output is unchanged. |
| `twx_machine_create(profile, out)` | Allocates a caller-owned opaque handle. | Null `out` gives `TWX_INVALID_ARGUMENT`; unknown profile gives `TWX_UNSUPPORTED_PROFILE`; allocation failure gives `TWX_OUT_OF_MEMORY`; `*out` is unchanged on failure. |
| `twx_machine_destroy(machine)` | Frees a handle; null is accepted. | A non-null handle must not be used after destruction. |
| `twx_cartridge_get_info(id, info)` | Copies the static description of a board (see Cartridge boards). | Null `info` gives `TWX_INVALID_ARGUMENT`; unknown id gives `TWX_UNSUPPORTED_CARTRIDGE`; the record is unchanged. |
| `twx_machine_load_cartridge(machine, board, bytes, size)` | Copies exactly 4096, 2048, 8192, 16384 or 32768 bytes for the board named by id (including F-series, SuperChip and E0 boards in the table above), then begins normal reset-vector boot. The caller may alter or release `bytes` after return. | Null machine/bytes gives `TWX_INVALID_ARGUMENT`; unknown board gives `TWX_UNSUPPORTED_CARTRIDGE`; wrong size gives `TWX_INVALID_IMAGE_SIZE`. A refused load preserves the previous cartridge, selected bank and complete machine session. Accepted replacement allocates nothing after create. |
| `twx_machine_reset(machine)` | Retains the cartridge and applies the deterministic profile reset policy. | Null gives `TWX_INVALID_ARGUMENT`; absent cartridge gives `TWX_NO_CARTRIDGE` and leaves the machine unchanged. |
| `twx_machine_advance(machine, input, budget, output, result)` | Consumes the exact positive budget up to 65,536 clocks, or returns a truthful prefix if guest execution reaches an unsupported opcode. | See the advance rules below. Every refused call preserves machine state, `result`, and caller sample bytes. |
| `twx_machine_read_riot_ram(machine, offset, out, count)` | Copies a read-only range of the 128-byte RIOT RAM without bus side effects. | Null machine, nonzero count with null output, or an out-of-range span gives `TWX_INVALID_ARGUMENT` before copying. A refused read leaves the destination unchanged. Count zero accepts offsets 0–128 and a null output. |
| `twx_machine_audio_read(machine, out, capacity, written, info)` | Copies the mono int16 PCM produced by the most recent advance and reports the two persistent pre-clamp counters; it never advances, resets or allocates. | Null machine, `out` or `written` gives `TWX_INVALID_ARGUMENT`. A capacity below the produced count gives `TWX_OUTPUT_TOO_SMALL` and leaves `out` unchanged. Before any advance the produced count is zero, so the call returns `TWX_OK` with `written = 0`. |
| `twx_diagnostics_init(diagnostics, events, capacity)` | Validates a caller-owned record and event array, clears the ring, records the capacity and sets the ownership canary. | Null record, null events or zero capacity gives `TWX_INVALID_ARGUMENT` and leaves the record unchanged. No core allocation. |
| `twx_machine_set_diagnostics(machine, diagnostics)` | Attaches a caller-owned record to the machine; a null pointer detaches. The machine retains only the pointer and never allocates or copies the ring. | A null machine has no effect. The event array and record must outlive the attachment. |
| `twx_diagnostics_count(diagnostics)` | Returns the retained event count, `min(total appended, capacity)`. | A null record returns zero. |
| `twx_diagnostics_overwrites(diagnostics)` | Returns the number of oldest-event evictions. | A null record returns zero. |
| `twx_diagnostics_sequence(diagnostics)` | Returns the total appended count, saturating at `UINT64_MAX`. | A null record returns zero. |
| `twx_diagnostics_corrupt(diagnostics)` | Returns true when the record is null, already flagged corrupt, or its ownership canary no longer matches the value stored by init. | A null record returns true. |
| `twx_diagnostics_get_event(diagnostics, index, out)` | Copies retained event `index`, where 0 is the oldest retained event. | Null argument, out-of-range index or corrupt record gives `TWX_INVALID_ARGUMENT` and leaves `out` unchanged. |
| `twx_diagnostics_first_fault(diagnostics, out)` | Copies the first-fault record, including its `present` flag, captured once per initialized record (until the caller re-initializes it). | Null argument or corrupt record gives `TWX_INVALID_ARGUMENT` and leaves `out` unchanged. |

## Band-limited int16 audio accessor

`twx_machine_audio_read` is an additive layout-1 accessor for the core-owned
band-limited output stage. It copies the mono int16 PCM produced by the most
recent `twx_machine_advance` call into caller-owned storage; it never advances,
resets or reallocates the stage. The stream is the same integer source both
hosts consume: the SDL3 host scales each sample once with `sample / 32768.0f`
into its float32 device buffer, and the libretro adapter duplicates each sample
into the left and right channels of one interleaved stereo batch. No host
resamples, filters or keeps a second PCM path.

`twx_audio_output_info` carries `preclamp_peak`, the running maximum pre-clamp
magnitude since machine reset, and `preclamp_clip_count`, the running count of
samples whose pre-clamp magnitude exceeded the int16 range. Both are the
persistent format-5 Group B counters; the accessor reports them only after a
successful call, and `info` may be NULL.

A null machine, null `out` or null `written` gives `TWX_INVALID_ARGUMENT`. A
capacity below the produced count gives `TWX_OUTPUT_TOO_SMALL` and leaves the
destination bytes unchanged. Before any advance the produced count is zero, so
the call returns `TWX_OK` with `written = 0`; a zero-count call performs no
advance and no allocation. On success exactly the produced prefix is copied,
`written` receives that count, and bytes after the prefix are unchanged.
`written` must not overlap the destination span. `TWX_API_VERSION` stays `1u`,
so this is a new symbol and record only; existing enumerators and records keep
their layout and numeric values.

## First-fault diagnostics

Diagnostics are an opt-in, append-only layout-1 extension: `twx_diagnostic_domain`,
`twx_diagnostic_cpu_stage`, `twx_diagnostic_event`, `twx_diagnostic_first_fault`
and `twx_diagnostics` are new types, and every existing enumerator keeps its
numeric value. The caller owns a fixed `twx_diagnostic_event` array and a
`twx_diagnostics` record, initializes them with `twx_diagnostics_init` and
attaches the record with `twx_machine_set_diagnostics`. The machine retains only
the pointer and never allocates or copies the ring, so both the event array and
the record must outlive the attachment; `twx_machine_set_diagnostics` with a
null record detaches. The core performs no heap allocation for diagnostics, so
setup, advance and capture allocate nothing.

The ring is append-only and bounded by the caller's capacity. When full it
overwrites the oldest event, increments `twx_diagnostics_overwrites` and keeps a
monotonic `twx_diagnostics_sequence`. `twx_diagnostics_get_event` indexes 0 as
the oldest retained event. When the machine decides to stop on an
unsupported-execution fault it appends one event before it overwrites its stop
bookkeeping, so the recorded stage is the pre-stop
stage. The first-fault record is written exactly once per initialized record
(until the caller re-initializes it) at that same
site; later stops never replace it, and `twx_diagnostics_first_fault` copies it
out with `present` set. For a CPU FETCH-stage fault the recorded PC is the
faulting instruction address (`program_counter - 1`); for every other fault,
including a TIA or audio fault that lands in the FETCH interval, it is the
current program counter. Reset and cartridge replacement never clear core
diagnostics; a
host that wants a fresh session re-initializes its own ring. Diagnostics are
never serialized into any snapshot format, and attaching or detaching them does
not change snapshot bytes or machine output.

A record whose ownership canary was overwritten is reported as corrupt;
`twx_diagnostics_corrupt` returns true, and `get_event` and `first_fault` return
`TWX_INVALID_ARGUMENT` without a partial write instead of reading through it.
`twx_diagnostics_count`, `twx_diagnostics_overwrites` and
`twx_diagnostics_sequence` return zero for a null record.

## Machine snapshots

The snapshot API supports all three profiles and all nine explicitly selected
boards in the [board table](#cartridge-boards): 27 profile/board combinations.
`twx_machine_snapshot_size` reports 692 bytes. Save writes format 8 for NTSC
or format 9 for PAL into caller-owned storage. On refusal it sets a supplied
`written` to zero and leaves destination bytes unchanged. Restore accepts
exact supported formats 1–9 when the timing domain and loaded profile, board,
image extent and SHA-256 digest match. Formats 1–7 cannot encode board IDs 5–8.
It validates the whole candidate before application; refusal leaves live state
and the caller buffer unchanged.

The saved payload captures mutable guest continuation state: CPU microstate,
RIOT RAM/ports/timer, TIA and audio generator phases, the per-channel audio
generator counters and latches, each player's in-flight
new/old graphics latches, both missiles' and the ball's counter/HMOVE state and
new/old enable latches, the fifteen collision latches, the transient HBLANK
comb, the core-owned output-stage resample accumulator, filter history, and
DC-blocker state, the shared last-driven-bus latch, cartridge RAM, selectors, guest clock and
divider, frame-observer state,
and the seven
logical input levels. It does not contain cartridge ROM, pointers or
C padding, test tracing, caller buffers, host clocks, physical keys, SDL
devices, queued audio, or presentation pixels. The exact field order, ranges,
and identity encoding are in the [current wire contract](snapshot-format-v8.md).

Format 2 added captured player graphics latches; format 3 adds missile and
ball counter and pending-motion state; format 4 adds the player new/old
graphics latches, the ball new/old enable latches, the fifteen collision
latches, and the transient HBLANK comb; format 5 adds the per-channel TIA audio
generator state and the core-owned output-stage state; format 6 adds the shared
bus latch at offset 561. Format-1 restores seed
the missing player new latch from GRP and the old latch from the captured
delayed-graphics byte; format-1 and format-2 restores initialize the newer
missile/ball state to reset values;
formats 1-3 restore seed the format-4 fields they do not carry (ball enables
from ENABL, collision mask all clear, comb `68`) by the documented rules; and
formats 1-4 restore seed both format-5 groups at their all-zero reset values.
Formats 1-5 restore seed the bus latch `0xFF`. New saves use format 8 on NTSC and
format 9 on PAL at 692 bytes. See the
[format-1 specification](snapshot-format.md),
[format-2 specification](snapshot-format-v2.md),
[format-3 specification](snapshot-format-v3.md),
[format-4 specification](snapshot-format-v4.md),
[format-5 specification](snapshot-format-v5.md),
[format-6 specification](snapshot-format-v6.md), and
[format-7 specification](snapshot-format-v7.md).

Every release that advertises snapshot format 1 reads valid matching
format-1 states. A stored-state meaning change requires a new format version.
This does not promise the same gameplay across emulator builds,
cross-emulator interchange, migration, or continued support for v1 in every
future release. There is no integrity checksum: none of the nine formats carries a checksum. The cartridge SHA-256 digest binds state to already loaded
content and does not authenticate the snapshot or make its fields trustworthy.

SuperChip boards provide 128 bytes of volatile cartridge RAM. Fresh load and
replacement clear it, reset retains it, and a valid snapshot restores it.
Snapshots preserve machine continuation, not battery-backed game progress;
durable RAM storage needs a separate host and board contract.

For `twx_machine_advance`:

- The machine, `input`, output descriptor, and result must be non-null. Budget
  zero and unknown output-mask bits give `TWX_INVALID_ARGUMENT`. A budget over
  the profile cap, one not representable as `size_t` when captured, or a
  cumulative guest-clock overflow gives `TWX_ADVANCE_LIMIT`. A machine without
  content gives `TWX_NO_CARTRIDGE`.
- Any nonzero supported channel mask needs a non-null sample pointer and
  capacity for the full requested budget; missing storage gives
  `TWX_INVALID_ARGUMENT`, and short capacity gives `TWX_OUTPUT_TOO_SMALL`.
  These checks happen before progress. Audio runs on the same machine timeline
  as video and also advances when it is not captured.
- A zero channel mask accepts null sample storage and zero capacity while
  continuing guest time. It reports no valid channels and zero samples written.
- On accepted capture, capacity is measured in one sample per color clock.
  `samples_written` equals consumed clocks, and only that valid prefix is
  written. Unrequested sample fields are zero. A successful guest stop reports
  `TWX_STOP_BUDGET_EXHAUSTED` and
  consumes the full budget. Unsupported guest execution reports
  `TWX_STOP_UNSUPPORTED_EXECUTION` with a truthful partial prefix and a
  `TWX_OK` status. `TWX_STOP_GUEST_FAULT` is reserved in the result type and is
  not currently emitted by the selected implementation.
- The result reports requested and consumed clocks, absolute guest clock after
  the call, stop reason, valid channel mask, sample count, and the number of
  observer frame boundaries seen during this call.

These ownership and refusal claims are exercised by the core lifecycle tests
and again through the relocated installed consumer. Fixture inputs, their
independent expected values, rebuild identity, and local rights boundary are
indexed in [`tests/fixtures/PROVENANCE.md`](../tests/fixtures/PROVENANCE.md).
