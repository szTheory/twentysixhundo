#!/bin/sh
# Packaging contract for the Linux x86_64 libretro release archive.
#
# Usage:
#   sh tests/libretro/packaging_contract.sh --packager <script> --core <so> \
#       --info <info> --artifact-contract <script> --info-contract <script> \
#       --exports <expected-exports> --license <file> --notice <file> \
#       --abi <dlopen-harness> --version <version> [--commit <40-hex>] \
#       [--epoch <integer>] [--control <case>]
#
# Positive mode runs the packager twice with identical inputs and asserts the
# two .tar.gz files and their .sha256 files are byte-identical; the archive
# member set is exactly the directory plus seven files with no traversal,
# absolute path, .git or build directory; both checksum levels verify with
# sha256sum -c; and the extracted .so and .info are re-run through the existing
# artifact and core-info contracts. It also asserts the README records the
# version, commit, license and evidence limits without a private path, and the
# ES-DE command file names the -L form and both core paths.
#
# Control mode passes only when the packager or the member/checksum check fails
# for the named reason. Every missing tool, malformed input or unexpected
# result is a hard failure, never a skip.
set -eu
LC_ALL=C
export LC_ALL

usage() {
    echo "usage: $0 --packager <script> --core <so> --info <info>" >&2
    echo "       --artifact-contract <script> --info-contract <script>" >&2
    echo "       --exports <expected-exports> --license <file> --notice <file>" >&2
    echo "       --abi <harness> --version <version> [--commit <40-hex>]" >&2
    echo "       [--epoch <integer>] [--control <case>]" >&2
}

fail() {
    echo "LIBRETRO_PACKAGING_FAIL: $*" >&2
    exit 1
}

packager=
core=
info=
artifact_contract=
info_contract=
exports=
license=
notice=
abi=
version=
commit=0123456789abcdef0123456789abcdef01234567
epoch=1700000000
control=

while [ "$#" -gt 0 ]; do
    case "$1" in
        --packager)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            packager=$2
            shift 2
            ;;
        --core)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            core=$2
            shift 2
            ;;
        --info)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            info=$2
            shift 2
            ;;
        --artifact-contract)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            artifact_contract=$2
            shift 2
            ;;
        --info-contract)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            info_contract=$2
            shift 2
            ;;
        --exports)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            exports=$2
            shift 2
            ;;
        --license)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            license=$2
            shift 2
            ;;
        --notice)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            notice=$2
            shift 2
            ;;
        --abi)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            abi=$2
            shift 2
            ;;
        --version)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            version=$2
            shift 2
            ;;
        --commit)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            commit=$2
            shift 2
            ;;
        --epoch)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            epoch=$2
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
            echo "unexpected argument: $1" >&2
            usage
            exit 2
            ;;
    esac
done

[ -n "$packager" ] && [ -n "$core" ] && [ -n "$info" ] &&
    [ -n "$artifact_contract" ] && [ -n "$info_contract" ] &&
    [ -n "$exports" ] && [ -n "$license" ] && [ -n "$notice" ] &&
    [ -n "$abi" ] && [ -n "$version" ] || { usage; exit 2; }

for tool in tar gzip sha256sum cmp sort find awk grep sed mktemp basename \
    mkdir cp tr wc comm xargs; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing required tool: $tool"
done

work=$(mktemp -d) || fail "mktemp failed"
trap 'rm -rf "$work"' EXIT

# package_into <outdir> <version> <commit> <epoch> [unset-var]
# Runs the packager in a subshell with explicit inputs. The optional fifth
# argument names one variable to unset after the others are exported, so a
# missing-input control can exercise the packager's own required-input check.
package_into() {
    p_out=$1
    p_version=$2
    p_commit=$3
    p_epoch=$4
    p_unset=${5:-}
    (
        export TWX_VERSION="$p_version"
        export TWX_SOURCE_COMMIT="$p_commit"
        export SOURCE_DATE_EPOCH="$p_epoch"
        export TWX_CORE="$core"
        export TWX_INFO="$info"
        export TWX_LICENSE="$license"
        export TWX_NOTICE="$notice"
        if [ -n "$p_unset" ]; then
            unset "$p_unset"
        fi
        sh "$packager" "$p_out"
    )
}

