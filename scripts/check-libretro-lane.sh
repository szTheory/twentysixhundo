#!/bin/sh
# In-container lane for the Linux x86_64 libretro core.
#
# Usage: sh check-libretro-lane.sh <src> <out> <mode> <ctest-regex> [dasm-archive]
#
# The source tree is mounted read-only; every generated file goes under <out>.
# Every required tool, artifact assertion and ctest result fails closed.
#
# Modes:
#   prepare    provision DASM from the verified archive and build the admitted
#              Beacon Relay F6/F4 images once into <out>/beacon, printing the
#              image SHA-256 for each board; both build modes reuse them
#   release    build with TWX_ENABLE_SANITIZERS=OFF, run the release artifact
#              contract, then the matching ctest lanes
#   sanitized  build the module and harness with ASan/UBSan, verify the
#              sanitizer NEEDED entries, then run the lifecycle lanes with
#              ASAN_OPTIONS/UBSAN_OPTIONS; the release artifact contract is
#              excluded because a sanitized module necessarily needs libasan
#              and libubsan
#
# The sanitized module is loaded only by the sanitized harness, never by
# RetroArch. Each build mode writes <out>/lane-<mode>.count with its passing
# lane count so the host orchestrator can report both modes in one run.
set -eu

if [ "$#" -lt 4 ] || [ "$#" -gt 5 ]; then
    echo "usage: $0 <src> <out> <mode> <ctest-regex> [dasm-archive]" >&2
    exit 2
fi
src=$1
out=$2
mode=$3
regex=$4
dasm_archive=${5:-/inputs/dasm.tar.gz}

fail() {
    echo "LIBRETRO_LANE_FAIL: $*" >&2
    exit 1
}

for tool in cmake ctest readelf nm ldd file gcc ld; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing required tool: $tool"
done

# Assert the toolchain recorded in the qualification evidence. A rebuilt image
# with a different compiler, CMake, binutils, file or glibc fails closed here
# instead of silently changing the evidence while the lane still passes.
assert_tool_version() {
    name=$1
    actual=$2
    expected=$3
    [ "$actual" = "$expected" ] \
        || fail "toolchain drift: $name expected $expected, got ${actual:-<none>}"
    echo "TWX_LIBRETRO_TOOLCHAIN: $name=$actual"
}

assert_tool_version gcc "$(gcc -dumpfullversion)" 13.3.0
assert_tool_version cmake "$(cmake --version | sed -n '1s/^cmake version //p')" 3.28.3
assert_tool_version binutils "$(ld --version | sed -n '1s/.*) //p')" 2.42
assert_tool_version file "$(file --version | sed -n '1s/^file-//p')" 5.45
assert_tool_version glibc "$(ldd --version | sed -n '1s/.*) //p')" 2.39

# report_value <report> <key>: print the single string value a generated CMake
# report assigns to <key>. A missing report or an absent key is a lane failure.
report_value() {
    [ -f "$1" ] || fail "missing admission report: $1"
    sed -n "s/^set($2 \"\\(.*\\)\")$/\\1/p" "$1"
}

# read_images loads the F6/F4 image paths from the prepare lane's admission
# reports and fails closed when the prepare lane did not run.
read_images() {
    f6_report="$out/beacon/f6-16k/admission-report.cmake"
    f4_report="$out/beacon/f4-32k/admission-report.cmake"
    f6_image=$(report_value "$f6_report" TWX_BEACON_REPORT_IMAGE)
    f4_image=$(report_value "$f4_report" TWX_BEACON_REPORT_IMAGE)
    [ -n "$f6_image" ] && [ -n "$f4_image" ] \
        || fail "an admission report has no image path"
}

