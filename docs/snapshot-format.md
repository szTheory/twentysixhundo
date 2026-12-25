# Native snapshot wire contract

## Current formats and historical records

The detailed current reference is [formats 8 and 9](snapshot-format-v8.md).

The core writes format 8 for NTSC Diagnostic and NTSC Color and format 9 for
PAL Color, for every one of the nine [cartridge boards](cartridge-board-design.md).
Each of the 27 board/profile combinations produces exactly 692 bytes: a
64-byte header and a 628-byte payload. Integers are little-endian. The magic is
`TWXSTATE`; header fields at offsets 8, 10, 12, 16, 20, 24, 28 and 32 are
respectively version (u16), header extent (u16), zero reserved (u32), profile
wire (u32), board wire (u32), exact image extent (u32), payload extent (u32),
and SHA-256 of the loaded image (32 bytes). The profile, board, extent and
digest identify the target, not authenticate the record.

| Version and extent | Payload | Accepted profile wires | Accepted board wires |
|---|---:|---|---|
| (1,372) | 308 | 0, 1, 2 | 0–4 |
| (2,374) | 310 | 0, 1, 2 | 0–4 |
| (3,386) | 322 | 0, 1, 2 | 0–4 |
| (4,393) | 329 | 0, 1, 2 | 0–4 |
| (5,561) | 497 | 0, 1, 2 | 0–4 |
| (6,562) | 498 | 0, 1 | 0–4 |
| (7,562) | 498 | 2 | 0–4 |
| (8,692) | 628 | 0, 1 | 0–8 |
| (9,692) | 628 | 2 | 0–8 |

