# Native snapshot format 3

Format 3 is the current fixed-width, little-endian encoding of one loaded
`twentysixhundo` machine. New saves are exactly **386 bytes**: a 64-byte header
and a 322-byte payload. The record contains no C object representation,
padding, host pointers, presentation buffers, or file-system data.

## Compatibility and identity

Format 3 retains all format-1 and format-2 fields at their existing offsets
and appends the phase and pending HMOVE state for both missiles and the ball.
The cartridge identity remains the profile ID, board ID, exact image extent,
and SHA-256 digest in the header. Restore requires a loaded target with the
same identity tuple. The digest binds state to already loaded content; it does
not authenticate the snapshot or make its fields trustworthy.

The encoder writes only format 3. The decoder accepts valid exact records of
372 bytes (format 1), 374 bytes (format 2), and 386 bytes (format 3). Every
release that advertises a format continues to read valid matching records for
that format. Format-1 and format-2 records lack the new object state; restoring
them initializes missile and ball counters and HMOVE state to reset values.
Format 1 is specified in [snapshot-format.md](snapshot-format.md), and format
2 is preserved in [snapshot-format-v2.md](snapshot-format-v2.md).

Neither format promises cross-emulator interchange, state migration, equal
gameplay across emulator builds, or continued support in every future release.

## Header and payload

Bytes 0–63 retain the earlier header layout. The 16-bit little-endian version
at offset 8 is `3`; the header size at offset 10 is `64`; and the 32-bit
little-endian payload extent at offset 28 is `322`. All other header fields
retain their earlier meaning and validation rules.

Payload bytes 0–309 (absolute offsets 64–373) retain the exact format-2 fields
and order. Format 3 appends:

| Absolute offset | Width | Field |
| ---: | ---: | --- |
| 374 | 1 | Missile 0 visible counter phase, 0–159 |
| 375 | 1 | Missile 0 pending HMOVE steps, 0–8 |
| 376 | 1 | Missile 0 HMOVE clock delay, 0–3 |
| 377 | 1 | Missile 0 HMOVE direction, canonical boolean |
| 378 | 1 | Missile 1 visible counter phase, 0–159 |
| 379 | 1 | Missile 1 pending HMOVE steps, 0–8 |
| 380 | 1 | Missile 1 HMOVE clock delay, 0–3 |
| 381 | 1 | Missile 1 HMOVE direction, canonical boolean |
| 382 | 1 | Ball visible counter phase, 0–159 |
| 383 | 1 | Ball pending HMOVE steps, 0–8 |
| 384 | 1 | Ball HMOVE clock delay, 0–3 |
| 385 | 1 | Ball HMOVE direction, canonical boolean |

The payload ends at byte 385; no trailing bytes are accepted. These fields
preserve the visible object counters and an in-progress motion operation across
a mid-scanline save/restore. The object enable, width, color, and motion
register values remain in the existing TIA register block.

## Validation and refusal behavior

The decoder requires exactly one of the version/extent pairs `(1, 372)`,
`(2, 374)`, or `(3, 386)`, checks the corresponding payload length, and
validates the complete candidate before applying any live state. Format-3
object phases, motion counts, delays, and direction booleans must be in range;
the diagnostic profile requires reset object state.

Malformed framing, unsupported versions, invalid fields, or wrong cartridge
identity refuse the restore without changing live machine state. New saves
always contain version `3`, payload extent `322`, and all twelve object-state
bytes.

## Phase 20 transitional seeding

The Phase 20 live-object model adds a new graphics latch and an old display
latch per player and a new/old enable pair for the ball, but this record keeps
the version-3 wire size at exactly 386 bytes and does not add fields. Formats
1-3 restore deterministically seed the new/old latches from the stored
delayed-graphics/latch byte, the GRP register and the ENABL register, and the
restored ball pixel remains observable. The new latch state is not serialized
until `format 4` in Phase 23, which also owns the collision latches; this is an
explicit transitional limitation rather than a silent gap.

## Phase 21 counter/reset/HMOVE behavior

Phase 21 models the documented four-phase object counter, the measured
RESP/RESM/RESBL reset offsets, the early-HMOVE comb with its signed HMxx
displacement, and HMCLR. These change how the existing phase and motion fields
are driven but add no wire fields: the version-3 record stays exactly 386 bytes.
The transient comb (`tia_hblank_clocks`) is an in-memory value reset to 68 on
restore and is not serialized. `format 4` in Phase 23 owns the new mutable
state, including the transient comb and the live new-latch state; this is an
explicit transitional limitation rather than a silent gap.

