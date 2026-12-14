#!/bin/sh
# Publish a release snapshot of this working tree to the public repository.
#
# Usage:
#   scripts/publish-release.sh v0.8.0-preview.1
#
# The working repository keeps the full local history, including the era when
# planning records were still in the public tree. The public repository must not
# receive that history, so this script builds a single snapshot commit from the
# tested HEAD on top of the public branch, tags it, and pushes both. The tag
# triggers the release workflow.
#
# One directory, one command. No mirror checkout.
set -eu

version=${1:?usage: $0 <version>}
remote=${TWX_PUBLIC_REMOTE:-public}
branch=${TWX_PUBLIC_BRANCH:-main}

case "$version" in
    v*) ;;
    *) echo "publish-release: version must start with 'v': $version" >&2; exit 2 ;;
esac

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
commit=$(printf 'Sync through release %s\n\nSource: %s %s\n' \
    "$version" "$(git rev-parse --short=12 HEAD)" "$subject" |
    git commit-tree "$tree" -p "$base")

# Push the snapshot commit first. The base was fetched above and the commit is
# built on it, so this is a fast-forward; if it still fails (branch protection,
# or a concurrent advance), a previously published tag is left intact.
git push "$remote" "$commit:refs/heads/$branch" || exit 1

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
