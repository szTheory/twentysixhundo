# twentysixhundo libretro core

This is the first libretro frontend artifact for twentysixhundo: a thin C17
adapter over the unchanged public native API. It links the existing static core
and adds no SDL or other host library to the core. The frontend owns timing,
video presentation and audio playback; the core performs no sleep, host-clock
read or self-pacing.
The libretro core version is 0.13.0; the native package remains 0.3.0 and its
API version remains 1.

The adapter lives beside `hosts/sdl3/` so `src/`, `include/` and the SDL3 host
stay byte-identical to the phase baseline. It includes only `libretro.h`, its
own internal headers (`instance.h`, `video.h`, `audio.h`), the SDL-free
`presentation.h` and the public `twentysixhundo/twentysixhundo.h`. The include
guard allowlists exactly those names plus C standard headers.

## Build

The target is opt-in and Linux x86_64 only:

```sh
cmake -S . -B build/libretro -DTWX_BUILD_LIBRETRO=ON -DBUILD_TESTING=OFF
cmake --build build/libretro --target twx_libretro
```

The result is `build/libretro/hosts/libretro/twx_libretro.so`: an ELF64 x86-64
shared object exporting exactly the 25 libretro API v1 symbols. The default
Darwin canonical check does not build it. The vendored `libretro.h` is pinned by
commit and SHA-256, and configure fails with `LIBRETRO_HEADER_DIGEST` on drift.

## `twx_region` core option

The television region is explicit and captured at load. `twx_region` has
exactly two values, `ntsc` and `pal`, with `ntsc` as the default; there is no
`auto` value. An absent or unrecognized value resolves to `ntsc` and is logged
once.

The region selects the machine profile and the presentation row at load. A PAL
load runs the PAL profile, publishes 160x228 frames and reports the exact PAL
fps rational 3546894/71136; an NTSC load runs the NTSC profile and publishes
160x192 frames at 59.922743 fps. `retro_get_region` reports the loaded region.

The region is captured at load. If the frontend reports a changed value after
load, the core emits one bounded message saying the change takes effect on the
next content load and keeps running. It never applies the change live and never
restarts the machine or reloads content on its own.

## `twx_mapper` core option

Board identity and image size are never inferred. The frontend supplies the
board selection and image bytes and size; the selected board sets the required
extent. Equal-sized bytes load as selected even if authored for another board:
F8, F8SC and E0 each accept 8192 bytes, but choosing another can change
execution. `twx_mapper` has exactly nine values in this order, with
`unbanked-4k` as the default:

| Value | Board | Image extent |
|---|---|---|
| `unbanked-4k` | `TWX_CART_UNBANKED_4K` | 4096 bytes |
| `unbanked-2k` | `TWX_CART_UNBANKED_2K` | 2048 bytes |
| `f8-8k` | `TWX_CART_BANKED_F8_8K` | 8192 bytes |
| `f6-16k` | `TWX_CART_BANKED_F6_16K` | 16384 bytes |
| `f4-32k` | `TWX_CART_BANKED_F4_32K` | 32768 bytes |
| `f8sc-8k` | `TWX_CART_BANKED_F8SC_8K` | 8192 bytes |
| `f6sc-16k` | `TWX_CART_BANKED_F6SC_16K` | 16384 bytes |
| `f4sc-32k` | `TWX_CART_BANKED_F4SC_32K` | 32768 bytes |
| `e0-8k` | `TWX_CART_BANKED_E0_8K` | 8192 bytes |

The SuperChip boards add shared 128-byte volatile RAM to their F-series bank
switching. E0 instead has three independently selected 1 KiB windows and a
fourth fixed to bank 7. See the [board design](../../docs/cartridge-board-design.md).

There is no `auto` value and no size inference. An absent or unrecognized value
resolves to `unbanked-4k` and is logged once; the frontend may pass a stale
saved value.

