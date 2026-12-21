# Native snapshot format 2 (legacy)

Format 2 is the 374-byte fixed-width, little-endian encoding that added TIA
player graphics latches. Current saves use format 6 at 562 bytes; this page
preserves the format-2 wire contract and decoder compatibility details. See the
[format-6 specification](snapshot-format-v6.md).

## Compatibility and identity

Format 2 keeps the format-1 header and payload fields at their existing
offsets, changes the wire version to `2`, and appends two TIA graphics-latch
bytes. The cartridge identity remains the profile ID, board ID, exact image
extent, and SHA-256 digest in the header. Restore requires a loaded target with
the same identity tuple. The digest binds state to already loaded content; it
does not authenticate the snapshot or make its fields trustworthy.

The current encoder writes format 6. The decoder continues to accept valid
exact 372-byte format-1, 374-byte format-2, 386-byte format-3, 393-byte
format-4, 561-byte format-5, and 562-byte format-6 records.
Format 1 is specified in [snapshot-format.md](snapshot-format.md); every
release that advertises either legacy format must keep reading valid matching
records. A format-1 record does not contain the in-flight player graphics
latches added to format 2. When format 1 is restored, the new latch is
initialized from GRP and the old latch from the format-1 delayed-graphics byte.

Neither format has a checksum. Neither promises cross-emulator interchange,
state migration, equal gameplay across emulator builds, or continued format-1
support in every future release.

## Header and payload

Bytes 0–63 retain the format-1 header layout. The 16-bit little-endian version
at offset 8 is `2`; the 16-bit header size at offset 10 is `64`; the 32-bit
little-endian payload extent at offset 28 is `310`. All other header fields
retain their format-1 meaning and validation rules.

Payload bytes 0–307 (absolute offsets 64–371) retain the exact format-1 fields
and order documented in [snapshot-format.md](snapshot-format.md). Format 2
appends:

| Absolute offset | Width | Field |
| ---: | ---: | --- |
| 372 | 1 | TIA player 0 graphics value captured at its current object start |
| 373 | 1 | TIA player 1 graphics value captured at its current object start |

The payload ends at byte 373; no trailing bytes are accepted. These values
preserve a player's already captured graphics across a mid-object snapshot
even if its live GRP or VDEL source register changes afterward.

## Validation and refusal behavior

The decoder requires a version/extent pair of exactly `(1, 372)`, `(2, 374)`,
`(3, 386)`, `(4, 393)`, `(5, 561)`, or `(6, 562)`, checks the matching payload length, and validates the
complete candidate before applying any live state. The original format-1 boolean,
domain, cross-field, and identity checks continue to apply. Format-2 latch
bytes accept all byte values, matching the corresponding TIA graphics sources.

Malformed framing, unsupported versions, invalid fields, or wrong cartridge
identity refuse the restore without changing live machine state. Format-2
records contain version `2`, payload extent `310`, and both appended latch
bytes. Format 3 is specified separately.
