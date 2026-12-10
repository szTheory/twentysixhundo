#!/bin/sh
# One documented, path-free owner launch command for the Beacon Relay F6/F4
# images built by scripts/build-owner-proof.cmake.
#
#   scripts/launch-beacon-relay.sh f6
#   scripts/launch-beacon-relay.sh f4
#   scripts/launch-beacon-relay.sh f6 --check
#
# The board is always the explicit argument and is never inferred from image
# size. The launcher resolves build/owner-proof/current, validates the 40-hex
# commit, reads the path-free identities.txt with sed only, refuses a forced or
# actual dummy/offscreen/empty driver, re-hashes the exact driver probe, host and
# image, and execs the host so SIGINT/SIGTERM reach it directly. No absolute or
# personal path is printed. With --check it performs the same preflight and
# prints OWNER_LAUNCH_READY without opening a window or execing the host.

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
PROOF="$ROOT/build/owner-proof"

die() {
    printf 'OWNER_LAUNCH_REFUSED: %s\n' "$1" >&2
    exit 4
}

CHECK=0
if [ "$#" -eq 2 ] && [ "$2" = "--check" ]; then
    CHECK=1
elif [ "$#" -ne 1 ]; then
    printf 'usage: scripts/launch-beacon-relay.sh f6|f4 [--check]\n' >&2
    exit 2
fi

case "$1" in
    f6) BOARD=f6-16k; SHORT=f6 ;;
    f4) BOARD=f4-32k; SHORT=f4 ;;
    *)
        printf 'usage: scripts/launch-beacon-relay.sh f6|f4 [--check]\n' >&2
        exit 2
        ;;
esac

[ -f "$PROOF/current" ] || die "no current owner-proof build; run the documented build command"
COMMIT=$(sed -n '1p' "$PROOF/current")
printf '%s' "$COMMIT" | grep -Eq '^[0-9a-f]{40}$' || die "invalid current commit pointer"
COMMIT_ROOT="$PROOF/$COMMIT"
[ -f "$COMMIT_ROOT/identities.txt" ] || die "missing identities.txt"

read_field() {
    sed -n "s/^$1=//p" "$COMMIT_ROOT/identities.txt" | sed -n '1p'
}

HOST_REL=$(read_field host)
HOST_SHA=$(read_field host_sha256)
PROBE_REL=$(read_field probe)
PROBE_SHA=$(read_field probe_sha256)
F6_REL=$(read_field f6)
F4_REL=$(read_field f4)
F6_SHA=$(read_field f6_sha256)
F4_SHA=$(read_field f4_sha256)
if [ "$SHORT" = "f6" ]; then
    IMAGE_REL="$F6_REL"
    IMAGE_SHA="$F6_SHA"
else
    IMAGE_REL="$F4_REL"
    IMAGE_SHA="$F4_SHA"
fi
MANIFEST_COMMIT=$(read_field commit)
[ "$MANIFEST_COMMIT" = "$COMMIT" ] || die "manifest commit does not match current"