The mapper is captured at load. If the frontend reports a changed value after
load, the core emits one bounded message saying the change takes effect on the
next content load and keeps running. It never applies the change live and never
restarts the machine or reloads content on its own.

Content is declared with `need_fullpath=false` and `block_extract=false`, so
`retro_load_game` receives a buffer and size and never reads `game->path`. A
load whose size differs from the selected board's `twx_cartridge_get_info`
extent is refused before any machine state exists. The refusal names the
canonical mapper and both sizes and contains no filesystem path, for example
`twentysixhundo: twx_mapper=f8-8k expects 8192 bytes; received 8191 bytes. Content not loaded.`
The call returns false and leaves no partial machine.

## `twx_palette` core option

`twx_palette` is presentation-only. It has exactly three values, `region`,
`ntsc` and `pal`, with `region` as the default. `region` follows the loaded
television region's default table; an explicit `ntsc` or `pal` selects that
table and, when it differs from the region's default, emits one bounded warning
because it changes presented colors only. The selection never reaches machine
state: it cannot change the region, the profile, the geometry or the audio.

The palette is applied once at load. If the frontend reports a changed value
after load, the core emits one bounded message saying the selection is applied
at load and keeps running; the loaded presentation keeps its table until the
next content load.

## Video

Each `retro_run` advances the native machine in one-line 228-color-clock chunks,
capped at 353 chunks per call, and stops at the first new complete frame or
frame boundary. It submits at most one frame per call from the presentation's
stable published front: 160x192 on an NTSC load and 160x228 on a PAL load. The
in-progress assembly buffer is never submitted. The core declares the loaded
region's geometry: 160x192 base and maximum with a 4:3 aspect ratio and
59.922743 fps on NTSC, or 160x228 with the exact PAL rational 3546894/71136 fps
on PAL, and a 48000 Hz sample rate in both.

The core requests `RETRO_PIXEL_FORMAT_XRGB8888` and publishes the stable front
at pitch 640. If the frontend refuses XRGB8888 it requests
`RETRO_PIXEL_FORMAT_RGB565` and publishes a converted 160x192 (NTSC) or 160x228
(PAL) buffer at pitch 320 by high-bit truncation (red from bits 23..19, green
from 15..10, blue from 7..3, high byte ignored). If both formats are refused the
load is refused with a bounded path-free message before any machine exists.
Audio samples are accumulated across the call and submitted as described in the
audio section below.

The adapter and the presentation path contain no sleep, host-clock read or
self-pacing call; the frontend owns timing. The presentation refuses a stream
that runs too long without a frame boundary, with a region-selected limit
(`hosts/sdl3/presentation.h`):

| Region | After the first boundary | Before it, and after a restore |
| --- | --- | --- |
| NTSC | 72,960 color clocks, 320 lines | 136,800 color clocks, 600 lines |
| PAL | 80,256 color clocks, 352 lines | 144,096 color clocks, 632 lines |

Some software waits on a timer before its first VSYNC, so the startup limit is
longer. One `retro_run` consumes at most 353 chunks of 228 color clocks
(`hosts/libretro/video.h`), so such a wait can span two calls: the first
publishes nothing and submits no audio (its video callback gets NULL right
after a load). A guest that never asserts VSYNC is stopped on its second call.
The stop emits exactly one bounded, path-free diagnostic carrying the numeric
`native_boundaries=` and `published_frames=` counters, and later `retro_run`
calls return immediately while still polling input once.

After every chunk the adapter checks that the machine's boundary count and the
presentation's differ by at most one. It also stops (`reason=6`) after more than
two boundaries in a row that publish nothing. The first boundary after a reset
only anchors the picture, and the first one after a restore can end a frame
assembled only in part, so neither is counted. A guest that qualifies VSYNC
falls without ever completing a frame therefore stops on its fourth call, while
one or two short frames do not stop a guest. That count is of boundaries the
presentation has seen, and it restarts at every publication, reset and restore.
The diagnostic's counters are relative to the last reset or restore, so a
content reload cannot weaken the bound.

