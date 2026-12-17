#!/bin/sh
# Fail if a pull request removes a required test lane relative to its base.
#
# Usage:
#   scripts/check-required-inventory-ratchet.sh <base-ref>
#   scripts/check-required-inventory-ratchet.sh --self-test
#
# The check reads the three required inventories (core, host and libretro) from
# <base-ref>:tests/required-tests.cmake and from the working tree, and fails if
# any lane name present at the base is absent now. Names are compared as a set,
# not as counts, so a delete-plus-rename that keeps the total still fails.
#
# It fails closed. A missing base ref, an unreadable base manifest, or a
# manifest this script cannot parse is an error, never a pass. CI fetches the
# pull request's base SHA before calling it:
#
#   git fetch --depth=1 origin "$BASE_SHA"
#   sh scripts/check-required-inventory-ratchet.sh "$BASE_SHA"
#
# The self-test deletes one name from a temporary copy and requires the
# comparison to fail, then requires the unchanged tree to pass. It also proves
# an unreadable base manifest fails closed.
set -eu

MANIFEST=tests/required-tests.cmake
CAP=20

usage() {
    echo "usage: $0 <base-ref> | --self-test" >&2
}

# extract_names <manifest>: print "list<TAB>name" for every name in
# TWX_REQUIRED_TESTS, TWX_REQUIRED_HOST_TESTS and TWX_REQUIRED_LIBRETRO_TESTS.
# It follows set(...) and list(APPEND ...) forms, drops full-line comments, and
# ignores the marker maps and the exclusion list. Core rows are "name|suite";
# only the name before the pipe is emitted.
extract_names() {
    awk '
        function emit(tok,    name) {
            sub(/^[ \t]+/, "", tok)
            sub(/[ \t]+$/, "", tok)
            if (tok == "") return
            if (tok == ")") { inblock = 0; return }
            # A one-line list may close immediately after its final name.
            if (tok ~ /\)$/) {
                tok = substr(tok, 1, length(tok) - 1)
                close_after = 1
            }
            if (tok != "") {
                if (target == "core") {
                    if (tok ~ /^".*"$/) {
                        name = substr(tok, 2, length(tok) - 2)
                        sub(/\|.*/, "", name)
                        print "core\t" name
                    }
                } else if (target == "host" || target == "libretro") {
                    print target "\t" tok
                }
            }
            if (close_after) { inblock = 0; close_after = 0 }
        }
        function emit_tokens(text,    n, i, tokens) {
            n = split(text, tokens, /[ \t]+/)
            for (i = 1; i <= n; i++) emit(tokens[i])
        }
        {
            line = $0
            # Entries in this manifest carry no inline comments or "#" bytes.
            if (line ~ /^[ \t]*#/) next
            if (!inblock) {
                if (match(line, /set\(TWX_REQUIRED_TESTS([ \t]|\)|$)/)) {
                    target = "core"; inblock = 1
                    emit_tokens(substr(line, RSTART + RLENGTH)); next
                }
                if (match(line, /set\(TWX_REQUIRED_HOST_TESTS([ \t]|\)|$)/)) {
                    target = "host"; inblock = 1
                    emit_tokens(substr(line, RSTART + RLENGTH)); next
                }
                if (match(line, /set\(TWX_REQUIRED_LIBRETRO_TESTS([ \t]|\)|$)/)) {
                    target = "libretro"; inblock = 1
                    emit_tokens(substr(line, RSTART + RLENGTH)); next
                }
                if (match(line, /list\(APPEND[ \t]+TWX_REQUIRED_TESTS([ \t]|\)|$)/)) {
                    target = "core"; inblock = 1
                    emit_tokens(substr(line, RSTART + RLENGTH)); next
                }
                if (match(line, /list\(APPEND[ \t]+TWX_REQUIRED_HOST_TESTS([ \t]|\)|$)/)) {
                    target = "host"; inblock = 1
                    emit_tokens(substr(line, RSTART + RLENGTH)); next
                }
                if (match(line, /list\(APPEND[ \t]+TWX_REQUIRED_LIBRETRO_TESTS([ \t]|\)|$)/)) {
                    target = "libretro"; inblock = 1
                    emit_tokens(substr(line, RSTART + RLENGTH)); next
                }
                next
            }
            emit_tokens(line)
        }
    ' "$1"
}

