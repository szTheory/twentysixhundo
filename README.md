# twentysixhundo

`twentysixhundo` is an experimental Atari 2600 emulator core with a portable C
API. The current local delivery normally boots and plays the rights-reviewed
corrected 2 KiB 2048 2600 derivative through an optional installed-package SDL3
host. It also retains the deterministic 4 KiB diagnostic profile. Compatibility
is limited to the admitted workload and selected digital behavior.

The working planning record is private and is not part of this repository; see
[planning records](docs/planning-records.md).

## Build and reproduce the local evidence

Requirements are CMake 3.21 or newer and a C17 compiler. The currently
qualified target is macOS arm64 with Apple Clang 21.0.0.21000101 and CMake /
CTest 4.4.3. Other platforms and the CMake minimum version are candidates until
the same checks run there; see [qualification evidence](docs/qualification.md).

From a clean checkout or worktree, keep the pinned DASM archive listed in
[`tests/fixtures/game2048/NOTICE.md`](tests/fixtures/game2048/NOTICE.md) under
the ignored `build/inputs/` directory, verify its SHA-256, and pass its local
path explicitly:

```sh
cmake -E make_directory build/inputs
curl -L --fail --output build/inputs/dasm-v2.20.18.tar.gz \
  https://github.com/dasm-assembler/dasm/archive/e629d260b92dd8d2b5c2ff11cbbc6265ebb46946.tar.gz
shasum -a 256 build/inputs/dasm-v2.20.18.tar.gz
# Expected: 7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/check.cmake
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/qualify.cmake
cmake -P scripts/perf.cmake
```

The default headless check builds the C17 core, runs the required core lanes,
installs and relocates the package, then builds and runs one external C17
consumer. It builds DASM from a fresh extraction of the supplied archive and
does not fetch or reuse a previously provisioned tool. Qualification performs
fresh regular and ASan/UBSan canonical runs with that same explicit archive
input.
The performance command measures bounded, source-derived diagnostic
workloads. Exact results, fixture hashes, limits and unrun candidates are in
[`docs/qualification.md`](docs/qualification.md) and
[`docs/performance.md`](docs/performance.md).

## Banked cartridges, the F8 game and board selection