A successful restore keeps the presentation and the published front, restarts
the no-sync count with the startup limit, and restarts the counters from the
presentation. The restored machine can be at another line phase than the kept
presentation; if the first chunk after the restore is refused, the presentation
is reset once and fed the same samples again, and a second refusal stops with
`reason=4`. The two boundary counts are not compared until the presentation
counts its next boundary. A frontend that restores before every call, as
run-ahead and continuous rewind do, restarts both counts each time, so neither
the never-completing stop (`reason=6`) nor the no-sync stop (`reason=4`) may
fire on the continuing game; each call stays bounded. The
`libretro_restore_continuity` lane covers the restore and short-frame cases.

A call ends at the machine's frame boundary. A guest whose VSYNC-off write lands
on a line's last color clock reaches that boundary one chunk before the
presentation sees the edge. This is a known limitation: such a guest publishes
on every second call, so it runs at half speed, and nearly all of its audio is
discarded with the calls that publish nothing.

## Audio

Each `retro_run` that publishes a new complete frame submits exactly one
`audio_batch_cb` batch of 48 kHz interleaved int16 stereo samples. `frames` is
the number of mono samples the presentation produced for that call, and the
buffer holds `2 * frames` int16 values. A 262-line frame produces a per-call
batch near 801 samples, because the bounded loop stops after the 228-color-clock
chunk that contains the frame boundary. A call that publishes no new frame
submits no audio.

Each mono sample is duplicated into the left and right channels, so every left
value equals its right. The core's band-limited output stage emits int16 mono
PCM through `twx_machine_audio_read`; the adapter copies those integers
unchanged, so a full-scale `32767` stays `32767`. There is no adapter
conversion, resampler, filter or `libm` call. The SDL3 host copies the same
int16 stream once and scales it to its float32 device format with
`sample / 32768.0f`; libretro does not scale. The release artifact has no
`libm` `NEEDED` entry (its only library entry is `libc.so.6`).

A stop that publishes no frame submits exactly one all-zero batch of 801 frames
on NTSC or 808 on PAL (`TWX_LIBRETRO_STOP_SILENCE_FRAMES_PAL`) and no later
stopped call submits audio, so the frontend cannot underrun. A call that
publishes and stops submits its real PCM batch and skips the silence.
The core's output-stage state is cleared by the machine reset that reset, unload
and reload perform; the same lifecycle funnel clears the adapter accumulator
(and a full reset also zeroes the interleaved scratch). The presentation holds
no PCM, resampler or DC-blocker state. A NULL `audio_batch_cb` is skipped
without a failure or a single-sample fallback.

The audio lanes and their named controls are:

| Lane | Proves |
|---|---|
| `libretro_audio_frame` | One batch per publishing call with the live reference's per-call count, none on the anchor call, `L == R`, exact parity with the native int16 accessor and the independent mode-4 model, and the 801.03 average. |
| `libretro_audio_frame_duplicated_swap` | Named control: a channel-swapped stream is rejected. |
| `libretro_audio_frame_wrong_scale` | Named control: a doubled sample scale is rejected. |
| `libretro_audio_frame_dropped_sample` | Named control: a chunk-boundary sample loss is rejected. |
| `libretro_audio_frame_duplicated_sample` | Named control: a chunk-boundary sample repeat is rejected. |
| `libretro_audio_frame_state_reset` | Named control: a per-call filter reset is rejected. |
| `libretro_audio_parity` | The real SDL3 host and the dlopened module produce sample-exact int16 PCM from the same authored frames; a mismatch names the first differing sample index and both values. |
| `libretro_audio_parity_wrong_sample` | Named control: a one-sample perturbation is rejected with that same first-difference report. |
| `libretro_audio_parity_pal` | The real SDL3 host and the directly driven adapter produce sample-exact PAL int16 PCM from the same authored frames; a mismatch names the first differing sample index and both values. |
| `libretro_audio_parity_pal_wrong_sample` | Named control: a one-sample PAL perturbation is rejected with that same first-difference report. |
| `libretro_audio_lifecycle` | Reset, unload and reload clear PCM state against fresh references; a stop submits exactly one 801-frame zero batch and nothing later. |
| `libretro_audio_lifecycle_missing_stop_silence` | Named control: a stop with no silent batch is rejected. |
| `libretro_audio_lifecycle_audio_after_stop` | Named control: a repeated silent batch after the stop is rejected. |
| `libretro_audio_lifecycle_pal_stop_silence` | A PAL stop submits exactly one 808-frame all-zero batch and no audio on later stopped calls. |
| `libretro_audio_lifecycle_null_callback` | A NULL batch callback is served with video and no crash. |

