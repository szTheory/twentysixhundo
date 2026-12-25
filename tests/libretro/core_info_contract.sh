#!/bin/sh
# Core metadata contract for the shipped twx_libretro.info.
#
# Usage:
#   sh tests/libretro/core_info_contract.sh <info> --core-name <twx_libretro.so> \
#       [--abi <twx_libretro_dlopen_lifecycle>] [--display-version <version>] \
#       [--control <case>]
#
# Positive mode asserts the .info is basename-matched to the core, carries every
# required flat key with its exact value (including savestate=true and
# savestate_features=deterministic), and agrees with the live adapter. With --abi
# the lifecycle harness runs in --abi-values mode and the adapter-fixed values
# (valid_extensions, need_fullpath, serialize_size, geometry, fps, sample_rate,
# library_name, library_version) are compared, so drift in either direction
# fails closed. With --display-version the shipped display_version must equal the
# release tag; without it the value must equal the adapter's library_version.
#
# Every missing tool, malformed field or unexpected result is a hard failure,
# never a skip.
set -eu
LC_ALL=C
export LC_ALL

usage() {
    echo "usage: $0 <info> --core-name <twx_libretro.so> [--abi <harness>] [--display-version <version>] [--control <case>]" >&2
}

fail() {
    echo "LIBRETRO_INFO_FAIL: $*" >&2
    exit 1
}

info=
core_name=
abi=
display_version=
control=

while [ "$#" -gt 0 ]; do
    case "$1" in
        --core-name)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            core_name=$2
            shift 2
            ;;
        --abi)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            abi=$2
            shift 2
            ;;
        --display-version)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            display_version=$2
            shift 2
            ;;
        --control)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            control=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        -*)
            echo "unknown argument: $1" >&2
            usage
            exit 2
            ;;
        *)
            if [ -z "$info" ]; then
                info=$1
            else
                echo "unexpected argument: $1" >&2
                usage
                exit 2
            fi
            shift
            ;;
    esac
done

[ -n "$info" ] || { usage; exit 2; }

for tool in grep sed awk sort mktemp cmp basename; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing required tool: $tool"
done

work=$(mktemp -d) || fail "mktemp failed"
trap 'rm -rf "$work"' EXIT

# value <key>: print the single double-quoted value of <key> in $info. A key
# that appears zero times is "missing field"; more than once is "duplicate
# key"; a matching line whose value is not exactly one double-quoted string is
# "unquoted value". A genuinely empty quoted value such as permissions = "" is
# accepted.
value() {
    key=$1
    count=$(grep -c "^[[:space:]]*${key}[[:space:]]*=" "$info" || true)
    if [ "$count" -eq 0 ]; then
        fail "missing field: $key"
    fi
    if [ "$count" -gt 1 ]; then
        fail "duplicate key: $key"
    fi
    line=$(grep "^[[:space:]]*${key}[[:space:]]*=" "$info" || true)
    extracted=$(printf '%s\n' "$line" \
        | sed -n "s/^[[:space:]]*${key}[[:space:]]*=[[:space:]]*\"\(.*\)\"[[:space:]]*$/\1/p")
    if [ -z "$extracted" ]; then
        # Distinguish a valid empty quoted value from an unquoted one.
        printf '%s\n' "$line" \
            | grep -q "^[[:space:]]*${key}[[:space:]]*=[[:space:]]*\"\"[[:space:]]*$" \
            || fail "unquoted value for $key"
    fi
    printf '%s\n' "$extracted"
}

# abi_value <key>: print the single value the --abi-values mode reported.
abi_value() {
    key=$1
    count=$(printf '%s\n' "$abi_output" | grep -c "^${key}=" || true)
    [ "$count" -eq 1 ] || fail "abi field $key appears $count times (expected 1)"
    printf '%s\n' "$abi_output" | sed -n "s/^${key}=//p"
}