# check_members <tarball> <member-directory>
# Fails with a named diagnostic for a traversal, absolute or .git/build member,
# for a missing expected member, or for any unexpected member.
check_members() {
    m_tarball=$1
    m_dir=$2
    tar -t -f "$m_tarball" > "$work/members.actual" || fail "tar listing failed"
    forbidden='^/|(^|/)\.\.(/|$)|(^|/)\.git(/|$)|(^|/)build(/|$)'
    if grep -Eq "$forbidden" "$work/members.actual"; then
        fail "forbidden archive member shape: $(grep -E "$forbidden" "$work/members.actual" | tr '\n' ' ')"
    fi
    printf '%s\n' \
        "${m_dir}/" \
        "${m_dir}/ES-DE-COMMAND.txt" \
        "${m_dir}/LICENSE" \
        "${m_dir}/NOTICE" \
        "${m_dir}/README.txt" \
        "${m_dir}/SHA256SUMS" \
        "${m_dir}/twx_libretro.info" \
        "${m_dir}/twx_libretro.so" | LC_ALL=C sort > "$work/members.expected"
    LC_ALL=C sort "$work/members.actual" > "$work/members.sorted"
    m_missing=$(LC_ALL=C comm -23 "$work/members.expected" "$work/members.sorted")
    [ -z "$m_missing" ] \
        || fail "missing archive member: $(printf '%s' "$m_missing" | tr '\n' ' ')"
    m_extra=$(LC_ALL=C comm -13 "$work/members.expected" "$work/members.sorted")
    [ -z "$m_extra" ] \
        || fail "unexpected archive member: $(printf '%s\n' "$m_extra" \
            | awk -v p="${m_dir}/" \
                'index($0, p) == 1 { print substr($0, length(p) + 1); next } { print }' \
            | tr '\n' ' ')"
    m_count=$(wc -l < "$work/members.actual" | tr -d ' ')
    [ "$m_count" -eq 8 ] || fail "archive member count is $m_count, expected 8"
}

# check_positive <version> <commit> <epoch>
# Runs the full contract. Invoked in a subshell by the controls so a deliberate
# failure exits only that subshell.
check_positive() {
    c_version=$1
    c_commit=$2
    c_epoch=$3

    [ -f "$core" ] || fail "core module missing: $core"
    [ -f "$info" ] || fail "info file missing: $info"
    [ -f "$artifact_contract" ] || fail "artifact contract missing: $artifact_contract"
    [ -f "$info_contract" ] || fail "core-info contract missing: $info_contract"
    [ -f "$exports" ] || fail "expected exports missing: $exports"
    [ -f "$license" ] || fail "license missing: $license"
    [ -f "$notice" ] || fail "notice missing: $notice"
    [ -f "$abi" ] || fail "abi harness missing: $abi"
    [ -f "$packager" ] || fail "packager missing: $packager"

    c_name="twentysixhundo-libretro-linux-x86_64-${c_version}"
    c_tarball1="$work/run1/$c_name.tar.gz"
    c_tarball2="$work/run2/$c_name.tar.gz"
    mkdir -p "$work/run1" "$work/run2"

    if ! package_into "$work/run1" "$c_version" "$c_commit" "$c_epoch" \
        > "$work/run1.log" 2>&1; then
        cat "$work/run1.log" >&2
        fail "first packaging run failed"
    fi
    if ! package_into "$work/run2" "$c_version" "$c_commit" "$c_epoch" \
        > "$work/run2.log" 2>&1; then
        cat "$work/run2.log" >&2
        fail "second packaging run failed"
    fi

    [ -f "$c_tarball1" ] || fail "first run produced no tarball"
    [ -f "$c_tarball2" ] || fail "second run produced no tarball"
    cmp -s "$c_tarball1" "$c_tarball2" \
        || fail "two packaging runs produced different tarballs"
    cmp -s "$work/run1/$c_name.tar.gz.sha256" \
        "$work/run2/$c_name.tar.gz.sha256" \
        || fail "two packaging runs produced different .sha256 files"

    check_members "$c_tarball1" "$c_name"

    archive_sha=$(awk '{print $1}' "$work/run1/$c_name.tar.gz.sha256")
    [ "${#archive_sha}" -eq 64 ] \
        || fail "outer .sha256 does not carry a 64-hex digest"
    case "$archive_sha" in
        *[!0-9a-f]*) fail "outer .sha256 is not lowercase hexadecimal" ;;
    esac

    ( cd "$work/run1" && sha256sum -c "$c_name.tar.gz.sha256" > /dev/null ) \
        || fail "outer .sha256 does not verify the tarball"

    extract_dir="$work/extract/$c_name"
    mkdir -p "$work/extract"
    tar -xzf "$c_tarball1" -C "$work/extract" || fail "archive extraction failed"
    [ -d "$extract_dir" ] || fail "extracted archive directory missing"

    ( cd "$extract_dir" && sha256sum -c SHA256SUMS > /dev/null ) \
        || fail "SHA256SUMS does not verify the extracted members"

    sh "$artifact_contract" "$extract_dir/twx_libretro.so" "$exports" \
        || fail "packaged .so failed the artifact contract"
    sh "$info_contract" "$extract_dir/twx_libretro.info" \
        --core-name "$extract_dir/twx_libretro.so" \
        --abi "$abi" --display-version "$c_version" \
        || fail "packaged .info failed the core-info contract"

    grep -qF "twentysixhundo ${c_version}" "$extract_dir/README.txt" \
        || fail "README.txt does not name the release version"
    grep -qF "$c_commit" "$extract_dir/README.txt" \
        || fail "README.txt does not record the source commit"
    grep -qF "Apache-2.0" "$extract_dir/README.txt" \
        || fail "README.txt does not record the Apache-2.0 license"
    grep -qF "No game content" "$extract_dir/README.txt" \
        || fail "README.txt does not state that no game content is bundled"
    if grep -Eq '/Users/|/private/|/home/|\.planning/' \
        "$extract_dir/README.txt"; then
        fail "README.txt contains a private path or planning locator"
    fi

    grep -qF '%EMULATOR_RETROARCH% -L %CORE_RETROARCH%/twx_libretro.so %ROM%' \
        "$extract_dir/ES-DE-COMMAND.txt" \
        || fail "ES-DE-COMMAND.txt lacks the ES-DE -L form"
    grep -qF '~/.var/app/org.libretro.RetroArch/config/retroarch/cores' \
        "$extract_dir/ES-DE-COMMAND.txt" \
        || fail "ES-DE-COMMAND.txt lacks the Flatpak core path"
    grep -qF '~/.config/retroarch/cores' "$extract_dir/ES-DE-COMMAND.txt" \
        || fail "ES-DE-COMMAND.txt lacks the native core path"
    grep -qF 'retroarch -L' "$extract_dir/ES-DE-COMMAND.txt" \
        || fail "ES-DE-COMMAND.txt lacks the native shell form"
    grep -qF 'flatpak run org.libretro.RetroArch -L' \
        "$extract_dir/ES-DE-COMMAND.txt" \
        || fail "ES-DE-COMMAND.txt lacks the Flatpak shell form"

    printf 'LIBRETRO_PACKAGING_PASS: members=8 deterministic=sha256:%s display_version=%s\n' \
        "$archive_sha" "$c_version"
}

