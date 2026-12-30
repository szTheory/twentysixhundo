#!/bin/sh
# Structural contract for the Linux x86_64 release workflow.
#
# Usage:
#   sh tests/libretro/release_workflow_contract.sh <workflow> [--control <case>]
#
# Positive mode asserts the workflow has exactly five jobs (release-test,
# platform-gate, build-host, build-libretro, publish) and no others, that both
# build jobs only upload artifacts, that only the publish job may call
# gh release, and that the single publish job has needs on the test and platform
# gates plus both builds, a tag guard and a tag-keyed concurrency group with
# cancel-in-progress disabled, verifies every artifact checksum before any
# gh release create, and runs one verified create without upload or edit. It also
# asserts the release-test job runs the libretro lanes in both modes (no
# lane-restricting flag) and the sanitized canonical check, and that the libretro
# build job configures, builds, contracts, packages with the tagged commit's
# epoch and re-verifies the extracted archive.
#
# Every missing tool, malformed input or unexpected result is a hard failure,
# never a skip.
set -eu
LC_ALL=C
export LC_ALL

usage() {
    echo "usage: $0 <workflow> [--control <case>]" >&2
}

fail() {
    echo "LIBRETRO_RELEASE_WORKFLOW_FAIL: $*" >&2
    exit 1
}

workflow=
control=

while [ "$#" -gt 0 ]; do
    case "$1" in
        --control)
            [ "$#" -ge 2 ] || { usage; exit 2; }
            control=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        -*)
            echo "unknown argument: $1" >&2
            usage
            exit 2
            ;;
        *)
            if [ -z "$workflow" ]; then
                workflow=$1
            else
                echo "unexpected argument: $1" >&2
                usage
                exit 2
            fi
            shift
            ;;
    esac
done

[ -n "$workflow" ] || { usage; exit 2; }
[ -f "$workflow" ] || fail "workflow missing: $workflow"

for tool in grep sed awk mktemp; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing required tool: $tool"
done

work=$(mktemp -d) || fail "mktemp failed"
trap 'rm -rf "$work"' EXIT

# slice_job <workflow> <job>: print one job's lines, from its two-space-indented
# key through the line before the next two-space-indented key or EOF. Step
# names, run blocks and nested maps are indented deeper, so they stay inside.
slice_job() {
    awk -v job="$2" '
        $0 ~ ("^  " job ":[[:space:]]*$") { inside = 1; print; next }
        inside && /^  [A-Za-z0-9_.-]+:[[:space:]]*$/ { exit }
        inside { print }
    ' "$1"
}

# preprocess <workflow> <out>: write the structural scan copy. Two-space-indented
# job keys are canonicalized (surrounding quotes stripped, an optional space
# before the colon and a trailing comment removed) so a hidden sixth job cannot
# dodge the count, and shell line continuations are joined so a split
# `gh \` / `release create` cannot dodge the publisher scan.
preprocess() {
    sed -E 's/^  (["'"'"']?)([A-Za-z0-9_.-]+)(["'"'"']?)[[:space:]]*:[[:space:]]*(#.*)?$/  \2:/' "$1" \
        | awk '
            {
                line = $0
                while (line ~ /\\$/) {
                    sub(/\\$/, "", line)
                    if ((getline nxt) > 0) line = line nxt
                    else break
                }
                print line
            }
        ' > "$2"
}

# require_text <slice> <literal> <diagnostic>
require_text() {
    printf '%s\n' "$1" | grep -Fq -- "$2" || fail "$3"
}

