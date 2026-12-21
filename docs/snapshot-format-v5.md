# Native snapshot format 5

Format 5 is the previous fixed-width, little-endian encoding of one loaded
`twentysixhundo` machine. A format-5 record is exactly **561 bytes**: a 64-byte
header and a 497-byte payload. New saves use format 6 at 562 bytes; this page
preserves the format-5 wire contract and decoder compatibility details. See the
[format-6 specification](snapshot-format-v6.md). The record contains no C object
representation, padding, host pointers, presentation buffers, or file-system
data.

## Compatibility and identity

Format 5 retains bytes 0–392 in their format-4 layout and meaning verbatim,
including the legacy 12-byte per-channel audio block at offsets 268 and 280 and
the 114-period reference phase at offset 302. Those fields remain compatibility
state: they are carried and validated under the format-4 rules so an earlier
record round-trips exactly. The header layout, the identity tuple (profile ID,
board ID, exact image extent, and SHA-256 digest), and every earlier field
meaning are unchanged. Restore requires a loaded target with the same identity
tuple. The digest binds state to already loaded content; it does not
authenticate the snapshot or make its fields trustworthy.

The encoder writes only format 6. The decoder accepts valid exact records of
372 bytes (format 1), 374 bytes (format 2), 386 bytes (format 3), 393 bytes
(format 4), 561 bytes (format 5), and 562 bytes (format 6). Every release that
advertises a format continues to read valid matching records for that format.
Formats 1–4 lack the appended groups; restoring them seeds the missing state by
the rules below. Formats 1–5 also lack the format-6 bus latch and seed `0xFF`
for it. Format 1 is specified in [snapshot-format.md](snapshot-format.md),
format 2 in [snapshot-format-v2.md](snapshot-format-v2.md), format 3 in
[snapshot-format-v3.md](snapshot-format-v3.md), format 4 in
[snapshot-format-v4.md](snapshot-format-v4.md), and format 6 in
[snapshot-format-v6.md](snapshot-format-v6.md).

Neither format promises cross-emulator interchange, state migration, equal
gameplay across emulator builds, or continued support in every future release.

## Header and payload

Bytes 0–63 retain the earlier header layout. The 16-bit little-endian version
at offset 8 is `5`; the header size at offset 10 is `64`; and the 32-bit
little-endian payload extent at offset 28 is `497`. All other header fields
retain their earlier meaning and validation rules.

Payload bytes 0–328 (absolute offsets 64–392) retain the exact format-4 fields
and order. Format 5 appends two named groups: Group A carries the per-channel
TIA audio generator state in bytes 393–404, and Group B carries the core-owned
output-stage state in bytes 405–560.

### Group A — TIA audio generator state

| Absolute offset | Width | Field | Domain | Reset | Populated by |
| ---: | ---: | --- | --- | ---: | --- |
| 393 | 1 | Channel 0 divider count | `0`–`31` (5-bit modulo-32 counter) | `0` | audio generator |
| 394 | 1 | Channel 0 noise register | `0`–`31` (5-bit LFSR) | `0` | audio generator |
| 395 | 1 | Channel 0 pulse register | `0`–`15` (4-bit LFSR) | `0` | audio generator |
| 396 | 1 | Channel 0 divider pre-reset latch | canonical `0`/`1` | `0` | audio generator |
| 397 | 1 | Channel 0 divider reset latch | canonical `0`/`1` | `0` | audio generator |
| 398 | 1 | Channel 0 AUDC-selected data latch | canonical `0`/`1` | `0` | audio generator |
| 399 | 1 | Channel 1 divider count | `0`–`31` | `0` | audio generator |
| 400 | 1 | Channel 1 noise register | `0`–`31` | `0` | audio generator |
| 401 | 1 | Channel 1 pulse register | `0`–`15` | `0` | audio generator |
| 402 | 1 | Channel 1 divider pre-reset latch | canonical `0`/`1` | `0` | audio generator |
| 403 | 1 | Channel 1 divider reset latch | canonical `0`/`1` | `0` | audio generator |
| 404 | 1 | Channel 1 AUDC-selected data latch | canonical `0`/`1` | `0` | audio generator |

The AUDC/AUDF/AUDV register bytes are not duplicated here; they are the
format-4 control, frequency and volume bytes at offsets 268–270 and 280–282,
which the generator reads. The all-zero reset matches the deterministic
compatibility policy: the physical TIA has no reset pin, so power-on generator
state is a model choice.

The decoder enforces one reachable-state relation in addition to the per-field
domains: a set divider reset latch (offset 397 or 403) must have a zero divider
count (offset 393 or 399), because the compare-first recurrence always clears
the counter on a match. It deliberately does not enforce a counter-versus-
frequency relation: a documented mid-run AUDF decrease can legally leave the
counter above the new frequency while it wraps, so that relation would refuse
clock-reachable states.

### Group B — output-stage state

