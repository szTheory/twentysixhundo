#!/bin/sh
# Offline controls: all Git transport is restricted to a disposable local remote.
set -eu
case "${1:-snapshot}" in snapshot|tag|workflow) ;; *) echo "unknown control group: $1" >&2; exit 2 ;; esac
# One work directory per group, so groups that run at the same time cannot
# remove each other's parent.
work=build/phase67-03-${1:-snapshot}
mkdir -p "$work"
python3 - "$PWD" "${1:-snapshot}" "$work" <<'PY'
import os
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile
import textwrap
import hashlib
import unittest

work = sys.argv.pop()
group = sys.argv.pop()
root = pathlib.Path(sys.argv.pop())
work = root / work
git = shutil.which('git')
url = 'https://github.com/szTheory/twentysixhundo.git'
tag = 'v0.13.0-preview.4'
# A CI runner exports GITHUB_* and may export a token, and a Git hook exports
# GIT_DIR. No fixture may inherit them; each test class sets what it needs.
for name in [n for n in os.environ if n.startswith(('GITHUB_', 'GH_', 'GIT_'))]:
    del os.environ[name]

class SnapshotControls(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='snapshot-', dir=work)
        self.addCleanup(self.tmp.cleanup)
        self.dir = pathlib.Path(self.tmp.name)
        self.repo, self.remote, self.bin = (self.dir / n for n in ('repo', 'remote.git', 'bin'))
        self.repo.mkdir(); self.bin.mkdir()
        self.env = os.environ.copy()
        self.env.update(GIT_CONFIG_NOSYSTEM='1',
                        GIT_CONFIG_GLOBAL=str(self.dir / 'config'), GIT_ALLOW_PROTOCOL='file',
                        GIT_TERMINAL_PROMPT='0', PATH=str(self.bin) + os.pathsep + os.environ['PATH'],
                        GH_RESPONSE='[[]]', GH_STATUS='0', GH_REPO_STATUS='0',
                        GH_REPO_RESPONSE='{"full_name":"szTheory/twentysixhundo","private":false,"permissions":{"push":true}}',
                        PUSH_LOG=str(self.dir / 'push.log'))
        self.env.pop('TWX_PUBLIC_REMOTE', None); self.env.pop('TWX_PUBLIC_BRANCH', None)
        self.run_git('init', '--bare', str(self.remote), cwd=self.dir)
        self.run_git('init', '-b', 'main')
        self.run_git('config', 'user.name', 'Fixture')
        self.run_git('config', 'user.email', 'fixture@example.invalid')
        self.run_git('config', '--global', 'url.' + self.remote.as_uri() + '.insteadOf', url)
        (self.repo / 'scripts').mkdir(); (self.repo / 'docs/releases').mkdir(parents=True)
        for name in ('publish-release.sh', 'check-public-tree.sh'):
            shutil.copy(root / 'scripts' / name, self.repo / 'scripts' / name)
        (self.repo / 'docs/releases' / (tag + '.md')).write_text('Release notes\n')
        self.run_git('add', 'scripts', 'docs')
        self.run_git('commit', '-m', 'qualified tree')
        self.head = self.run_git('rev-parse', 'HEAD').stdout.strip()
        self.tree = self.run_git('rev-parse', 'HEAD^{tree}').stdout.strip()
        self.run_git('remote', 'add', 'public', url)
        self.run_git('push', 'public', 'HEAD:refs/heads/main')
        (self.bin / 'gh').write_text('#!/bin/sh\nif [ "$*" = "api repos/szTheory/twentysixhundo" ]; then printf "%s\\n" "$GH_REPO_RESPONSE"; exit "$GH_REPO_STATUS"; fi\ncase "$*" in *installation/repositories*) printf "%s\\n" "${GH_INSTALL_RESPONSE:-}"; exit 0 ;; esac\nprintf "%s\\n" "$GH_RESPONSE"\nexit "$GH_STATUS"\n')
        (self.bin / 'git').write_text('#!/bin/sh\nif [ "$1" = push ]; then printf "%s\\n" "$*" >> "$PUSH_LOG"; if [ "${RACE_TAG:-0}" = 1 ]; then ' + git + ' --git-dir "$RACE_REMOTE" update-ref "$RACE_REF" "$RACE_TARGET" || exit 1; fi; fi\nif [ "$1" = ls-remote ] && [ "${FAIL_LS_REMOTE:-0}" = 1 ]; then exit 42; fi\nif [ "$1" = status ] && [ "${FAIL_STATUS:-0}" = 1 ]; then exit 42; fi\nexec ' + git + ' "$@"\n')
        (self.bin / 'gh').chmod(0o755); (self.bin / 'git').chmod(0o755)

    def run_git(self, *args, cwd=None, check=True):
        return subprocess.run([git, *args], cwd=cwd or self.repo, env=self.env,
                              capture_output=True, text=True, check=check)

    def refs(self):
        return self.run_git('--git-dir', str(self.remote), 'for-each-ref',
                            '--format=%(refname) %(objectname)').stdout

    def invoke(self, *args):
        return subprocess.run(['sh', 'scripts/publish-release.sh', *args], cwd=self.repo,
                              env=self.env, capture_output=True, text=True)

    def refusal(self, *args):
        before = self.refs()
        result = self.invoke(*args)
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertEqual(self.refs(), before)
        self.assertFalse((self.dir / 'push.log').exists())

    def test_authenticated_empty_release_inventory_is_accepted(self):
        result = self.invoke('--assert-release-absent', tag)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_snapshot_pushes_qualified_tree_without_tag(self):
        result = self.invoke('--release-snapshot', tag, self.head)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('RELEASE_SNAPSHOT_PASS', result.stdout)
        main = self.run_git('--git-dir', str(self.remote), 'rev-parse', 'refs/heads/main').stdout.strip()
        self.assertEqual(self.run_git('rev-parse', main + '^{tree}').stdout.strip(), self.tree)
        self.assertNotIn('refs/tags/', self.refs())
        self.assertEqual(len((self.dir / 'push.log').read_text().splitlines()), 1)

    def test_snapshot_only_is_independent(self):
        result = self.invoke('--snapshot-only')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('no tag, no release', result.stdout)
        self.assertNotIn('refs/tags/', self.refs())
        self.assertEqual(len((self.dir / 'push.log').read_text().splitlines()), 1)

    def test_local_tag_refuses(self):
        self.run_git('tag', tag)
        self.refusal('--release-snapshot', tag, self.head)

    def test_remote_tag_refuses(self):
        self.run_git('--git-dir', str(self.remote), 'update-ref', 'refs/tags/' + tag, self.head)
        self.refusal('--release-snapshot', tag, self.head)

    def test_releases_and_drafts_on_later_pages_refuse(self):
        for draft in ('true', 'false'):
            self.env['GH_RESPONSE'] = '[[{"id":1,"tag_name":"v1.0","draft":false}],[{"id":2,"tag_name":"' + tag + '","draft":' + draft + '}]]'
            self.refusal('--release-snapshot', tag, self.head)

    def test_incomplete_release_pages_refuse(self):
        self.env['GH_RESPONSE'] = '[[],[]]'
        self.refusal('--release-snapshot', tag, self.head)
        self.env['GH_RESPONSE'] = '[[{"id":1,"tag_name":"v1.0","draft":false}],[]]'
        self.refusal('--release-snapshot', tag, self.head)
        page = [dict(id=i, tag_name='v1.' + str(i), draft=False) for i in range(1, 101)]
        self.env['GH_RESPONSE'] = json.dumps([page, [dict(id=101, tag_name=tag, draft=True)]])
        self.refusal('--release-snapshot', tag, self.head)
        self.env['GH_RESPONSE'] = json.dumps([page, []])
        result = self.invoke('--assert-release-absent', tag)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_failed_queries_and_malformed_inventory_refuse(self):
        for response, status in [('', '1'), ('', '0'), ('[]', '0'), ('[{}]', '0'), ('[[]] [[]]', '0'),
                                 ('[[{"id":1,"tag_name":"v1.0"}]]', '0'),
                                 ('[[{"id":1,"tag_name":"v1.0","draft":false}],[{"id":1,"tag_name":"v2.0","draft":false}]]', '0')]:
            self.env.update(GH_RESPONSE=response, GH_STATUS=status)
            self.refusal('--release-snapshot', tag, self.head)
        self.env.update(GH_RESPONSE='[[]]', GH_STATUS='0', FAIL_LS_REMOTE='1')
        self.refusal('--release-snapshot', tag, self.head)
        self.env.update(FAIL_LS_REMOTE='0', FAIL_STATUS='1')
        self.refusal('--release-snapshot', tag, self.head)

    def test_repository_permissions_and_query_fail_closed(self):
        for response, status in [('', '1'), ('{}', '0'),
                                 ('{"full_name":"fork/repo","private":false,"permissions":{"push":true}}', '0'),
                                 ('{"full_name":"szTheory/twentysixhundo","private":false,"permissions":{"push":false}}', '0'),
                                 ('{"full_name":"szTheory/twentysixhundo","private":false}', '0')]:
            self.env.update(GH_REPO_RESPONSE=response, GH_REPO_STATUS=status)
            self.refusal('--release-snapshot', tag, self.head)
        self.env.update(GITHUB_ACTIONS='true', GH_TOKEN='fixture', GITHUB_REPOSITORY='szTheory/twentysixhundo', GITHUB_EVENT_NAME='push', GITHUB_REF_TYPE='tag', GITHUB_JOB='publish', GITHUB_REF_NAME=tag, GITHUB_REF='refs/tags/' + tag)
        self.refusal('--release-snapshot', tag, self.head)
        # Operator mode never takes the workflow fallback, even with evidence that would satisfy it.
        repo = dict(full_name='szTheory/twentysixhundo', private=False, permissions=dict(push=False),
                    allow_merge_commit=True, allow_squash_merge=True, allow_rebase_merge=True)
        install = dict(total_count=1, repositories=[dict(full_name='szTheory/twentysixhundo', private=False, permissions=dict(push=False))])
        self.env.update(GH_REPO_RESPONSE=json.dumps(repo), GH_REPO_STATUS='0', GH_INSTALL_RESPONSE=json.dumps([install]))
        self.refusal('--release-snapshot', tag, self.head)

    def test_dirty_wrong_head_and_ambiguous_inputs_refuse(self):
        self.refusal('--release-snapshot', tag, 'HEAD')
        self.refusal('--release-snapshot', 'v1.0/other', self.head)
        self.refusal('--release-snapshot', 'v1.0\nv2.0', self.head)
        self.refusal('--release-snapshot', tag, self.head, 'extra')
        (self.repo / 'unexpected').write_text('dirty')
        self.refusal('--release-snapshot', tag, self.head)

    def test_wrong_destination_and_missing_note_refuse(self):
        self.run_git('remote', 'set-url', '--push', 'public', 'https://invalid.example/repo')
        self.refusal('--release-snapshot', tag, self.head)
        self.run_git('remote', 'set-url', '--delete', '--push', 'public', 'https://invalid.example/repo')
        self.refusal('--release-snapshot', 'v0.14.0', self.head)

    def refused_release(self, diagnostic):
        before = self.refs()
        result = self.invoke('--release-snapshot', tag, self.head)
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(diagnostic, result.stderr)
        self.assertEqual(self.refs(), before)
        self.assertFalse((self.dir / 'push.log').exists())

    # Each destination below would be published to without its guard.
    def test_release_accepts_only_public_main(self):
        self.run_git('remote', 'add', 'mirror', self.remote.as_uri())
        self.run_git('push', 'public', 'HEAD:refs/heads/side')
        for name, value in (('TWX_PUBLIC_REMOTE', 'mirror'), ('TWX_PUBLIC_BRANCH', 'side')):
            self.env[name] = value
            self.refused_release('release requires public main')
            del self.env[name]

    def test_other_configured_or_effective_destinations_refuse(self):
        other = 'https://github.com/someone/else.git'
        rewrite = 'url.' + self.remote.as_uri() + '.insteadOf'
        # Another configured repository, rewritten to the same local remote.
        self.run_git('config', '--global', '--add', rewrite, other)
        self.run_git('remote', 'set-url', 'public', other)
        self.refused_release('unexpected remote URL')
        self.run_git('remote', 'set-url', 'public', url)
        # A local destination while other transports are allowed.
        self.env['GIT_ALLOW_PROTOCOL'] = 'file:https'
        self.refused_release('local transport must be isolated')
        self.env['GIT_ALLOW_PROTOCOL'] = 'file'
        # The configured URL rewritten to something else, here a plain path.
        self.run_git('config', '--global', '--unset-all', rewrite)
        self.run_git('config', '--global', 'url.' + str(self.remote) + '.insteadOf', url)
        self.refused_release('unexpected effective destination')

