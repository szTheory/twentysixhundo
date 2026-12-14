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

if [ "$fail" -ne 0 ]; then
    exit 1
fi

echo "check-public-tree: clean"
exit 0
