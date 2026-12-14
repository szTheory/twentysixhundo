#!/bin/sh
# Commit planning artifacts to the private sidecar repository mounted at .planning/.
#
# The public repository ignores .planning/ entirely; GSD therefore reports its
# planning commits as skipped_gitignored. This script is the supported path that
# records those artifacts in the private repository instead.
#
# Safe to run anywhere:
#   - exits 0 when no sidecar repository is present (a plain public clone)
#   - exits 0 when there is nothing to commit
#
# Environment:
#   TWX_PLANNING_PUSH=1   also push the sidecar to its configured remote
set -eu

ROOT=$(git rev-parse --show-toplevel 2>/dev/null) || exit 0
PLANNING="$ROOT/.planning"

# A public clone has no sidecar; nothing to do.
[ -d "$PLANNING/.git" ] || exit 0

# Nothing changed in the planning tree.
if [ -z "$(git -C "$PLANNING" status --porcelain)" ]; then
    exit 0
fi

PARENT_SHA=$(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || echo unknown)
PARENT_SUBJECT=$(git -C "$ROOT" log -1 --pretty=%s 2>/dev/null || echo "planning sync")

git -C "$PLANNING" add -A

if [ -z "$(git -C "$PLANNING" diff --cached --name-only)" ]; then
    exit 0
fi

if ! git -C "$PLANNING" commit -q -m "planning: sync with ${PARENT_SHA} (${PARENT_SUBJECT})"; then
    echo "planning-sync: sidecar commit failed" >&2
    exit 1
fi

if [ "${TWX_PLANNING_PUSH:-0}" = "1" ]; then
    if ! git -C "$PLANNING" push -q origin HEAD; then
        echo "planning-sync: sidecar push failed (commit is local and safe)" >&2
        exit 1
    fi
fi

exit 0
