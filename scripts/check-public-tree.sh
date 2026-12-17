#!/bin/sh
# Fail if the public tree could publish planning records or a locator to them.
#
# Run locally before publishing and from the release workflow. It needs only
# the public checkout: CI does not need the private planning repository.
set -eu

ROOT=$(git rev-parse --show-toplevel 2>/dev/null) || {
    echo "check-public-tree: not inside a git repository" >&2
    exit 1
}
cd "$ROOT"

fail=0

# 1. No planning path may be tracked.
tracked=$(git ls-files -- .planning 2>/dev/null || true)
if [ -n "$tracked" ]; then
    echo "error: .planning/ is tracked by the public tree:" >&2
    printf '%s\n' "$tracked" | head -20 >&2
    fail=1
fi

# 2. No pointer to the private repository may be published.
if [ -f .gitmodules ] && grep -q '\.planning' .gitmodules; then
    echo "error: .gitmodules references .planning" >&2
    fail=1
fi

# 3. The archive of HEAD (the publication unit) must not contain planning paths.
if git rev-parse --verify HEAD >/dev/null 2>&1; then
    if git archive HEAD | tar -t 2>/dev/null | grep -q '^\.planning/'; then
        echo "error: git archive HEAD contains .planning/" >&2
        fail=1
    fi
fi

# 4. No tracked public file may carry a real absolute home path or a private
#    workspace locator. The gate regexes and negative-control fixtures use the
#    literal `/Users/example/...` and the bare pattern `/Users/`, which are not
#    real paths; anything else is a leak. `git grep` scans the tracked content,
#    so a new file carrying a path fails here without needing a build.
path_hits=$(git grep -nE '/Users/[A-Za-z0-9._-]+/|/home/[A-Za-z0-9._-]+/|[A-Za-z]:\\\\?Users\\\\?[A-Za-z0-9._-]+|private-playtests|steam-deck' \
    -- . ':!.planning' ':!scripts/check-public-tree.sh' 2>/dev/null | grep -v '/Users/example/' || true)
if [ -n "$path_hits" ]; then
    echo "error: a tracked public file carries an absolute home or private path:" >&2
    printf '%s\n' "$path_hits" | head -20 >&2
    fail=1
fi

if [ "$fail" -ne 0 ]; then
    exit 1
fi

echo "check-public-tree: clean"
exit 0