| Absolute offset | Width | Field | Domain | Reset | Populated by |
| ---: | ---: | --- | --- | ---: | --- |
| 405 | 4 | `resample_phase` (little-endian `u32`) | `0`–`39,374,999` | `0` | Phase 39 output stage |
| 409 | 128 | `filter_history[16]` (16 × little-endian `int64`, two's complement) | each `-2^40`–`2^40` (`±1,099,511,627,776`) | all `0` | Phase 39 output stage |
| 537 | 8 | `dc_previous_input` (little-endian `int64`, Q30) | `-2^46`–`2^46` (`±70,368,744,177,664`) | `0` | Phase 39 output stage |
| 545 | 8 | `dc_previous_output` (little-endian `int64`, Q30) | `-2^48`–`2^48` (`±281,474,976,710,656`) | `0` | Phase 39 output stage |
| 553 | 4 | `preclamp_peak` (little-endian `u32`) | `0`–`UINT32_MAX` | `0` | Phase 39 output stage |
| 557 | 4 | `preclamp_clip_count` (little-endian `u32`) | `0`–`UINT32_MAX` | `0` | Phase 39 output stage |

Phase 39 populates this group: the core output stage advances `resample_phase`
and the 16-slot filter ring once per color clock and updates the blocker words
and the two counters when a sample is emitted. The domains above are the
decoder bounds implemented in `src/snapshot.c`; they are validation limits, not
encoder ranges. Populating the group changes no wire byte: the record stays 561
bytes and the group stays at offsets 405-560.

The three Group B ranges are overflow-safety bounds, not reachable limits. The
integrated Q23 ring stays below `2^38`, the derived `x` below `2^45` and the
blocked `y` below `2^47`, so every state the encoder can produce lies well
inside them and no clock-reachable save is refused. A wider adversarial word
is refused because `x = (dc_previous_input / 128 + ring[0]) * 128` and the Q30
feedback would otherwise overflow `int64` in the blocker.

`preclamp_peak` and `preclamp_clip_count` are full `u32`, but one relation is
encoder-impossible: a nonzero clip count requires a peak above `32767`. The
clip counter increments only for a sample whose pre-clamp magnitude exceeded
`INT16_MAX`, and the peak records that magnitude before the clamp. A record
with `preclamp_clip_count > 0` and `preclamp_peak <= 32767` is therefore
refused.

The 16-slot history is the persistent filter ring, not per-call scratch. The
resampler step and the DC-blocker pole are profile constants and are not
serialized; only the accumulator position and the blocker memory are state.

The A/B schedule phase is not a new field: it is derived from the already
serialized horizontal clock at offset 343. The per-call PCM scratch and the
host's presentation double state are not serialized. The payload ends at byte
560 with no padding, pointer, or reserved tail; every byte is a named field.

## Legacy seeding

Formats 1–4 seed both appended groups at their all-zero reset values, then
behave identically to a format-5 restore for the shared prefix. The seeded
values are observable through a subsequent format-5 encode.

| Group | Formats 1–4 seeding | Observable via |
| --- | --- | --- |
| Group A | Every divider, noise, pulse and latch byte `0` | A format-5 re-encode writes the reset values at 393–404 |
| Group B | `resample_phase 0`, `filter_history` all zero, both DC words `0`, peak and clip count `0` | A format-5 re-encode writes the reset values at 405–560 |
| Format-4 prefix | Carried verbatim under the format-4 rules, including the legacy audio block | The shared prefix is preserved exactly |

The format-4 prefix, including the legacy audio block, is carried rather than
seeded: a format-1–4 record restores its prefix bytes exactly and a format-5
re-encode preserves them.

## Validation and refusal behavior

The decoder requires exactly one of the version/extent pairs `(1, 372)`,
`(2, 374)`, `(3, 386)`, `(4, 393)`, `(5, 561)`, or `(6, 562)`, checks the corresponding
payload length (`308`, `310`, `322`, `329`, `497`, or `498`), and validates the
complete candidate before applying any live state. The header size is `64`, the
reserved bytes are zero, and the magic is ASCII `TWXSTATE`. A version/extent
mismatch is malformed; an unknown version is unsupported.

For format 5 the decoder additionally requires every Group A byte to lie in its
documented domain: the three counters per channel within their bit width and
the three latch bytes canonical `0`/`1`. Every Group B word must lie in its
documented domain: `resample_phase` below the profile denominator
(`< 39,375,000`), each filter-history slot within `±2^40`, `dc_previous_input`
within `±2^46`, `dc_previous_output` within `±2^48`, and a nonzero
`preclamp_clip_count` only with `preclamp_peak > 32767`. Values the encoder can
never produce are refused, such as `resample_phase` equal to `39,375,000`, a
noise register of `32`, a pulse register of `16`, a divider count of `32`, a
boolean byte of `2` or above, a filter-history slot of `2^40 + 1`, or a clip
count with an unclipped peak.

These are validation changes only: the 561-byte extent, the Group B offsets
405–560 and every field meaning are unchanged, so no format-6 bump or new
field is introduced. Formats 1–4 seed all Group B words at zero, which
satisfies every bound and the peak/clip relation.

Malformed framing, unsupported versions, wrong extents or payload lengths,
invalid fields, or wrong cartridge identity refuse the restore without changing
live machine state or the caller's buffer. New saves always contain version
`6`, payload extent `498`, and the appended bus latch. This page specifies the
format-5 record, which the decoder still reads with the seeded `0xFF` bus latch.