# run_lane_ctest <build> <regex> <log> <exclude-or-empty> <mode-tag>
run_lane_ctest() {
    build=$1
    re=$2
    log=$3
    exclude=$4
    tag=$5

    if [ "$tag" = sanitized ]; then
        set -- env \
            ASAN_OPTIONS=detect_leaks=1:verify_asan_link_order=1:abort_on_error=1:halt_on_error=1 \
            UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:abort_on_error=1 \
            ctest --test-dir "$build" --verbose -R "$re"
    else
        set -- ctest --test-dir "$build" --verbose -R "$re"
    fi
    if [ -n "$exclude" ]; then
        set -- "$@" -E "$exclude"
    fi

    if ! "$@" > "$log" 2>&1; then
        cat "$log" >&2
        fail "ctest failed in $tag mode"
    fi
    cat "$log"

    passed=$(sed -n \
        's/.*tests passed, *[0-9][0-9]* tests failed out of *\([0-9][0-9]*\).*/\1/p' \
        "$log" | tail -n 1)
    [ -n "$passed" ] || fail "could not read the passing test count in $tag mode"
    echo "$passed" > "$out/lane-$tag.count"
    echo "LIBRETRO_LANE_MODE_PASS: mode=$tag tests=$passed"
}

# The full lane selection (the default ^libretro_ regex) must include the
# fail-closed inventory lane in both modes. A focused --tests filter is a
# development convenience and is not required to run it.
require_inventory() {
    log=$1
    tag=$2
    case "$regex" in
        '^libretro_')
            grep -q 'LIBRETRO_INVENTORY_PASS' "$log" \
                || fail "libretro inventory lane did not pass in $tag mode"
            ;;
    esac
}

case "$mode" in
prepare)
    beacon_root="$out/beacon"
    mkdir -p "$beacon_root"
    [ -f "$dasm_archive" ] || fail "the DASM archive is not mounted at $dasm_archive"
    cmake -DTWX_DASM_ARCHIVE="$dasm_archive" -DTWX_DASM_PREFIX="$out/dasm" \
        -P "$src/scripts/provision-dasm.cmake"
    [ -x "$out/dasm/bin/dasm" ] || fail "DASM was not provisioned into the lane output"
    for board in f6-16k f4-32k; do
        cmake -DTWX_BEACON_BOARD="$board" \
            -DTWX_BEACON_WORK_DIR="$beacon_root/$board" \
            -DTWX_DASM_EXECUTABLE="$out/dasm/bin/dasm" \
            -DTWX_DASM_PROVENANCE="$out/dasm/dasm-provenance.cmake" \
            -P "$src/scripts/build-beacon-relay.cmake"
        report="$beacon_root/$board/admission-report.cmake"
        admitted=$(report_value "$report" TWX_BEACON_REPORT_ADMITTED)
        [ "$admitted" = "TRUE" ] \
            || fail "the $board admission report is not admitted"
        image_sha=$(report_value "$report" TWX_BEACON_REPORT_IMAGE_SHA256)
        [ -n "$image_sha" ] \
            || fail "the $board admission report has no image digest"
        echo "LIBRETRO_BEACON_IMAGE: board=$board image_sha256=$image_sha"
    done
    ;;
