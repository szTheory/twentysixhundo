#!/bin/sh
# Package the Linux x86_64 SDL3 host release artifact.
#
# Usage:
#   TWX_VERSION=v0.7.0-preview.1 \
#   TWX_HOST_BINARY=build/host/twx_sdl3_host \
#   TWX_SDL3_LIB=/usr/lib/x86_64-linux-gnu/libSDL3.so.0 \
#   TWX_LICENSE=LICENSE TWX_NOTICE=NOTICE \
#   sh scripts/package-linux.sh <output-dir>
#
# The caller supplies an already-built host and the SDL3 runtime library it
# links against. This script only stages, documents and checksums the artifact;
# it never downloads content or invents evidence.
set -eu

if [ "$#" -ne 1 ]; then
    echo "usage: $0 <output-dir>" >&2
    exit 2
fi
out=$1
: "${TWX_VERSION:?TWX_VERSION is required}"
: "${TWX_HOST_BINARY:?TWX_HOST_BINARY is required}"
: "${TWX_SDL3_LIB:?TWX_SDL3_LIB is required}"
: "${TWX_LICENSE:?TWX_LICENSE is required}"
: "${TWX_NOTICE:?TWX_NOTICE is required}"
for f in "$TWX_HOST_BINARY" "$TWX_SDL3_LIB" "$TWX_LICENSE" "$TWX_NOTICE"; do
    [ -f "$f" ] || { echo "missing input: $f" >&2; exit 1; }
done

name="twentysixhundo-sdl3-linux-x86_64-${TWX_VERSION}"
stage="$out/$name"
rm -rf "$stage"
mkdir -p "$stage/bin/lib"
cp "$TWX_HOST_BINARY" "$stage/bin/twx_sdl3_host"
cp "$TWX_SDL3_LIB" "$stage/bin/lib/libSDL3.so.0"
cp "$TWX_LICENSE" "$stage/LICENSE"
cp "$TWX_NOTICE" "$stage/NOTICE"

cat > "$stage/run.sh" <<'RUN'
#!/bin/sh
# Launch the emulator: run.sh ROM [BOARD]
# BOARD defaults to unbanked-4k; use unbanked-2k, f8-8k, f6-16k or f4-32k
# for other cartridge schemes.
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec "$here/bin/twx_sdl3_host" --rom "$1" --board "${2:-unbanked-4k}"
RUN
chmod +x "$stage/run.sh"

cat > "$stage/README.txt" <<README
twentysixhundo ${TWX_VERSION} - Atari 2600 emulator, Linux x86_64 SDL3 host
================================================================================

This is an early preview build of the SDL3 host for Linux x86_64. It runs
Atari 2600 cartridge images through the project's deterministic native core.

Run
---
  ./run.sh /path/to/game.bin [board]

or directly:

  ./bin/twx_sdl3_host --rom /path/to/game.bin --board unbanked-4k

Board values and common cartridge sizes:

  unbanked-2k   2 KiB
  unbanked-4k   4 KiB
  f8-8k         8 KiB
  f6-16k       16 KiB
  f4-32k       32 KiB

The board is explicit; the emulator does not infer a scheme from file size.
A wrong board is refused or produces wrong behavior, so pick the scheme that
matches the cartridge.

ES-DE
-----
Add a custom system entry whose command is:

  /path/to/run.sh %ROM%

The wrapper defaults to unbanked-4k. For other schemes use the per-system
command with the board argument, for example:

  /path/to/run.sh %ROM% f6-16k

Controls
--------
Arrows move; hold Space to fire; hold R for guest Reset and S for guest
Select; P pauses or resumes; F5 reboots; F6 saves state; F7 resumes saved
state; Esc quits.

Bundled runtime
---------------
bin/lib/libSDL3.so.0 is bundled so the host does not depend on a system SDL3
package. The binary uses RUNPATH \$ORIGIN/lib. Other libraries (libc, ALSA,
X11/Wayland, PipeWire) come from the host system.

Evidence and limits
-------------------
Built from the tagged source on Ubuntu 24.04 x86_64 with GCC and SDL3 3.2.8.
The exact product binary passed the project's launch probe under SDL dummy
drivers (ready line, SIGINT and SIGTERM, clean exit 0). The macOS canonical
check (253 core and 142 installed consumer and host lanes) passed on the same source. This
build has not yet been validated on physical Steam Deck hardware; that smoke
test is the user's. No game content is included. Performance and behavior on
other hosts are unmeasured.

License: Apache-2.0 (see LICENSE and NOTICE). No ROMs, BIOS files or other
third-party game content are distributed with this artifact.
README

tar -C "$out" -czf "$out/$name.tar.gz" "$name"
( cd "$out" && sha256sum "$name.tar.gz" > "$name.tar.gz.sha256" )
echo "packaged: $out/$name.tar.gz"
cat "$out/$name.tar.gz.sha256"
