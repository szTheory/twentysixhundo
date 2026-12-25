# Cartridge board and snapshot design

The machine implements the five original boards, F8SC, F6SC, F4SC and E0.
Board identity is explicit and is never inferred from image length. SuperChip
and E0 continuation is carried by formats 8 and 9. None of the cited descriptions is a measurement of this implementation
on physical hardware.

Sources checked 2026-12-24: Horton's 1997 *Cart Information*, **Extra RAM in
Carts** and mapper table, in the [AtariAge machine-readable mirror](https://atariage.com/2600/programming/bankswitch_sizes.txt)
(historical description, modified mirror); and Stella revision
[`b813fa078d16ff181fe29ecde92bff8e23bf6fab`](https://github.com/stella-emu/stella/tree/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore)
(emulator implementation, not independent hardware evidence). The original
`kevtris.org` Horton URL and the separate kevtris mapper document were not
accessible in this check; claims attributed to those original locations are
reported, not independently verified. No external fixture or code is imported.

## Board rules

| Rule and evidence | Selected model, dissent and discriminating observation |
|---|---|
| SC geometry: [Horton mirror, Extra RAM](https://atariage.com/2600/programming/bankswitch_sizes.txt) describes 128 bytes and separate ports; Stella's [F8SC](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartF8SC.hxx), [F6SC](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartF6SC.hxx), and [F4SC](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartF4SC.hxx) describe their inherited banking. | One shared, unbanked 128-byte RAM array spans every 4 KiB bank. `$1000–$107F` writes `RAM[addr & $7F]`, `$1080–$10FF` reads it; 13-bit aliases fold identically and ROM under the entire `$000–$0FF` cartridge window is shadowed. F8SC, F6SC and F4SC retain parent hotspots `$1FF8–$1FF9`, `$1FF6–$1FF9`, `$1FF4–$1FFB`. **Control:** write `$F000`, switch banks, read `$F080`, and vary the hidden ROM; reversed ports, bank-local RAM, missing alias and ROM fallback must fail. |
| SC wrong-port behavior: [Horton mirror, Extra RAM](https://atariage.com/2600/programming/bankswitch_sizes.txt) describes the address-selected ports; Stella's [CartEnhanced read handling](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartEnhanced.cxx) models unwanted writes. | A write to the read port is ignored. A read of the write port stores **and returns the pre-access shared bus latch**, a deterministic project policy, not a measured electrical value. A non-destructive read and a fixed `$FF` result are competing models. **Control:** seed a distinct latch, RAM and underlying ROM, read the write port, then inspect the read port; reject each alternative separately. SARA recovery timing and executing code from cartridge RAM are unqualified limits. |
| E0 geometry: [Stella E0 header](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartE0.hxx), [switching implementation](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartE0.cxx), and [REFORGE mapper discussion](https://www.portthepast.com/reforge/research/atari2600/) describe 1 KiB slices. | An 8192-byte image has eight 1 KiB banks (shift 10), four 1 KiB windows, no RAM, three independent selectors and a final fixed bank 7 including vectors. Any read or write at `$1FE0–$1FE7`, `$1FE8–$1FEF`, or `$1FF0–$1FF7` selects A0–A2, including 7, for windows 0, 1, or 2. Aliases fold at 13 bits; adjacent addresses do not switch. **Control:** vary each selector independently, test both access directions, all eight values, aliases and neighbors. Reject a shared selector, bank-7 exclusion, or an off-by-one endpoint. |
| E0 switching cycle: [Stella E0 implementation](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartE0.cxx) shows the ranges. | A switching read returns the fixed-slice ROM byte. This is project policy; electrical latch timing is not established. The modified Horton mirror's prose ends the third range at `$1FF8`, while its mapper key ends at `$1FF7`; the inaccessible original has not been checked. The endpoint is project policy. Stella's [inherited normal non-PlusROM read path](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartEnhanced.cxx) resolves the fixed segment after switching, except when randomized hotspot reads are enabled. **Control:** give the fixed hotspot byte a signature unlike the selected bank and test `$1FF7` versus `$1FF8`; reject pre-switch or wrong-slice return and an expanded range. |
| E0 initial state: [Stella E0 reset](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartE0.cxx) offers random and 4/5/6 defaults; [REFORGE](https://www.portthepast.com/reforge/research/atari2600/) discusses uncertain power-on state. | This project selects 4/5/6 with fixed 7 on load and reset. 7/7/7 and indeterminate startup are plausible alternatives, not disproved hardware states. **Control:** inspect distinct window signatures before any hotspot and reject 7/7/7. |

The SC guests use filler at `$F000–$F0FF` and start at `$F100` or later.
The [E0 guest](../tests/unit/test_e0.c) resides in the fixed slice, gives banks
distinct signatures and never fetches the hotspot range. Its independent model
was frozen before the recipe. The [direct matrix](../tests/unit/test_cartridge_banked.c)
checks read/write aliases, endpoints, fixed-byte return and driven writes; the
startup, neighbor and fixed-bank guest controls reject alternative policies.

For metadata, `bank_count` is image size divided by bank granularity: E0
reports eight banks at 1 KiB granularity, while its three selectors are a
separate property. Stella's [E0 header](https://github.com/stella-emu/stella/blob/b813fa078d16ff181fe29ecde92bff8e23bf6fab/src/emucore/CartE0.hxx)
uses a different debugger-oriented bank reporting convention; reporting one
here would change the meaning of the existing public field. **Control:** check
all five legacy rows and E0 against explicit sizes and granularity, and reject
one-bank E0 metadata. This is an API convention, not a hardware measurement.

## RAM transitions

These are deterministic project policies. [Horton's port description](https://atariage.com/2600/programming/bankswitch_sizes.txt)
does not determine all lifecycle semantics. RIOT's project zeroing policy is
an analogy, not proof that cartridge SRAM resets; cartridge reset-line and
physical power-up behavior remain uncertain. Cartridge RAM must live in
`twx_machine` outside `twx_cart_state`, which the current restart clears.

| Transition | Policy and executable evidence | Competing behavior rejected by lane |
|---|---|---|
| Create and fresh load | Zero all 128 RAM bytes; `cartridge_banked_sc_lifecycle` reports `SC_CREATE` for each board and profile. | Uninitialized or inherited bytes. |
| Reset | Preserve RAM and restore the default bank; `cartridge_banked_sc_lifecycle` reports `SC_RESET` after seeding and switching banks. | Clearing RAM or preserving a non-default selector. |
| Successful replace | Zero new cartridge RAM; `cartridge_banked_sc_lifecycle` reports `SC_REPLACE` for changed images, other SC boards and a legacy round trip. | Carrying the old cartridge's bytes into the replacement. |
| Valid same-board restore | `cartridge_banked_sc_snapshot` and the guest continuation controls atomically restore RAM and selectors, compare immediate state and bounded continuation. | Partial apply or stale RAM. |
| Legacy restore | `cartridge_banked_sc_snapshot` rejects formats 1–7 for new board identities without mutation and checks continuation. | Seeding nonexistent legacy RAM or selectors as though the record had carried them. |

Refused replacement is separately exercised by `cartridge_banked_sc_lifecycle`
(`SC_REFUSAL`); `cartridge_banked_sc_snapshot` exercises current restore and
legacy refusal. Guest continuation checks cover RAM use and E0 selections.

## Snapshot design

The current public snapshot contract is described in [current snapshot contract](snapshot-format.md#current-formats-and-historical-records)
and `snapshot_version_profile_accepted` in [the decoder](../src/snapshot.c).
Versions 1–5 accept profile wires 0, 1 and 2 subject to matching the loaded
profile; versions 6 and 8 accept wires 0/1, and versions 7 and 9 accept wire 2. Identity,
content digest and exact extent are validated before state is applied.

All entries below are **version / bytes**. All nine boards write 8/692 for
NTSC and 9/692 for PAL. Legacy acceptance also requires the
specific version/profile combination above and matching content identity.

| Board (wire ID) | NTSC diagnostic (wire 0) | NTSC color (wire 1) | PAL color (wire 2) | Legacy 1–7 |
|---|---|---|---|---|
| unbanked-4k (0) | 8/692 | 8/692 | 9/692 | accepted by domain |
| unbanked-2k (1) | 8/692 | 8/692 | 9/692 | accepted by domain |
| f8-8k (2) | 8/692 | 8/692 | 9/692 | accepted by domain |
| f6-16k (3) | 8/692 | 8/692 | 9/692 | accepted by domain |
| f4-32k (4) | 8/692 | 8/692 | 9/692 | accepted by domain |
| f8sc-8k (5) | 8/692 | 8/692 | 9/692 | refused |
| f6sc-16k (6) | 8/692 | 8/692 | 9/692 | refused |
| f4sc-32k (7) | 8/692 | 8/692 | 9/692 | refused |
| e0-8k (8) | 8/692 | 8/692 | 9/692 | refused |

Version follows the timing domain, not RAM capability: format 8 accepts wires
0/1; format 9 accepts wire 2. This keeps a single extent across boards and
avoids a board-dependent size contract. The alternative capability axis
retains smaller non-RAM records but changes the size by board. **Control:**
save each board/profile pair and reject a version selected by capability.

Preserve the layout of bytes 0–561, although version and state bytes naturally
change. Offset 371 is the selector for the base cartridge window; bytes
562–689 hold cartridge RAM and 690–691 E0 selectors 1 and 2. Extent 692 reuses
offset 371 for selector 0; 690 omits required E0 selectors, while 694 duplicates
selectors and introduces conflicting sources of truth. **Control:** require
exact 692-byte extent and independently check each selector's offset.

Before atomic apply, check exact length, version/profile domain, board and
content digest, every selector against its bank count, zero RAM on boards
without RAM, and zero unused selectors. Board wires 5–8 in formats 1–7 are
encoder-impossible and must be refused even if their new board rows exist.
**Controls:** independently mutate each field, including a cross-board record,
and require unchanged prior state. Hand-derived format 8/9 goldens and fresh-machine continuation are independent
of the production encoder. The hosts accept the current extent and expose
all nine boards; earlier five-board proofs describe the historical selection.
