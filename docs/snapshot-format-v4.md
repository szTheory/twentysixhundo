# Native snapshot format 4 (legacy)

Format 4 is the previous fixed-width, little-endian encoding of one loaded
`twentysixhundo` machine. A format-4 record is exactly **393 bytes**: a 64-byte
header and a 329-byte payload. The record contains no C object representation,
padding, host pointers, presentation buffers, or file-system data. Current
saves use format 6 at 562 bytes; this page preserves the format-4 wire contract
and decoder compatibility details. See the
[format-6 specification](snapshot-format-v6.md).

## Compatibility and identity

Format 4 retains every format-3 field at its existing offset and appends the
mutable TIA state introduced after format 3: the player new/old graphics
latches, the ball new/old enable latches, the fifteen collision latches, and the
transient HBLANK comb length. The header layout, the identity tuple (profile ID,
board ID, exact image extent, and SHA-256 digest), and every earlier field
meaning are unchanged. Restore requires a loaded target with the same identity
tuple. The digest binds state to already loaded content; it does not
authenticate the snapshot or make its fields trustworthy.

Format 4 records were written by earlier releases; the current encoder writes
only format 6. The decoder accepts valid exact records of
372 bytes (format 1), 374 bytes (format 2), 386 bytes (format 3), 393 bytes
(format 4), 561 bytes (format 5), and 562 bytes (format 6). Every release that advertises a format continues to read valid
matching records for that format. Formats 1, 2, and 3 lack one or more of the
appended fields; restoring them seeds the missing state by the rules below.
Format 1 is specified in [snapshot-format.md](snapshot-format.md), format 2 in
[snapshot-format-v2.md](snapshot-format-v2.md), and format 3 in
[snapshot-format-v3.md](snapshot-format-v3.md).

Neither format promises cross-emulator interchange, state migration, equal
gameplay across emulator builds, or continued support in every future release.

## Header and payload

Bytes 0–63 retain the earlier header layout. The 16-bit little-endian version
at offset 8 is `4`; the header size at offset 10 is `64`; and the 32-bit
little-endian payload extent at offset 28 is `329`. All other header fields
retain their earlier meaning and validation rules.

Payload bytes 0–321 (absolute offsets 64–385) retain the exact format-3 fields
and order. Format 4 appends seven bytes:

| Absolute offset | Width | Field | Domain |
| ---: | ---: | --- | --- |
| 386 | 1 | Player 0 new graphics latch | Diagnostic: exactly `0`; Color: GRP0 (`$1B`) |
| 387 | 1 | Player 1 new graphics latch | Diagnostic: exactly `0`; Color: GRP1 (`$1C`) |
| 388 | 1 | Ball new enable latch | Diagnostic: any byte; Color: ENABL (`$1F`); bit 1 (`0x02`) enables the ball |
| 389 | 1 | Ball old enable latch | any byte; bit 1 (`0x02`) enables the ball |
| 390 | 2 | Collision mask, little-endian `u16` | Diagnostic: exactly `0`; Color: subset of `0x7fff`; bit 15 reserved-zero |
| 392 | 1 | HBLANK comb length (`tia_hblank_clocks`) | Diagnostic: exactly `68`; Color: exactly `68` or `76` |

The payload ends at byte 392; no trailing bytes are accepted. The ball old-enable
field and the Diagnostic ball new-enable field store the raw `ENABL` byte
verbatim; only bit 1 (`0x02`) gates the ball. On the Color profile each player
new-graphics latch must equal its GRP register (`$1B`/`$1C`) and the ball
new-enable latch must equal ENABL (`$1F`): `twx_tia_write` updates each latch and
its raw register atomically in the same call. The collision mask
carries the fifteen per-color-clock collision latches in their frozen
player/missile/ball-versus-playfield/ball pair order; bit 15 is reserved and must
be zero. The comb field is the transient distance between the HBLANK start and
the first visible pixel, `68` at rest and `76` while an early-HMOVE comb is
active; serializing it makes a mid-line restore exact. Power-on collision state
is policy (all clear); format 4 round-trips a live mask exactly.

## Legacy seeding

Formats 1–3 seed the fields they do not serialize, then behave identically to a
format-4 restore for the shared prefix. All seeded values are documented and
observable through a subsequent format-4 encode.

| Field | Format 1 (372) | Format 2 (374) | Format 3 (386) |
| --- | --- | --- | --- |
| Player new graphics | Diagnostic: `0`; Color: GRP (`$1B`/`$1C`) | Diagnostic: `0`; Color: GRP | Diagnostic: `0`; Color: GRP |
| Player old graphics | Diagnostic: `0`; Color: the captured delayed byte | stored latch (bytes 372/373) | stored latch |
| Ball new/old enable | ENABL (`$1F`) | ENABL | ENABL |
| Collision mask | `0` (all clear) | `0` (all clear) | `0` (all clear) |
| Comb length | `68` | `68` | `68` |

The Diagnostic profile never displays the player latch and its GRP writes do not
update the latch, so a legacy Diagnostic record matching a nonzero GRP seeds
both latches zero rather than being rejected. Formats 1–3 also initialize the
missile and ball object counter/HMOVE state to reset values, as recorded in the
[format-3 specification](snapshot-format-v3.md).

## Validation and refusal behavior

The decoder requires exactly one of the version/extent pairs `(1, 372)`,
`(2, 374)`, `(3, 386)`, `(4, 393)`, `(5, 561)`, or `(6, 562)`, checks the corresponding
payload length (`308`, `310`, `322`, `329`, or `497`), and validates the
complete candidate before
applying any live state. For format 4 it additionally requires the collision
mask to be a subset of `0x7fff` and the comb length to be exactly `68` or `76`.

For format 4 the decoder also applies profile-specific producibility bounds that
mirror what a live machine can produce. A Diagnostic record must carry an
all-clear collision mask, a `68` comb and zero player new-graphics latches:
Diagnostic never latches collisions, never extends the comb and never updates the
new-graphics latch, and legacy seeding leaves those fields at their reset
values. A Color record must carry each player new-graphics latch equal to its GRP
register (`$1B`/`$1C`) and the ball new-enable latch equal to ENABL (`$1F`),
because `twx_tia_write` updates each latch and its raw register in the same
write. The ball old-enable latch and the Color old-graphics latches remain
unconstrained because VDEL cross-loads can legitimately make them differ.

Malformed framing, unsupported versions, wrong extents or payload lengths,
invalid fields (including collision bits outside `0x7fff` or an out-of-domain
comb), or wrong cartridge identity refuse the restore without changing live
machine state. A format-4 save contains version `4`, payload extent `329`, and
all seven appended bytes; current saves use version `6` as specified in the
[format-6 specification](snapshot-format-v6.md).