release)
    read_images
    build="$out/release"

    # The release lane proves the image guard non-vacuously: a configure that
    # omits TWX_BEACON_F4_IMAGE must fail and name the missing variable.
    guard_log="$out/configure-guard.log"
    if cmake -S "$src" -B "$out/configure-guard" \
        -DBUILD_TESTING=ON \
        -DTWX_BUILD_LIBRETRO=ON \
        -DTWX_ENABLE_SANITIZERS=OFF \
        -DCMAKE_BUILD_TYPE=Release \
        -DTWX_BEACON_F6_IMAGE="$f6_image" > "$guard_log" 2>&1; then
        fail "a configure that omits TWX_BEACON_F4_IMAGE was accepted"
    fi
    grep -q 'BEACON_IMAGE_REQUIRED' "$guard_log" \
        || fail "the negative configure failed without BEACON_IMAGE_REQUIRED"
    echo "LIBRETRO_BEACON_IMAGE_GUARD_PASS: omitted=TWX_BEACON_F4_IMAGE"

    cmake -S "$src" -B "$build" \
        -DBUILD_TESTING=ON \
        -DTWX_BUILD_LIBRETRO=ON \
        -DTWX_ENABLE_SANITIZERS=OFF \
        -DCMAKE_BUILD_TYPE=Release \
        -DTWX_BEACON_F6_IMAGE="$f6_image" \
        -DTWX_BEACON_F4_IMAGE="$f4_image"
    cmake --build "$build" --target \
        twx_libretro twx_libretro_dlopen_lifecycle twx_libretro_mapper_options \
        twx_libretro_palette_option \
        twx_libretro_region_option \
        twx_libretro_video_frame twx_libretro_video_fallback \
        twx_libretro_title_control_12 \
        twx_libretro_audio_frame twx_libretro_audio_parity \
        twx_libretro_audio_parity_pal \
        twx_libretro_zero_allocation \
        twx_libretro_audio_lifecycle \
        twx_libretro_savestate \
        twx_libretro_runahead \
        twx_libretro_restore_continuity \
        twx_libretro_board_state \
        twx_libretro_input_contract \
        twx_libretro_input_reset \
        twx_libretro_latency \
        twx_libretro_beacon_route \
        fixture_layout_validation

    artifact="$build/hosts/libretro/twx_libretro.so"
    [ -f "$artifact" ] || fail "artifact missing: $artifact"

    # The release artifact contract and its named negative controls live in
    # tests/libretro/artifact_contract.sh; the single export list is
    # tests/libretro/expected-exports.txt. Run it before the longer ctest step.
    sh "$src/tests/libretro/artifact_contract.sh" \
        "$artifact" "$src/tests/libretro/expected-exports.txt"

    run_lane_ctest "$build" "$regex" "$out/ctest-release.log" "" release
    require_inventory "$out/ctest-release.log" release
    ;;
sanitized)
    read_images
    build="$out/sanitized"
    cmake -S "$src" -B "$build" \
        -DBUILD_TESTING=ON \
        -DTWX_BUILD_LIBRETRO=ON \
        -DTWX_ENABLE_SANITIZERS=ON \
        -DCMAKE_BUILD_TYPE=Release \
        -DTWX_BEACON_F6_IMAGE="$f6_image" \
        -DTWX_BEACON_F4_IMAGE="$f4_image"
    cmake --build "$build" --target \
        twx_libretro twx_libretro_dlopen_lifecycle twx_libretro_mapper_options \
        twx_libretro_palette_option \
        twx_libretro_region_option \
        twx_libretro_video_frame twx_libretro_video_fallback \
        twx_libretro_title_control_12 \
        twx_libretro_audio_frame twx_libretro_audio_parity \
        twx_libretro_audio_parity_pal \
        twx_libretro_zero_allocation \
        twx_libretro_audio_lifecycle \
        twx_libretro_savestate \
        twx_libretro_runahead \
        twx_libretro_restore_continuity \
        twx_libretro_board_state \
        twx_libretro_input_contract \
        twx_libretro_input_reset \
        twx_libretro_latency \
        twx_libretro_beacon_route \
        fixture_layout_validation

    artifact="$build/hosts/libretro/twx_libretro.so"
    [ -f "$artifact" ] || fail "sanitized artifact missing: $artifact"
    # GCC 13.3 on Ubuntu 24.04 provides libasan.so.8 and libubsan.so.1.
    readelf -d "$artifact" | grep -q 'libasan\.so\.8' \
        || fail "sanitized artifact lacks libasan.so.8"
    readelf -d "$artifact" | grep -q 'libubsan\.so\.1' \
        || fail "sanitized artifact lacks libubsan.so.1"

    # The sanitized lane excludes the release-only artifact and packaging
    # contracts because a sanitized module necessarily needs libasan.so.8 and
    # libubsan.so.1, which both contracts reject as unexpected NEEDED entries.
    run_lane_ctest "$build" "$regex" "$out/ctest-sanitized.log" \
        '^libretro_(api_contract|packaging_contract)' sanitized
    require_inventory "$out/ctest-sanitized.log" sanitized
    ;;
*)
    fail "unknown lane mode: $mode"
    ;;
esac