class TagControls(SnapshotControls):
    def setUp(self):
        super().setUp()
        result = self.invoke('--release-snapshot', tag, self.head)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.snapshot = self.run_git('--git-dir', str(self.remote), 'rev-parse', 'refs/heads/main').stdout.strip()
        self.run_data = dict(id=12345, name='ci', path='.github/workflows/ci.yml', event='push',
                        head_branch='main', head_sha=self.snapshot, status='completed',
                        conclusion='success', run_attempt=1)
        steps = [dict(name=n, status='completed', conclusion='success') for n in
                 ('Canonical check (core + installed host)', 'Libretro release lanes')]
        self.jobs = [dict(total_count=1, jobs=[dict(id=1, name='ci-linux', head_sha=self.snapshot,
                          run_attempt=1, status='completed', conclusion='success', steps=steps)])]
        self.env['GH_COUNT'] = str(self.dir / 'gh-count')
        (self.bin / 'gh').write_text('#!/bin/sh\ncase "$*" in "api repos/szTheory/twentysixhundo") printf "%s\\n" "$GH_REPO_RESPONSE"; exit "$GH_REPO_STATUS" ;; *"/jobs?per_page=100"*) [ "${FAIL_JOBS:-0}" != 1 ] || exit 1; printf "%s\\n" "$GH_JOBS_RESPONSE" ;; *"/actions/runs/12345"*) [ "${FAIL_RUN:-0}" != 1 ] || exit 1; printf "%s\\n" "$GH_RUN_RESPONSE" ;; *) n=0; [ ! -f "$GH_COUNT" ] || n=$(cat "$GH_COUNT"); n=$((n+1)); printf "%s" "$n" > "$GH_COUNT"; if [ "${RACE_RELEASE:-0}" = 1 ] && [ "$n" -ge 2 ]; then printf "%s\\n" "$GH_RACE_RESPONSE"; else printf "%s\\n" "$GH_RESPONSE"; fi ;; esac\nexit "$GH_STATUS"\n')

    def tag_call(self):
        self.env['GH_RUN_RESPONSE'] = json.dumps(self.run_data)
        self.env['GH_JOBS_RESPONSE'] = json.dumps(self.jobs)
        return self.invoke('--release-tag', tag, self.head, self.snapshot, '12345')

    def tag_refusal(self, diagnostic=''):
        refs, pushes = self.refs(), (self.dir / 'push.log').read_text()
        result = self.tag_call()
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(diagnostic, result.stderr)
        self.assertEqual(self.refs(), refs)
        self.assertEqual((self.dir / 'push.log').read_text(), pushes)

    def test_green_main_ci_allows_annotated_tag_on_snapshot(self):
        result = self.tag_call()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('RELEASE_TAG_PASS', result.stdout)
        peeled = self.run_git('--git-dir', str(self.remote), 'rev-parse', 'refs/tags/' + tag + '^{}').stdout.strip()
        self.assertEqual(peeled, self.snapshot)
        self.assertEqual(len((self.dir / 'push.log').read_text().splitlines()), 2)

    def test_stale_wrong_or_unsuccessful_runs_refuse(self):
        for key, value in [('id', 12346), ('event', 'pull_request'), ('head_branch', 'other'),
                           ('head_sha', self.head), ('path', '.github/workflows/other.yml'),
                           ('status', 'in_progress'), ('conclusion', 'failure'), ('run_attempt', 0)]:
            saved = self.run_data[key]; self.run_data[key] = value
            self.tag_refusal(); self.run_data[key] = saved

    def test_incomplete_duplicate_and_skipped_jobs_refuse(self):
        job = self.jobs[0]['jobs'][0]
        for key, value in [('head_sha', self.head), ('status', 'queued'), ('conclusion', 'skipped'), ('run_attempt', 2)]:
            saved = job[key]; job[key] = value
            self.tag_refusal(); job[key] = saved
        for step in job['steps']:
            step['conclusion'] = 'skipped'; self.tag_refusal()
            step['conclusion'] = 'success'
        self.jobs[0]['total_count'] = 2; self.tag_refusal()
        self.jobs[0]['total_count'] = 1
        self.jobs.append(self.jobs[0]); self.tag_refusal()

    def test_snapshot_with_another_tree_refuses(self):
        # Public main moves to a commit with a different tree and green CI.
        other = self.run_git('commit-tree', 'HEAD:scripts', '-p', self.snapshot, '-m', 'other tree').stdout.strip()
        self.run_git('push', 'public', other + ':refs/heads/main')
        self.snapshot = self.run_data['head_sha'] = self.jobs[0]['jobs'][0]['head_sha'] = other
        self.tag_refusal('snapshot tree differs from qualified tree')

    def test_remote_tag_moved_by_the_push_is_not_a_release(self):
        # The remote accepts the push, then points the tag somewhere else.
        hook = self.remote / 'hooks' / 'post-receive'
        hook.parent.mkdir(exist_ok=True)
        hook.write_text('#!/bin/sh\nexec ' + git + ' update-ref refs/tags/' + tag + ' ' + self.head + '\n')
        hook.chmod(0o755)
        result = self.tag_call()
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn('remote peeled tag differs from snapshot', result.stderr)

    def test_changed_main_or_new_tag_refuses(self):
        self.run_git('--git-dir', str(self.remote), 'update-ref', 'refs/heads/main', self.head)
        self.tag_refusal()
        self.run_git('--git-dir', str(self.remote), 'update-ref', 'refs/heads/main', self.snapshot)
        self.run_git('--git-dir', str(self.remote), 'update-ref', 'refs/tags/' + tag, self.head)
        self.tag_refusal()

    def test_release_appearing_during_recheck_refuses(self):
        self.env['RACE_RELEASE'] = '1'
        self.env['GH_RACE_RESPONSE'] = json.dumps([[dict(id=1, tag_name=tag, draft=True)]])
        self.tag_refusal()

    def test_service_failure_refuses(self):
        self.env['GH_STATUS'] = '1'
        self.tag_refusal()
        self.env['GH_STATUS'] = '0'
        self.env['FAIL_RUN'] = '1'; self.tag_refusal()
        self.env['FAIL_RUN'] = '0'; self.env['FAIL_JOBS'] = '1'; self.tag_refusal()

    def test_unexpected_additional_job_refuses(self):
        self.jobs[0]['total_count'] = 2
        self.jobs.append(dict(total_count=2, jobs=[dict(id=2, name='other')]))
        self.tag_refusal()

    def test_concurrent_tag_is_not_overwritten(self):
        self.env.update(RACE_TAG='1', RACE_REMOTE=str(self.remote), RACE_REF='refs/tags/' + tag,
                        RACE_TARGET=self.head)
        result = self.tag_call()
        self.assertNotEqual(result.returncode, 0, result.stdout)
        remote_tag = self.run_git('--git-dir', str(self.remote), 'rev-parse', 'refs/tags/' + tag).stdout.strip()
        self.assertEqual(remote_tag, self.head)
        self.assertEqual(self.run_git('--git-dir', str(self.remote), 'rev-parse', 'refs/heads/main').stdout.strip(), self.snapshot)
        self.assertEqual(len((self.dir / 'push.log').read_text().splitlines()), 2)

