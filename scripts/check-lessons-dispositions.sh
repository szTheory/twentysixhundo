#!/bin/sh
# Check the private cross-project lesson disposition table for shape and evidence.
#
# Usage:
#   scripts/check-lessons-dispositions.sh [path]
#   scripts/check-lessons-dispositions.sh --control <case>
#
# With no argument the check reads
# .planning/CROSS-PROJECT-LESSONS-DISPOSITIONS.md. It parses only the data rows of
# the "## Dispositions" table and fails closed when the file is unreadable, when an
# expected identifier is missing or appears twice, when a status is not one of
# adopted, declined, "not applicable" or deferred, when an adopted row names no
# code path, when a deferred row names no "trigger:", or when a declined or
# not-applicable row states no reason or boundary. It prints identifiers and
# counts only, never an evidence cell, so the private record stays private.
#
# The control mode proves each rejection with a planted failure: it writes a
# mutated copy under a temporary directory, runs the check on that copy, requires
# a nonzero result and the named diagnostic, and prints
# LESSONS_DISPOSITION_CONTROL_<CASE>_PASS.
#
# This is a local-only helper for the private sidecar record. It is deliberately
# not registered in tests/required-tests.cmake or any workflow: .planning/ is
# absent in CI.
set -eu

DEFAULT_FILE=.planning/CROSS-PROJECT-LESSONS-DISPOSITIONS.md
EXPECTED='1/2 3/6 4 5 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28a 28b fuzz'

usage() {
    echo "usage: $0 [path] | $0 --control <missing_row|duplicate_row|bad_status|adopted_trigger_only|deferred_path_only|declined_empty>" >&2
}