if [ -z "$control" ]; then
    check_positive "$version" "$commit" "$epoch"
    exit 0
fi

# expect_fail_contains <case> <diagnostic-substring> <command...>
# Passes only when the command exits non-zero and its combined output contains
# the named diagnostic.
expect_fail_contains() {
    case_name=$1
    needle=$2
    shift 2
    if output=$("$@" 2>&1); then
        fail "control $case_name accepted a wrong input"
    fi
    case "$output" in
        *"$needle"*) ;;
        *)
            fail "control $case_name produced an unexpected diagnostic: $output"
            ;;
    esac
    upper=$(printf '%s' "$case_name" | tr 'a-z' 'A-Z')
    echo "LIBRETRO_PACKAGING_CONTROL_${upper}_PASS"
}

control_root="$work/control"
mkdir -p "$control_root"

# The epoch must actually be used: two runs that differ only in the epoch must
# produce different tarball digests.
control_changed_epoch() {
    ce_name="twentysixhundo-libretro-linux-x86_64-${version}"
    mkdir -p "$control_root/changed_epoch_a" "$control_root/changed_epoch_b"
    if ! package_into "$control_root/changed_epoch_a" "$version" "$commit" \
        1700000000 > "$control_root/a.log" 2>&1; then
        cat "$control_root/a.log" >&2
        fail "changed_epoch first packaging run failed"
    fi
    if ! package_into "$control_root/changed_epoch_b" "$version" "$commit" \
        1700000001 > "$control_root/b.log" 2>&1; then
        cat "$control_root/b.log" >&2
        fail "changed_epoch second packaging run failed"
    fi
    ce_sha_a=$(sha256sum "$control_root/changed_epoch_a/$ce_name.tar.gz" \
        | awk '{print $1}')
    ce_sha_b=$(sha256sum "$control_root/changed_epoch_b/$ce_name.tar.gz" \
        | awk '{print $1}')
    [ -n "$ce_sha_a" ] && [ -n "$ce_sha_b" ] \
        || fail "changed_epoch produced no tarball digest"
    [ "$ce_sha_a" != "$ce_sha_b" ] \
        || fail "changed_epoch produced identical hashes, so the epoch is ignored"
    printf 'LIBRETRO_PACKAGING_CONTROL_CHANGED_EPOCH_PASS: sha256_a=%s sha256_b=%s\n' \
        "$ce_sha_a" "$ce_sha_b"
}