# compare_files <base-manifest> <head-manifest>
# 0 = every base name is present, 1 = a name disappeared, 2 = fail-closed error.
compare_files() {
    base_manifest=$1
    head_manifest=$2

    if [ ! -f "$base_manifest" ]; then
        echo "REQUIRED_INVENTORY_RATCHET_FAIL: base manifest is not readable: $base_manifest" >&2
        return 2
    fi
    if [ ! -f "$head_manifest" ]; then
        echo "REQUIRED_INVENTORY_RATCHET_FAIL: working-tree manifest is not readable: $head_manifest" >&2
        return 2
    fi

    base_lists=$(mktemp "${TMPDIR:-/tmp}/twx-ratchet-base.XXXXXX")
    head_lists=$(mktemp "${TMPDIR:-/tmp}/twx-ratchet-head.XXXXXX")
    base_names=$(mktemp "${TMPDIR:-/tmp}/twx-ratchet-base-names.XXXXXX")
    head_names=$(mktemp "${TMPDIR:-/tmp}/twx-ratchet-head-names.XXXXXX")

    if ! extract_names "$base_manifest" > "$base_lists"; then
        echo "REQUIRED_INVENTORY_RATCHET_FAIL: cannot parse the base manifest: $base_manifest" >&2
        rm -f "$base_lists" "$head_lists" "$base_names" "$head_names"
        return 2
    fi
    if ! extract_names "$head_manifest" > "$head_lists"; then
        echo "REQUIRED_INVENTORY_RATCHET_FAIL: cannot parse the working-tree manifest: $head_manifest" >&2
        rm -f "$base_lists" "$head_lists" "$base_names" "$head_names"
        return 2
    fi
    if [ ! -s "$base_lists" ]; then
        echo "REQUIRED_INVENTORY_RATCHET_FAIL: base manifest yielded no required lane names: $base_manifest" >&2
        rm -f "$base_lists" "$head_lists" "$base_names" "$head_names"
        return 2
    fi
    if [ ! -s "$head_lists" ]; then
        echo "REQUIRED_INVENTORY_RATCHET_FAIL: working-tree manifest yielded no required lane names: $head_manifest" >&2
        rm -f "$base_lists" "$head_lists" "$base_names" "$head_names"
        return 2
    fi

    LC_ALL=C cut -f2 "$base_lists" | LC_ALL=C sort -u > "$base_names"
    LC_ALL=C cut -f2 "$head_lists" | LC_ALL=C sort -u > "$head_names"
    missing=$(LC_ALL=C comm -23 "$base_names" "$head_names")

    if [ -z "$missing" ]; then
        base_count=$(wc -l < "$base_names" | tr -d ' ')
        echo "REQUIRED_INVENTORY_RATCHET_PASS: every base required lane name is present (base names=$base_count)"
        rm -f "$base_lists" "$head_lists" "$base_names" "$head_names"
        return 0
    fi

    count=$(printf '%s\n' "$missing" | grep -c . || true)
    echo "REQUIRED_INVENTORY_RATCHET_FAIL: $count required lane name(s) present at the base are absent now" >&2
    printf '%s\n' "$missing" | head -n "$CAP" | while IFS= read -r name; do
        [ -n "$name" ] || continue
        lists=$(awk -F '\t' -v n="$name" '
            $2 == n { if (seen[$1]++) next; printf "%s%s", (out++ ? "," : ""), $1 }
        ' "$base_lists")
        printf '  missing: %s (base list: %s)\n' "$name" "$lists" >&2
    done
    if [ "$count" -gt "$CAP" ]; then
        echo "  ... and $((count - CAP)) more" >&2
    fi
    rm -f "$base_lists" "$head_lists" "$base_names" "$head_names"
    return 1
}

self_test() {
    tmp=$(mktemp -d "${TMPDIR:-/tmp}/twx-ratchet-selftest.XXXXXX")
    # shellcheck disable=SC2064
    trap "rm -rf '$tmp'" EXIT HUP INT TERM

    if ! extract_names "$MANIFEST" > "$tmp/names"; then
        echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_FAIL: cannot parse $MANIFEST" >&2
        return 1
    fi
    [ -s "$tmp/names" ] || {
        echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_FAIL: $MANIFEST yielded no names" >&2
        return 1
    }

    # The unchanged tree must pass.
    if ! compare_files "$MANIFEST" "$MANIFEST" > "$tmp/unchanged.log" 2>&1; then
        echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_FAIL: the unchanged tree was rejected" >&2
        cat "$tmp/unchanged.log" >&2
        return 1
    fi

    # Delete one known core name from a temporary copy and require rejection.
    victim=fixture_layout_validation
    if ! grep -q "\"$victim|core\"" "$MANIFEST"; then
        victim=$(head -n 1 "$tmp/names" | cut -f2)
    fi
    awk -v n="$victim" '
        {
            line = $0
            t = line
            sub(/^[ \t]+/, "", t)
            sub(/[ \t]+$/, "", t)
            gsub(/"/, "", t)
            sub(/\|.*/, "", t)
            if (!removed && t == n) { removed = 1; next }
            print line
        }
    ' "$MANIFEST" > "$tmp/mutated.cmake"
    if extract_names "$tmp/mutated.cmake" | cut -f2 | grep -qx "$victim"; then
        echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_FAIL: could not remove $victim from the copy" >&2
        return 1
    fi
    if compare_files "$MANIFEST" "$tmp/mutated.cmake" > "$tmp/mutated.log" 2>&1; then
        echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_FAIL: removing $victim was accepted" >&2
        return 1
    fi
    if ! grep -q "missing: $victim " "$tmp/mutated.log"; then
        echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_FAIL: rejection did not name $victim" >&2
        cat "$tmp/mutated.log" >&2
        return 1
    fi

    # An unreadable base manifest must fail closed, not pass.
    if compare_files "$tmp/absent.cmake" "$MANIFEST" > "$tmp/absent.log" 2>&1; then
        echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_FAIL: an unreadable base manifest passed" >&2
        return 1
    fi

    echo "REQUIRED_INVENTORY_RATCHET_SELFTEST_PASS: unchanged tree passes; removing $victim fails; unreadable base fails closed"
    return 0
}

if [ "$#" -ne 1 ]; then
    usage
    exit 2
fi

case "$1" in
    --self-test) self_test; exit $? ;;
    -h|--help) usage; exit 0 ;;