# check_positive <workflow>: run the full structural contract.
check_positive() {
    wf=$1
    scan="$work/scan.yml"
    preprocess "$wf" "$scan" || fail "workflow preprocessing failed"

    jobs_block=$(sed -n '/^jobs:/,$p' "$scan")
    [ -n "$jobs_block" ] || fail "workflow has no jobs block"

    for job in release-test platform-gate build-host build-libretro publish; do
        count=$(printf '%s\n' "$jobs_block" | grep -c "^  ${job}:" || true)
        [ "$count" -eq 1 ] \
            || fail "job $job appears $count times (expected 1)"
    done

    # The documented invariant is exactly five jobs. Counting only the five
    # expected names would accept a sixth job, so count every two-space-indented
    # key in the jobs block and require the total.
    total_jobs=$(printf '%s\n' "$jobs_block" \
        | grep -c '^  [A-Za-z0-9_.-][A-Za-z0-9_.-]*:[[:space:]]*$' || true)
    [ "$total_jobs" -eq 5 ] \
        || fail "workflow has $total_jobs jobs (expected 5)"

    build_host=$(slice_job "$scan" build-host)
    build_libretro=$(slice_job "$scan" build-libretro)
    publish=$(slice_job "$scan" publish)
    release_test=$(slice_job "$scan" release-test)
    [ -n "$build_host" ] || fail "build-host job missing"
    [ -n "$build_libretro" ] || fail "build-libretro job missing"
    [ -n "$publish" ] || fail "publish job missing"
    [ -n "$release_test" ] || fail "release-test job missing"
    for build in "$build_host" "$build_libretro"; do
        require_text "$build" 'sh scripts/publish-release.sh --validate-tag "$GITHUB_REF_NAME"' 'build job lacks tag validation'
    done
    if printf '%s\n' "$build_libretro" | grep -Fq '${{ github.ref_type =='; then
        fail 'libretro build interpolates the ref into shell'
    fi

    # Every checkout is pinned to a commit SHA, not a mutable major tag, so the
    # code that builds and publishes the release cannot change under a tag move.
    checkout_pin='checkout@11d5960a326750d5838078e36cf38b85af677262'
    for job_slice in "$release_test" "$build_host" "$build_libretro" "$publish"; do
        require_text "$job_slice" "$checkout_pin" \
            "a job does not pin actions/checkout to a commit SHA"
    done

    # Publish job: waits for both builds, runs only on a tag, and serializes
    # with a tag-keyed group; a failed create can still leave a draft.
    needs_line=$(printf '%s\n' "$publish" | grep -m1 'needs:' || true)
    [ -n "$needs_line" ] || fail "publish job lacks needs"
    # Every gate must stay in the publish needs: a workflow that drops the test
    # or platform gate would publish from an unverified tree.
    for need in release-test platform-gate build-host build-libretro; do
        case "$needs_line" in
            *"$need"*) ;;
            *) fail "publish job needs $need" ;;
        esac
    done
    printf '%s\n' "$publish" | grep -Fq -- "if: startsWith(github.ref, 'refs/tags/v')" \
        || fail "publish job lacks the tag guard"
    require_text "$publish" "github.repository == 'szTheory/twentysixhundo'" \
        'publish job lacks the repository guard'
    require_text "$publish" '"${GITHUB_REPOSITORY:-}"' \
        'publish command lacks the repository guard'
    printf '%s\n' "$publish" | grep -q 'concurrency:' \
        || fail "publish job lacks concurrency"
    group_line=$(printf '%s\n' "$publish" | grep -m1 'group:' || true)
    case "$group_line" in
        *github.ref*) ;;
        *) fail "publish job lacks concurrency" ;;
    esac
    printf '%s\n' "$publish" | grep -q 'cancel-in-progress: false' \
        || fail "publish job lacks concurrency"
    require_text "$publish" \
        'download-artifact@d3f86a106a0bac45b974a628896c90dbdf5c8093' \
        "publish job lacks the pinned download-artifact"

    create_count=$(printf '%s\n' "$publish" | grep -c 'gh release create' || true)
    [ "$create_count" -eq 1 ] \
        || fail "publish job has $create_count gh release create commands (expected 1)"
    if printf '%s\n' "$publish" | grep -Eq 'release[[:space:]]+(upload|edit|delete)|--clobber'; then
        fail 'publish job contains forbidden release mutation'
    fi
    create_line=$(printf '%s\n' "$publish" | grep 'gh release create' || true)
    for flag in --verify-tag --prerelease --title --notes-file; do
        printf '%s\n' "$create_line" | grep -Fq -- "$flag" || fail "publish create lacks $flag"
    done
    asset_count=$(printf '%s\n' "$create_line" | awk '{ print gsub(/dist\//, "&") }')
    [ "$asset_count" -eq 4 ] || fail 'publish create must name exactly four assets'
    require_text "$create_line" '--title "$GITHUB_REF_NAME"' 'publish create lacks the tag title'
    require_text "$create_line" '--repo szTheory/twentysixhundo' 'publish create lacks the explicit repository'
    require_text "$create_line" '--notes-file "$note"' 'publish create lacks the tracked note'
    case "$create_line" in *'dist/*'*) fail 'publish create uses an asset wildcard' ;; esac
    printf '%s\n' "$publish" | grep -Fq -- 'GH_TOKEN: ${{ github.token }}' || fail 'publish job lacks the workflow token'
    printf '%s\n' "$publish" | awk '
        /sh scripts\/publish-release\.sh --assert-release-absent "\$GITHUB_REF_NAME"[[:space:]]*$/ { check=NR }
        /gh release create/ { create=NR }
        END { exit !(check && create == check + 1) }
    ' || fail 'release absence check must immediately precede creation'

    # The release note is tracked, nonempty and read by the one create call.
    notes_file_count=$(printf '%s\n' "$publish" | grep -c -- '--notes-file' || true)
    [ "$notes_file_count" -eq 1 ] \
        || fail "publish job does not read one release note"
    require_text "$publish" 'docs/releases/${GITHUB_REF_NAME}.md' \
        "publish job does not read the tag-keyed release note"
    require_text "$publish" 'the release note is missing or empty' \
        "publish job does not guard a missing release note"
    require_text "$publish" 'git ls-files --error-unmatch' \
        "publish job does not require a tracked release note"

    # Both packagers name the archive with the release version, so the expected
    # list must assert the versioned prefixes the tag run actually produces.
    require_text "$publish" \
        'twentysixhundo-sdl3-linux-x86_64-${GITHUB_REF_NAME}.tar.gz' \
        "publish job does not assert the versioned SDL3 archive"
    require_text "$publish" \
        'twentysixhundo-libretro-linux-x86_64-${GITHUB_REF_NAME}.tar.gz' \
        "publish job does not assert the versioned libretro archive"
    for asset in \
        'dist/twentysixhundo-sdl3-linux-x86_64-${GITHUB_REF_NAME}.tar.gz' \
        'dist/twentysixhundo-sdl3-linux-x86_64-${GITHUB_REF_NAME}.tar.gz.sha256' \
        'dist/twentysixhundo-libretro-linux-x86_64-${GITHUB_REF_NAME}.tar.gz' \
        'dist/twentysixhundo-libretro-linux-x86_64-${GITHUB_REF_NAME}.tar.gz.sha256'; do
        printf '%s\n' "$create_line" | grep -Fq -- "$asset" || fail 'publish create lacks an expected asset'
    done
    require_text "$publish" 'release asset set is unexpected' \
        'publish job does not require the exact asset set'
    # The exact-main CI check must be a whole uncommented line immediately before
    # the absence check: commented out, suffixed with "|| true" or moved after
    # the create it no longer gates publication.
    printf '%s\n' "$publish" | awk '
        /^[[:space:]]*sh scripts\/publish-release\.sh --assert-main-ci "\$GITHUB_SHA"[[:space:]]*$/ { ci=NR }
        /^[[:space:]]*sh scripts\/publish-release\.sh --assert-release-absent / { absent=NR }
        END { exit !(ci && absent == ci + 1) }
    ' || fail 'publish job lacks exact-main CI verification'
    require_text "$publish" 'length($1) == 64' \
        'publish job lacks checksum row validation'
    require_text "$publish" '$0 == $1 "  " name' \
        'publish job does not bind checksums to sibling filenames'

    # The release-test job must exercise the libretro lanes in both modes and run
    # the sanitized canonical check, so the tag is the sanitizer authority point
    # rather than a release-only build. Any flag that selects or skips a lane
    # (--release-only, --sanitized-only, --provision-only) is rejected.
    require_text "$release_test" 'check-libretro.sh' \
        "release-test does not run the libretro lanes"
    if printf '%s\n' "$release_test" \
        | grep -qE -- '--(release-only|sanitized-only|provision-only)'; then
        fail "release-test restricts the libretro modes"
    fi
    require_text "$release_test" '-DTWX_ENABLE_SANITIZERS=ON' \
        "release-test lacks the sanitized canonical check"
    require_text "$release_test" '-P scripts/check.cmake' \
        "release-test lacks the sanitized canonical check"

    # The publish job must verify every workflow-built checksum before the first
    # gh release create/upload, so a corrupted artifact cannot be published. An
    # upload moved above the checksum step fails just like a create.
    require_text "$publish" 'sha256sum -c' \
        "publish job does not verify artifact checksums"
    checksum_line=$(printf '%s\n' "$publish" | awk '/sha256sum -c/ { print NR; exit }')
    publish_line=$(printf '%s\n' "$publish" \
        | awk '/(^|[^[:alnum:]_])(gh[[:space:]]+)?release[[:space:]]+(create|upload)/ { print NR; exit }')
    if [ -z "$checksum_line" ] || [ -z "$publish_line" ] \
        || [ "$checksum_line" -ge "$publish_line" ]; then
        fail "checksum verification must precede gh release create/upload"
    fi

    # The host build job packages and uploads; it does not publish.
    require_text "$build_host" \
        'upload-artifact@ea165f8d65b6e75b540449e92b4886f43607fa02' \
        "build-host does not upload an artifact"
    require_text "$build_host" 'package-linux.sh' \
        "build-host does not invoke package-linux.sh"

    # The libretro build job configures, builds, contracts, packages from the
    # tagged commit, re-verifies the extracted archive and uploads.
    require_text "$build_libretro" '-DTWX_BUILD_LIBRETRO=ON' \
        "build-libretro does not configure TWX_BUILD_LIBRETRO=ON"
    require_text "$build_libretro" 'twx_libretro_dlopen_lifecycle' \
        "build-libretro does not build the dlopen lifecycle harness"
    require_text "$build_libretro" 'artifact_contract.sh' \
        "build-libretro does not run artifact_contract.sh"
    require_text "$build_libretro" 'core_info_contract.sh' \
        "build-libretro does not run core_info_contract.sh"
    require_text "$build_libretro" 'package-libretro.sh' \
        "build-libretro does not invoke package-libretro.sh"
    require_text "$build_libretro" 'SOURCE_DATE_EPOCH' \
        "build-libretro does not set SOURCE_DATE_EPOCH"
    require_text "$build_libretro" 'git log -1 --format=%ct' \
        "build-libretro does not derive the epoch from the tagged commit"
    require_text "$build_libretro" \
        'upload-artifact@ea165f8d65b6e75b540449e92b4886f43607fa02' \
        "build-libretro does not upload an artifact"

    install_line=$(printf '%s\n' "$build_libretro" | grep -m1 'apt-get install' || true)
    [ -n "$install_line" ] || fail "build-libretro has no install step"
    case " $install_line " in
        *" file "*) ;;
        *) fail "build-libretro does not install file" ;;
    esac

    # Every job is scanned, not only the build and publish jobs: a stray
    # gh release create in release-test or platform-gate would otherwise be
    # invisible. Only publish may publish, and exactly one job may do so. The
    # scan runs on the continuation-joined copy and accepts the `"$GH" release
    # create` variable spelling as well as the literal `gh` command, so neither
    # a split command nor a variable can hide a publisher.
    publisher_re='(^|[^[:alnum:]_])(gh[[:space:]]+)?release[[:space:]]+(create|upload|edit|delete)'
    publisher_jobs=0
    for job in release-test platform-gate build-host build-libretro publish; do
        if slice_job "$scan" "$job" | grep -Eq -- "$publisher_re"; then
            publisher_jobs=$((publisher_jobs + 1))
            [ "$job" = publish ] \
                || fail "publish command outside the publish job"
        fi
    done
    [ "$publisher_jobs" -eq 1 ] \
        || fail "workflow has $publisher_jobs publisher jobs (expected 1)"

    tag_guard_count=$(grep -c "if: startsWith(github.ref, 'refs/tags/v')" "$wf" || true)
    [ "$tag_guard_count" -eq 1 ] \
        || fail "workflow has $tag_guard_count tag guards (expected 1)"
    concurrency_count=$(grep -c 'concurrency:' "$wf" || true)
    [ "$concurrency_count" -eq 1 ] \
        || fail "workflow has $concurrency_count concurrency blocks (expected 1)"

    echo "LIBRETRO_RELEASE_WORKFLOW_PASS: jobs=$total_jobs publishers=$publisher_jobs tag_guard=$tag_guard_count concurrency=$concurrency_count"
}

