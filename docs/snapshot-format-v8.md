# Native snapshot formats 8 and 9

The current writer encodes one loaded machine in **692 bytes**: a 64-byte
header and a 628-byte payload. Multi-byte integers are little-endian. Version
8 is written for NTSC Diagnostic and NTSC Color; version 9 is written for PAL
Color. The version and profile select the timing domain together, not the
extent. There is no padding or trailing data.

## Header and identity

| Absolute offset | Width | Field |
| ---: | ---: | --- |
| 0 | 8 | ASCII `TWXSTATE` |
| 8 | 2 | Version: 8 or 9 |
| 10 | 2 | Header extent: 64 |
| 12 | 4 | Reserved: zero |
| 16 | 4 | Profile wire |
| 20 | 4 | Board wire |
| 24 | 4 | Exact image extent in bytes |
| 28 | 4 | Payload extent: 628 |
| 32 | 32 | SHA-256 of the exact loaded image |

Profile wires 0, 1 and 2 denote NTSC Diagnostic, NTSC Color and PAL Color.
Version 8 accepts 0 or 1; version 9 accepts 2. Board values are explicit wire
mappings, not inferred from image length:

| Wire | Board | Image bytes | Banks | Selector range |
| ---: | --- | ---: | ---: | --- |
| 0 | `TWX_CART_UNBANKED_4K` | 4,096 | 1 | 0 |
| 1 | `TWX_CART_UNBANKED_2K` | 2,048 | 1 | 0 |
| 2 | `TWX_CART_BANKED_F8_8K` | 8,192 | 2 | 0–1 |
| 3 | `TWX_CART_BANKED_F6_16K` | 16,384 | 4 | 0–3 |
| 4 | `TWX_CART_BANKED_F4_32K` | 32,768 | 8 | 0–7 |
| 5 | `TWX_CART_BANKED_F8SC_8K` | 8,192 | 2 | 0–1 |
| 6 | `TWX_CART_BANKED_F6SC_16K` | 16,384 | 4 | 0–3 |
| 7 | `TWX_CART_BANKED_F4SC_32K` | 32,768 | 8 | 0–7 |
| 8 | `TWX_CART_BANKED_E0_8K` | 8,192 | 8 | 0–7 |

The profile, board, extent and digest bind the record to the already loaded
image. They do not authenticate the record. The image and derived board
metadata remain owned by the loaded machine and are not replaced by restore.

## Payload and compatibility

Bytes 64–561 retain the format-6/7 layout, except that offset 371 is selector
0, including E0's first 1 KiB window. See the [format-1 field table and
domains](snapshot-format.md#payload-fields), and the additions and seeding in
[format 2](snapshot-format-v2.md), [format 3](snapshot-format-v3.md),
[format 4](snapshot-format-v4.md), [format 5](snapshot-format-v5.md),
[format 6](snapshot-format-v6.md), and [format 7](snapshot-format-v7.md).
The header version and payload length change; state values naturally vary.

| Absolute offset | Width | Current field and constraint |
| ---: | ---: | --- |
| 371 | 1 | Selector 0, within the board's bank range |
| 561 | 1 | Retained shared bus latch; any byte |
| 562 | 128 | Shared SuperChip RAM; all zero for boards without RAM |
| 690 | 1 | E0 selector 1, 0–7; zero on other boards |
| 691 | 1 | E0 selector 2, 0–7; zero on other boards |

E0's fourth 1 KiB window is fixed to bank 7, not serialized as a selector.
SuperChip RAM is mutable and shared across banks. The latch is deterministic
last-driven-bus policy, not a physical measurement. The payload also records
CPU, RIOT, TIA, scheduler, audio and logical-input state. ROM, derived board
metadata, host clocks, files, device state, output samples, presentation and
diagnostics are excluded. Snapshot storage and durable persistence belong to
the caller; the format has no payload checksum or authentication.

The reader accepts only these exact version/extent pairs. The profile must
also match the loaded machine, as must the rest of its identity.

| Version | Total bytes | Payload bytes | Profile wires | Board wires |
| ---: | ---: | ---: | --- | --- |
| 1 | 372 | 308 | 0, 1, 2 | 0–4 |
| 2 | 374 | 310 | 0, 1, 2 | 0–4 |
| 3 | 386 | 322 | 0, 1, 2 | 0–4 |
| 4 | 393 | 329 | 0, 1, 2 | 0–4 |
| 5 | 561 | 497 | 0, 1, 2 | 0–4 |
| 6 | 562 | 498 | 0, 1 | 0–4 |
| 7 | 562 | 498 | 2 | 0–4 |
| 8 | 692 | 628 | 0, 1 | 0–8 |
| 9 | 692 | 628 | 2 | 0–8 |

Formats 1–7 cannot represent SuperChip or E0 identities. Missing legacy fields
are seeded as specified in the historical references; formats 1–5 seed the
missing bus latch to `0xFF`, not the unknown pre-save value. Missing cartridge
RAM and extra selectors are zero. Valid legacy restores are subsequently saved
in the loaded profile's current format. This contract does not promise
cross-emulator interchange or identical gameplay across builds.

## Validation and refusal

The public restore call first rejects null arguments with `TWX_INVALID_ARGUMENT`
and missing content with `TWX_NO_CARTRIDGE`. For a loaded machine the decoder
checks, in order:

1. An accepted caller extent and the `TWXSTATE` magic.
2. Known version, then its exact extent, header size, reserved zero and payload
   size. An unknown version at an accepted extent and valid magic returns
   `TWX_UNSUPPORTED_SNAPSHOT_VERSION`; a known version with a wrong extent is
   malformed.
3. Known profile and board wires, the legacy board restriction, the
   version/profile domain, and board availability.
4. Loaded profile, board, image extent and digest identity. A different identity
   returns `TWX_SNAPSHOT_MISMATCH`.
5. The board extent, complete candidate decoding and all state domains,
   including selector bounds, non-E0 selector zeros and non-RAM zero bytes.

Malformed framing, domains or state return `TWX_INVALID_SNAPSHOT`. Thus an
invalid domain is refused before identity comparison, while a valid different
identity is refused before candidate fields are checked. Cross-board restore
cannot convert RAM or selectors. Only a completely validated candidate is
applied; every refusal preserves the entire live machine and caller's input
bytes. The public API and buffer ownership are described in
[native-api.md](native-api.md).
