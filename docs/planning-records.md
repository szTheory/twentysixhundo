# Planning records

This repository publishes code, tests, fixtures and deliberately published
evidence. It does **not** publish the working planning record.

## Layout

`.planning/` is a separate private Git repository mounted at that path. The
public repository ignores it, does not track it, and carries no pointer to the
private repository: there is no submodule, no `.gitmodules` entry, and no URL.
That is deliberate. A public submodule pointer would publish the private
repository's name and URL and would make `git clone --recurse-submodules` fail
for everyone without access.

A fresh public clone therefore has no `.planning/` directory. That is the
intended state.

## Working locally

The private repository is cloned into `.planning/` once:

```sh
TWX_PLANNING_REMOTE=<private-remote> scripts/setup-planning.sh
```

`setup-planning.sh` also installs the tracked hooks by setting
`core.hooksPath=scripts/git-hooks`. The URL is read from the environment and is
never stored in a tracked file.

## Commits

GSD detects that `.planning/` is gitignored and reports its planning commits as
`skipped_gitignored`. That is a supported GSD path, not an error. The planning
record is committed by the sidecar instead:

- `scripts/git-hooks/post-commit` runs `scripts/planning-sync.sh` after every
  commit in the public tree.
- `scripts/git-hooks/pre-push` runs it again and refuses to publish a tree that
  tracks planning records or a pointer to them.
- Planning-only stretches (discuss and plan workflows make no public commit)
  are synced by running `scripts/planning-sync.sh` directly. The sidecar commit
  is local; set `TWX_PLANNING_PUSH=1` to push it as well.

`scripts/planning-sync.sh` exits 0 when no sidecar is present, so a public
clone and CI are unaffected.

## CI

Continuous integration does not need the private repository. The public
workflows build and test the public tree only. `scripts/check-public-tree.sh`
runs in the canonical check as well as the publication guard and the pre-push
hook; it needs only the public checkout and fails if `.planning/` is tracked,
if `.gitmodules` references it, or if `git archive HEAD` contains it.

## Scope

Anything specific to the owner's library, machine, local paths, run logs or
private notes belongs in `.planning/` or another ignored local directory, never
in a tracked file. Published evidence that names a qualification host is
deliberate evidence, not incidental owner data.
