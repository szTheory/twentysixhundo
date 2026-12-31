#!/bin/sh
# Publish a tree-only snapshot; release tagging is a separate, gated operation.
set -eu

fail() { echo "publish-release: $*" >&2; exit 1; }
usage() { fail 'usage: --snapshot-only | --release-snapshot TAG QUALIFIED_HEAD | --release-tag TAG QUALIFIED_HEAD SNAPSHOT RUN_ID | --assert-release-absent TAG'; }
valid_tag() {
    case "$1" in ''|*[!A-Za-z0-9.-]*) fail 'invalid release tag' ;; esac
    printf '%s\n' "$1" | LC_ALL=C grep -Eq '^v[0-9]+(\.[0-9]+)+(-[A-Za-z0-9]+([.-][A-Za-z0-9]+)*)?$' || fail 'invalid release tag'
    git check-ref-format "refs/tags/$1" || fail 'invalid release ref'
}
assert_repository_access() {
    command -v gh >/dev/null 2>&1 || fail 'gh is required'
    command -v jq >/dev/null 2>&1 || fail 'jq is required'
    repository=$(gh api 'repos/szTheory/twentysixhundo') || fail 'repository access query failed'
    if printf '%s\n' "$repository" | jq -se '
      length == 1 and (.[0] | type == "object" and
        .full_name == "szTheory/twentysixhundo" and .private == false and
        (.permissions | type == "object" and .push == true))' >/dev/null; then echo 'repository access: push permission confirmed' >&2; return; fi
    [ "${1:-operator}" = workflow ] && [ "${GITHUB_ACTIONS:-}" = true ] && [ -n "${GH_TOKEN:-}" ] &&
      [ "${GITHUB_REPOSITORY:-}" = szTheory/twentysixhundo ] &&
      [ "${GITHUB_EVENT_NAME:-}" = push ] && [ "${GITHUB_REF_TYPE:-}" = tag ] || fail 'repository access evidence is insufficient'
    [ "${GITHUB_JOB:-}" = publish ] || fail 'workflow access context is invalid'
    valid_tag "${GITHUB_REF_NAME:-}"
    [ "${GITHUB_REF:-}" = "refs/tags/$GITHUB_REF_NAME" ] || fail 'workflow ref is invalid'
    printf '%s\n' "$repository" | jq -se '
      length == 1 and (.[0] | type == "object" and .full_name == "szTheory/twentysixhundo" and .private == false and
        ((has("permissions") | not) or ((.permissions | type) == "object" and ((.permissions | has("push") | not) or (.permissions.push | type) == "boolean"))))' >/dev/null || fail 'repository access evidence is malformed or insufficient'
    installation=$(gh api --paginate --slurp 'installation/repositories?per_page=100') || fail 'installation repository query failed'
    printf '%s\n' "$installation" | jq -se '
      length == 1 and (.[0] | type == "array" and length == 1 and
        (.[0] | type == "object" and .total_count == 1 and (.repositories | type == "array" and length == 1) and
        (.repositories[0] | .full_name == "szTheory/twentysixhundo" and .private == false and
          ((has("permissions") | not) or ((.permissions | type) == "object" and ((.permissions | has("push") | not) or (.permissions.push | type) == "boolean"))))))' >/dev/null || fail 'installation repository evidence is malformed or insufficient'
    # The Actions token can report push false despite Contents write. An explicit false is
    # never enough by itself: it needs the merge settings below, which a read token does not see.
    if printf '%s\n' "$repository" | jq -se '.[0].permissions.push != false' >/dev/null &&
      printf '%s\n' "$installation" | jq -se '.[0][0].repositories[0].permissions.push == true' >/dev/null; then echo 'repository access: installation push permission confirmed' >&2; return; fi
    printf '%s\n' "$repository" | jq -se '.[0] | (.allow_merge_commit | type == "boolean") and (.allow_squash_merge | type == "boolean") and (.allow_rebase_merge | type == "boolean")' >/dev/null || fail 'workflow write access evidence is insufficient'
    echo 'repository access: installation identity and merge settings confirmed' >&2
}
assert_release_absent() {
    valid_tag "$1"
    assert_repository_access "${2:-operator}"
    inventory=$(gh api --paginate --slurp 'repos/szTheory/twentysixhundo/releases?per_page=100') || fail 'release inventory query failed'
    printf '%s\n' "$inventory" | jq -se --arg tag "$1" '
      length == 1 and (.[0] | type == "array" and length > 0 and
      all(.[]; type == "array") and
      (. as $pages | length as $n | all(range(0; $n); . as $i | ($pages[$i] | length) <= 100 and ($i == $n - 1 or ($pages[$i] | length) == 100))) and
      ([.[][]] | all(.[]; type == "object" and
        (.id | type == "number" and . > 0 and floor == .) and
        (.tag_name | type == "string" and length > 0) and
        (.draft | type == "boolean")) and
        ([.[].id] | length == (unique | length)) and
        ([.[].tag_name] | length == (unique | length)) and
        all(.[]; .tag_name != $tag)))' >/dev/null || fail 'release inventory is malformed, ambiguous, or contains the tag'
}

