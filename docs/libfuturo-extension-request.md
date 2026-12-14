# LibFuturo extension request

## Evidence limit

No attributable Atari 2600 profile exists in any inspected LibFuturo revision.
The [LibFuturo fit record](libfuturo-fit.md) owns the inspection evidence: it
names the revisions that were read, the profiles those revisions list, and the
limits of that inspection. This is an evidence limit about the 2600 profile, not
a claim that no LibFuturo revision exists.

This document is a proposal to the LibFuturo maintainers. It does not assert
that LibFuturo accepts it, that a 2600 profile exists, or that the two APIs are
compatible.

## Requested profile and configuration identity

| Verified native contract | Requested LibFuturo contract |
|---|---|
| Two output profiles: `TWX_PROFILE_NTSC_DIAGNOSTIC = 0`, name `2600-ntsc-linear4k-joystick-p0`, and `TWX_PROFILE_NTSC_COLOR = 1`, name `2600-ntsc-color-joystick-p0` ([`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h), [`twx_api.c`](../src/twx_api.c)). | Define one profile-family id (proposal: `twentysixhundo-ntsc-v1`) with `core_id`/`build_id` identifying the native core and build and `api_revision`/`behavior_revision` identifying the native API and state contract. Represent the Diagnostic and Color output profiles as two profiles in that family, each carrying the five board configurations. |
| Five boards with exact extents and no size inference: `TWX_CART_UNBANKED_4K = 0` (4096 bytes), `TWX_CART_UNBANKED_2K = 1` (2048 bytes), `TWX_CART_BANKED_F8_8K = 2` (8192 bytes), `TWX_CART_BANKED_F6_16K = 3` (16384 bytes), `TWX_CART_BANKED_F4_32K = 4` (32768 bytes) ([`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h)). | Provide one configuration per board with exact `media_extent_bytes` and `max_content_bytes` equal to 2048/4096/8192/16384/32768. No board is inferred from a content size. |
| The profile reports 3 color clocks per CPU cycle, `TWX_MAX_ADVANCE_COLOR_CLOCKS = 65536`, a 228-clock line with 68 blank and 160 picture clocks, P0-only controller topology and a deterministic reset policy ([`twx_api.c`](../src/twx_api.c)). | If the profile declares `frame_rate_numerator`/`denominator`, they must match that profile's native observer: for Diagnostic, a VSYNC falling edge only after at least three complete lines were high; for Color, a VSYNC falling edge after three consecutive VSYNC-high h=0 samples within one uninterrupted pulse; otherwise both stay zero. Each configuration states its controller topology and power-on/reset policy explicitly. |

## Requested logical input

| Verified native contract | Requested LibFuturo contract |
|---|---|
| `twx_input` has exactly seven `bool` fields: `joystick_up`, `joystick_down`, `joystick_left`, `joystick_right`, `joystick_fire`, `console_reset`, `console_select` ([`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h)). Each accepted advance copies all seven atomically into per-instance state. | Define a 2600 bit layout in `lf_input.buttons`: bits 0-4 for P0 up/down/left/right/fire and bits 5-6 for console Reset/Select; reserve the P1 bits and refuse or ignore them explicitly. Sample the mask at advance start with `LF_INPUT_AT_ADVANCE_START`. |
| P0 directions drive active-low SWCHA D7-D4; P0 fire drives INPT4 D7 when VBLANK D6 latching is disabled; P1 is disconnected. `console_reset` drives active-low SWCHB D0 and `console_select` drives active-low SWCHB D1 ([`libfuturo-fit.md`](libfuturo-fit.md)). | Reset and Select are guest switches: they do not invoke native reset or cartridge replacement. No host clock or physical input participates in the sample. |

## Requested bounded guest-time unit

| Verified native contract | Requested LibFuturo contract |
|---|---|
| `twx_machine_advance` accepts a positive `uint64_t color_clock_budget` up to `TWX_MAX_ADVANCE_COLOR_CLOCKS` (65536), stops exactly at the budget, preserves split-call CPU phase, and reports requested/consumed/guest-clock-after/stop-reason/valid-channels/samples-written/frame-boundaries ([`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h)). Unsupported execution returns `TWX_OK` with a truthful partial prefix. | Add a color-clock time unit (proposal: `LF_TIME_COLOR_CLOCK`) with `work_units` in color clocks, `max_work_units = 65536`, `max_guest_units = 65536`, `atomic_quantum_units = 1` and `max_overshoot_units = 0`. `actual_units` is consumed color clocks; `cumulative_units` is cumulative guest color clocks. |
| Bounded progress is independent of frame completion: a budget can stop mid-line, mid-frame or at any color clock. | Require exact stop, zero overshoot, split-call CPU phase preservation and a truthful partial prefix. A frame unit is insufficient because bounded progress must be independent of frame completion. |