esac

base_ref=$1

root=$(git rev-parse --show-toplevel 2>/dev/null) || {
    echo "REQUIRED_INVENTORY_RATCHET_FAIL: not inside a git repository" >&2
    exit 1
}
cd "$root"

if ! git rev-parse --verify --quiet "${base_ref}^{commit}" >/dev/null 2>&1; then
    echo "REQUIRED_INVENTORY_RATCHET_FAIL: base ref '$base_ref' is not present in this checkout; fetch it first (git fetch --depth=1 origin <sha>)" >&2
    exit 1
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/twx-ratchet-base.XXXXXX")
# shellcheck disable=SC2064
trap "rm -rf '$tmp'" EXIT HUP INT TERM

if ! git show "${base_ref}:${MANIFEST}" > "$tmp/base.cmake" 2> "$tmp/git.err"; then
    echo "REQUIRED_INVENTORY_RATCHET_FAIL: cannot read ${MANIFEST} at base '$base_ref'" >&2
    cat "$tmp/git.err" >&2
    exit 1
fi
if [ ! -s "$tmp/base.cmake" ]; then
    echo "REQUIRED_INVENTORY_RATCHET_FAIL: ${MANIFEST} at base '$base_ref' is empty" >&2
    exit 1
fi

compare_files "$tmp/base.cmake" "$MANIFEST"
