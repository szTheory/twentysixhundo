#!/bin/sh
# Release artifact contract for the Linux x86_64 libretro core.
#
# Usage:
#   sh tests/libretro/artifact_contract.sh <artifact> <expected-exports> \
#       [--glibc-ceiling <version>] [--control <case>]
#
# Positive mode asserts the artifact is an ELF64 little-endian x86-64 shared
# object, exports exactly the names in <expected-exports>, needs only
# libc.so.6, carries no SONAME/RPATH/RUNPATH/TEXTREL, leaks no twx_ or SDL
# symbol and requires no GLIBC symbol newer than the ceiling (default 2.39).
#
# Control mode builds a deliberately wrong fixture in the lane's writable
# output directory and passes only when the checker rejects it with the named
# diagnostic. Every missing tool, malformed input or unexpected result is a
# hard failure, never a skip.
set -eu
LC_ALL=C
export LC_ALL

usage() {
    echo "usage: $0 <artifact> <expected-exports> [--glibc-ceiling <version>] [--control <case>]" >&2
}

fail() {
    echo "LIBRETRO_ARTIFACT_FAIL: $*" >&2
    exit 1
}

artifact=
expected=
ceiling=2.39
control=

while [ "$#" -gt 0 ]; do
    case "$1" in
        --glibc-ceiling)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            ceiling=$2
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
            if [ -z "$artifact" ]; then
                artifact=$1
            elif [ -z "$expected" ]; then
                expected=$1
            else
                echo "unexpected argument: $1" >&2
                usage
                exit 2
            fi
            shift
            ;;
    esac
done

[ -n "$artifact" ] && [ -n "$expected" ] || { usage; exit 2; }

for tool in readelf nm ldd file cmp sort awk grep comm mktemp; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing required tool: $tool"
done
if [ -n "$control" ]; then
    for tool in gcc dd tr; do
        command -v "$tool" >/dev/null 2>&1 || fail "missing required tool: $tool"
    done
fi

work=$(mktemp -d) || fail "mktemp failed"
trap 'rm -rf "$work"' EXIT

validate_expected() {
    [ -f "$expected" ] || fail "expected exports file missing: $expected"
    count=$(wc -l < "$expected" | tr -d ' ')
    [ "$count" -eq 25 ] || fail "expected exports has $count names, expected 25"
    sort -c "$expected" 2>/dev/null || fail "expected exports is not sorted"
    if grep -Eqv '^retro_[a-z_]+$' "$expected"; then
        fail "expected exports contains a malformed name"
    fi
}

# The positive check. Runs in a subshell when invoked by expect_fail so a
# deliberate failure exits only that subshell.
check_positive() {
    art=$1
    exp=$2
    ceil=$3

    [ -f "$art" ] || fail "artifact missing: $art"
    [ -f "$exp" ] || fail "expected exports file missing: $exp"

    readelf -h "$art" | grep -q 'Class:.*ELF64' \
        || fail "ELF class is not ELF64"
    readelf -h "$art" | grep -q "Data:.*2's complement, little endian" \
        || fail "ELF data is not little-endian"
    readelf -h "$art" | grep -q 'Type:.*DYN (Shared object file)' \
        || fail "ELF type is not DYN (Shared object file)"
    readelf -h "$art" | grep -q 'Machine:.*Advanced Micro Devices X86-64' \
        || fail "ELF machine is not Advanced Micro Devices X86-64"
    file "$art" | grep -q 'ELF 64-bit LSB shared object, x86-64' \
        || fail "file identity is not ELF 64-bit LSB shared object x86-64"

    readelf -d "$art" | grep -q 'NEEDED.*libc\.so\.6' \
        || fail "libc.so.6 is not a NEEDED library"
    if readelf -d "$art" | grep 'NEEDED' | grep -qv 'libc\.so\.6'; then
        fail "unexpected NEEDED entry"
    fi
    if readelf -d "$art" | grep -Eq 'SONAME|RPATH|RUNPATH|TEXTREL'; then
        fail "forbidden dynamic entry (SONAME/RPATH/RUNPATH/TEXTREL)"
    fi

    nm -D --defined-only --format=posix "$art" \
        | awk '{print $1}' | grep '^retro_' | sort > "$work/actual" || true
    sort "$exp" > "$work/expected"

    missing=$(comm -23 "$work/expected" "$work/actual")
    if [ -n "$missing" ]; then
        fail "missing export: $(printf '%s' "$missing" | tr '\n' ' ')"
    fi
    extra=$(comm -13 "$work/expected" "$work/actual")
    if [ -n "$extra" ]; then
        fail "export set mismatch: unexpected export $(printf '%s' "$extra" | tr '\n' ' ')"
    fi
    cmp -s "$work/actual" "$work/expected" \
        || fail "export set mismatch"
    count=$(wc -l < "$work/actual" | tr -d ' ')
    [ "$count" -eq 25 ] || fail "export count is $count, expected 25"

    if nm -D "$art" | grep -Eq 'twx_|SDL'; then
        fail "leaked native or SDL dynamic symbol"
    fi

    if ldd "$art" | grep -Ev 'linux-vdso|ld-linux|libc\.so\.6' | grep -q .; then
        fail "unexpected shared library dependency"
    fi

    max_glibc=$(readelf --version-info "$art" \
        | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -n 1 || true)
    [ -n "$max_glibc" ] || fail "no GLIBC version information"
    newest=$(printf '%s\n%s\n' "$max_glibc" "GLIBC_$ceil" | sort -V | tail -n 1)
    [ "$newest" = "GLIBC_$ceil" ] \
        || fail "GLIBC requirement $max_glibc exceeds $ceil"

    echo "LIBRETRO_API_CONTRACT_PASS: exports=25 needed=libc.so.6 elf=x86-64 glibc=$max_glibc"
}

