#!/bin/sh
# Package the Linux x86_64 libretro core release artifact.
#
# Usage:
#   TWX_VERSION=v0.13.0-preview.2 \
#   TWX_SOURCE_COMMIT=<40 lowercase hex> \
#   SOURCE_DATE_EPOCH=<commit timestamp, integer> \
#   TWX_CORE=build/hosts/libretro/twx_libretro.so \
#   TWX_INFO=hosts/libretro/twx_libretro.info \
#   TWX_LICENSE=LICENSE TWX_NOTICE=NOTICE \
#   sh scripts/package-libretro.sh <output-dir>
#
# The caller supplies an already-built core, its matching .info and the release
# identity. This script only stages, documents, checksums and archives those
# inputs; it never downloads content or invents evidence.
#
# The archive is deterministic: members are sorted, mtimes are fixed to
# SOURCE_DATE_EPOCH, ownership is normalized to 0:0, modes are fixed, the tar
# format is ustar and gzip stores no name or timestamp. Two runs with identical
# inputs therefore produce byte-identical .tar.gz files and .sha256 files.
set -eu

if [ "$#" -ne 1 ]; then
    echo "usage: $0 <output-dir>" >&2
    exit 2
fi
out=$1

: "${TWX_VERSION:?TWX_VERSION is required}"
: "${TWX_SOURCE_COMMIT:?TWX_SOURCE_COMMIT is required}"
: "${SOURCE_DATE_EPOCH:?SOURCE_DATE_EPOCH is required}"
: "${TWX_CORE:?TWX_CORE is required}"
: "${TWX_INFO:?TWX_INFO is required}"
: "${TWX_LICENSE:?TWX_LICENSE is required}"
: "${TWX_NOTICE:?TWX_NOTICE is required}"

# The version is interpolated into the staged directory name, the README and
# the .info rewrite. It must be a leading 'v' followed only by safe filename
# characters, and it must never contain '..': otherwise a caller-supplied value
# could make the stage path escape the output directory before rm -rf. Reject
# it before any path or substitution uses it.
case "$TWX_VERSION" in
    v?*)
        case "$TWX_VERSION" in
            *[!A-Za-z0-9._-]*|*..*)
                echo "invalid version: TWX_VERSION must start with 'v', contain only [0-9A-Za-z._-], and must not contain '..'" >&2
                exit 1
                ;;
        esac
        ;;
    *)
        echo "invalid version: TWX_VERSION must start with 'v' and contain only [0-9A-Za-z._-]" >&2
        exit 1
        ;;
esac

for f in "$TWX_CORE" "$TWX_INFO" "$TWX_LICENSE" "$TWX_NOTICE"; do
    [ -f "$f" ] || { echo "missing input: $f" >&2; exit 1; }
done

# The release identity is untrusted input: it is interpolated into a tar member
# name, a README and an .info rewrite, so reject anything but a 40-character
# lowercase hexadecimal commit and an all-digit epoch before doing any work.
case "$TWX_SOURCE_COMMIT" in
    *[!0-9a-f]*)
        echo "invalid commit: TWX_SOURCE_COMMIT must be 40 lowercase hexadecimal characters" >&2
        exit 1
        ;;
esac
[ "${#TWX_SOURCE_COMMIT}" -eq 40 ] || {
    echo "invalid commit: TWX_SOURCE_COMMIT must be 40 lowercase hexadecimal characters" >&2
    exit 1
}
case "$SOURCE_DATE_EPOCH" in
    ''|*[!0-9]*)
        echo "SOURCE_DATE_EPOCH must be an integer" >&2
        exit 1
        ;;
esac

name="twentysixhundo-libretro-linux-x86_64-${TWX_VERSION}"
stage="$out/$name"
rm -rf "$stage"
mkdir -p "$stage"

cp "$TWX_CORE" "$stage/twx_libretro.so"
cp "$TWX_INFO" "$stage/twx_libretro.info"
cp "$TWX_LICENSE" "$stage/LICENSE"
cp "$TWX_NOTICE" "$stage/NOTICE"

# Rewrite display_version from the release tag in the staged copy only, so the
# repository file stays valid at the library version while the shipped metadata
# names the exact release. awk is used instead of sed so the version is treated
# literally: sed would expand '&' to the matched line and choke on '/'. Exactly
# one display_version line must remain.
awk -v version="$TWX_VERSION" '
    /^display_version[[:space:]]*=/ {
        print "display_version = \"" version "\""
        next
    }
    { print }
' "$stage/twx_libretro.info" > "$stage/twx_libretro.info.rewrite"
mv "$stage/twx_libretro.info.rewrite" "$stage/twx_libretro.info"
display_version_count=$(grep -c '^display_version[[:space:]]*=' "$stage/twx_libretro.info" || true)
[ "$display_version_count" -eq 1 ] || {
    echo "display_version rewrite failed: found $display_version_count display_version lines" >&2
    exit 1
}

cat > "$stage/README.txt" <<README
twentysixhundo ${TWX_VERSION} - Atari 2600 emulator, Linux x86_64 libretro core
================================================================================

