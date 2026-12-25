# Native API and logical input

The experimental native package is `twentysixhundo` 0.3.0 with API version 1.
It provides one deterministic machine, three profiles and nine explicitly
selected cartridge boards; [the native API guide](native-api.md) gives their
ownership, exact extents and refusal rules. Image size does not infer a board.
The current [snapshot reference](snapshot-format-v8.md) specifies formats 8
and 9, their identity checks and the accepted historical records. Host clocks,
physical input, files and presentation remain outside the machine.

## Logical input for the NTSC diagnostic profile

Pass a `twx_input` value to each `twx_machine_advance` call. The machine copies
all seven fields together when an advance is accepted and holds those values
for that call. The core retains no pointer to caller input. A refused call does
not advance guest time or change caller output; the validation order is part
of the full [native API contract](native-api.md).

| `twx_input` field | Guest-visible behavior |
|---|---|
| `joystick_right` | SWCHA D7, active-low: pressed reads 0. |
| `joystick_left` | SWCHA D6, active-low: pressed reads 0. |
| `joystick_down` | SWCHA D5, active-low: pressed reads 0. |
| `joystick_up` | SWCHA D4, active-low: pressed reads 0. |
| `joystick_fire` | INPT4 bit 7: pressed reads 0 when the guest has disabled VBLANK D6 input latching. |
| P1 direction/fire | Not supplied by this profile. SWCHA D3–D0 and INPT5 bit 7 remain released. |
| `console_reset` | SWCHB D0, active-low: pressed reads 0. |
| `console_select` | SWCHB D1, active-low: pressed reads 0. |
| Other console switch lines | Not supplied; this profile's deterministic input policy holds them high. |

Direction fields are independent logical levels. If opposing directions are
both true, both corresponding SWCHA bits read low; the core does not resolve
or reject that combination.

The port and polarity mapping follows the Atari *Stella Programmer's Guide*
(1979), §5.3; INPT4/INPT5 and VBLANK D6 latching follow §12.2. The current
fire implementation supports the live-input mode selected by a guest write
that clears VBLANK D6; it does not model the latched mode. The timing and
remaining hardware limits are recorded in
[`hardware-timing.md`](hardware-timing.md). See the Atari *Stella Programmer's
Guide* (1979), §5.3 and §12.2, [public PDF](https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf).

The snapshot applies when the caller starts an accepted advance, even when the
budget ends between CPU cycles. The guest reads the electrical level at its
own bus operation. Splitting an unchanged-input interval across calls keeps
the same guest result and raster samples. Host keyboard, joystick, and
frontend mapping stay outside this native API.

The console Reset and Select fields are guest input levels. They do not call
`twx_machine_reset`, rewind the CPU, or restart a cartridge. A caller that
wants a native restart must call `twx_machine_reset` explicitly. Reset clears
RIOT RAM, RIOT port latches and direction registers, TIA registers, the held
input snapshot, guest time, and CPU divider phase; it retains the loaded
cartridge and begins its normal reset-vector sequence. Loading a replacement
cartridge also starts a fresh session with the new image. Both paths use the
same deterministic initialization policy, so the selected public consumer
compares them with fresh-machine runs.

The RIOT exposes SWCHA/SWACNT and SWCHB/SWBCNT data and direction registers.
P0 directions and guest console switches are active-low input pins in the
selected profile. The R6532 itself supports configurable output bits and
latches; the 2600 programmer's guide describes Port B as input for this board,
which is a software/board-use convention rather than a RIOT silicon limit.
The selected tests exercise P1 Port A output bits and an otherwise unused
Port B output bit without assigning those pins a physical console connection.