# check_positive <info> <core-name> <abi> <display-version>
# Runs the full contract. Invoked in a subshell by the controls so a deliberate
# failure exits only that subshell.
check_positive() {
    info=$1
    core_name=$2
    abi=$3
    display_version=$4

    [ -f "$info" ] || fail "info file missing: $info"
    [ -n "$core_name" ] || fail "--core-name is required"
    [ -f "$core_name" ] || fail "core module missing: $core_name"

    info_base=$(basename "$info" .info)
    core_base=$(basename "$core_name" .so)
    [ "$info_base" = "$core_base" ] \
        || fail "basename mismatch: $info_base vs $core_base"

    abi_output=
    if [ -n "$abi" ]; then
        [ -f "$abi" ] || fail "abi harness missing: $abi"
        abi_output=$("$abi" --abi-values "$core_name") \
            || fail "abi harness failed for $core_name"
    fi

    # Assign every required value first so a missing, duplicate or unquoted key
    # fails with its own diagnostic before any comparison runs.
    supported=$(value supported_extensions)
    needs_fullpath=$(value needs_fullpath)
    savestate=$(value savestate)
    savestate_features=$(value savestate_features)
    license_value=$(value license)
    permissions=$(value permissions)
    core_options=$(value core_options)
    core_options_version=$(value core_options_version)
    corename=$(value corename)
    display_name=$(value display_name)
    description=$(value description)
    authors=$(value authors)
    categories=$(value categories)
    shipped_version=$(value display_version)
    savestate_features_count=$(grep -c 'savestate_features' "$info" || true)

    # The adapter comparison for supported_extensions runs before the static
    # value assertion and is authoritative for that key, so adapter drift is
    # reported as adapter drift rather than as a static mismatch.
    if [ -n "$abi" ]; then
        [ "$supported" = "$(abi_value valid_extensions)" ] \
            || fail "supported_extensions does not match the adapter"
        [ "$needs_fullpath" = "$(abi_value need_fullpath)" ] \
            || fail "needs_fullpath does not match the adapter"
        [ "$(abi_value library_name)" = "twentysixhundo" ] \
            || fail "adapter library_name is not twentysixhundo"
        [ "$(abi_value library_version)" = "0.13.0" ] \
            || fail "adapter library_version is not 0.13.0"
        if [ "$savestate" = "true" ]; then
            [ "$savestate_features" = "deterministic" ] \
                || fail "savestate_features is not deterministic"
            [ "$(abi_value serialize_size)" = "692" ] \
                || fail "adapter serialize_size is not 692 while savestate is true"
            [ "$(abi_value serialize_returns_false)" = "false" ] \
                || fail "adapter serialize does not return true"
            [ "$(abi_value unserialize_returns_false)" = "false" ] \
                || fail "adapter unserialize does not return true"
        fi
        [ "$(abi_value base_width)" = "160" ] \
            || fail "adapter base_width is not 160"
        [ "$(abi_value base_height)" = "192" ] \
            || fail "adapter base_height is not 192"
        [ "$(abi_value max_width)" = "160" ] \
            || fail "adapter max_width is not 160"
        [ "$(abi_value max_height)" = "192" ] \
            || fail "adapter max_height is not 192"
        [ "$(abi_value fps)" = "59.922743" ] \
            || fail "adapter fps is not 59.922743"
        [ "$(abi_value sample_rate)" = "48000.000000" ] \
            || fail "adapter sample_rate is not 48000.000000"
    fi

    [ "$supported" = "a26|bin" ] \
        || fail "supported_extensions is not a26|bin"
    [ "$license_value" = "Apache-2.0" ] || fail "license is not Apache-2.0"
    [ "$permissions" = "" ] || fail "permissions is not empty"
    [ "$savestate" = "true" ] || fail "savestate is not true"
    [ "$needs_fullpath" = "false" ] || fail "needs_fullpath is not false"
    [ "$core_options" = "true" ] || fail "core_options is not true"
    [ "$core_options_version" = "2.0" ] \
        || fail "core_options_version is not 2.0"
    [ "$corename" = "twentysixhundo" ] || fail "corename is not twentysixhundo"

    [ -n "$display_name" ] || fail "display_name is empty"
    [ "$description" = "A deterministic Atari 2600 emulator core with an explicit nine-value cartridge mapper, an explicit ntsc or pal region option, and deterministic savestates over the native 692-byte snapshot (format 8 for NTSC, format 9 for PAL)." ] \
        || fail "description does not name the nine-value mapper and snapshot contract"
    [ -n "$authors" ] || fail "authors is empty"
    [ -n "$categories" ] || fail "categories is empty"

    [ "$savestate_features_count" -eq 1 ] \
        || fail "savestate_features must appear exactly once"

    if [ -n "$display_version" ]; then
        [ "$shipped_version" = "$display_version" ] \
            || fail "display_version is not $display_version"
    else
        [ -n "$abi" ] || fail "--display-version or --abi is required"
        [ "$shipped_version" = "$(abi_value library_version)" ] \
            || fail "display_version does not match the adapter library_version"
    fi

    printf 'LIBRETRO_INFO_PASS: basename=%s license=Apache-2.0 core_options=2.0 display_version=%s geometry=160x192 fps=59.922743 sample_rate=48000\n' \
        "$info_base" "$shipped_version"
}

if [ -z "$control" ]; then
    check_positive "$info" "$core_name" "$abi" "$display_version"
    exit 0
fi