Profile wires 0, 1 and 2 are NTSC Diagnostic, NTSC Color and PAL Color.
Board wires 0–8 are 4K, 2K, F8, F6, F4, F8SC, F6SC, F4SC and E0;
the [board table](native-api.md#cartridge-boards) gives their exact image
extents. Formats 1–7 cannot represent the four newer board identities.

Formats 8/9 retain the field layout through offset 561, with the header's
version and length updated. At offset 371 the byte is selector 0: the active
bank for 4K, 2K, F8/F6/F4 and SuperChip boards, or E0's first 1 KiB window.
Offsets 562–689 contain 128 cartridge RAM bytes, zero for every non-RAM board;
offsets 690–691 hold E0 selectors 1 and 2 and must be zero for other boards.
All selectors must be below the board's bank count. E0's fourth window remains
fixed at bank 7. No padding or trailing bytes are accepted.

The decoder first checks caller extent and magic, then version (an unknown
version at an accepted extent is `TWX_UNSUPPORTED_SNAPSHOT_VERSION`), matching
version/extent and framing. It validates profile and board wires, rejects new
board wires on legacy formats, checks the version/profile domain and board
availability, then compares the loaded identity. Only then does it decode and
validate all candidate fields before applying the complete state atomically.
Malformed representation is `TWX_INVALID_SNAPSHOT`; a valid identity for a
different loaded target is `TWX_SNAPSHOT_MISMATCH`. Refusal preserves live
state and caller bytes. Public argument and missing-content checks apply before
the decoder.

The historical field tables below document format 1. Additional fields and
legacy seeding are documented in [format 2](snapshot-format-v2.md),
[format 3](snapshot-format-v3.md), [format 4](snapshot-format-v4.md),
[format 5](snapshot-format-v5.md), [format 6](snapshot-format-v6.md), and
[format 7](snapshot-format-v7.md). Their historical statements describe those
formats at introduction, not the current writer.

## Format 1 (historical)

Format 1 is a fixed-width, little-endian encoding of the mutable state of one
loaded `twentysixhundo` machine. Its extent is exactly **372 bytes**: a 64-byte
header followed by a 308-byte payload. It contains no C object representation,
padding, host pointers, presentation buffers, or file-system data.

## Compatibility and identity

The identity tuple is the profile ID, cartridge board ID, exact image extent,
and SHA-256 digest stored in the header. Restore requires a loaded target with
the same tuple. The digest is SHA-256 of the exact cartridge bytes accepted at
load time. It binds state to already loaded content; it does not authenticate
the snapshot or make its fields trustworthy.

Every release that advertises format 1 reads valid format-1 snapshots for a
matching identity tuple. A change to the wire layout or to the meaning of a
stored field that would make old format-1 bytes incompatible requires a new
format version. This reader promise does not guarantee identical gameplay
across emulator builds, define cross-emulator interchange, or require a later
release to continue advertising format 1. There is no migration between
versions.

Format 1 has **no checksum**. The cartridge digest covers cartridge content,
not the payload. Snapshot bytes remain untrusted input and every restored field
is validated before application.

## Header

Multi-byte integers use little-endian byte order. Reserved bytes must be zero.

| Absolute offset | Width | Field | Format-1 value |
| ---: | ---: | --- | --- |
| 0 | 8 | Magic | ASCII `TWXSTATE` |
| 8 | 2 | Format version | `1` |
| 10 | 2 | Header extent | `64` |
| 12 | 4 | Reserved | `0` |
| 16 | 4 | Profile ID | Explicit mapping below |
| 20 | 4 | Cartridge board ID | Explicit mapping below |
| 24 | 4 | Exact cartridge image extent | Bytes accepted for the board |
| 28 | 4 | Payload extent | `308` |
| 32 | 32 | Cartridge SHA-256 | Digest of exact loaded image bytes |

### Profile IDs

| Wire ID | Profile |
| ---: | --- |
| 0 | `TWX_PROFILE_NTSC_DIAGNOSTIC` |
| 1 | `TWX_PROFILE_NTSC_COLOR` |

### Cartridge board IDs

| Wire ID | Board | Exact image extent | Bank count |
| ---: | --- | ---: | ---: |
| 0 | `TWX_CART_UNBANKED_4K` | 4,096 bytes | 1 |
| 1 | `TWX_CART_UNBANKED_2K` | 2,048 bytes | 1 |
| 2 | `TWX_CART_BANKED_F8_8K` | 8,192 bytes | 2 |
| 3 | `TWX_CART_BANKED_F6_16K` | 16,384 bytes | 4 |
| 4 | `TWX_CART_BANKED_F4_32K` | 32,768 bytes | 8 |

These values are explicit wire mappings, not enum casts. Unknown profile or
board IDs are malformed. A known ID that differs from the loaded target is an
identity mismatch.

## Payload fields

The table gives absolute offsets, including the 64-byte header. A `u16`,
`u32`, or `u64` field is an unsigned little-endian integer. A `bool` is exactly
one byte and accepts only `0` or `1`. Arrays are serialized in ascending index
order. Each audio channel and player is complete before the next record.

| Absolute offset | Width | Field |
| ---: | ---: | --- |
| 64 | 128 | RIOT RAM `[0..127]` |
| 192 | 1 | RIOT Port A output latch |
| 193 | 1 | RIOT Port A data direction |
| 194 | 1 | RIOT Port B output latch |
| 195 | 1 | RIOT Port B data direction |
| 196 | 1 | RIOT timer value |
| 197 | 2 | RIOT timer prescale |
| 199 | 2 | RIOT timer phase |
| 201 | 1 | RIOT timer running (`bool`) |
| 202 | 1 | RIOT timer interrupt flag (`bool`) |
| 203 | 1 | RIOT timer underflow-this-tick (`bool`) |
| 204 | 64 | Raw TIA registers `[0..63]` |
| 268 | 1 | Audio 0 pending control |
| 269 | 1 | Audio 0 pending frequency |
| 270 | 1 | Audio 0 pending volume |
| 271 | 1 | Audio 0 effective control |
| 272 | 1 | Audio 0 effective frequency |
| 273 | 1 | Audio 0 effective volume |
| 274 | 1 | Audio 0 divider |
| 275 | 2 | Audio 0 poly4 state |
| 277 | 2 | Audio 0 poly9 state |
| 279 | 1 | Audio 0 waveform (`bool`) |
| 280 | 1 | Audio 1 pending control |
| 281 | 1 | Audio 1 pending frequency |
| 282 | 1 | Audio 1 pending volume |
| 283 | 1 | Audio 1 effective control |
| 284 | 1 | Audio 1 effective frequency |
| 285 | 1 | Audio 1 effective volume |
| 286 | 1 | Audio 1 divider |
| 287 | 2 | Audio 1 poly4 state |
| 289 | 2 | Audio 1 poly9 state |
| 291 | 1 | Audio 1 waveform (`bool`) |
| 292 | 1 | Player 0 phase |
| 293 | 1 | Player 0 delayed graphics |
| 294 | 1 | Player 0 motion remaining |
| 295 | 1 | Player 0 motion delay |
| 296 | 1 | Player 0 motion direction (`bool`) |
| 297 | 1 | Player 1 phase |
| 298 | 1 | Player 1 delayed graphics |
| 299 | 1 | Player 1 motion remaining |
| 300 | 1 | Player 1 motion delay |
| 301 | 1 | Player 1 motion direction (`bool`) |
| 302 | 1 | TIA audio reference phase |
| 303 | 1 | CPU accumulator |
| 304 | 1 | CPU X register |
| 305 | 1 | CPU Y register |
| 306 | 1 | CPU status |
| 307 | 1 | CPU stack pointer |
| 308 | 2 | CPU program counter |
| 310 | 1 | CPU stage |
| 311 | 1 | CPU reset phase |
| 312 | 1 | CPU opcode |
| 313 | 1 | CPU micro-operation |
| 314 | 1 | CPU operand low byte |
| 315 | 1 | CPU data latch |
| 316 | 2 | CPU address latch |
| 318 | 2 | CPU base address |
| 320 | 2 | CPU provisional address |
| 322 | 1 | CPU page-crossed (`bool`) |
| 323 | 2 | CPU branch target |
| 325 | 1 | CPU branch page-crossed (`bool`) |
| 326 | 8 | CPU cycle count (`u64`) |
| 334 | 8 | Guest color clock (`u64`) |
| 342 | 1 | CPU divider phase |
| 343 | 2 | Horizontal clock |
| 345 | 1 | TIA WSYNC wait (`bool`) |
| 346 | 8 | Observed frame boundaries (`u64`) |
| 354 | 4 | Diagnostic complete VSYNC lines (`u32`) |
| 358 | 4 | Color VSYNC line starts (`u32`) |
| 362 | 1 | Whole-line-high VSYNC latch (`bool`) |
| 363 | 1 | Unsupported execution latch (`bool`) |
| 364 | 1 | Joystick up (`bool`) |
| 365 | 1 | Joystick down (`bool`) |
| 366 | 1 | Joystick left (`bool`) |
| 367 | 1 | Joystick right (`bool`) |
| 368 | 1 | Joystick fire (`bool`) |
| 369 | 1 | Console reset (`bool`) |
| 370 | 1 | Console select (`bool`) |
| 371 | 1 | Active cartridge bank |

The CPU stage wire values are `RESET=0`, `FETCH=1`, `EXECUTE=2`, and
`STOPPED=3`. The payload ends at byte 371; no trailing bytes are accepted.

## Validation rules

Validation applies to the complete candidate before any live state changes.
The current decoder applies the framing and identity order above before field
validation. The rules below document the original format-1 domains; later
format-specific additions and timing domains are described in their linked
references. Any refusal leaves the target machine unchanged.

### RIOT timer

RAM, port latches, and direction registers accept all byte values. A stopped
timer has value, prescale, phase, interrupt flag, and underflow flag all zero.
A running timer has prescale `1`, `8`, `64`, or `1024` and phase in
`1..prescale`. An interrupt flag requires prescale `1`. The underflow flag
requires interrupt set, timer value `255`, and phase `1`.

### TIA and audio

Raw TIA registers and delayed graphics accept all byte values. Pending audio
control, frequency, and volume equal the corresponding register masks:

| Register | Mask |
| --- | ---: |
| `AUDC0` / `AUDC1` | `0x0f` |
| `AUDF0` / `AUDF1` | `0x1f` |
| `AUDV0` / `AUDV1` | `0x0f` |

Control and volume are in `0..15`; frequency and divider are in `0..31`;
poly4 is in `1..15`; poly9 is in `1..511`. The divider may exceed a newly
pending frequency. Diagnostic-profile players retain their reset values:
phase, delayed graphics, motion count, motion delay, and direction are all
zero. Each Diagnostic audio channel retains poly4 state `15` and poly9 state
`511`. Color-profile player phase is `0..159`, motion remaining is `0..8`, and
motion delay is `0..3`; a completed move can retain delay `3`.

Effective audio mode 0 is supported only with volume 0. Mode 4 is supported in
both profiles. Color additionally supports modes 1 and 8. Pending unsupported
settings are valid before the next audio reference edge. If an unsupported
effective setting stops execution, the stop is at a positive 114-color-clock
edge, reference phase is 0, CPU divider phase is 2, CPU cycle count is
`guest_clock / 3 - 1`, the CPU is not in `STOPPED`, and both effective channel
tuples equal their pending tuples. At least one effective tuple must be
unsupported. The subtraction is used only when guest clock is positive.

### CPU, scheduler, and observers

CPU status bit 5 is set and bit 4 is clear. During RESET, reset phase is `0..6`,
micro-operation is 0, and CPU cycle count equals reset phase. FETCH and STOPPED
use reset phase 7 and micro-operation 0. STOPPED requires an unsupported opcode
and the unsupported-execution latch. EXECUTE requires a supported production
opcode and a micro-operation within the selected instruction's production
cycle range: implied, accumulator, and immediate operations use micro-operation
0; branches use `0..2`; absolute JMP uses `0..1`; indirect JMP uses `0..3`;
PHA/PHP use `0..1`; PLA/PLP use `0..2`; JSR/RTS/RTI use `0..4`; BRK uses
`0..5`; memory forms use the production address-cycle count, with two more
steps for read-modify-write instructions. Branch latches, indexed and
zero-page addresses, and page-cross flags are checked while those values are
live. Stale latches and full-width register, PC, or address values are
otherwise retained.

Horizontal clock is `0..227` and equals `guest_clock % 228`. Audio reference
phase is `0..113` and equals `guest_clock % 114`. CPU divider phase is `0..2`.
In normal execution and CPU-stop states it equals `guest_clock % 3`, and CPU
cycle count equals `guest_clock / 3`. The frame-boundary count cannot exceed
`guest_clock / 456`. Diagnostic complete-line count and Color line-start count
are each at most 3, and the inactive profile's counter is zero. VSYNC register,
line latch, and counters are not required to be equal: a CPU TIA write happens
after the TIA observer tick and can leave a valid snapshot at an edge between
those observations.

### Input and cartridge bank

All 128 combinations of the seven logical inputs are valid. The bank index is
less than the loaded board's bank count. Its derived window offset is
`bank * 4096`; the mapped extent is `min(image_extent, 4096)` and must fit within
the already loaded image. The ROM, board constants, address mask, cached
digest, and tracing state remain owned by the loaded target and are not restored
from the snapshot.

## Excluded data and persistence boundary

The payload excludes cartridge ROM bytes, derived board metadata, C structure
padding, test traces, caller buffers, audio/video output samples, physical
devices, host clocks, display state, file handles, and other host presentation
state. It captures logical input sampled by the machine. Restoring a snapshot
does not read or write a file; the caller owns the versioned record buffer and
any file workflow remains outside the core.

Snapshots describe volatile emulator state. They are not durable cartridge RAM
or battery-backed storage. Format 1 carries no cartridge RAM and does not add durable persistence, authentication,
rewind, rollback, or content migration.

The native API's ownership, refusal, and installed-consumer contracts are in
[`native-api.md`](native-api.md); file selection and durable host storage remain
outside the core.