The post-reset no-audio assertion — a `retro_run` after `retro_reset()` submits
no batch — is made by `libretro_video_frame`, not `libretro_audio_frame`.

## Input

Only port 0 with `RETRO_DEVICE_JOYPAD` is supported. The core registers seven
`retro_input_descriptor` entries with `SET_INPUT_DESCRIPTORS` and one port-0
joypad entry with `SET_CONTROLLER_INFO`; the controller-info entry declares the
device type, not the individual buttons. The seven controls map to the guest as
follows:

| RetroPad input | Guest switch | Active level |
|---|---|---|
| D-pad Up | SWCHA D4 | low = pressed |
| D-pad Down | SWCHA D5 | low = pressed |
| D-pad Left | SWCHA D6 | low = pressed |
| D-pad Right | SWCHA D7 | low = pressed |
| B | INPT4 D7 (VBLANK D6 clear) | low = pressed |
| START | SWCHB D0 (guest Reset) | low = pressed |
| SELECT | SWCHB D1 (guest Select) | low = pressed |

Each `retro_run` calls `input_poll_cb` exactly once, then reads the seven
declared IDs into one `twx_input` snapshot. That snapshot is passed unchanged to
every advance chunk in the call, so a guest that samples the switches more than
once within a frame observes the same seven booleans. The adapter does not
latch, debounce, remap or read a second port; the guest owns edge and repeat
behavior, and holding a direction across frames produces continuous guest
movement.

A stopped `retro_run` still calls `input_poll_cb` exactly once, reads no state,
advances nothing and publishes nothing; it uses an all-zero snapshot. A frontend
that supplies no input callbacks, or sets the port-0 device to
`RETRO_DEVICE_NONE`, is treated as all-zero and the core still runs.
`retro_set_controller_port_device` accepts `RETRO_DEVICE_JOYPAD` or
`RETRO_DEVICE_NONE` on port 0 and ignores every other value, including
subclasses.

START drives the guest console Reset switch (`SWCHB` D0) only; it never calls
the native reset. `retro_reset` is the distinct host hard reset: it restarts
guest execution, clears RIOT RAM, the switch latches and the TIA registers, and
retains the cartridge. The `libretro_input_contract` lane proves the seven
controls end to end against a live reference.

## Savestates