[ -f "$info" ] || fail "info file missing: $info"

# expect_fail <case> <reason-substring> <command...>
# Passes only when the command exits non-zero and prints
# "LIBRETRO_INFO_FAIL: <reason-substring>".
expect_fail() {
    case_name=$1
    reason=$2
    shift 2
    if output=$("$@" 2>&1); then
        fail "control $case_name accepted a wrong fixture"
    fi
    case "$output" in
        *"LIBRETRO_INFO_FAIL: $reason"*) ;;
        *)
            fail "control $case_name produced an unexpected diagnostic: $output"
            ;;
    esac
    upper=$(printf '%s' "$case_name" | tr 'a-z' 'A-Z')
    echo "LIBRETRO_INFO_CONTROL_${upper}_PASS"
}

# control_fixture <case> <sed-expression>: copy the real .info into a per-case
# directory as twx_libretro.info and apply a mutation, so the basename stays
# matched and only the targeted drift is exercised.
control_fixture() {
    case_name=$1
    expression=$2
    mkdir -p "$work/$case_name"
    sed "$expression" "$info" > "$work/$case_name/twx_libretro.info" \
        || fail "control $case_name fixture mutation failed"
    printf '%s\n' "$work/$case_name/twx_libretro.info"
}

case "$control" in
    wrong_basename)
        mkdir -p "$work/wrong_basename"
        cp "$info" "$work/wrong_basename/twentysixhundo.info"
        expect_fail wrong_basename "basename mismatch" \
            check_positive "$work/wrong_basename/twentysixhundo.info" \
                "$core_name" "$abi" "$display_version"
        ;;
    missing_field)
        fixture=$(control_fixture missing_field \
            '/^[[:space:]]*savestate[[:space:]]*=/d')
        expect_fail missing_field "missing field: savestate" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    wrong_license)
        fixture=$(control_fixture wrong_license \
            's/^[[:space:]]*license[[:space:]]*=.*/license = "MIT"/')
        expect_fail wrong_license "license is not Apache-2.0" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    wrong_core_options_version)
        fixture=$(control_fixture wrong_core_options_version \
            's/^[[:space:]]*core_options_version[[:space:]]*=.*/core_options_version = "1.0"/')
        expect_fail wrong_core_options_version \
            "core_options_version is not 2.0" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    wrong_savestate)
        fixture=$(control_fixture wrong_savestate \
            's/^[[:space:]]*savestate[[:space:]]*=.*/savestate = "false"/')
        expect_fail wrong_savestate "savestate is not true" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    missing_savestate_features)
        fixture=$(control_fixture missing_savestate_features \
            '/^[[:space:]]*savestate_features[[:space:]]*=/d')
        expect_fail missing_savestate_features \
            "missing field: savestate_features" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    wrong_savestate_features)
        fixture=$(control_fixture wrong_savestate_features \
            's/^[[:space:]]*savestate_features[[:space:]]*=.*/savestate_features = "serialized"/')
        expect_fail wrong_savestate_features \
            "savestate_features is not deterministic" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    duplicate_key)
        mkdir -p "$work/duplicate_key"
        cp "$info" "$work/duplicate_key/twx_libretro.info"
        printf 'license = "Apache-2.0"\n' \
            >> "$work/duplicate_key/twx_libretro.info"
        expect_fail duplicate_key "duplicate key: license" \
            check_positive "$work/duplicate_key/twx_libretro.info" \
                "$core_name" "$abi" "$display_version"
        ;;
    unquoted_value)
        fixture=$(control_fixture unquoted_value \
            's/^[[:space:]]*license[[:space:]]*=.*/license = Apache-2.0/')
        expect_fail unquoted_value "unquoted value for license" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    adapter_drift)
        [ -n "$abi" ] || fail "adapter_drift control requires --abi"
        fixture=$(control_fixture adapter_drift \
            's/^[[:space:]]*supported_extensions[[:space:]]*=.*/supported_extensions = "a26|bin|rom"/')
        expect_fail adapter_drift \
            "supported_extensions does not match the adapter" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        fixture=$(control_fixture stale_version \
            's/^[[:space:]]*display_version[[:space:]]*=.*/display_version = "0.12.0"/')
        expect_fail stale_version \
            "display_version does not match the adapter library_version" \
            check_positive "$fixture" "$core_name" "$abi" ""
        fixture=$(control_fixture stale_description \
            's/nine-value/five-value/')
        expect_fail stale_description \
            "description does not name the nine-value mapper and snapshot contract" \
            check_positive "$fixture" "$core_name" "$abi" "$display_version"
        ;;
    *)
        fail "unknown control case: $control"
        ;;
esac