## Requested video and audio output ownership

| Verified native contract | Requested LibFuturo contract |
|---|---|
| Caller owns sample storage: `twx_output_buffers` has `samples`, `capacity_color_clocks` and `requested_channels`; `TWX_CAPTURE_VIDEO = 1u` and `TWX_CAPTURE_AUDIO = 2u`; `twx_av_sample` has `color_code`, `video_flags` (HBLANK/VBLANK/VSYNC bits), `audio_channel_0` and `audio_channel_1` ([`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h)). | Preserve caller-owned, disjoint video and audio spans with capacity for the full budget and consumed-prefix writes. Provide a no-output (zero-channel) mode that still advances guest time and preserves state on refusal. |
| A requested capture needs capacity for the full budget and writes only the consumed prefix; a zero-channel advance makes progress without output storage. Diagnostic supports mode 4 plus silent mode-0 startup; Color additionally supports modes 1 and 8; unsupported audio controls stop at the next reference edge with a truthful prefix. | Request either a raw per-color-clock format (7-bit color code, HBLANK/VBLANK/VSYNC flags and two raw audio channel bytes) or an exact profile-defined rasterization/crop/palette rule and an exact audio resampling/filter rule. Any conversion is lossy and is not a claim of composite/CRT color, audible sound or device behavior. LibFuturo's current `LF_VIDEO_GRAY8`/`RGB24`/`INDEX8` fixed-dimension formats and `LF_AUDIO_S16_NATIVE` interleaved audio cannot represent the raw 228-clock stream without a documented conversion. |

## Requested snapshot representation

| Verified native contract | Requested LibFuturo contract |
|---|---|
| Format 4 is exactly 393 bytes; formats 1/2/3 are 372/374/386. Save writes exactly 393; restore accepts matching formats 1-4 bound to profile and exact cartridge identity; every refusal preserves the live machine; no allocation, file I/O, host-clock read or presentation work; calls serialized ([`twentysixhundo.h`](../include/twentysixhundo/twentysixhundo.h), [`snapshot-format-v4.md`](snapshot-format-v4.md)). | Map the 393-byte span to `lf_get_snapshot_size`/`lf_capture_snapshot`/`lf_restore_snapshot`: size discovery after a successful load, exact extent, caller-owned span, identity-bound restore, refusal preservation and no guest-time advance. |
| The native snapshot is not a durable file format; the host owns checkpoint I/O, and cross-process/cross-build validity is not claimed. | State that LibFuturo's ordinary validity is the same live instance/profile/effective configuration/core build/native state format/successful-load session. A named fresh-process exception would require independent qualification and is not requested here. |

## Non-goals

- There is no adapter, dependency or binding, and no compatibility claim.
- No claim that a 2600 profile exists or that LibFuturo accepts the request.
- No hardware-accuracy, physical-device, audible-sound, composite/CRT-color, other-platform or publication claim.
- No change to the native API, wire format, fixtures or expectations.
