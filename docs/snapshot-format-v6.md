# Native snapshot format 6

**Historical specification.** The descriptions below record the contract when
this format was current. For the current writer and all accepted version rows,
see the [current snapshot contract](snapshot-format.md#current-formats-and-historical-records).

Format 6 is the current fixed-width, little-endian encoding of one loaded
`twentysixhundo` machine. New saves are exactly **562 bytes**: a 64-byte header
and a 498-byte payload. The record contains no C object representation,
padding, host pointers, presentation buffers, or file-system data.

## Compatibility and identity

Format 6 retains bytes 0–560 in their format-5 layout and meaning verbatim,
including the per-channel TIA audio-generator group at offsets 393–404 and the
core-owned output-stage group at offsets 405–560. The header layout, the
identity tuple (profile ID, board ID, exact image extent, and SHA-256 digest),
and every earlier field meaning are unchanged. Restore requires a loaded target
with the same identity tuple. The digest binds state to already loaded content;
it does not authenticate the snapshot or make its fields trustworthy.

The encoder writes only format 6. The decoder accepts valid exact records of
372 bytes (format 1), 374 bytes (format 2), 386 bytes (format 3), 393 bytes
(format 4), 561 bytes (format 5), and 562 bytes (format 6). Every release that
advertises a format continues to read valid matching records for that format.
Formats 1–5 lack the appended bus latch; restoring them seeds the latch by the
rules below. Format 1 is specified in [snapshot-format.md](snapshot-format.md),
format 2 in [snapshot-format-v2.md](snapshot-format-v2.md), format 3 in
[snapshot-format-v3.md](snapshot-format-v3.md), format 4 in
[snapshot-format-v4.md](snapshot-format-v4.md), and format 5 in
[snapshot-format-v5.md](snapshot-format-v5.md).

Neither format promises cross-emulator interchange, state migration, equal
gameplay across emulator builds, or continued support in every future release.

## Header and payload

Bytes 0–63 retain the earlier header layout. The 16-bit little-endian version
at offset 8 is `6`; the header size at offset 10 is `64`; and the 32-bit
little-endian payload extent at offset 28 is `498`. All other header fields
retain their earlier meaning and validation rules.

Payload bytes 0–496 (absolute offsets 64–560) retain the exact format-5 fields
and order. Format 6 appends one named byte:

| Absolute offset | Width | Field | Domain | Reset | Populated by |
| ---: | ---: | --- | --- | ---: | --- |
| 561 | 1 | Shared bus latch (`bus_latch`) | `0`–`255` (any byte) | `0xFF` | Core bus model |

The latch is the last value the guest placed on the data bus: a read stores the
value the access returns, and a write stores the written value. It is the
continuation state behind the deterministic open-bus read model. Every byte
`0`–`255` is encoder-reachable, so there is no domain validation beyond the
one-byte width. The payload ends at byte 561 with no padding, pointer, or
reserved tail; every byte is a named field.

The latch is deterministic last-driven-bus policy, not a silicon measurement:
the real 2600 data bus is open or floating at an undriven bit, so the value
depends on prior bus activity and on console and board variance. WSYNC-halted
cycles that skip repeated reads remain outside the latch model, so a snapshot
cut taken mid-hold does not capture a skipped access.

## Legacy seeding

Formats 1–5 do not serialize the bus latch. Restoring them seeds `0xFF`, the
deterministic reset value, so the first unmodeled read after a legacy restore
returns `0xFF` exactly as before this format existed. A legacy restore cannot recover a pre-save latch: the older wires carry no
latch byte, so the seed is
the only value they can produce. This is a documented limit of the earlier
formats, not a decoder bug.
The seed is observable through a subsequent format-6 encode, which writes
`0xFF` at offset 561. A format-6 record instead applies its stored byte, so
re-reading an unmodeled address after a format-6 restore is idempotent.

## Validation and refusal behavior

The decoder requires exactly one of the version/extent pairs `(1, 372)`,
`(2, 374)`, `(3, 386)`, `(4, 393)`, `(5, 561)`, or `(6, 562)`, checks the
corresponding payload length (`308`, `310`, `322`, `329`, `497`, or `498`),
and validates the complete candidate before applying any live state. The header
size is `64`, the reserved bytes are zero, and the magic is ASCII `TWXSTATE`. A
version/extent mismatch is malformed; an unknown version is unsupported. A
version-6 record at any other extent is `TWX_INVALID_SNAPSHOT`; an unknown
version is `TWX_UNSUPPORTED_SNAPSHOT_VERSION`.

Malformed framing, unsupported versions, wrong extents or payload lengths,
invalid fields, or wrong cartridge identity refuse the restore without changing
live machine state or the caller's buffer. New saves always contain version
`6`, payload extent `498`, and the appended bus latch.

## Native API and adapter compatibility

`twx_machine_snapshot_size`, the save capacity and the written count all report
`562`. `retro_serialize_size` follows the native size (0 before content loads
and `562` after). `retro_serialize` still requires a buffer of at least `562`
bytes and writes exactly `562`. `retro_unserialize` accepts every extent the
native decoder accepts, so a format-1 through format-5 savestate restores and
re-saves as format 6. The SDL3 host accepts `372`, `374`, `386`, `393`, `561`
and `562` on resume and re-saves as format 6.