if [ -z "$control" ]; then
    check_positive "$workflow"
    exit 0
fi

# expect_fail <case> <reason-substring> <workflow>
# Passes only when the structural check rejects the mutated workflow and prints
# "LIBRETRO_RELEASE_WORKFLOW_FAIL: <reason-substring>".
expect_fail() {
    case_name=$1
    reason=$2
    wf=$3
    if output=$(check_positive "$wf" 2>&1); then
        fail "control $case_name accepted a mutated workflow"
    fi
    case "$output" in
        *"LIBRETRO_RELEASE_WORKFLOW_FAIL: $reason"*) ;;
        *)
            fail "control $case_name produced an unexpected diagnostic: $output"
            ;;
    esac
    upper=$(printf '%s' "$case_name" | tr 'a-z' 'A-Z')
    echo "LIBRETRO_RELEASE_WORKFLOW_CONTROL_${upper}_PASS"
}

case "$control" in
    missing_verify_tag)
        grep -v -- '--verify-tag' "$workflow" > "$work/mutation.yml"
        expect_fail "$control" 'publish create lacks --verify-tag' "$work/mutation.yml"
        ;;
    missing_absence)
        grep -v -- '--assert-release-absent' "$workflow" > "$work/mutation.yml"
        expect_fail "$control" 'release absence check must immediately precede creation' "$work/mutation.yml"
        ;;
    forbidden_edit|overwrite|second_create)
        case "$control" in
            forbidden_edit) injected='gh release edit bogus'; reason='publish job contains forbidden release mutation' ;;
            overwrite) injected='gh release upload bogus --clobber'; reason='publish job contains forbidden release mutation' ;;
            second_create) injected='gh release create bogus'; reason='publish job has 2 gh release create commands' ;;
        esac
        awk -v injected="$injected" '/gh release create/ && !done { print "          " injected; done=1 } { print }' "$workflow" > "$work/mutation.yml"
        expect_fail "$control" "$reason" "$work/mutation.yml"
        ;;
    missing_asset)
        sed '/gh release create/,/--prerelease/ s@dist/twentysixhundo-libretro-linux-x86_64-${GITHUB_REF_NAME}.tar.gz.sha256@dist/other.sha256@' "$workflow" > "$work/mutation.yml"
        expect_fail "$control" 'publish create lacks an expected asset' "$work/mutation.yml"
        ;;
    missing_note)
        sed '/gh release create/,/--prerelease/ s/--notes-file/--no-note/' "$workflow" > "$work/mutation.yml"
        expect_fail "$control" 'publish create lacks --notes-file' "$work/mutation.yml"
        ;;
    two_publishers)
        awk '
            { print }
            /^  build-host:[[:space:]]*$/ {
                print "    # control mutation: a second publisher in a build job"
                print "    gh release create bogus-control"
            }
        ' "$workflow" > "$work/two_publishers.yml" \
            || fail "control fixture write failed"
        expect_fail two_publishers "publish command outside the publish job" \
            "$work/two_publishers.yml"
        ;;
    missing_needs)
        awk '
            /^  publish:[[:space:]]*$/ { inpublish = 1; print; next }
            inpublish && /^  [A-Za-z0-9_.-]+:[[:space:]]*$/ { inpublish = 0 }
            inpublish && /^[[:space:]]*needs:/ { next }
            { print }
        ' "$workflow" > "$work/missing_needs.yml" \
            || fail "control fixture write failed"
        expect_fail missing_needs "publish job lacks needs" \
            "$work/missing_needs.yml"
        ;;
    missing_tag_guard)
        awk '
            /^  publish:[[:space:]]*$/ { inpublish = 1; print; next }
            inpublish && /^  [A-Za-z0-9_.-]+:[[:space:]]*$/ { inpublish = 0 }
            inpublish && /if: startsWith\(github\.ref, .refs\/tags\/v.\)/ { next }
            { print }
        ' "$workflow" > "$work/missing_tag_guard.yml" \
            || fail "control fixture write failed"
        expect_fail missing_tag_guard "publish job lacks the tag guard" \
            "$work/missing_tag_guard.yml"
        ;;
    missing_concurrency)
        awk '
            /^  publish:[[:space:]]*$/ { inpublish = 1; print; next }
            inpublish && /^  [A-Za-z0-9_.-]+:[[:space:]]*$/ { inpublish = 0 }
            inpublish && /^[[:space:]]*concurrency:/ { skip = 1; next }
            skip && /^      / { next }
            skip { skip = 0 }
            { print }
        ' "$workflow" > "$work/missing_concurrency.yml" \
            || fail "control fixture write failed"
        expect_fail missing_concurrency "publish job lacks concurrency" \
            "$work/missing_concurrency.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # Phase 35 lane count stays stable; the positive check above is the gate.
    missing_draft_clear)
        grep -v -- '--prerelease' "$workflow" > "$work/missing_draft_clear.yml" \
            || fail "control fixture write failed"
        expect_fail missing_draft_clear "publish create lacks --prerelease" \
            "$work/missing_draft_clear.yml"
        ;;
    missing_file_tool)
        awk '
            /^  build-libretro:[[:space:]]*$/ { inlibretro = 1; print; next }
            inlibretro && /^  [A-Za-z0-9_.-]+:[[:space:]]*$/ { inlibretro = 0 }
            inlibretro && /apt-get install/ {
                sub(/[[:space:]]+file([[:space:]]|$)/, " ")
                print
                next
            }
            { print }
        ' "$workflow" > "$work/missing_file_tool.yml" \
            || fail "control fixture write failed"
        expect_fail missing_file_tool "build-libretro does not install file" \
            "$work/missing_file_tool.yml"
        ;;
    missing_package_step)
        awk '
            /^  build-libretro:[[:space:]]*$/ { inlibretro = 1; print; next }
            inlibretro && /^  [A-Za-z0-9_.-]+:[[:space:]]*$/ { inlibretro = 0 }
            inlibretro && /package-libretro\.sh/ { next }
            { print }
        ' "$workflow" > "$work/missing_package_step.yml" \
            || fail "control fixture write failed"
        expect_fail missing_package_step \
            "build-libretro does not invoke package-libretro.sh" \
            "$work/missing_package_step.yml"
        ;;
    release_only_libretro)
        awk '
            /check-libretro\.sh/ {
                sub(/check-libretro\.sh/, "check-libretro.sh --release-only")
            }
            { print }
        ' "$workflow" > "$work/release_only_libretro.yml" \
            || fail "control fixture write failed"
        expect_fail release_only_libretro \
            "release-test restricts the libretro modes" \
            "$work/release_only_libretro.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    sanitized_only_libretro)
        awk '
            /check-libretro\.sh/ {
                sub(/check-libretro\.sh/, "check-libretro.sh --sanitized-only")
            }
            { print }
        ' "$workflow" > "$work/sanitized_only_libretro.yml" \
            || fail "control fixture write failed"
        expect_fail sanitized_only_libretro \
            "release-test restricts the libretro modes" \
            "$work/sanitized_only_libretro.yml"
        ;;
    missing_sanitized_canonical)
        grep -v -- '-DTWX_ENABLE_SANITIZERS=ON' "$workflow" \
            > "$work/missing_sanitized_canonical.yml" \
            || fail "control fixture write failed"
        expect_fail missing_sanitized_canonical \
            "release-test lacks the sanitized canonical check" \
            "$work/missing_sanitized_canonical.yml"
        ;;
    missing_checksum_verification)
        grep -v -- 'sha256sum -c' "$workflow" \
            > "$work/missing_checksum_verification.yml" \
            || fail "control fixture write failed"
        expect_fail missing_checksum_verification \
            "publish job does not verify artifact checksums" \
            "$work/missing_checksum_verification.yml"
        ;;
    checksum_after_publish)
        awk '
            /sha256sum -c/ { saved = $0; next }
            { print }
            /--prerelease/ { print saved }
        ' "$workflow" > "$work/checksum_after_publish.yml" \
            || fail "control fixture write failed"
        expect_fail checksum_after_publish \
            "checksum verification must precede gh release create/upload" \
            "$work/checksum_after_publish.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    checksum_after_upload)
        awk '
            /sha256sum -c/ { print "          gh release upload bogus-control" }
            { print }
        ' "$workflow" > "$work/checksum_after_upload.yml" \
            || fail "control fixture write failed"
        expect_fail checksum_after_upload \
            "publish job contains forbidden release mutation" \
            "$work/checksum_after_upload.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    sixth_job)
        awk '1; END {
            print ""
            print "  sneaky-extra:"
            print "    runs-on: ubuntu-24.04"
            print "    steps:"
            print "      - uses: actions/checkout@v4"
        }' "$workflow" > "$work/sixth_job.yml" \
            || fail "control fixture write failed"
        expect_fail sixth_job "workflow has 6 jobs (expected 5)" \
            "$work/sixth_job.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    sixth_job_comment)
        awk '1; END {
            print ""
            print "  sneaky-extra:  # hidden"
            print "    runs-on: ubuntu-24.04"
            print "    steps:"
            print "      - uses: actions/checkout@v4"
        }' "$workflow" > "$work/sixth_job_comment.yml" \
            || fail "control fixture write failed"
        expect_fail sixth_job_comment "workflow has 6 jobs (expected 5)" \
            "$work/sixth_job_comment.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    sixth_job_quoted)
        awk '1; END {
            print ""
            print "  \"sneaky-extra\":"
            print "    runs-on: ubuntu-24.04"
            print "    steps:"
            print "      - uses: actions/checkout@v4"
        }' "$workflow" > "$work/sixth_job_quoted.yml" \
            || fail "control fixture write failed"
        expect_fail sixth_job_quoted "workflow has 6 jobs (expected 5)" \
            "$work/sixth_job_quoted.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    sixth_job_space_before_colon)
        awk '1; END {
            print ""
            print "  sneaky-extra :"
            print "    runs-on: ubuntu-24.04"
            print "    steps:"
            print "      - uses: actions/checkout@v4"
        }' "$workflow" > "$work/sixth_job_space_before_colon.yml" \
            || fail "control fixture write failed"
        expect_fail sixth_job_space_before_colon \
            "workflow has 6 jobs (expected 5)" \
            "$work/sixth_job_space_before_colon.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    publisher_in_release_test)
        awk '
            { print }
            /^  release-test:[[:space:]]*$/ {
                print "    # control mutation: a stray publisher in the test job"
                print "    gh release create bogus-control"
            }
        ' "$workflow" > "$work/publisher_in_release_test.yml" \
            || fail "control fixture write failed"
        expect_fail publisher_in_release_test \
            "publish command outside the publish job" \
            "$work/publisher_in_release_test.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    publisher_continuation)
        awk '
            { print }
            /^  release-test:[[:space:]]*$/ {
                print "    # control mutation: a split publisher in the test job"
                print "    gh \\"
                print "    release create bogus-control"
            }
        ' "$workflow" > "$work/publisher_continuation.yml" \
            || fail "control fixture write failed"
        expect_fail publisher_continuation \
            "publish command outside the publish job" \
            "$work/publisher_continuation.yml"
        ;;
    # Direct-invocation control: kept out of the registered CTest set so the
    # libretro lane count stays stable; the positive check above is the gate.
    publisher_variable)
        awk '
            { print }
            /^  release-test:[[:space:]]*$/ {
                print "    # control mutation: a variable-spelled publisher"
                print "    \"$GH\" release create bogus-control"
            }
        ' "$workflow" > "$work/publisher_variable.yml" \
            || fail "control fixture write failed"
        expect_fail publisher_variable \
            "publish command outside the publish job" \
            "$work/publisher_variable.yml"
        ;;
    *)
        fail "unknown control case: $control"
        ;;
esac
