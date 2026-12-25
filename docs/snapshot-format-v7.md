# Native snapshot format 7

**Historical specification.** The descriptions below record the contract when
this format was current. For the current writer and all accepted version rows,
see the [current snapshot contract](snapshot-format.md#current-formats-and-historical-records).

Format 7 is the fixed-width, little-endian encoding of one loaded
`twentysixhundo` machine in the PAL timing domain. New saves are exactly **562 bytes**: a 64-byte header and a 498-byte payload. The record contains no C
object representation, padding, host pointers, presentation buffers, or
file-system data.

## Compatibility and identity

Format 7 keeps the format-6 byte layout and payload verbatim; only the version
number and the timing domain it selects differ. An NTSC machine writes format 6
byte-identically, and a PAL machine writes format 7 at the same 562-byte extent.
No 563rd byte is added: the version number and the profile byte together select
the timing domain, and neither can drift alone.

The encoder selects the version by profile. The decoder accepts valid exact
records of 372 bytes (format 1), 374 bytes (format 2), 386 bytes (format 3), 393
bytes (format 4), 561 bytes (format 5), 562 bytes (format 6), and 562 bytes
(format 7). Every release that advertises a format continues to read valid
matching records for that format. Formats 1-6 still load, and a version-7 record
requires the PAL profile wire.

| Record version | Accepted profile wire |
| ---: | --- |
| 6 | 0 or 1 |
| 7 | 2 |

A version/profile disagreement is `TWX_INVALID_SNAPSHOT` at the identity gate
before any field is read: a version-6 record carrying the PAL profile wire, and a
version-7 record carrying an NTSC profile wire, are both refused. A refused
restore leaves the machine and the caller buffer byte-identically unchanged, and
the cross-region refusal prints one fixed path-free line naming the region
difference.

## Header and payload

Bytes 0-63 retain the format-6 header layout. The 16-bit little-endian version at
offset 8 is `7`; the header size at offset 10 is `64`; and the 32-bit
little-endian payload extent at offset 28 is `498`. The profile byte carries the
region identity, and every other header field retains its earlier meaning and
validation rules.

Payload bytes 0-497 (absolute offsets 64-561) are byte-identical to format 6,
including the appended shared bus latch at offset 561. The latch is a one-byte
field whose reset value is `0xFF` and whose domain is every byte `0`-`255`; the
payload ends at byte 561 with no padding, pointer, or reserved tail.

## Validation and refusal behavior

The decoder requires exactly one of the version/extent pairs `(1, 372)`,
`(2, 374)`, `(3, 386)`, `(4, 393)`, `(5, 561)`, `(6, 562)`, or `(7, 562)`, and
validates the complete candidate before applying any live state. The header size
is `64`, the reserved bytes are zero, and the magic is ASCII `TWXSTATE`. A
version/extent mismatch is malformed; an unknown version is unsupported. A
version-7 record at any other extent, or a version/profile disagreement, is
`TWX_INVALID_SNAPSHOT`; an unknown version is
`TWX_UNSUPPORTED_SNAPSHOT_VERSION`.

Malformed framing, unsupported versions, wrong extents or payload lengths,
invalid fields, or wrong cartridge identity refuse the restore without changing
live machine state or the caller's buffer.

## Native API and adapter compatibility

`twx_machine_snapshot_size`, the save capacity and the written count all report
`562` for both formats. `retro_serialize_size` follows the native size (0 before
content loads and `562` after). `retro_serialize` writes exactly `562` bytes in
the loaded region's format (6 on NTSC, 7 on PAL). `retro_unserialize` accepts
every extent the native decoder accepts, so a format-1 through format-6
savestate restores and re-saves as the loaded region's format. The SDL3 host
accepts `372`, `374`, `386`, `393`, `561` and `562` on resume and re-saves as the
loaded region's format.