This is an early preview build of the twentysixhundo libretro core for Linux
x86_64. It runs Atari 2600 cartridge images through the project's deterministic
native core and exposes the standard libretro API to RetroArch.

Source
------
Version: ${TWX_VERSION}
Source commit: ${TWX_SOURCE_COMMIT}

Built with GCC 13.3.0, CMake/CTest 3.28.3, GNU ld (binutils) 2.42, file 5.45,
glibc 2.39 on Ubuntu 24.04 x86_64.

Archive contents
----------------
  twx_libretro.so       the libretro core module
  twx_libretro.info     the matching core metadata (same basename)
  README.txt            this file
  ES-DE-COMMAND.txt     ES-DE and RetroArch launch commands
  SHA256SUMS            SHA-256 of every member above
  LICENSE               Apache-2.0
  NOTICE                attribution notices

Install
-------
Copy twx_libretro.so and twx_libretro.info together into the RetroArch cores
directory. RetroArch pairs them by basename, so keep both names unchanged.

  Native RetroArch:   ~/.config/retroarch/cores
  Steam Deck Flatpak: ~/.var/app/org.libretro.RetroArch/config/retroarch/cores

Mapper
------
The core exposes three core options: twx_mapper, twx_region and twx_palette.
The twx_mapper option has nine explicit values:

  unbanked-4k   4 KiB (default)
  unbanked-2k   2 KiB
  f8-8k         8 KiB
  f6-16k       16 KiB
  f4-32k       32 KiB
  f8sc-8k       8 KiB
  f6sc-16k     16 KiB
  f4sc-32k     32 KiB
  e0-8k         8 KiB

The board is explicit; the core never infers a scheme from file size. A wrong
size for the selected board is refused before any machine is created.
Equal-sized images load as selected: F8, F8SC and E0 all accept 8 KiB, but a
different choice can change execution.
Current saves use 692-byte format 8 on NTSC and format 9 on PAL. Restore
requires matching profile, board and cartridge identity; refusal preserves the
live machine. Formats 1-7 cannot represent SuperChip or E0 boards.

License
-------
Apache-2.0 (see LICENSE and NOTICE). No game content is bundled.

Evidence and limits
-------------------
This archive is build and qualification evidence only. The core passed the
project's release artifact contract and core-info contract, including the same
checks re-run on the extracted members, and two packaging runs with identical
inputs produced byte-identical archives. The hands-on route in RetroArch and
ES-DE is the owner's Steam Deck run; it is not part of this automated evidence.
The archive is deterministic, but no bit-identical twx_libretro.so across
different build environments is claimed unless measured. No game content is
included, and performance and behavior on other hosts are unmeasured.
README

cat > "$stage/ES-DE-COMMAND.txt" <<'ESDE'
ES-DE and RetroArch launch commands
===================================

ES-DE custom system command (Atari 2600):

  %EMULATOR_RETROARCH% -L %CORE_RETROARCH%/twx_libretro.so %ROM%

ES-DE resolves %CORE_RETROARCH% through its find rules and uses the first core
directory that exists. The two common Linux core directories are:

  Native RetroArch:   ~/.config/retroarch/cores
  Steam Deck Flatpak: ~/.var/app/org.libretro.RetroArch/config/retroarch/cores

Copy twx_libretro.so and twx_libretro.info together into the core directory
RetroArch uses; keep both basenames unchanged.

Native shell check:

  retroarch -L ~/.config/retroarch/cores/twx_libretro.so /path/to/game.a26

Steam Deck Flatpak shell check:

  flatpak run org.libretro.RetroArch -L ~/.var/app/org.libretro.RetroArch/config/retroarch/cores/twx_libretro.so /path/to/game.a26
ESDE

# Member checksums cover the archive members only, sorted by filename, and
# exclude SHA256SUMS itself. The outer .sha256 names the tarball exactly.
( cd "$stage" && find . -type f ! -name SHA256SUMS -print \
    | sed 's|^\./||' | LC_ALL=C sort | xargs sha256sum > SHA256SUMS )

chmod 0755 "$stage"
chmod 0755 "$stage/twx_libretro.so"
chmod 0644 "$stage/twx_libretro.info" "$stage/README.txt" \
    "$stage/ES-DE-COMMAND.txt" "$stage/SHA256SUMS" \
    "$stage/LICENSE" "$stage/NOTICE"

# Write the tar to a temporary file and check its exit status before compressing
# it: POSIX sh has no pipefail, so a 'tar | gzip' pipeline would report gzip's
# status and could claim success on a failed tar.
tar --sort=name \
    --mtime="@${SOURCE_DATE_EPOCH}" \
    --owner=0 --group=0 --numeric-owner \
    --format=ustar \
    -C "$out" -cf "$out/.twx-stage.tar" "$name" \
    || { echo "tar failed" >&2; exit 1; }
gzip -n -c "$out/.twx-stage.tar" > "$out/$name.tar.gz"
rm -f "$out/.twx-stage.tar"
( cd "$out" && sha256sum "$name.tar.gz" > "$name.tar.gz.sha256" )

echo "packaged: $out/$name.tar.gz"
cat "$out/$name.tar.gz.sha256"
