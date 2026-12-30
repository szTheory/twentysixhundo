# twentysixhundo SDL3 host

This optional C17 application consumes the installed native package and a system
SDL3 shared library. The core build stays SDL-free. CMake 3.21 or later and an
already installed SDL3 CONFIG package (3.2 or later) are required; this project
does not download or install SDL. Local evidence uses SDL 3.4.10 on macOS.

Build and relocate the native package, then configure this independent consumer:

```sh
cmake -S . -B build/core -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core
cmake --install build/core --prefix "$PWD/build/native-stage"
mv build/native-stage build/native-relocated
cmake -S hosts/sdl3 -B build/sdl3 -DCMAKE_BUILD_TYPE=Release \
  -DTWX_PACKAGE_PREFIX="$PWD/build/native-relocated" -DBUILD_TESTING=OFF
cmake --build build/sdl3 --target twx_sdl3_host
build/sdl3/twx_sdl3_host --rom PATH --board unbanked-2k
```

Board identity and image size are never inferred. `--board` is mandatory: the
caller supplies the board and image, and the selected board sets the required
extent. Equal-sized bytes load as selected even if authored for another board:
F8, F8SC and E0 each accept 8192 bytes, but a different selection can change
execution. The accepted values and exact extents are:

| `--board` | Extent (bytes) | Banks |
|---|---|---|
| `unbanked-4k` | 4096 | 1 |
| `unbanked-2k` | 2048 | 1 |
| `f8-8k` | 8192 | 2 |
| `f6-16k` | 16384 | 4 |
| `f4-32k` | 32768 | 8 |
| `f8sc-8k` | 8192 | 2 |
| `f6sc-16k` | 16384 | 4 |
| `f4sc-32k` | 32768 | 8 |
| `e0-8k` | 8192 | 8 |

E0 uses eight 1 KiB banks in four 1 KiB windows, with three independently
selected windows and a fixed final window. F8SC, F6SC and F4SC each add one
shared 128-byte volatile RAM array to their respective F-series banking.

The host takes each extent from `twx_cartridge_get_info`. It reads at most the
largest extent plus one byte (32769) from a regular file, so an oversized file
is refused without reading it whole, and a file of the wrong extent is refused
before the core is called. A refusal prints fixed text, for example
`ROM must be exactly 8192 bytes for --board f8-8k`, which contains no path. No
window opens until arguments and a readable local regular file of the exact
board extent are valid. To play the small original [F8 game](../../docs/f8game.md)
after building it as that document describes:

```sh
build/sdl3/twx_sdl3_host --rom PATH_TO_BUILT_IMAGE --board f8-8k
```

For the paired F6/F4 Beacon Relay fixture build and launch commands, see the
[Beacon Relay guide](../../docs/beacon-relay.md).

`--help` prints the profile and controls without opening a session.
SDL stays in its system installation; moving the native prefix is not a bundled
SDL runtime distribution. If the system package is outside CMake's usual search,
set `SDL3_DIR` to its existing CONFIG directory.

Controls: Arrows move; hold Space to fire; hold R for guest Reset and S for guest
Select; P pauses or resumes; F5 reboots; F6 saves state; F7 resumes saved state;
drop a same-board ROM to replace; Esc quits. Window close also quits. Physical
scancodes are used; S is Select, with no WASD alias. Guest Reset/Select are held
levels; F5 restarts the native machine with its cartridge retained. Every
repeated keydown is ignored.
Ctrl-C/SIGINT and SIGTERM also exit through ordinary resource teardown.