# expect_fail <case> <reason-substring> <command...>
# Passes only when the command exits non-zero and prints
# "LIBRETRO_ARTIFACT_FAIL: <reason-substring>".
expect_fail() {
    case_name=$1
    reason=$2
    shift 2
    if output=$("$@" 2>&1); then
        fail "control $case_name accepted a wrong artifact"
    fi
    case "$output" in
        *"LIBRETRO_ARTIFACT_FAIL: $reason"*) ;;
        *)
            fail "control $case_name produced an unexpected diagnostic: $output"
            ;;
    esac
    upper=$(printf '%s' "$case_name" | tr 'a-z' 'A-Z')
    echo "LIBRETRO_ARTIFACT_CONTROL_${upper}_PASS"
}

build_missing_export() {
    cat > "$work/missing-export.c" <<'EOF'
#include <stdio.h>
int retro_init(void) { return puts("twx-control") < 0; }
EOF
    gcc -shared -fPIC -o "$work/missing-export.so" "$work/missing-export.c" \
        || fail "control fixture build failed"
}

build_extra_export() {
    {
        echo '#include <stdio.h>'
        first=1
        while IFS= read -r name; do
            if [ "$first" -eq 1 ]; then
                echo "void $name(void) { (void)puts(\"twx-control\"); }"
                first=0
            else
                echo "void $name(void) {}"
            fi
        done < "$expected"
        echo 'void retro_bogus(void) {}'
    } > "$work/extra-export.c"
    gcc -shared -fPIC -o "$work/extra-export.so" "$work/extra-export.c" \
        || fail "control fixture build failed"
}

build_forbidden_needed() {
    cat > "$work/forbidden-needed.c" <<'EOF'
#include <math.h>
#include <stdio.h>
double control_value(double x) { (void)puts("twx-control"); return sqrt(x); }
EOF
    gcc -shared -fPIC -o "$work/forbidden-needed.so" \
        "$work/forbidden-needed.c" -lm \
        || fail "control fixture build failed"
}

build_forbidden_dynamic_entry() {
    cat > "$work/forbidden-dynamic-entry.c" <<'EOF'
#include <stdio.h>
void control_soname(void) { (void)puts("twx-control"); }
EOF
    gcc -shared -fPIC -Wl,-soname,libtwx-control.so \
        -o "$work/forbidden-dynamic-entry.so" \
        "$work/forbidden-dynamic-entry.c" \
        || fail "control fixture build failed"
}

build_wrong_class() {
    cp "$artifact" "$work/wrong-class.so" || fail "control fixture copy failed"
    printf '\001' | dd of="$work/wrong-class.so" bs=1 seek=4 count=1 \
        conv=notrunc status=none || fail "control fixture patch failed"
}

build_wrong_machine() {
    cp "$artifact" "$work/wrong-machine.so" || fail "control fixture copy failed"
    printf '\050\000' | dd of="$work/wrong-machine.so" bs=1 seek=18 count=2 \
        conv=notrunc status=none || fail "control fixture patch failed"
}

if [ -z "$control" ]; then
    validate_expected
    check_positive "$artifact" "$expected" "$ceiling"
    exit 0
fi

validate_expected

case "$control" in
    missing_export)
        build_missing_export
        expect_fail missing_export "missing export" \
            check_positive "$work/missing-export.so" "$expected" "$ceiling"
        ;;
    extra_export)
        build_extra_export
        expect_fail extra_export "export set mismatch" \
            check_positive "$work/extra-export.so" "$expected" "$ceiling"
        ;;
    forbidden_needed)
        build_forbidden_needed
        expect_fail forbidden_needed "unexpected NEEDED entry" \
            check_positive "$work/forbidden-needed.so" "$expected" "$ceiling"
        ;;
    forbidden_dynamic_entry)
        build_forbidden_dynamic_entry
        expect_fail forbidden_dynamic_entry "forbidden dynamic entry" \
            check_positive "$work/forbidden-dynamic-entry.so" "$expected" "$ceiling"
        ;;
    wrong_class)
        build_wrong_class
        expect_fail wrong_class "ELF class" \
            check_positive "$work/wrong-class.so" "$expected" "$ceiling"
        ;;
    wrong_machine)
        build_wrong_machine
        expect_fail wrong_machine "ELF machine" \
            check_positive "$work/wrong-machine.so" "$expected" "$ceiling"
        ;;
    glibc_too_new)
        expect_fail glibc_too_new "GLIBC requirement" \
            check_positive "$artifact" "$expected" "2.0"
        ;;
    *)
        fail "unknown control case: $control"
        ;;
esac
