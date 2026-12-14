#!/bin/sh
# Host orchestrator for the Linux x86_64 libretro build lane.
#
# Usage:
#   sh scripts/check-libretro.sh [--release-only|--sanitized-only]
#                                [--tests <regex>] [--provision-only]
#                                [--dasm-archive <path>]
#
# The default runs a prepare lane (provision DASM and build the admitted Beacon
# Relay F6/F4 images once), then the release lane and the sanitized lane. The
# first invocation builds the project-named image with network access. Each lane
# run is offline (--network none) with the repository mounted read-only, the
# verified DASM archive mounted read-only, and a token-owned output directory.
# The output directory is removed only when this run's ownership marker matches.
# Both build modes run the fail-closed libretro inventory lane; its result is
# part of the reported LIBRETRO_LANE_PASS counts.
set -eu

usage() {
    echo "usage: $0 [--release-only|--sanitized-only] [--tests <regex>] [--provision-only] [--dasm-archive <path>]" >&2
}

mode=both
regex='^libretro_'
provision_only=0
dasm_archive=''

while [ "$#" -gt 0 ]; do
    case "$1" in
        --release-only) mode=release; shift ;;
        --sanitized-only) mode=sanitized; shift ;;
        --tests)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            regex=$2
            shift 2
            ;;
        --dasm-archive)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            dasm_archive=$2
            shift 2
            ;;
        --provision-only) provision_only=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown argument: $1" >&2; usage; exit 2 ;;
    esac
done

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$script_dir/.." && pwd)
image=twx-libretro-build:ubuntu24.04

# The DASM source archive is a host-supplied build input. It is never
# downloaded: the host verifies the pinned digest before the read-only mount.
dasm_sha256=7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1
if [ -z "$dasm_archive" ]; then
    dasm_archive="$repo/build/inputs/dasm-v2.20.18.tar.gz"
else
    case "$dasm_archive" in
        /*) ;;
        *) dasm_archive="$repo/$dasm_archive" ;;
    esac
fi
[ -f "$dasm_archive" ] || {
    echo "LIBRETRO_LANE_FAIL: DASM archive not found: $dasm_archive" >&2
    echo "  Obtain the commit archive and verify SHA-256 $dasm_sha256." >&2
    exit 1
}
if command -v sha256sum >/dev/null 2>&1; then
    dasm_actual=$(sha256sum "$dasm_archive" | awk '{print $1}')
elif command -v shasum >/dev/null 2>&1; then
    dasm_actual=$(shasum -a 256 "$dasm_archive" | awk '{print $1}')
else
    echo "LIBRETRO_LANE_FAIL: neither sha256sum nor shasum is available" >&2
    exit 1
fi
[ "$dasm_actual" = "$dasm_sha256" ] || {
    echo "LIBRETRO_LANE_FAIL: DASM archive digest mismatch: expected $dasm_sha256, got $dasm_actual" >&2
    exit 1
}
echo "TWX_LIBRETRO_DASM_ARCHIVE_SHA256: $dasm_sha256"

built_here=0
if ! docker image inspect "$image" >/dev/null 2>&1; then
    echo "TWX_LIBRETRO_IMAGE_BUILD: $image"
    docker build --platform linux/amd64 -t "$image" \
        -f "$repo/scripts/docker/libretro.Dockerfile" "$repo/scripts/docker"
    echo "TWX_LIBRETRO_IMAGE_READY: $image"
    built_here=1
fi

# The image tag is mutable, so record the image ID and fail closed when it does
# not match the recorded qualification identity. A fresh build cannot reproduce
# the recorded config digest, so its ID is accepted only for provisioning or
# when the caller explicitly supplies the identity to check with
# TWX_LIBRETRO_IMAGE_ID; the in-container lane still asserts the recorded
# toolchain versions. Provisioning prints the built ID so the caller can record
# it before the next full run.
image_id=$(docker image inspect "$image" --format '{{.Id}}')
expected_image_id=${TWX_LIBRETRO_IMAGE_ID:-sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d}
echo "TWX_LIBRETRO_IMAGE_ID: $image_id"

# Provisioning is allowed to establish a new identity; it must exit before the
# assertion so a fresh host can provision successfully.
if [ "$provision_only" -eq 1 ]; then
    exit 0
fi

if [ "$built_here" -eq 0 ] || [ -n "${TWX_LIBRETRO_IMAGE_ID:-}" ]; then
    if [ "$image_id" != "$expected_image_id" ]; then
        echo "LIBRETRO_LANE_FAIL: image ID drift for $image: expected $expected_image_id, got $image_id" >&2
        echo "  Set TWX_LIBRETRO_IMAGE_ID to the rebuilt image ID only after re-recording the qualification evidence." >&2
        exit 1
    fi
fi

token="$(date +%s)-$$"
out="$repo/build/docker-libretro-$token"
mkdir -p "$out"
printf '%s\n' "$token" > "$out/.twx-libretro-owner"

cleanup() {
    status=$?
    trap - EXIT INT TERM
    if [ -f "$out/.twx-libretro-owner" ] \
        && [ "$(cat "$out/.twx-libretro-owner")" = "$token" ]; then
        rm -rf "$out"
    fi
    exit "$status"
}
trap cleanup EXIT INT TERM

run_lane() {
    lane=$1
    docker run --rm \
        --name "twx-libretro-build-$token-$lane" \
        --platform linux/amd64 \
        --network none \
        --user "$(id -u):$(id -g)" \
        -e HOME=/tmp \
        -v "$repo:/src:ro" \
        -v "$out:/out" \
        -v "$dasm_archive:/inputs/dasm.tar.gz:ro" \
        -w /src \
        "$image" \
        sh /src/scripts/check-libretro-lane.sh /src /out "$lane" "$regex" \
            /inputs/dasm.tar.gz
}

release_count=0
sanitized_count=0

# The prepare lane provisions DASM from the verified archive and builds the
# admitted F6/F4 images once; both build modes configure against them.
run_lane prepare

if [ "$mode" = release ] || [ "$mode" = both ]; then
    run_lane release
    release_count=$(cat "$out/lane-release.count")
fi

if [ "$mode" = sanitized ] || [ "$mode" = both ]; then
    run_lane sanitized
    sanitized_count=$(cat "$out/lane-sanitized.count")
fi

echo "LIBRETRO_LANE_PASS: release=$release_count sanitized=$sanitized_count"