# A modified member must fail SHA256SUMS and name the member.
control_tampered_member() {
    tm_name="twentysixhundo-libretro-linux-x86_64-${version}"
    tm_dir="$control_root/tampered_member"
    mkdir -p "$tm_dir"
    if ! package_into "$tm_dir" "$version" "$commit" "$epoch" \
        > "$tm_dir/package.log" 2>&1; then
        cat "$tm_dir/package.log" >&2
        fail "tampered_member packaging run failed"
    fi
    mkdir -p "$tm_dir/extract"
    tar -xzf "$tm_dir/$tm_name.tar.gz" -C "$tm_dir/extract" \
        || fail "tampered_member extraction failed"
    tm_member="$tm_dir/extract/$tm_name/README.txt"
    [ -f "$tm_member" ] || fail "tampered_member README.txt missing"
    printf 'x' >> "$tm_member"
    if tm_output=$( cd "$tm_dir/extract/$tm_name" && sha256sum -c SHA256SUMS 2>&1 ); then
        fail "tampered_member SHA256SUMS accepted a modified member"
    fi
    case "$tm_output" in
        *README.txt*) ;;
        *) fail "tampered_member failed without naming README.txt: $tm_output" ;;
    esac
    echo "LIBRETRO_PACKAGING_CONTROL_TAMPERED_MEMBER_PASS"
}

# An extra staged file must be reported by the exact member-set assertion.
control_extra_member() {
    em_name="twentysixhundo-libretro-linux-x86_64-${version}"
    em_dir="$control_root/extra_member"
    mkdir -p "$em_dir"
    if ! package_into "$em_dir" "$version" "$commit" "$epoch" \
        > "$em_dir/package.log" 2>&1; then
        cat "$em_dir/package.log" >&2
        fail "extra_member packaging run failed"
    fi
    em_stage="$em_dir/$em_name"
    [ -d "$em_stage" ] || fail "extra_member staged directory missing"
    printf 'private\n' > "$em_stage/private.txt"
    tar --sort=name --mtime="@${epoch}" --owner=0 --group=0 --numeric-owner \
        --format=ustar -C "$em_dir" -cf - "$em_name" | gzip -n \
        > "$em_dir/extra.tar.gz" \
        || fail "extra_member tarball build failed"
    if em_output=$( check_members "$em_dir/extra.tar.gz" "$em_name" 2>&1 ); then
        fail "extra_member member-set assertion accepted private.txt"
    fi
    case "$em_output" in
        *"unexpected archive member: private.txt"*) ;;
        *) fail "extra_member produced an unexpected diagnostic: $em_output" ;;
    esac
    echo "LIBRETRO_PACKAGING_CONTROL_EXTRA_MEMBER_PASS"
}

# A present-but-malicious version must be refused before it reaches a path or
# the .info rewrite. Both a path-traversal form and a bare '..' segment fail
# closed with the same diagnostic; neither is allowed to stage or delete.
control_bad_version() {
    bv_root="$control_root/bad_version"
    mkdir -p "$bv_root"
    for bv_version in '../../tmp/twx-victim' 'v0.8.0..preview.1' 'v0.8.0/preview.1'; do
        if bv_output=$(package_into "$bv_root" "$bv_version" "$commit" \
            "$epoch" 2>&1); then
            fail "bad_version accepted a malicious version: $bv_version"
        fi
        case "$bv_output" in
            *"invalid version"*) ;;
            *)
                fail "bad_version produced an unexpected diagnostic for $bv_version: $bv_output"
                ;;
        esac
    done
    echo "LIBRETRO_PACKAGING_CONTROL_BAD_VERSION_PASS"
}

case "$control" in
    missing_version)
        expect_fail_contains missing_version "TWX_VERSION is required" \
            package_into "$control_root/missing_version" "$version" "$commit" \
            "$epoch" TWX_VERSION
        ;;
    missing_commit)
        expect_fail_contains missing_commit "TWX_SOURCE_COMMIT is required" \
            package_into "$control_root/missing_commit" "$version" "$commit" \
            "$epoch" TWX_SOURCE_COMMIT
        ;;
    bad_epoch)
        expect_fail_contains bad_epoch "SOURCE_DATE_EPOCH must be an integer" \
            package_into "$control_root/bad_epoch" "$version" "$commit" abc
        ;;
    bad_commit)
        expect_fail_contains bad_commit "invalid commit" \
            package_into "$control_root/bad_commit" "$version" xyz "$epoch"
        ;;
    bad_version)
        control_bad_version
        ;;
    changed_epoch)
        control_changed_epoch
        ;;
    tampered_member)
        control_tampered_member
        ;;
    extra_member)
        control_extra_member
        ;;
    *)
        fail "unknown control case: $control"
        ;;
esac