# run_check <file>: parse the Dispositions table and print either one PASS line or
# one FAIL line. Returns 0 only on a complete, well-formed table.
run_check() {
    check_file=$1
    if [ ! -r "$check_file" ]; then
        echo "LESSONS_DISPOSITION_FAIL: cannot read the disposition file" >&2
        return 1
    fi
    if output=$(awk -v expected="$EXPECTED" '
        BEGIN {
            n = split(expected, arr, " ")
            for (i = 1; i <= n; i++) want[arr[i]] = 1
            found_section = 0
            in_section = 0
            rows = 0
        }
        /^## Dispositions[[:space:]]*$/ { found_section = 1; in_section = 1; next }
        /^## / { in_section = 0; next }
        {
            if (!in_section) next
            if ($0 !~ /^\|/) next
            nf = split($0, f, "|")
            if (nf < 5) next
            id = f[2]; status = f[4]; ev = f[5]
            gsub(/^[ \t]+/, "", id); gsub(/[ \t]+$/, "", id)
            gsub(/^[ \t]+/, "", status); gsub(/[ \t]+$/, "", status)
            gsub(/^[ \t]+/, "", ev); gsub(/[ \t]+$/, "", ev)
            if (id == "" || id == "#" || id ~ /^[-:]+$/) next
            if (!(id in want)) {
                printf "LESSONS_DISPOSITION_FAIL: unknown_row %s\n", id
                failed = 1; exit 1
            }
            seen[id]++
            if (seen[id] > 1) {
                printf "LESSONS_DISPOSITION_FAIL: duplicate_row %s\n", id
                failed = 1; exit 1
            }
            if (status == "adopted") {
                # Adopted means a failing check or a code change proves it: the
                # evidence must name a code path (or ci.yml), not only a trigger.
                if (ev !~ /\// && ev !~ /ci\.yml/) {
                    printf "LESSONS_DISPOSITION_FAIL: missing_evidence %s\n", id
                    failed = 1; exit 1
                }
            } else if (status == "deferred") {
                # Deferred means an explicit trigger; a bare code path is not a
                # disposition.
                if (ev !~ /trigger:/) {
                    printf "LESSONS_DISPOSITION_FAIL: missing_evidence %s\n", id
                    failed = 1; exit 1
                }
            } else if (status == "declined" || status == "not applicable") {
                # Declined needs a dated reason and not-applicable a named
                # boundary; either way the cell must say why.
                if (ev == "") {
                    printf "LESSONS_DISPOSITION_FAIL: missing_reason %s\n", id
                    failed = 1; exit 1
                }
            }
            if (status == "adopted") { adopted++; rows++ }
            else if (status == "deferred") { deferred++; rows++ }
            else if (status == "declined") { declined++; rows++ }
            else if (status == "not applicable") { not_applicable++; rows++ }
            else {
                printf "LESSONS_DISPOSITION_FAIL: bad_status %s\n", id
                failed = 1; exit 1
            }
        }
        END {
            if (failed) exit 1
            if (!found_section) {
                print "LESSONS_DISPOSITION_FAIL: missing_section"
                exit 1
            }
            for (id in want) {
                if (!(id in seen)) {
                    printf "LESSONS_DISPOSITION_FAIL: missing_row %s\n", id
                    exit 1
                }
            }
            printf "LESSONS_DISPOSITION_PASS: rows=%d adopted=%d declined=%d not_applicable=%d deferred=%d\n", rows, adopted, declined, not_applicable, deferred
        }
    ' "$check_file"); then
        printf '%s\n' "$output"
        return 0
    else
        printf '%s\n' "$output" >&2
        return 1
    fi
}

# Each mutation writes a copy of the real record to <out>. The control then runs
# the check on the copy, which must fail with the named diagnostic.
mutate_missing() {
    out_file=$1
    awk -v victim="5" '
        /^## Dispositions[[:space:]]*$/ { ins = 1; print; next }
        /^## / { ins = 0 }
        ins && /^\|/ {
            nf = split($0, f, "|")
            id = f[2]; gsub(/^[ \t]+/, "", id); gsub(/[ \t]+$/, "", id)
            if (!removed && id == victim) { removed = 1; next }
        }
        { print }
    ' "$file" > "$out_file"
}

mutate_duplicate() {
    out_file=$1
    awk -v victim="8" '
        /^## Dispositions[[:space:]]*$/ { ins = 1; print; next }
        /^## / { ins = 0 }
        {
            print
            if (ins && /^\|/) {
                nf = split($0, f, "|")
                id = f[2]; gsub(/^[ \t]+/, "", id); gsub(/[ \t]+$/, "", id)
                if (!dup && id == victim) { print; dup = 1 }
            }
        }
    ' "$file" > "$out_file"
}

mutate_bad_status() {
    out_file=$1
    awk -v victim="9" '
        /^## Dispositions[[:space:]]*$/ { ins = 1; print; next }
        /^## / { ins = 0 }
        {
            if (ins && !done && /^\|/) {
                nf = split($0, f, "|")
                id = f[2]; gsub(/^[ \t]+/, "", id); gsub(/[ \t]+$/, "", id)
                if (id == victim) {
                    out = f[1] "|" f[2] "|" f[3] "| bogus |" f[5]
                    for (i = 6; i <= nf; i++) out = out "|" f[i]
                    print out
                    done = 1
                    next
                }
            }
            print
        }
    ' "$file" > "$out_file"
}

# The three status-specific rules each get a planted failure: a row whose
# evidence proves only a trigger cannot be adopted, a bare code path cannot be
# deferred, and an empty cell cannot be declined.
mutate_adopted_trigger_only() {
    out_file=$1
    awk -v victim="4" '
        /^## Dispositions[[:space:]]*$/ { ins = 1; print; next }
        /^## / { ins = 0 }
        {
            if (ins && !done && /^\|/) {
                nf = split($0, f, "|")
                id = f[2]; gsub(/^[ \t]+/, "", id); gsub(/[ \t]+$/, "", id)
                if (id == victim) {
                    out = f[1] "|" f[2] "|" f[3] "| adopted | trigger: only a trigger "
                    for (i = 6; i <= nf; i++) out = out "|" f[i]
                    print out
                    done = 1
                    next
                }
            }
            print
        }
    ' "$file" > "$out_file"
}

mutate_deferred_path_only() {
    out_file=$1
    awk -v victim="11" '
        /^## Dispositions[[:space:]]*$/ { ins = 1; print; next }
        /^## / { ins = 0 }
        {
            if (ins && !done && /^\|/) {
                nf = split($0, f, "|")
                id = f[2]; gsub(/^[ \t]+/, "", id); gsub(/[ \t]+$/, "", id)
                if (id == victim) {
                    out = f[1] "|" f[2] "|" f[3] "| deferred | src/emulator.c "
                    for (i = 6; i <= nf; i++) out = out "|" f[i]
                    print out
                    done = 1
                    next
                }
            }
            print
        }
    ' "$file" > "$out_file"
}

mutate_declined_empty() {
    out_file=$1
    awk -v victim="12" '
        /^## Dispositions[[:space:]]*$/ { ins = 1; print; next }
        /^## / { ins = 0 }
        {
            if (ins && !done && /^\|/) {
                nf = split($0, f, "|")
                id = f[2]; gsub(/^[ \t]+/, "", id); gsub(/[ \t]+$/, "", id)
                if (id == victim) {
                    out = f[1] "|" f[2] "|" f[3] "| declined |  "
                    for (i = 6; i <= nf; i++) out = out "|" f[i]
                    print out
                    done = 1
                    next
                }
            }
            print
        }
    ' "$file" > "$out_file"
}

run_control() {
    case_name=$1
    # A control proves nothing on an already-broken base: the expected
    # diagnostic could be pre-existing rather than planted by the mutation.
    if ! base_out=$(run_check "$file" 2>&1); then
        echo "HARNESS_FAILURE: control $case_name base record does not pass: $base_out" >&2
        return 1
    fi
    ctl_tmp=$(mktemp -d "${TMPDIR:-/tmp}/twx-lessons-ctl.XXXXXX")
    # Expand $ctl_tmp when the trap runs, not when it is defined, so a quote in
    # TMPDIR cannot break the cleanup command. Signals exit too, so an
    # interrupted control cannot continue past the cleanup.
    trap 'rm -rf "$ctl_tmp"' EXIT
    trap 'rm -rf "$ctl_tmp"; exit 1' HUP INT TERM
    case "$case_name" in
        missing_row) mutate_missing "$ctl_tmp/mutated.md"; reason='missing_row 5' ;;
        duplicate_row) mutate_duplicate "$ctl_tmp/mutated.md"; reason='duplicate_row 8' ;;
        bad_status) mutate_bad_status "$ctl_tmp/mutated.md"; reason='bad_status 9' ;;
        adopted_trigger_only) mutate_adopted_trigger_only "$ctl_tmp/mutated.md"; reason='missing_evidence 4' ;;
        deferred_path_only) mutate_deferred_path_only "$ctl_tmp/mutated.md"; reason='missing_evidence 11' ;;
        declined_empty) mutate_declined_empty "$ctl_tmp/mutated.md"; reason='missing_reason 12' ;;
        *) echo "LESSONS_DISPOSITION_FAIL: unknown control case $case_name" >&2; return 1 ;;
    esac
    # The mutation must actually change the copy; an identical file would mean
    # the planted failure was never planted.
    cmp_status=0
    cmp -s "$file" "$ctl_tmp/mutated.md" || cmp_status=$?
    if [ "$cmp_status" -ne 1 ]; then
        echo "HARNESS_FAILURE: control $case_name mutation did not change the record" >&2
        return 1
    fi
    if out=$(run_check "$ctl_tmp/mutated.md" 2>&1); then
        echo "LESSONS_DISPOSITION_FAIL: control $case_name accepted a mutated file" >&2
        return 1
    fi
    case "$out" in
        *"LESSONS_DISPOSITION_FAIL: $reason"*) ;;
        *)
            echo "LESSONS_DISPOSITION_FAIL: control $case_name produced an unexpected diagnostic" >&2
            return 1
            ;;
    esac
    upper=$(printf '%s' "$case_name" | tr 'a-z' 'A-Z')
    echo "LESSONS_DISPOSITION_CONTROL_${upper}_PASS"
}

file=$DEFAULT_FILE

case "${1:-}" in
    --control)
        [ "$#" -ge 2 ] || { usage; exit 2; }
        run_control "$2"
        exit 0
        ;;
    -h|--help)
        usage
        exit 0
        ;;
    '')
        run_check "$file"
        ;;
    *)
        file=$1
        run_check "$file"
        ;;
esac