Besides the unbanked 2 KiB and 4 KiB boards, the core supports banked F8 (8 KiB),
F6 (16 KiB), F4 (32 KiB), their SuperChip variants, and E0 (8 KiB), selected by explicit board id and
described by `twx_cartridge_get_info`; the hotspot rules and their sources are in
[hardware timing](docs/hardware-timing.md#banked-cartridge-hotspot-access-semantics)
and the [native API](docs/native-api.md#cartridge-boards). The small original
[F8 game](docs/f8game.md) demonstrates the F8 board, and the SDL3 host selects
all nine boards with `--board` (see the [host guide](hosts/sdl3/README.md)).
The CPU's external test vectors are described in
[oracle provenance](docs/oracle-provenance.md). The banked core's cost against the
earlier release is recorded in [the performance record](docs/performance-v0.3.md).
No commercial-title compatibility is claimed.

## Play the admitted title and qualify the optional host

The [SDL3 host guide](hosts/sdl3/README.md) gives the exact retained local
Release executable/ROM launch command, standalone installed-package build,
controls and recovery behavior. The core has no SDL dependency; the optional
host uses an installed SDL3 development/runtime package. The observed local
SDK is 3.4.10. Keyboard controls are arrows, Space (Fire), held R/S (guest
Reset/Select), P (pause/resume), F5 (native reboot), and Esc (quit).

The canonical full-host local check and paired qualification are:

```sh
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/check.cmake
cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -DTWX_ENABLE_SDL3_HOST=ON -P scripts/qualify.cmake
```

These retain all mandatory core/native-consumer checks and add the SDL host
lanes. Automated SDL runs force dummy video/audio before initialization and
use hidden software rendering. They do not establish physical display, input
or audibility quality. See [host qualification](docs/sdl3-qualification.md)
and [correctness-held performance](docs/sdl3-performance.md) for evidence and
limits. The default commands above remain the SDL-free headless route.

## Build and consume the installed C library

Build and install the static package:

```sh
cmake -S . -B build/package -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/package --config Release
cmake --install build/package --prefix build/install --config Release
```

An adopter's CMake project uses the exported target and public umbrella header:

```cmake
cmake_minimum_required(VERSION 3.21)
project(my_diagnostic_runner LANGUAGES C)

find_package(twentysixhundo 0.3.0 EXACT CONFIG REQUIRED)
add_executable(my_diagnostic_runner main.c)
set_target_properties(my_diagnostic_runner PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(my_diagnostic_runner PRIVATE twentysixhundo::core)
```

Configure it with `-DCMAKE_PREFIX_PATH=build/install`. The version and API are
experimental; exact-version package matching avoids implying ABI stability.
See [native API build and package details](docs/native-api.md).

The runner owns its machine and exact 4096-byte cartridge buffer. After the
application reads and validates a source-authored or otherwise permitted image
into `cartridge_bytes`, a minimal public-call sequence inside `main` is:

```c
#include <stdint.h>
#include "twentysixhundo/twentysixhundo.h"

uint8_t cartridge_bytes[4096]; /* fill with the validated image before loading */
twx_machine *machine = NULL;
twx_input input = {0};
twx_av_sample samples[100];
twx_output_buffers output = {
    samples, 100u, TWX_CAPTURE_VIDEO | TWX_CAPTURE_AUDIO
};
twx_advance_result result;

if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK) {
    return 1;
}
if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K,
                               cartridge_bytes, 4096u) != TWX_OK) {
    twx_machine_destroy(machine);
    return 1;
}
if (twx_machine_advance(machine, &input, 100u, &output, &result) != TWX_OK ||
    result.consumed_color_clocks != 100u || result.samples_written != 100u) {
    twx_machine_destroy(machine);
    return 1;
}
twx_machine_destroy(machine);
```

The `cartridge_bytes` array is application-owned. A caller reading a file must
check the exact length before loading; the API copies accepted content. Destroy
the machine once and do not use its handle afterward. Full ownership,
replacement/reset postconditions, refusal behavior and output extents are
specified in the [native API contract](docs/native-api.md).

## Supported machine boundary

The diagnostic profile is `TWX_PROFILE_NTSC_DIAGNOSTIC`: a deterministic
linear unbanked 4 KiB cartridge, a 3:1 color-clock/CPU-cycle ratio, joystick P0
directions/fire, and logical console Reset/Select inputs. The exact
`twx_machine_advance` budget is positive and at most 65,536 color clocks per
call. Callers choose the budget directly; progress does not wait for a frame.

Each captured color clock produces one `twx_av_sample` with a raw color code,
HBLANK/VBLANK/VSYNC flags, and two raw audio-channel levels. Requested output
channels require a non-null buffer large enough for the full requested budget.
The result reports requested and consumed clocks, valid channels, sample
extent, stop reason, guest clock and observed frame boundaries. A frame
boundary is an observer result, not a pacing mechanism. Preflight refusals
preserve machine state and caller output. Unsupported guest execution returns
a truthful consumed prefix and stop reason.

The additive `TWX_PROFILE_NTSC_COLOR` supports the admitted game
with explicit `TWX_CART_UNBANKED_2K` or `TWX_CART_UNBANKED_4K` board selection,
composed playfield/player pixels and reached audio modes 1/4/8. Profile and
board choice remain separate. Its timing, unsupported TIA-read behavior and
authored host palette/crop are bounded model policies; see the
[game qualification](docs/game2048-qualification.md).

F8, F6 and F4 banked boards are selected only by explicit ids
(`TWX_CART_BANKED_F8_8K`, `TWX_CART_BANKED_F6_16K`, `TWX_CART_BANKED_F4_32K`)
with sizes reported by `twx_cartridge_get_info`; the F-series probe images
(8, 16 and 32 KiB) are listed in the
[fixture provenance record](tests/fixtures/PROVENANCE.md).

Diagnostic audio qualification covers the selected deterministic two-channel
mode-4 model and its reference-edge/phase policy. Modes outside each profile's
qualified subset may stop execution at the next reference edge.
Output is raw model data, not analog sound, television presentation or a
physical-console capture. The CPU executes the 151 documented NMOS opcode bytes and refuses the other
105 with an explicit stop; this is differential evidence, not a claim to run
commercial titles. Cartridge schemes outside the supported finite set are
refused.
Read [hardware timing and model assumptions](docs/hardware-timing.md) for the
details.

## Source-authored diagnostics and rights

The canonical check builds `diagnostic_recipe` from project-authored C. For
example, with `BUILD_TESTING=ON`, the `diagnostic_recipe` target emits a boot
fixture using `diagnostic_recipe <output-file> boot`. Its variants are finite
and source-listed. The fourteen admitted 4096-byte images are rebuilt and
checked against exact SHA-256 identities in
[`tests/fixtures/PROVENANCE.md`](tests/fixtures/PROVENANCE.md). Expected guest
results are maintained separately from emulator output.

The admitted homebrew derivative has separate pinned source, generated-byte
rights and exclusions in its [fixture notice](tests/fixtures/game2048/NOTICE.md).
Its normal scoring replay is separate from CPU-seeded celebration/game-over
scenarios. No upstream ROM, cover art or attributed GPL startup excerpt is used.

The diagnostics contain no commercial game, firmware, copied emulator source
or downloaded media. Their source and generated bytes are project-authored for
local diagnostic use; no redistribution right is asserted. Project license,
visibility, publication channel and release decisions remain open. The
qualification and local acceptance evidence does not authorize publication or
distribution.