class WorkflowControls(unittest.TestCase):
    def test_existing_release_never_enters_mutation_path(self):
        workflow = (root / '.github/workflows/release-linux.yml').read_text()
        publish = workflow.split('      - name: Publish release (tags only)', 1)[1]
        self.assertNotIn('gh release upload', publish, 'existing releases must be refused before mutation')

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='workflow-', dir=work)
        self.addCleanup(self.tmp.cleanup)
        self.dir = pathlib.Path(self.tmp.name)
        for name in ('scripts', 'docs/releases', 'dist', 'bin'):
            (self.dir / name).mkdir(parents=True)
        shutil.copy(root / 'scripts/publish-release.sh', self.dir / 'scripts/publish-release.sh')
        self.note = self.dir / 'docs/releases' / (tag + '.md')
        self.note.write_text('Release notes\n')
        self.env = os.environ.copy()
        self.env.update(GIT_CONFIG_NOSYSTEM='1', GIT_CONFIG_GLOBAL=str(self.dir / 'config'),
                        GIT_ALLOW_PROTOCOL='file', GIT_TERMINAL_PROMPT='0',
                        PATH=str(self.dir / 'bin') + os.pathsep + os.environ['PATH'],
                        GITHUB_REF_NAME=tag, GITHUB_REF='refs/tags/' + tag, GITHUB_SHA='a' * 40, GITHUB_REPOSITORY='szTheory/twentysixhundo', GITHUB_ACTIONS='true', GITHUB_EVENT_NAME='push', GITHUB_REF_TYPE='tag', GITHUB_JOB='publish', GH_TOKEN='fixture-token', GH_RESPONSE='[[]]', GH_STATUS='0', CREATE_STATUS='0', GH_REPO_STATUS='0',
                        GH_REPO_RESPONSE='{"full_name":"szTheory/twentysixhundo","private":false,"permissions":{"push":true}}',
                        CREATE_LOG=str(self.dir / 'create.log'))
        subprocess.run([git, 'init', '-q', str(self.dir)], env=self.env, check=True, capture_output=True)
        subprocess.run([git, 'add', str(self.note.relative_to(self.dir))], cwd=self.dir, env=self.env, check=True)
        for platform in ('sdl3', 'libretro'):
            name = 'twentysixhundo-' + platform + '-linux-x86_64-' + tag + '.tar.gz'
            data = ('archive ' + platform).encode()
            (self.dir / 'dist' / name).write_bytes(data)
            (self.dir / 'dist' / (name + '.sha256')).write_text(hashlib.sha256(data).hexdigest() + '  ' + name + '\n')
        gh = self.dir / 'bin/gh'
        sha = self.env['GITHUB_SHA']
        run = dict(id=12345, path='.github/workflows/ci.yml', event='push', head_branch='main', head_sha=sha, status='completed', conclusion='success', run_attempt=1)
        steps = [dict(name=n, status='completed', conclusion='success') for n in ('Canonical check (core + installed host)', 'Libretro release lanes')]
        self.env['GH_RUN_RESPONSE'] = json.dumps(run)
        self.env['GH_MAIN_RESPONSE'] = json.dumps(dict(ref='refs/heads/main', object=dict(type='commit', sha=sha)))
        self.env['GH_RUNS_RESPONSE'] = json.dumps([dict(total_count=1, workflow_runs=[run])])
        self.env['GH_JOBS_RESPONSE'] = json.dumps([dict(total_count=1, jobs=[dict(id=1, name='ci-linux', head_sha=sha, run_attempt=1, status='completed', conclusion='success', steps=steps)])])
        self.env['GH_INSTALL_RESPONSE'] = json.dumps([dict(total_count=1, repositories=[dict(full_name='szTheory/twentysixhundo', private=False, permissions=dict(push=True))])])
        gh.write_text('#!/bin/sh\ncase "$*" in "api repos/szTheory/twentysixhundo") printf "%s\\n" "$GH_REPO_RESPONSE"; exit "$GH_REPO_STATUS" ;; *"installation/repositories?per_page=100"*) printf "%s\\n" "$GH_INSTALL_RESPONSE"; exit "${GH_INSTALL_STATUS:-0}" ;; *"/git/ref/heads/main"*) printf "%s\\n" "$GH_MAIN_RESPONSE"; exit "$GH_STATUS" ;; *"/workflows/ci.yml/runs?"*) printf "%s\\n" "$GH_RUNS_RESPONSE"; exit "$GH_STATUS" ;; *"/jobs?per_page=100"*) printf "%s\\n" "$GH_JOBS_RESPONSE"; exit "$GH_STATUS" ;; *"/actions/runs/12345"*) printf "%s\\n" "$GH_RUN_RESPONSE"; exit "$GH_STATUS" ;; esac\ncase "$1" in api) printf "%s\\n" "$GH_RESPONSE"; exit "$GH_STATUS" ;; release) printf "%s\\n" "$@" >> "$CREATE_LOG"; exit "$CREATE_STATUS" ;; *) exit 99 ;; esac\n')
        gh.chmod(0o755)
        workflow = (root / '.github/workflows/release-linux.yml').read_text()
        self.blocks = []
        for name in ('Assert the expected release assets exist', 'Verify workflow-built artifact checksums',
                     'Assert the release note exists', 'Publish release (tags only)'):
            section = workflow.split('      - name: ' + name, 1)[1].split('\n      - name:', 1)[0]
            self.blocks.append(textwrap.dedent(section.split('        run: |\n', 1)[1]))

    def execute(self):
        for block in self.blocks:
            result = subprocess.run(['sh', '-eu', '-c', block], cwd=self.dir,
                                    env=self.env, capture_output=True, text=True)
            if result.returncode:
                return result
        return result

    def test_only_absent_release_creates_exactly_once(self):
        result = self.execute()
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        args = (self.dir / 'create.log').read_text().splitlines()
        self.assertEqual(args[:3], ['release', 'create', tag])
        self.assertEqual(args[args.index('--repo') + 1], 'szTheory/twentysixhundo')
        self.assertEqual(len([x for x in args if x.startswith('dist/')]), 4)
        self.assertIn('--verify-tag', args); self.assertIn('--prerelease', args)

    def test_existing_or_unknown_release_never_creates(self):
        for response, status in [(json.dumps([[dict(id=1, tag_name=tag, draft=True)]]), '0'),
                                 ('', '1'), ('bad json', '0')]:
            self.env.update(GH_RESPONSE=response, GH_STATUS=status)
            self.assertNotEqual(self.execute().returncode, 0)
            self.assertFalse((self.dir / 'create.log').exists())

    def test_create_failure_has_no_fallback(self):
        self.env['CREATE_STATUS'] = '1'
        self.assertNotEqual(self.execute().returncode, 0)
        self.assertEqual((self.dir / 'create.log').read_text().splitlines().count('create'), 1)
        self.env.update(CREATE_STATUS='0', GH_RESPONSE=json.dumps([[dict(id=1, tag_name=tag, draft=True)]]))
        self.assertNotEqual(self.execute().returncode, 0)
        self.assertEqual((self.dir / 'create.log').read_text().splitlines().count('create'), 1)

    def test_fork_and_insufficient_repository_access_never_create(self):
        self.env['GITHUB_REPOSITORY'] = 'fork/twentysixhundo'
        self.assertNotEqual(self.execute().returncode, 0)
        self.env['GITHUB_REPOSITORY'] = 'szTheory/twentysixhundo'
        for response, status in [('{}', '0'), ('', '1')]:
            self.env.update(GH_REPO_RESPONSE=response, GH_REPO_STATUS=status)
            self.assertNotEqual(self.execute().returncode, 0)
        self.assertFalse((self.dir / 'create.log').exists())

    def test_scoped_workflow_access_and_read_only_proof(self):
        def probe(mode):
            return subprocess.run(['sh', 'scripts/publish-release.sh', mode], cwd=self.dir, env=self.env, capture_output=True, text=True)
        repo = dict(full_name='szTheory/twentysixhundo', private=False)
        self.env['GH_REPO_RESPONSE'] = json.dumps(repo)
        self.assertEqual(probe('--assert-workflow-access').returncode, 0)
        install = dict(total_count=1, repositories=[dict(full_name='szTheory/twentysixhundo', private=False)])
        self.env['GH_INSTALL_RESPONSE'] = json.dumps([install])
        self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        repo.update(allow_merge_commit=True, allow_squash_merge=False, allow_rebase_merge=False)
        self.env['GH_REPO_RESPONSE'] = json.dumps(repo)
        self.assertEqual(probe('--assert-workflow-access').returncode, 0)
        bare = dict(full_name='szTheory/twentysixhundo', private=False)
        for bad in (dict(bare, permissions=dict(push=False)), dict(repo, permissions=dict(push='true')), dict(repo, permissions=dict(push=None)), dict(repo, permissions=None), dict(repo, allow_rebase_merge=None)):
            self.env['GH_REPO_RESPONSE'] = json.dumps(bad)
            self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        for key in ('allow_merge_commit', 'allow_squash_merge'):
            self.env['GH_REPO_RESPONSE'] = json.dumps(dict(repo, **{key: None}))
            self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        # A false repository push still needs merge settings when the installation reports true.
        self.env['GH_INSTALL_RESPONSE'] = json.dumps([dict(total_count=1, repositories=[dict(install['repositories'][0], permissions=dict(push=True))])])
        self.env['GH_REPO_RESPONSE'] = json.dumps(dict(bare, permissions=dict(push=False)))
        self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        self.env['GH_INSTALL_RESPONSE'] = json.dumps([install])
        self.env['GH_REPO_RESPONSE'] = json.dumps(repo)
        for invalid in ('[]', '[{}]', json.dumps([dict(total_count=2, repositories=[])])):
            self.env['GH_INSTALL_RESPONSE'] = invalid
            self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        for push in ('true', None):
            self.env['GH_INSTALL_RESPONSE'] = json.dumps([dict(total_count=1, repositories=[dict(install['repositories'][0], permissions=dict(push=push))])])
            self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        self.env['GH_INSTALL_STATUS'] = '1'
        self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        self.env['GH_INSTALL_STATUS'] = '0'; self.env['GH_INSTALL_RESPONSE'] = json.dumps([install])
        self.env['GITHUB_JOB'] = 'other'
        self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        self.env['GITHUB_JOB'] = 'build-host'
        self.env['GH_REPO_RESPONSE'] = json.dumps(dict(full_name='szTheory/twentysixhundo', private=False))
        self.assertEqual(probe('--assert-read-only-workflow').returncode, 0)
        self.assertNotEqual(probe('--assert-workflow-access').returncode, 0)
        self.env.update(GITHUB_JOB='ci-linux', GITHUB_REF_TYPE='branch', GITHUB_REF='refs/heads/main', GITHUB_REF_NAME='main')
        self.assertEqual(probe('--assert-read-only-workflow').returncode, 0)
        self.env['GITHUB_REF'] = 'refs/heads/other'
        self.assertNotEqual(probe('--assert-read-only-workflow').returncode, 0)
        self.env.update(GITHUB_JOB='build-host', GITHUB_REF_TYPE='tag', GITHUB_REF='refs/tags/' + tag, GITHUB_REF_NAME=tag)
        self.env['GH_INSTALL_STATUS'] = '1'
        self.assertNotEqual(probe('--assert-read-only-workflow').returncode, 0)

    # The refusal cases below each start from answers the guard accepts and
    # change one thing, then require the refusal that names it.
    def probe(self, *args):
        return subprocess.run(['sh', 'scripts/publish-release.sh', *args], cwd=self.dir,
                              env=self.env, capture_output=True, text=True)

    def answers(self, repo, entry):
        self.env['GH_REPO_RESPONSE'] = json.dumps(repo)
        self.env['GH_INSTALL_RESPONSE'] = json.dumps([dict(total_count=1, repositories=[entry])])

    def accepted(self, *args):
        result = self.probe(*args)
        self.assertEqual(result.returncode, 0, result.stderr)

    def refused(self, diagnostic, *args):
        result = self.probe(*args)
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(diagnostic, result.stderr)

    def test_read_only_proof_refuses_any_write_evidence(self):
        self.env['GITHUB_JOB'] = 'build-host'
        bare = dict(full_name='szTheory/twentysixhundo', private=False)
        self.answers(bare, bare)
        self.accepted('--assert-read-only-workflow')
        for extra in (dict(permissions=dict(push=True)), dict(allow_merge_commit=True),
                      dict(allow_squash_merge=True), dict(allow_rebase_merge=True)):
            self.answers(dict(bare, **extra), bare)
            self.refused('read-only repository evidence', '--assert-read-only-workflow')
        self.answers(bare, dict(bare, permissions=dict(push=True)))
        self.refused('read-only installation evidence', '--assert-read-only-workflow')
        for repo in (dict(bare, full_name='fork/twentysixhundo'), dict(bare, private=True)):
            self.answers(repo, bare)
            self.refused('read-only repository evidence', '--assert-read-only-workflow')

    def test_installation_entry_must_be_this_public_repository(self):
        bare = dict(full_name='szTheory/twentysixhundo', private=False)
        merge = dict(bare, allow_merge_commit=True, allow_squash_merge=True, allow_rebase_merge=True)
        for job, mode, repo, diagnostic in (
                ('build-host', '--assert-read-only-workflow', bare, 'read-only installation evidence'),
                ('publish', '--assert-workflow-access', merge, 'installation repository evidence')):
            self.env['GITHUB_JOB'] = job
            self.answers(repo, bare)
            self.accepted(mode)
            for entry in (dict(bare, full_name='fork/twentysixhundo'), dict(bare, private=True)):
                self.answers(repo, entry)
                self.refused(diagnostic, mode)

    def test_release_check_without_push_permission_needs_the_publish_context(self):
        bare = dict(full_name='szTheory/twentysixhundo', private=False)
        merge = dict(bare, allow_merge_commit=True, allow_squash_merge=True, allow_rebase_merge=True)
        self.answers(merge, bare)
        self.accepted('--assert-release-absent', tag)
        for name, value, diagnostic in (
                ('GITHUB_REPOSITORY', 'fork/twentysixhundo', 'repository access evidence is insufficient'),
                ('GITHUB_EVENT_NAME', 'workflow_dispatch', 'repository access evidence is insufficient'),
                ('GITHUB_JOB', 'build-host', 'workflow access context is invalid'),
                ('GITHUB_REF', 'refs/heads/main', 'workflow ref is invalid')):
            saved = self.env[name]
            self.env[name] = value
            self.refused(diagnostic, '--assert-release-absent', tag)
            self.env[name] = saved

    def test_disabled_or_late_main_ci_check_is_rejected(self):
        workflow = (root / '.github/workflows/release-linux.yml').read_text()
        line = '          sh scripts/publish-release.sh --assert-main-ci "$GITHUB_SHA"\n'
        last = '            --prerelease\n'
        self.assertEqual(workflow.count(line), 1)
        self.assertEqual(workflow.count(last), 1)

        def contract(text):
            (self.dir / 'mutated.yml').write_text(text)
            return subprocess.run(['sh', str(root / 'tests/libretro/release_workflow_contract.sh'),
                                   str(self.dir / 'mutated.yml')], env=self.env, capture_output=True, text=True)

        result = contract(workflow)
        self.assertEqual(result.returncode, 0, result.stderr)
        for name, mutated in (
                ('commented', workflow.replace(line, line.replace('sh ', '# sh ', 1))),
                ('suffixed', workflow.replace(line, line.rstrip('\n') + ' || true\n')),
                ('after the create', workflow.replace(line, '').replace(last, last + line))):
            self.assertNotEqual(mutated, workflow, name)
            result = contract(mutated)
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn('publish job lacks exact-main CI verification', result.stderr, name)

    def test_publish_with_scoped_installation_evidence(self):
        self.env['GH_REPO_RESPONSE'] = json.dumps(dict(full_name='szTheory/twentysixhundo', private=False, allow_merge_commit=True, allow_squash_merge=False, allow_rebase_merge=False))
        self.env['GH_INSTALL_RESPONSE'] = json.dumps([dict(total_count=1, repositories=[dict(full_name='szTheory/twentysixhundo', private=False)])])
        result = self.execute()
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)

    def test_observed_scoped_token_response(self):
        # Shape observed for the publish token: explicit false push and pull on both endpoints.
        denied = dict(admin=False, maintain=False, push=False, triage=False, pull=False)
        repo = dict(full_name='szTheory/twentysixhundo', private=False, permissions=denied)
        merge = dict(allow_merge_commit=True, allow_squash_merge=True, allow_rebase_merge=True)
        self.env['GH_INSTALL_RESPONSE'] = json.dumps([dict(total_count=1, repositories=[repo])])
        self.env['GH_REPO_RESPONSE'] = json.dumps(repo)
        self.assertNotEqual(self.execute().returncode, 0)
        self.assertFalse((self.dir / 'create.log').exists())
        self.env['GH_REPO_RESPONSE'] = json.dumps(dict(repo, **merge))
        result = self.execute()
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertEqual((self.dir / 'create.log').read_text().splitlines().count('create'), 1)

    def test_missing_ambiguous_wrong_and_failed_ci_never_create(self):
        valid = json.loads(self.env['GH_RUNS_RESPONSE'])
        for inventory in ([dict(total_count=0, workflow_runs=[])],
                          [dict(total_count=2, workflow_runs=[valid[0]['workflow_runs'][0], dict(valid[0]['workflow_runs'][0], id=12346)])],
                          [dict(total_count=1, workflow_runs=[dict(valid[0]['workflow_runs'][0], head_sha='b' * 40)])]):
            self.env['GH_RUNS_RESPONSE'] = json.dumps(inventory)
            self.assertNotEqual(self.execute().returncode, 0)
        self.env['GH_RUNS_RESPONSE'] = json.dumps(valid)
        run = json.loads(self.env['GH_RUN_RESPONSE']); run['conclusion'] = 'failure'
        self.env['GH_RUN_RESPONSE'] = json.dumps(run)
        self.assertNotEqual(self.execute().returncode, 0)
        self.assertFalse((self.dir / 'create.log').exists())

    def test_off_main_commit_never_creates(self):
        self.env['GH_MAIN_RESPONSE'] = json.dumps(dict(ref='refs/heads/main', object=dict(type='commit', sha='b' * 40)))
        self.assertNotEqual(self.execute().returncode, 0)
        self.assertFalse((self.dir / 'create.log').exists())

    def test_build_tag_guard_and_manual_dispatch(self):
        workflow = (root / '.github/workflows/release-linux.yml').read_text()
        for job in ('build-host', 'build-libretro'):
            section = workflow.split('  ' + job + ':', 1)[1]
            guard = section.split('      - name: Validate release tag', 1)[1].split('\n      - name:', 1)[0]
            guard = textwrap.dedent(guard.split('        run: |\n', 1)[1])
            self.env.update(GITHUB_REF_TYPE='tag', GITHUB_REF_NAME='v1.0;touch injected')
            result = subprocess.run(['sh', '-eu', '-c', guard], cwd=self.dir, env=self.env, capture_output=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse((self.dir / 'injected').exists())
            self.env.update(GITHUB_REF_TYPE='branch', GITHUB_REF_NAME='main')
            result = subprocess.run(['sh', '-eu', '-c', guard], cwd=self.dir, env=self.env, capture_output=True)
            self.assertEqual(result.returncode, 0)

    def test_swapped_duplicate_and_extra_checksum_rows_refuse(self):
        sums = sorted((self.dir / 'dist').glob('*.sha256'))
        original = [p.read_text() for p in sums]
        for content in (original[1], original[0] + original[0], original[0] + original[1]):
            sums[0].write_text(content)
            self.assertNotEqual(self.execute().returncode, 0)
        self.assertFalse((self.dir / 'create.log').exists())

    def test_missing_or_extra_assets_notes_and_bad_checksum_refuse(self):
        asset = next((self.dir / 'dist').glob('*.tar.gz'))
        data = asset.read_bytes()
        asset.unlink(); self.assertNotEqual(self.execute().returncode, 0); asset.write_bytes(data)
        extra = self.dir / 'dist/extra'; extra.write_text('extra')
        self.assertNotEqual(self.execute().returncode, 0); extra.unlink()
        self.note.unlink(); self.assertNotEqual(self.execute().returncode, 0); self.note.write_text('Release notes\n')
        asset.write_bytes(b'corrupt'); self.assertNotEqual(self.execute().returncode, 0)
        self.assertFalse((self.dir / 'create.log').exists())

    def test_structural_mutations_are_rejected(self):
        for control in ('missing_verify_tag', 'missing_absence', 'forbidden_edit', 'overwrite',
                        'second_create', 'missing_asset', 'missing_note'):
            result = subprocess.run(['sh', str(root / 'tests/libretro/release_workflow_contract.sh'),
                                     str(root / '.github/workflows/release-linux.yml'), '--control', control],
                                    env=self.env, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, control + ': ' + result.stdout + result.stderr)

if group == 'snapshot':
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(SnapshotControls)
elif group == 'tag':
    suite = unittest.TestSuite(TagControls(name) for name in TagControls.__dict__ if name.startswith('test_'))
else:
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(WorkflowControls)
result = unittest.TextTestRunner(verbosity=2).run(suite)
if not result.wasSuccessful():
    sys.exit(1)
print({'snapshot': 'RELEASE_SNAPSHOT_CONTROLS_PASS', 'tag': 'RELEASE_TAG_CONTROLS_PASS',
       'workflow': 'RELEASE_CREATE_CONTROLS_PASS'}[group])
PY
rmdir "$work" 2>/dev/null || :
