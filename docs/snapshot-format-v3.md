# Native snapshot format 3 (legacy)

Format 3 is the 386-byte fixed-width, little-endian encoding of one loaded
`twentysixhundo` machine. A format-3 save is exactly **386 bytes**: a 64-byte
header and a 322-byte payload. The record contains no C object representation,
padding, host pointers, presentation buffers, or file-system data. Current
saves use format 6 at 562 bytes; this page preserves the format-3 wire contract
and decoder compatibility details. See the
[format-6 specification](snapshot-format-v6.md).

## Compatibility and identity

Format 3 retains all format-1 and format-2 fields at their existing offsets
and appends the phase and pending HMOVE state for both missiles and the ball.
The cartridge identity remains the profile ID, board ID, exact image extent,
and SHA-256 digest in the header. Restore requires a loaded target with the
same identity tuple. The digest binds state to already loaded content; it does
not authenticate the snapshot or make its fields trustworthy.

Current saves use format 6 at 562 bytes. The decoder accepts valid exact
records of
372 bytes (format 1), 374 bytes (format 2), 386 bytes (format 3), 393 bytes
(format 4), 561 bytes (format 5), and 562 bytes (format 6). Every release that advertises a format continues to read valid
matching records for that format. Format-1 and format-2 records lack the new
object state; restoring them initializes missile and ball counters and HMOVE
state to reset values. Formats 1, 2, and 3 also seed the format-4 fields they do
not carry; format 4 now serializes the player new/old latches, the ball enable
pair, the collision mask, and the transient comb, retiring the Phase 20-22
transitional limitation. Format 1 is specified in
[snapshot-format.md](snapshot-format.md), format 2 is preserved in
[snapshot-format-v2.md](snapshot-format-v2.md), format 4 is specified in
[snapshot-format-v4.md](snapshot-format-v4.md), format 5 is specified in
[snapshot-format-v5.md](snapshot-format-v5.md), and format 6 is specified in
[snapshot-format-v6.md](snapshot-format-v6.md).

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
`(2, 374)`, `(3, 386)`, `(4, 393)`, `(5, 561)`, or `(6, 562)`, checks the corresponding payload length,
and validates the complete candidate before applying any live state. Format-3
object phases, motion counts, delays, and direction booleans must be in range;
the diagnostic profile requires reset object state.

Malformed framing, unsupported versions, invalid fields, or wrong cartridge
identity refuse the restore without changing live machine state. A format-3
record contains version `3`, payload extent `322`, and the format-1/2 fields
plus the twelve appended object bytes; current saves use version `6` as
specified in the [format-6 specification](snapshot-format-v6.md).

## Phase 20 transitional seeding

The Phase 20 live-object model adds a new graphics latch and an old display
latch per player and a new/old enable pair for the ball, but this record keeps
the version-3 wire size at exactly 386 bytes and does not add fields. Formats
1-3 restore deterministically seed the new/old latches from the stored
delayed-graphics/latch byte, the GRP register and the ENABL register, and the
restored ball pixel remains observable. The new latch state is not serialized in
format 3 and is seeded by the rules above; format 4 now serializes the new/old
latch state along with the collision latches, so the format-3 transitional
limitation is retired.

## Phase 21 counter/reset/HMOVE behavior

Phase 21 models the documented four-phase object counter, the measured
RESP/RESM/RESBL reset offsets, the early-HMOVE comb with its signed HMxx
displacement, and HMCLR. These change how the existing phase and motion fields
are driven but add no wire fields: the version-3 record stays exactly 386 bytes.
The transient comb (`tia_hblank_clocks`) is an in-memory value reset to 68 on
restore and is not serialized in format 3. Format 4 now serializes that new
mutable state, including the transient comb and the live new-latch state, so the
format-3 transitional limitation is retired.

## Phase 22 priority and collision behavior

Phase 22 implements the normal, PFP and score priority tiers and all fifteen
per-color-clock collision latches with CXCLR-only clearing. These change the
composed color and drive fifteen in-memory latch bits but add no wire fields:
`format 3` does not serialize the collision latches, and the version-3 record
stays exactly **386 bytes**. Formats 1-3 decode deterministically seed them to zero
(all clear), while a format-4 record round-trips the live mask exactly.
Format 4 now serializes the collision latches along with the other new mutable
state, so the format-3 transitional limitation is retired.