[ "$#" -gt 0 ] || usage
mode=$1; shift
case "$mode" in
  --assert-release-absent) [ "$#" -eq 1 ] || usage; assert_release_absent "$1" workflow; exit 0 ;;
  --assert-workflow-access) [ "$#" -eq 0 ] || usage
    [ "${GITHUB_ACTIONS:-}" = true ] && [ -n "${GH_TOKEN:-}" ] && [ "${GITHUB_REPOSITORY:-}" = szTheory/twentysixhundo ] && [ "${GITHUB_EVENT_NAME:-}" = push ] && [ "${GITHUB_REF_TYPE:-}" = tag ] || fail 'workflow access context is invalid'
    [ "${GITHUB_JOB:-}" = publish ] || fail 'workflow access context is invalid'
    valid_tag "${GITHUB_REF_NAME:-}"
    [ "${GITHUB_REF:-}" = "refs/tags/$GITHUB_REF_NAME" ] || fail 'workflow ref is invalid'
    assert_repository_access workflow; exit 0 ;;
  --assert-read-only-workflow) [ "$#" -eq 0 ] || usage
    [ "${GITHUB_ACTIONS:-}" = true ] && [ -n "${GH_TOKEN:-}" ] && [ "${GITHUB_REPOSITORY:-}" = szTheory/twentysixhundo ] && [ "${GITHUB_EVENT_NAME:-}" = push ] || fail 'workflow access context is invalid'
    case "${GITHUB_JOB:-}:${GITHUB_REF_TYPE:-}:${GITHUB_REF:-}" in
      build-host:tag:refs/tags/*) valid_tag "${GITHUB_REF_NAME:-}"; [ "$GITHUB_REF" = "refs/tags/$GITHUB_REF_NAME" ] || fail 'workflow ref is invalid' ;;
      ci-linux:branch:refs/heads/main) [ "${GITHUB_REF_NAME:-}" = main ] || fail 'workflow ref is invalid' ;;
      *) fail 'workflow access context is invalid' ;;
    esac
    read_repo=$(gh api 'repos/szTheory/twentysixhundo') || fail 'repository access query failed'
    printf '%s\n' "$read_repo" | jq -se 'length == 1 and (.[0] | .full_name == "szTheory/twentysixhundo" and .private == false and ((has("permissions") | not) or ((.permissions | type) == "object" and ((.permissions | has("push") | not) or .permissions.push == false))) and (has("allow_merge_commit") | not) and (has("allow_squash_merge") | not) and (has("allow_rebase_merge") | not))' >/dev/null || fail 'read-only repository evidence is malformed or grants write access'
    read_install=$(gh api --paginate --slurp 'installation/repositories?per_page=100') || fail 'installation repository query failed'
    printf '%s\n' "$read_install" | jq -se 'length == 1 and (.[0] | type == "array" and length == 1 and (.[0] | .total_count == 1 and (.repositories | type == "array" and length == 1) and (.repositories[0] | .full_name == "szTheory/twentysixhundo" and .private == false and ((has("permissions") | not) or ((.permissions | type) == "object" and ((.permissions | has("push") | not) or .permissions.push == false))))))' >/dev/null || fail 'read-only installation evidence is malformed or grants write access'
    echo 'WORKFLOW_READ_ONLY_PROOF_PASS'; exit 0 ;;
  --validate-tag) [ "$#" -eq 1 ] || usage; valid_tag "$1"; exit 0 ;;
  --assert-main-ci) [ "$#" -eq 1 ] || usage; snapshot=$1 ;;
  --release-snapshot) [ "$#" -eq 2 ] || usage; tag=$1; qualified=$2; valid_tag "$tag" ;;
  --release-tag) [ "$#" -eq 4 ] || usage; tag=$1; qualified=$2; snapshot=$3; run_id=$4; valid_tag "$tag" ;;
  --snapshot-only) [ "$#" -eq 0 ] || usage ;;
  *) usage ;;
esac

remote=${TWX_PUBLIC_REMOTE:-public}
branch=${TWX_PUBLIC_BRANCH:-main}
if [ "$mode" != --assert-main-ci ]; then
    head=$(git rev-parse --verify 'HEAD^{commit}') || fail 'HEAD is unavailable'
    tree=$(git rev-parse --verify 'HEAD^{tree}') || fail 'HEAD tree is unavailable'
fi

release_preconditions() {
    [ "$remote" = public ] && [ "$branch" = main ] || fail 'release requires public main'
    [ "$qualified" = "$head" ] || fail 'qualified HEAD must be the full current commit ID'
    current_head=$(git rev-parse --verify 'HEAD^{commit}') || fail 'HEAD query failed'
    [ "$current_head" = "$head" ] || fail 'HEAD changed'
    work_status=$(git status --porcelain --untracked-files=all) || fail 'working tree status unavailable'
    [ -z "$work_status" ] || fail 'working tree is dirty'
    note="docs/releases/$tag.md"
    git ls-files --error-unmatch -- "$note" >/dev/null 2>&1 && [ -s "$note" ] || fail 'tracked nonempty release note required'
    if git show-ref --verify --quiet "refs/tags/$tag"; then fail 'local tag exists'; else
        status=$?; [ "$status" -eq 1 ] || fail 'local tag query failed'
    fi
    # Check the configured identity and both rewritten destinations before any fetch.
    configured=$(git config --get-all remote.public.url) || fail 'missing remote URL'
    [ "$configured" = 'https://github.com/szTheory/twentysixhundo.git' ] || fail 'unexpected remote URL'
    fetch_url=$(git remote get-url --all public) || fail 'fetch destination unavailable'
    push_url=$(git remote get-url --push --all public) || fail 'push destination unavailable'
    [ "$fetch_url" = "$push_url" ] || fail 'fetch and push destinations differ'
    case "$fetch_url" in
        "$configured") ;;
        file:///*) [ "${GIT_ALLOW_PROTOCOL:-}" = file ] || fail 'local transport must be isolated' ;;
        *) fail 'unexpected effective destination' ;;
    esac
    remote_tag=$(git ls-remote --refs public "refs/tags/$tag") || fail 'remote tag query failed'
    [ -z "$remote_tag" ] || fail 'remote tag exists or query is ambiguous'
    assert_release_absent "$tag"
}

check_main_snapshot() {
    main_report=$(git ls-remote --refs public refs/heads/main) || fail 'main query failed'
    expected_main=$(printf '%s\trefs/heads/main' "$snapshot")
    [ "$main_report" = "$expected_main" ] || fail 'public main does not match snapshot'
}

assert_ci_success() {
    run=$(gh api "repos/szTheory/twentysixhundo/actions/runs/$run_id") || fail 'CI run query failed'
    attempt=$(printf '%s\n' "$run" | jq -se --arg id "$run_id" --arg sha "$snapshot" '
      if length == 1 and (.[0] | type == "object" and
        (.id | type == "number" and tostring == $id) and
        .path == ".github/workflows/ci.yml" and .event == "push" and
        .head_branch == "main" and .head_sha == $sha and
        .status == "completed" and .conclusion == "success" and
        (.run_attempt | type == "number" and . >= 1 and floor == .))
      then .[0].run_attempt else empty end') || fail 'CI run evidence is malformed or does not match'
    [ -n "$attempt" ] || fail 'CI run evidence is malformed or does not match'
    jobs=$(gh api --paginate --slurp "repos/szTheory/twentysixhundo/actions/runs/$run_id/attempts/$attempt/jobs?per_page=100") || fail 'CI jobs query failed'
    printf '%s\n' "$jobs" | jq -se --arg sha "$snapshot" --argjson attempt "$attempt" '
      length == 1 and (.[0] | type == "array" and length > 0 and
        all(.[]; type == "object" and (.total_count | type == "number" and . >= 0 and floor == .) and (.jobs | type == "array")) and
        ((.[0].total_count) as $total |
        all(.[]; .total_count == $total) and
        ([.[].jobs[]] | length == $total and length == 1 and
          all(.[]; type == "object" and (.id | type == "number" and . > 0) and (.name | type == "string" and length > 0)) and
          ([.[].id] | length == (unique | length)) and
          ([.[] | select(.name == "ci-linux")] | length == 1 and
            (.[0] | .head_sha == $sha and .run_attempt == $attempt and .status == "completed" and .conclusion == "success" and
              (.steps | type == "array" and
                ([.[] | select(.name == "Canonical check (core + installed host)")] | length == 1 and .[0].status == "completed" and .[0].conclusion == "success") and
                ([.[] | select(.name == "Libretro release lanes")] | length == 1 and .[0].status == "completed" and .[0].conclusion == "success")))))))' >/dev/null || fail 'CI job evidence is malformed or unsuccessful'
}

assert_main_ref() {
    main_ref=$(gh api 'repos/szTheory/twentysixhundo/git/ref/heads/main') || fail 'main ref query failed'
    printf '%s\n' "$main_ref" | jq -se --arg sha "$snapshot" 'length == 1 and (.[0] | .ref == "refs/heads/main" and .object.type == "commit" and .object.sha == $sha)' >/dev/null || fail 'main ref differs from snapshot'
}

if [ "$mode" = --assert-main-ci ]; then
    case "$snapshot" in *[!0-9a-f]*|'') fail 'invalid snapshot SHA' ;; esac
    [ "${#snapshot}" -eq 40 ] || fail 'snapshot must be a full commit ID'
    assert_main_ref
    runs=$(gh api --paginate --slurp "repos/szTheory/twentysixhundo/actions/workflows/ci.yml/runs?event=push&branch=main&head_sha=$snapshot&per_page=100") || fail 'CI inventory query failed'
    run_id=$(printf '%s\n' "$runs" | jq -ser --arg sha "$snapshot" '
      if length == 1 and (.[0] | type == "array" and length > 0 and
        all(.[]; type == "object" and (.total_count | type == "number" and . >= 0 and floor == .) and (.workflow_runs | type == "array")) and
        ((.[0].total_count) as $total | all(.[]; .total_count == $total) and
        ([.[].workflow_runs[]] | length == $total and all(.[]; type == "object" and (.id | type == "number" and . > 0) and (.head_sha | type == "string") and (.event | type == "string") and (.head_branch | type == "string")) and
          ([.[].id] | length == (unique | length)) and
          ([.[] | select(.head_sha == $sha and .event == "push" and .head_branch == "main")] | length == 1))))
      then [.[0][].workflow_runs[] | select(.head_sha == $sha and .event == "push" and .head_branch == "main")][0].id else empty end') || fail 'CI inventory is malformed or ambiguous'
    case "$run_id" in ''|0*|*[!0-9]*) fail 'CI inventory is malformed or ambiguous' ;; esac
    [ "${#run_id}" -le 15 ] || fail 'invalid run ID'
    assert_ci_success
    assert_main_ref
    exit 0
fi

if [ "$mode" = --release-tag ]; then
    case "$snapshot" in *[!0-9a-f]*|'') fail 'invalid snapshot SHA' ;; esac
    [ "${#snapshot}" -eq 40 ] || fail 'snapshot must be a full commit ID'
    case "$run_id" in ''|0*|*[!0-9]*) fail 'invalid run ID' ;; esac
    [ "${#run_id}" -le 15 ] || fail 'invalid run ID'
    snapshot_commit=$(git rev-parse --verify "$snapshot^{commit}") || fail 'snapshot commit unavailable'
    [ "$snapshot_commit" = "$snapshot" ] || fail 'snapshot must be a commit ID'
    snapshot_tree=$(git rev-parse --verify "$snapshot^{tree}") || fail 'snapshot tree unavailable'
    [ "$snapshot_tree" = "$tree" ] || fail 'snapshot tree differs from qualified tree'
    release_preconditions
    check_main_snapshot
    assert_ci_success
    sh scripts/check-public-tree.sh
    release_preconditions
    check_main_snapshot
    assert_ci_success
    git -c user.name=twentysixhundo -c user.email=release@users.noreply.github.com tag -a "$tag" "$snapshot" -m "twentysixhundo $tag" || fail 'tag creation failed'
    git push public "refs/tags/$tag:refs/tags/$tag" || fail 'tag push failed; local tag retained'
    remote_peeled=$(git ls-remote public "refs/tags/$tag^{}") || fail 'remote peeled tag query failed'
    expected_peeled=$(printf '%s\trefs/tags/%s^{}' "$snapshot" "$tag")
    [ "$remote_peeled" = "$expected_peeled" ] || fail 'remote peeled tag differs from snapshot'
    printf 'RELEASE_TAG_PASS HEAD=%s tree=%s snapshot=%s run=%s tag=%s\n' "$head" "$tree" "$snapshot" "$run_id" "$tag"
    exit 0
fi

if [ "$mode" = --release-snapshot ]; then release_preconditions; fi
sh scripts/check-public-tree.sh
base_report=$(git ls-remote --refs "$remote" "refs/heads/$branch") || fail 'main query failed'
base=$(printf '%s\n' "$base_report" | awk -v ref="refs/heads/$branch" 'NF != 2 || $2 != ref { bad=1 } NF == 2 && $2 == ref { print $1; n++ } END { if (bad || n != 1) exit 1 }') || fail 'main ref missing or ambiguous'
case "$base" in *[!0-9a-f]*|'') fail 'invalid main SHA' ;; esac
[ "${#base}" -eq 40 ] || fail 'invalid main SHA'
git fetch --no-tags "$remote" "refs/heads/$branch" || fail 'fetch failed'
fetched=$(git rev-parse --verify 'FETCH_HEAD^{commit}') || fail 'fetched base unavailable'
[ "$fetched" = "$base" ] || fail 'fetched base changed'

if [ "$mode" = --release-snapshot ]; then
    release_preconditions
    current=$(git ls-remote --refs "$remote" refs/heads/main) || fail 'main recheck failed'
    [ "$current" = "$(printf '%s\trefs/heads/main' "$base")" ] || fail 'main changed'
    sh scripts/check-public-tree.sh
    message="Sync release $tag snapshot"
else
    message='Sync snapshot'
fi
snapshot=$(printf '%s\n' "$message" | git -c user.name=twentysixhundo -c user.email=release@users.noreply.github.com commit-tree "$tree" -p "$base") || fail 'snapshot creation failed'
snapshot_tree=$(git rev-parse --verify "$snapshot^{tree}") || fail 'snapshot tree unavailable'
[ "$snapshot_tree" = "$tree" ] || fail 'snapshot tree mismatch'
git push "$remote" "$snapshot:refs/heads/$branch" || fail 'snapshot push failed'
result=$(git ls-remote --refs "$remote" "refs/heads/$branch") || fail 'pushed main query failed'
[ "$result" = "$(printf '%s\trefs/heads/%s' "$snapshot" "$branch")" ] || fail 'pushed main mismatch'
if [ "$mode" = --release-snapshot ]; then
    printf 'RELEASE_SNAPSHOT_PASS HEAD=%s tree=%s snapshot=%s\n' "$head" "$tree" "$snapshot"
else
    printf 'published snapshot: %s (no tag, no release)\n' "$snapshot"
fi
