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
#   TWX_PLANNING_PUSH=0   skip the push (the default is to push)
#
# The push is guarded: the script asks GitHub whether the sidecar remote is
# private and refuses to push when it cannot prove that. A planning commit is
# always local and safe even when the push is skipped.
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

if [ "${TWX_PLANNING_PUSH:-1}" = "1" ]; then
    remote_url=$(git -C "$PLANNING" config --get remote.origin.url 2>/dev/null || true)
    slug=$(printf '%s' "$remote_url" | sed -E 's#^.*github\.com[:/]##; s#\.git$##')
    if [ -z "$slug" ] || ! command -v gh >/dev/null 2>&1; then
        echo "planning-sync: cannot verify the sidecar remote is private; push skipped (commit is local and safe)" >&2
        exit 0
    fi
    private=$(gh api "repos/${slug}" --jq '.private' 2>/dev/null || true)
    if [ "$private" != "true" ]; then
        echo "planning-sync: sidecar remote ${slug} is not verified private; push skipped (commit is local and safe)" >&2
        exit 0
    fi
    if ! git -C "$PLANNING" push -q origin HEAD; then
        echo "planning-sync: sidecar push failed (commit is local and safe)" >&2
        exit 1
    fi
fi

exit 0
