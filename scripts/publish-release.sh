#!/bin/sh
# Publish a release snapshot of this working tree to the public repository.
#
# Usage:
#   scripts/publish-release.sh v0.8.0-preview.1
#   scripts/publish-release.sh --snapshot-only
#
# The working repository keeps the full local history, including the era when
# planning records were still in the public tree. The public repository must not
# receive that history, so this script builds a single snapshot commit from the
# tested HEAD on top of the public branch, tags it, and pushes both. The tag
# triggers the release workflow.
#
# --snapshot-only pushes the snapshot commit and stops: no tag, no release. Use
# it to land changes that must exist on the public branch before a release,
# such as CI configuration. It is the same sanitized tree, so it is safe to run
# more than once; each run adds one fast-forward snapshot commit.
#
# One directory, one command. No mirror checkout.
set -eu

snapshot_only=0
if [ "${1:-}" = "--snapshot-only" ]; then
    snapshot_only=1
    shift
fi

if [ "$snapshot_only" -eq 1 ]; then
    version="snapshot"
else
    version=${1:?usage: $0 <version> | --snapshot-only}
fi
remote=${TWX_PUBLIC_REMOTE:-public}
branch=${TWX_PUBLIC_BRANCH:-main}

if [ "$snapshot_only" -eq 0 ]; then
    case "$version" in
        v*) ;;
        *) echo "publish-release: version must start with 'v': $version" >&2; exit 2 ;;
    esac
fi

git rev-parse --verify "HEAD^{commit}" >/dev/null
# Fetch the base unconditionally so the snapshot commit is built on the current
# public branch tip and the later push is a fast-forward.
echo "publish-release: fetching $remote..." >&2
git fetch "$remote" "$branch"

sh scripts/check-public-tree.sh

# Build a tree from HEAD without touching the working tree or the index.
index=$(mktemp "${TMPDIR:-/tmp}/twx-publish-index-XXXXXX")
rm -f "$index"
trap 'rm -f "$index"' EXIT
GIT_INDEX_FILE=$index git read-tree HEAD
tree=$(GIT_INDEX_FILE=$index git write-tree)

base=$(git rev-parse "$remote/$branch")
subject=$(git log -1 --format=%s HEAD)
if [ "$snapshot_only" -eq 1 ]; then
    commit=$(printf 'Sync snapshot %s\n\nSource: %s %s\n' \
        "$(date -u +%Y-%m-%d)" "$(git rev-parse --short=12 HEAD)" "$subject" |
        git commit-tree "$tree" -p "$base")
else
    commit=$(printf 'Sync through release %s\n\nSource: %s %s\n' \
        "$version" "$(git rev-parse --short=12 HEAD)" "$subject" |
        git commit-tree "$tree" -p "$base")
fi

# Push the snapshot commit first. The base was fetched above and the commit is
# built on it, so this is a fast-forward; if it still fails (branch protection,
# or a concurrent advance), a previously published tag is left intact.
git push "$remote" "$commit:refs/heads/$branch" || exit 1

if [ "$snapshot_only" -eq 1 ]; then
    echo "published snapshot: $commit (no tag, no release)"
    exit 0
fi

# The commit is now confirmed on the branch, so replacing the tag cannot strand
# a prior release. A failed workflow leaves the tag behind with no release;
# re-publishing the same version removes and recreates it.
if git rev-parse -q --verify "refs/tags/$version" >/dev/null; then
    git tag -d "$version" >/dev/null
fi
if git ls-remote --tags "$remote" "refs/tags/$version" | grep -q .; then
    git push "$remote" ":refs/tags/$version"
fi

git tag -a "$version" "$commit" -m "twentysixhundo $version"
git push "$remote" "$version"

echo "published: $version -> $commit"
echo "watch: gh run list -R $(git config --get remote.$remote.url | sed 's#^https://github.com/##; s#\.git$##') --workflow release-linux.yml"
