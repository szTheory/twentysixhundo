#!/bin/sh
# Fail-closed verifier for a libretro release archive.
#
# Usage:
#   sh scripts/verify-release-artifact.sh <archive.tar.gz> <display-version> \
#       [--expect-sha256 <hex>]
#
# The caller supplies an already-built release archive. This script never
# downloads content and never modifies the archive: it verifies the sibling
# .sha256 (when present) and the optional expected digest, then extracts the
# archive inside the pinned Linux x86_64 image and re-runs the artifact and
# core-info contracts against the extracted members. Every missing tool,
# malformed argument or unexpected result is a hard failure, never a skip.
set -eu

usage() {
    echo "usage: $0 <archive.tar.gz> <display-version> [--expect-sha256 <hex>]" >&2
}

fail() {
    echo "RELEASE_ARTIFACT_FAIL: $*" >&2
    exit 1
}

archive=
display_version=
expect_sha256=

while [ "$#" -gt 0 ]; do
    case "$1" in
        --expect-sha256)
            [ "$#" -ge 2 ] || { usage; fail "missing value for --expect-sha256"; }
            expect_sha256=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        -*)
            usage
            fail "unknown argument: $1"
            ;;
        *)
            if [ -z "$archive" ]; then
                archive=$1
            elif [ -z "$display_version" ]; then
                display_version=$1
            else
                usage
                fail "unexpected argument: $1"
            fi
            shift
            ;;
    esac
done

if [ -z "$archive" ] || [ -z "$display_version" ]; then
    usage
    fail "missing required argument"
fi

case "$display_version" in
    v?*) ;;
    *) fail "display version must start with 'v': $display_version" ;;
esac

[ -f "$archive" ] || fail "archive is not a file: $archive"

if [ -n "$expect_sha256" ]; then
    case "$expect_sha256" in
        *[!0-9a-f]*) fail "expect-sha256 must be 64 lowercase hex characters" ;;
    esac
    [ "${#expect_sha256}" -eq 64 ] \
        || fail "expect-sha256 must be 64 lowercase hex characters"
fi

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$script_dir/.." && pwd)
archive_dir=$(CDPATH= cd -- "$(dirname -- "$archive")" && pwd)
archive_base=$(basename -- "$archive")
archive_path="$archive_dir/$archive_base"

# The image tag is mutable, so assert the recorded identity before any
# container runs. TWX_LIBRETRO_IMAGE_ID supplies a re-recorded override.
image=twx-libretro-build:ubuntu24.04
expected_image_id=${TWX_LIBRETRO_IMAGE_ID:-sha256:ca69ab0b67f53a18b43c0bdda3b5a49c23bb1a6a46de8c77b060dec21b6b678d}

command -v docker >/dev/null 2>&1 || fail "docker is not available"
docker image inspect "$image" >/dev/null 2>&1 \
    || fail "pinned image is not available: $image"
image_id=$(docker image inspect "$image" --format '{{.Id}}')
[ "$image_id" = "$expected_image_id" ] \
    || fail "image ID drift for $image: expected $expected_image_id, got $image_id"

out=$(mktemp -d) || fail "mktemp failed"
cleanup() {
    status=$?
    trap - EXIT INT TERM
    rm -rf "$out"
    exit "$status"
}
trap cleanup EXIT INT TERM

sha256_of() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{print $1}'
    else
        fail "neither sha256sum nor shasum is available"
    fi
}

# Verify the sibling .sha256, when present, in a temporary directory so the
# archive directory is never written.
if [ -f "$archive_path.sha256" ]; then
    sibling="$out/sibling"
    mkdir -p "$sibling"
    cp "$archive_path" "$sibling/$archive_base" \
        || fail "could not stage the archive for checksum verification"
    cp "$archive_path.sha256" "$sibling/$archive_base.sha256" \
        || fail "could not stage the sibling .sha256 for verification"
    if command -v sha256sum >/dev/null 2>&1; then
        ( cd "$sibling" && sha256sum -c "$archive_base.sha256" >/dev/null ) \
            || fail "sibling .sha256 does not match the archive"
    elif command -v shasum >/dev/null 2>&1; then
        ( cd "$sibling" && shasum -a 256 -c "$archive_base.sha256" >/dev/null ) \
            || fail "sibling .sha256 does not match the archive"
    else
        fail "neither sha256sum nor shasum is available"
    fi
    rm -rf "$sibling"
fi

archive_sha256=$(sha256_of "$archive_path")
if [ -n "$expect_sha256" ]; then
    [ "$archive_sha256" = "$expect_sha256" ] \
        || fail "archive sha256 $archive_sha256 does not match expected $expect_sha256"
fi

# The in-container verifier runs as the invoking user against a read-only
# repository mount and a read-only archive directory. It extracts the archive,
# requires exactly one core and one .info, builds the dlopen lifecycle harness
# and runs both contracts on the extracted members.
cat > "$out/verify-inside.sh" <<'INSIDE'
set -eu
src=$1
archive=$2
display_version=$3
extract=$4
build=$5

mkdir -p "$extract"
tar -xzf "$archive" -C "$extract" \
    || { echo "RELEASE_ARTIFACT_FAIL: archive is not a readable .tar.gz" >&2; exit 1; }

core_count=$(find "$extract" -type f -name twx_libretro.so | wc -l | tr -d ' ')
info_count=$(find "$extract" -type f -name twx_libretro.info | wc -l | tr -d ' ')
[ "$core_count" -eq 1 ] \
    || { echo "RELEASE_ARTIFACT_FAIL: archive must contain exactly one twx_libretro.so, found $core_count" >&2; exit 1; }
[ "$info_count" -eq 1 ] \
    || { echo "RELEASE_ARTIFACT_FAIL: archive must contain exactly one twx_libretro.info, found $info_count" >&2; exit 1; }
core=$(find "$extract" -type f -name twx_libretro.so)
info=$(find "$extract" -type f -name twx_libretro.info)

cmake -S "$src" -B "$build" \
    -DCMAKE_BUILD_TYPE=Release \
    -DTWX_BUILD_LIBRETRO=ON \
    -DBUILD_TESTING=OFF >/dev/null
cmake --build "$build" --target twx_libretro_dlopen_lifecycle >/dev/null
harness="$build/hosts/libretro/twx_libretro_dlopen_lifecycle"
[ -x "$harness" ] \
    || { echo "RELEASE_ARTIFACT_FAIL: dlopen lifecycle harness was not built" >&2; exit 1; }

sh "$src/tests/libretro/artifact_contract.sh" \
    "$core" "$src/tests/libretro/expected-exports.txt"
sh "$src/tests/libretro/core_info_contract.sh" \
    "$info" \
    --core-name "$core" \
    --abi "$harness" \
    --display-version "$display_version"
INSIDE

docker run --rm \
    --platform linux/amd64 \
    --network none \
    --user "$(id -u):$(id -g)" \
    -e HOME=/tmp \
    -v "$repo:/src:ro" \
    -v "$archive_dir:/in:ro" \
    -v "$out:/out" \
    -w /src \
    "$image" \
    sh /out/verify-inside.sh /src "/in/$archive_base" "$display_version" \
        /out/extract /out/build \
    || fail "container verification failed"

echo "RELEASE_ARTIFACT_VERIFIED: archive_sha256=$archive_sha256 display_version=$display_version core=twx_libretro.so info=twx_libretro.info"
