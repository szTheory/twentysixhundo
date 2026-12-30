#!/bin/sh
# Release safety controls as one lane: the three publisher control groups and
# the qualification controls. They run at the same time, because one after
# another they take too large a part of the regular qualification bound.
#
# Usage, from the repository root:
#   sh tests/release_controls.sh <cmake> <verified-dasm-archive>
#
# RELEASE_CONTROLS_PASS is printed only when all four exit 0 and each prints its
# own final marker, and the qualification controls left an inherited GIT_DIR
# repository untouched.
set -eu

[ "$#" -eq 2 ] || { echo "usage: $0 <cmake> <dasm-archive>" >&2; exit 2; }
cmake=$1
dasm=$2

mkdir -p build
logs=$(mktemp -d build/release-controls.XXXXXX)
pids=''
cleanup() {
    status=$?
    trap - EXIT INT TERM
    [ -z "$pids" ] || kill $pids 2>/dev/null || :
    rm -rf "$logs"
    exit "$status"
}
trap cleanup EXIT INT TERM

# start <name> <command...>: run one group, keeping its log, status and seconds.
start() {
    name=$1
    shift
    (
        begin=$(date +%s)
        status=0
        "$@" > "$logs/$name.log" 2>&1 || status=$?
        echo "$(( $(date +%s) - begin ))" > "$logs/$name.seconds"
        echo "$status" > "$logs/$name.status"
    ) &
    pids="$pids $!"
}

# The qualification controls commit into fixture repositories of their own. A
# Git hook in a linked worktree exports GIT_DIR, which overrides `git -C`, so
# they run here with GIT_DIR naming a decoy that must stay empty.
decoy=$PWD/$logs/decoy
(unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY
 git init -q "$decoy")

start snapshot sh tests/publish_release_controls.sh snapshot
start tag sh tests/publish_release_controls.sh tag
start workflow sh tests/publish_release_controls.sh workflow
start qualification env "GIT_DIR=$decoy/.git" \
    "$cmake" "-DTWX_DASM_ARCHIVE=$dasm" -P tests/qualification_controls.cmake
wait
pids=''

failed=''
summary=''
for group in \
    'snapshot RELEASE_SNAPSHOT_CONTROLS_PASS' \
    'tag RELEASE_TAG_CONTROLS_PASS' \
    'workflow RELEASE_CREATE_CONTROLS_PASS' \
    'qualification -- QUALIFICATION_IDENTITY_CONTROLS_PASS'; do
    name=${group%% *}
    marker=${group#* }
    status=$(cat "$logs/$name.status" 2>/dev/null || echo missing)
    seconds=$(cat "$logs/$name.seconds" 2>/dev/null || echo missing)
    echo "=== release control group $name: status=$status seconds=$seconds"
    cat "$logs/$name.log" || :
    if [ "$status" != 0 ] || ! grep -qxF -e "$marker" "$logs/$name.log"; then
        failed="$failed $name"
    fi
    summary="$summary $name=${seconds}s"
done
if [ -e "$decoy/.git/index" ] ||
    [ -n "$(git --git-dir="$decoy/.git" for-each-ref)" ]; then
    echo "the qualification controls wrote into the repository GIT_DIR named"
    failed="$failed git-environment"
fi

if [ -n "$failed" ]; then
    echo "RELEASE_CONTROLS_FAIL:$failed" >&2
    exit 1
fi
echo "RELEASE_CONTROLS_PASS:$summary"