# Validate the repo-relative manifest paths before resolving them under the
# commit root. The manifest is bounded untrusted input: never source or eval it.
case "$HOST_REL" in
    ""|/*|*..*|*';'*|*'
'*) die "unsafe host path in identities" ;;
esac
case "$PROBE_REL" in
    ""|/*|*..*|*';'*|*'
'*) die "unsafe probe path in identities" ;;
esac
case "$IMAGE_REL" in
    ""|/*|*..*|*';'*|*'
'*) die "unsafe image path in identities" ;;
esac
case "$HOST_SHA" in
    ""|*[!0-9a-f]*) die "invalid host hash in identities" ;;
esac
case "$PROBE_SHA" in
    ""|*[!0-9a-f]*) die "invalid probe hash in identities" ;;
esac
case "$IMAGE_SHA" in
    ""|*[!0-9a-f]*) die "invalid image hash in identities" ;;
esac
[ "${#HOST_SHA}" -eq 64 ] || die "invalid host hash length in identities"
[ "${#PROBE_SHA}" -eq 64 ] || die "invalid probe hash length in identities"
[ "${#IMAGE_SHA}" -eq 64 ] || die "invalid image hash length in identities"

# SDL 3.4.10 treats SDL_VIDEO_DRIVER and SDL_AUDIO_DRIVER as comma-separated
# fallback lists. Refuse any token that forces the dummy driver.
for VAR in SDL_VIDEO_DRIVER SDL_AUDIO_DRIVER; do
    VALUE=$(printenv "$VAR" 2>/dev/null || true)
    if [ -n "${VALUE:-}" ]; then
        OLDIFS=$IFS
        IFS=','
        for TOKEN in $VALUE; do
            TOKEN=$(printf '%s' "$TOKEN" | tr -d '[:space:]' | tr '[:upper:]' '[:lower:]')
            if [ "$TOKEN" = "dummy" ]; then
                IFS=$OLDIFS
                die "$VAR forces dummy; unset it for the human lane"
            fi
        done
        IFS=$OLDIFS
    fi
done

# Re-hash the exact artifacts against the manifest. macOS ships shasum;
# sha256sum is the portable fallback.
if command -v shasum >/dev/null 2>&1; then
    HASH_KIND=shasum
elif command -v sha256sum >/dev/null 2>&1; then
    HASH_KIND=sha256sum
else
    die "no SHA-256 tool available"
fi
hash_file() {
    case "$HASH_KIND" in
        shasum) shasum -a 256 "$1" | cut -d' ' -f1 ;;
        sha256sum) sha256sum "$1" | cut -d' ' -f1 ;;
    esac
}

# The probe reports the actually selected drivers without creating a window or
# opening an audio stream. It is authoritative; the environment check is only
# an early refusal. Hash the probe against the manifest before executing it.
PROBE="$COMMIT_ROOT/$PROBE_REL"
[ -f "$PROBE" ] || die "driver probe is missing"
[ "$(hash_file "$PROBE")" = "$PROBE_SHA" ] || die "probe hash mismatch"
[ -x "$PROBE" ] || die "driver probe is not executable"
PROBE_OUTPUT=$("$PROBE" 2>&1) || die "driver probe failed"
VIDEO=$(printf '%s\n' "$PROBE_OUTPUT" | sed -n 's/^TWX_DRIVER_PROBE: video=\([^ ]*\) audio=.*$/\1/p' | sed -n '1p')
AUDIO=$(printf '%s\n' "$PROBE_OUTPUT" | sed -n 's/^TWX_DRIVER_PROBE: video=[^ ]* audio=\(.*\)$/\1/p' | sed -n '1p')
case "$VIDEO" in
    ""|-|dummy|offscreen) die "video driver '$VIDEO' is not a real window driver" ;;
esac
case "$AUDIO" in
    ""|-|dummy) die "audio driver '$AUDIO' is not a real audio driver" ;;
esac
HOST_PATH="$COMMIT_ROOT/$HOST_REL"
IMAGE_PATH="$COMMIT_ROOT/$IMAGE_REL"
[ -f "$HOST_PATH" ] || die "host artifact is missing"
[ -f "$IMAGE_PATH" ] || die "image artifact is missing"
[ "$(hash_file "$HOST_PATH")" = "$HOST_SHA" ] || die "host hash mismatch"
[ "$(hash_file "$IMAGE_PATH")" = "$IMAGE_SHA" ] || die "image hash mismatch"

if [ "$CHECK" -eq 1 ]; then
    printf 'OWNER_LAUNCH_READY: commit=%s board=%s video=%s audio=%s host_sha256_ok=1 image_sha256_ok=1\n' \
        "$COMMIT" "$BOARD" "$VIDEO" "$AUDIO"
    exit 0
fi

printf 'OWNER_PROOF: commit=%s video=%s audio=%s\n' "$COMMIT" "$VIDEO" "$AUDIO" >&2
exec "$HOST_PATH" --rom "$IMAGE_PATH" --board "$BOARD"