`retro_serialize_size` returns 0 with no content loaded and exactly 692 bytes
after a load. `retro_serialize` and `retro_unserialize` delegate to the native
snapshot (`twx_machine_save_snapshot` / `twx_machine_restore_snapshot`): an NTSC
machine writes format 8 and a PAL machine writes format 9, both at the same
692-byte extent, so the payload is the frozen native wire, including output-stage
state, bus latch, cartridge RAM and E0 registers; there is no libretro-specific
header, version or audio blob. The version number and the profile byte select the
timing domain together, and a version/profile disagreement is refused as
`TWX_INVALID_SNAPSHOT` before any field is read. The adapter accepts every extent
the native decoder accepts. Formats 1–5 restore on either timing domain with
matching profile and cartridge identity. Format 6 requires NTSC and format 7
requires PAL; formats 1–7 admit only board IDs 0–4. Formats 8/9 admit all nine
boards and require NTSC/PAL respectively. Exact version/extent pairs and
validation order are in the [current snapshot reference](../../docs/snapshot-format-v8.md).
A new save uses format 8 on NTSC or 9 on PAL. A short
buffer, a wrong-size payload, a malformed payload or an unsupported
`RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT` (netplay rollback or unknown) is a
bounded refusal that leaves the live machine and the caller buffer unchanged.
A snapshot from a different board is likewise refused without changing the live
machine, even if the image bytes and extent match. A
successful restore discards the per-call audio accumulator and marks the cached
guest clock for re-anchor; the presentation is not reset unless it refuses the
next chunk. The one-line chunk fixed point is the run-ahead foundation: with the presentation
phase invariant at each call boundary, the machine-only 692-byte payload is
sufficient. The Linux lane proves the run-ahead model at depths 1-3 against a
live uninterrupted reference, and each of the four broken-host controls carries
the correct model as its positive sibling: omitted and stale restores and a
one-call-late input must change the published frame and the 692-byte state,
while the leaked-audio control builds the batch with the anchor call's PCM
prepended and requires the lane's own audio comparison to reject it. The shipped
`.info` advertises `savestate = "true"` and
`savestate_features = "deterministic"`.

## Safe stubs

`retro_cheat_reset` and `retro_cheat_set` are no-ops, `retro_get_memory_data`
returns `NULL` with size 0, `retro_load_game_special` returns false, and
`retro_get_region` reports the loaded region: NTSC by default and
`RETRO_REGION_PAL` while a PAL machine is loaded. These are asserted by the
lifecycle and region harnesses, not left untested.

## Sanitizer rule

The sanitized module and harness are built only for the sanitizer lane. The
sanitized module is loaded only by the sanitized harness and is **never** loaded
into RetroArch; its ASan/UBSan runtime dependencies are not a release artifact
contract. The release artifact is the one shipped to a frontend.

## Lane

The Linux x86_64 lane is offline after its first image build, mounts the
repository read-only and writes only to a token-owned output directory:

```sh
sh scripts/check-libretro.sh              # release, then sanitized
sh scripts/check-libretro.sh --release-only
sh scripts/check-libretro.sh --sanitized-only
sh scripts/check-libretro.sh --provision-only
```

The lane runs `ctest --verbose` so each passing lane's marker is visible. It
covers the release artifact contract and its seven named negative controls, the
real-dlopen lifecycle and its oracle control, the `twx_mapper` lanes and their
three controls, the video and audio frame/lifecycle lanes with their named
controls, the four savestate lanes (round-trip, refusal, context and
preservation) over the native 692-byte format-8 snapshot, the three latency
lanes (same-call, neutral and one-frame-late), the seven run-ahead lanes (depths
1-3 plus the omitted-load, stale-load, late-input and leaked-audio broken-host
controls), the include-guard lanes, and the fail-closed Linux-only lane
inventory. The inventory passes only when every required Linux-only lane is
registered exactly once and is neither disabled nor skipped.

This Linux x86_64 lane is build and qualification evidence only. It is **never**
performance evidence: x86_64 emulation timing is not representative of the
target host, and the lane does not measure emulator throughput or latency.

## Install and release

The published core is a basename-matched pair: `twx_libretro.so` and
`twx_libretro.info` must be installed together in the same RetroArch cores
directory, because RetroArch pairs the metadata with the core by basename. The
owner route is [`docs/libretro-hands-on.md`](../../docs/libretro-hands-on.md).

A release archive contains the core, the `.info`, `SHA256SUMS`,
`ES-DE-COMMAND.txt`, `README.txt`, `LICENSE` and `NOTICE`. No game content is
bundled; the owner supplies content they are entitled to run. The release is
Apache-2.0.

The Linux x86_64 lane is build and qualification evidence only and is **never**
performance evidence.
