#!/bin/sh
# One-time local setup for the private planning sidecar.
#
# - installs the tracked git hooks
# - clones the private planning repository into .planning/ when asked
#
# The private repository URL is deliberately NOT stored in this public file.
# Pass it in the environment:
#
#   TWX_PLANNING_REMOTE=git@github.com:<owner>/<private-repo>.git \
#     scripts/setup-planning.sh
set -eu

ROOT=$(git rev-parse --show-toplevel)
cd "$ROOT"

git config core.hooksPath scripts/git-hooks
chmod +x scripts/git-hooks/post-commit scripts/git-hooks/pre-push
chmod +x scripts/planning-sync.sh scripts/check-public-tree.sh 2>/dev/null || true

if [ -d .planning/.git ]; then
    echo "planning sidecar already present at .planning/"
    exit 0
fi

if [ -e .planning ]; then
    echo "error: .planning exists but is not a git repository." >&2
    echo "Move it aside, then re-run with TWX_PLANNING_REMOTE set." >&2
    exit 1
fi

if [ -z "${TWX_PLANNING_REMOTE:-}" ]; then
    echo "planning sidecar not cloned: set TWX_PLANNING_REMOTE to the private repository URL." >&2
    exit 1
fi

git clone "$TWX_PLANNING_REMOTE" .planning
echo "planning sidecar cloned into .planning/"