F6 writes the current machine state to `continue.tws` in SDL's per-user
preference directory for `twentysixhundo` ([SDL_GetPrefPath](https://wiki.libsdl.org/SDL3/SDL_GetPrefPath)).
This is one app-wide slot shared across cartridges; it stores machine state and
never copies or modifies cartridge files. Saving again replaces the slot after
the complete new file has been written and closed, with no confirmation prompt.
An ordinary write, close, or replacement failure keeps the previous complete
file. This is not a crash-durability guarantee.

F7 resumes only when the saved profile, board, image extent, and cartridge
content identity match the currently loaded cartridge. The fixed window title
reports a missing save or a refused resume without showing a path. A refusal
leaves the current machine, pause state, and picture unchanged, so play can
continue. New saves use 692-byte format-8 (NTSC) or format-9 (PAL) snapshots.
The host accepts exact extents 372, 374, 386, 393, 561, 562 and 692 bytes,
paired respectively with formats 1, 2, 3, 4, 5, 6/7 and 8/9. Formats 6/8
require NTSC and 7/9 require PAL; formats 1–5 require a matching profile.
Formats 1–7 admit only the five original board identities. A bounded file read
precedes the native decoder's domain, region and identity checks. The current
[format 8/9 reference](../../docs/snapshot-format-v8.md) and historical contracts are documented
in the [native snapshot format](../../docs/snapshot-format.md),
[format 2](../../docs/snapshot-format-v2.md),
[format 3](../../docs/snapshot-format-v3.md),
[format 4](../../docs/snapshot-format-v4.md), and
[format 5](../../docs/snapshot-format-v5.md),
[format 6](../../docs/snapshot-format-v6.md), and
[format 7](../../docs/snapshot-format-v7.md) references; incompatible state
layout or meaning changes require a new format version. The checked file
backend currently supports POSIX systems and refuses state file operations on
other platforms.

The native package supports NTSC Diagnostic, NTSC Color and PAL Color profiles.
This SDL3 host supports all nine boards in the table above with NTSC Color or
PAL Color; it does not expose the Diagnostic profile. The snapshot contains mutable guest continuation state, including the
CPU, RIOT, TIA/audio phases, selected bank, guest clock, frame observer, and
logical inputs. It binds to the loaded profile, board, exact image extent, and
cartridge digest, while excluding the ROM bytes and all host presentation,
device, physical-input, and wall-clock state. Every release advertising a
snapshot format reads valid matching files for that format; a future
incompatible wire or state meaning change requires a new format version. See the
[native API contract](../../docs/native-api.md#machine-snapshots) and the
[paired qualification record](../../docs/qualification.md) for the full
contract and evidence limits.

SuperChip boards have 128 bytes of volatile cartridge RAM, included in
`continue.tws` with their selectors; E0 selectors are included too. Fresh load
and replacement clear SuperChip RAM, while reset retains it. This machine-state
slot is not battery-backed game progress: durable cartridge RAM needs a
separate contract.

Pause and focus loss clear held inputs and queued/partial sound while keeping
the completed image. Focus gain stays paused: press P, then press guest keys
afresh. A successful F7 keeps the existing running or paused status and the last
complete image until the restored machine produces a complete new frame. It
clears stale queued audio and partial PCM history, resets pacing after file I/O,
and sends the seven saved logical input levels through the first successful
native advance. A mapped key already held when F7 is pressed remains suppressed
until its release, including when the restored machine is paused; a fresh press
then updates that control. F5 and accepted replacement discard partial
raster/audio and restart guest time, retaining the complete image until a new
complete frame exists.
Each dropped local file is handled synchronously for the chosen board. Dropping
a same-board file replaces the cartridge and restarts; dropping a file with
another board's extent is refused with the fixed text above, naming the current
board. A failed open, nonregular file, wrong extent, read/close failure or
native refusal leaves the prior session playable. No path or cartridge name appears in status text.
The host never alters cartridge content or writes sidecar metadata. Its only
persistent output is the explicit native machine-state slot described above.

The region is explicit: `--region ntsc` or `--region pal`, with `ntsc` as the
default, selects the machine profile and the presentation row. An NTSC session
publishes a 160x192 crop at 59.922743 fps; a PAL session publishes a 160x228
crop at the exact PAL frame rate; both present a centered 4:3 area with nearest
integer scaling and black bars. The exact PAL figures, crop and derivation are
in [`docs/pal-profile.md`](../../docs/pal-profile.md). The canvas uses the
documented 128-entry palette in
[`docs/video-presentation.md`](../../docs/video-presentation.md); `--palette
ntsc|pal` selects a table and is presentation-only, never changing the region,
the profile, the geometry or the audio. It adds no overlays or launcher. The
palette is a deterministic project-authored conversion, not measured composite/CRT
color or original hardware.
The admitted game's normal single-player source draws the inactive P1 score black-on-black; the host preserves those guest pixels.

Some software waits on a timer before its first VSYNC. Until the first frame
boundary after a start, reboot, replacement or resume, the presentation allows
600 lines (NTSC) or 632 (PAL) without one; after it, 320 or 352. A longer run
without a boundary stops the host.

Audio is the core-owned band-limited integer output stage: a 64-phase,
16-tap Q23 resampler with an exact528000/39375000 rational accumulator, a Q30
high-pass with pole1070934451 and an int16 clamp. The host copies the core
accessor's int16 mono stream once per advance and scales it to 48 kHz mono
native-endian F32 with `sample/32768.0f`; no host resampler, filter or second
conversion path exists. A4096-clock chunk produces at most55 frames in the
core's1024-sample scratch. Pause, focus loss, reboot, replacement and fatal stop
clear only the per-call host buffer; the persistent core stage state survives
them, and refused replacement retains it.

Pacing anchors each frame to an absolute monotonic deadline using exact nominal
39375000/11 guest clocks per second, and rebases the anchor on overrun. At most
four4096-clock advances run per event turn, with events polled between chunks.
VSync is off. The host carries underflow, wakeup and overrun counters: a sleep
that wakes with no work owed counts an underflow, a sleep that wakes with work
owed counts a wakeup, and a lag of more than one59736-clock frame (or more than
100ms of elapsed time) counts an overrun and rebases wall time without skipping
guest execution. When caught up, the host sleeps toward the next frame deadline
remainder, clamped to1-4ms, instead of a fixed2ms tick. Repeated overruns
indicate degraded pacing rather than realtime performance.

One main-thread producer prefills the initially paused AudioStream and resumes
it after copying PCM. Input is capped at19200bytes; overflow clears stale input
and is counted. Queue/query/device failures stop through owned cleanup. Queue
bytes and the maximum admitted input-byte count are not device latency: SDL
reports [queued input bytes](https://wiki.libsdl.org/SDL3/SDL_GetAudioStreamQueued),
and [Put copies unconverted input](https://wiki.libsdl.org/SDL3/SDL_PutAudioStreamData).
Destroying the [owning stream closes its device](https://wiki.libsdl.org/SDL3/SDL_OpenAudioDeviceStream).

Canonical local verification (uses the already admitted local DASM archive):

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -DTWX_ENABLE_SDL3_HOST=ON -P scripts/check.cmake
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz \
  -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake
```

The check stages an external consumer against a relocated exact native package,
forces dummy video/audio before SDL initialization, validates actual drivers and
uses hidden software rendering. It covers real pushed events, fixed status and
diagnostics, bounded file reads and failure cleanup. The installed event lane
proves F6/F7 refusal and restore paths, including matching cartridge identity,
saved inputs, audio and pacing reset, held-key release, and complete-frame
publication. Files and controls have separate required lanes. Sanitizer checks
use the same production seams and installed pipeline. Synthetic events do not
prove a physical keyboard, display, speaker or controller. Other platforms and
minimum tool/SDL versions remain unqualified; the opened-file implementation
currently supports POSIX systems and refuses file admission elsewhere. No
real-device launch is performed by automation. Full mode requires every native
and host lane; the paired command
requires separate full markers in regular and ASan+UBSan runs. Omitting the
flag retains the SDL-free headless route. Focused development selectors remain
available but cannot establish full qualification. See the
[qualification guide](../../docs/sdl3-qualification.md) for current evidence and
independent review limits.
The separate [bounded performance observation](../../docs/sdl3-performance.md)
retains the exact tested Release host and admitted cartridge. That receipt's
retained command is historical performance evidence, not the current owner path.
For the current-commit build and launch commands, see the
[owner playable proof guide](../../docs/owner-playable-proof.md).

This owner path can open a real window and audio device. Automated checks
always force both dummy drivers first. When both selected drivers are dummy,
the ordinary product path also requires hidden/software output and validates
the actual drivers. Its tested terminal-signal exits use no automation CLI flag.
The `installed_sdl3_pcm`, `installed_sdl3_pacing` and
`installed_sdl3_audio_queue` lanes add independent fractional integration,
fake-clock/event bounds, deterministic fake-queue failures and actual dummy
submission/clear/teardown. Each focused selector executes every currently
registered host lane, alongside the required core and installed consumer lanes.

The project-owned tests use the rights-reviewed corrected-source 2048 fixture;
source admission, changes and generated-byte provenance are documented in
[the fixture record](../../tests/fixtures/game2048/NOTICE.md). No upstream game
binary, cover art or private cartridge collection is supplied by this host.
SDL is separately maintained under its [zlib license](https://github.com/libsdl-org/SDL/blob/main/LICENSE.txt).
The shared library integration follows [SDL's CMake guidance](https://github.com/libsdl-org/SDL/blob/main/docs/README-cmake.md).
Event semantics follow [KeyboardEvent](https://wiki.libsdl.org/SDL3/SDL_KeyboardEvent)
and [PollEvent](https://wiki.libsdl.org/SDL3/SDL_PollEvent). Dropped paths are borrowed
SDL storage: they are read synchronously and never freed by this application;
the inspected release behavior is in [SDL 3.4.10 drop events](https://github.com/libsdl-org/SDL/blob/release-3.4.10/src/events/SDL_dropevents.c)
and [temporary event memory](https://github.com/libsdl-org/SDL/blob/release-3.4.10/src/events/SDL_events.c).
