---
name: feature-wrapup
description: Close a feature (specs/NNN-*), bug fix or other change without a separate docs PR. Before the merge, it checks tasks, spec status, docs, code comments, CLAUDE.md and governance records on the PR's own branch and commits the approved fixes into that PR. For a firmware release it does the same on the release branch. After the merge, it only removes the merged branches locally and on origin.
user-invocable: true
disable-model-invocation: true
---

# Feature wrap-up

Docs belong in the pull request that changes the behavior, not in a second PR after it. So
this skill runs **before** the feature's last PR is merged, and puts its fixes into that PR.
After the merge, the only work left is deleting the merged branches.

## User Input

```text
$ARGUMENTS
```

The input names the change: a spec number or directory (`004`, `specs/004-wifi-reconnect`),
a bug slug (`.specify/bugs/<slug>`), or a PR number for a change without a spec. With no
input, ask; don't guess from the current branch.

## Pick the mode

Find the change's PRs (`gh pr list --state all --search "<NNN> OR <short-name>"`, plus the
branch names in tasks.md), then choose by their state:

| State | Mode |
|---|---|
| The last PR of the change is **open** | **Before merge**: check, then fix on that PR's branch |
| A `release/<version>` PR into `main` is open and contains the change | **Release**: check the release records, fix on the release branch |
| All PRs are **merged** | **After merge**: delete the merged branches; nothing else |

When the state is unclear (for example several open PRs), ask which PR is the last one.

## Ground rules

- **Report, then ask, then act.** Checks are read-only. Commits, pushes and branch
  deletions happen only after the owner approves the list.
- **No new PR for docs.** Fixes go into the open PR of the change (before merge) or the
  release branch (release). If something stale is found after the merge, report it as a
  carry-over for the next PR that touches the file; don't open a PR for it.
- **Owner's untracked work is off limits** (CLAUDE.md "Pitfalls"): `dev_process/`,
  `feature_backlog/`, `remote_control_app/`, `docs/photos/`, `TODO`, coverage reports,
  local stashes. Report findings that concern them; edit them only if asked.
- **CRLF noise:** never stage files whose diff is only line endings; check with
  `git diff --ignore-cr-at-eol`.
- **Evidence over memory:** every "done" claim cites a PR, commit, tasks.md entry, CI run or
  command output. Say what wasn't checked.
- **Never merge PRs.** Push to the PR and report.

## Mode: before merge

Run on the branch of the change's last open PR, up to date with `develop`.

### 1. Footprint

1. Read `specs/NNN-*/spec.md`, `plan.md`, `tasks.md`, `quickstart.md`, `contracts/`,
   `checklists/` (or the bug's `.specify/bugs/<slug>/` files).
2. List the change's PRs: number, state, head branch.
3. Changed files: the union of the PRs' files (`gh pr view <n> --json files`), merged ones
   included. This is the scope for the code checks.

### 2. Checks

Each check yields `pass`, `finding` (with file:line and the proposed fix) or `not checked`
(with the reason).

**A. Spec Kit artifacts**
- A1. `tasks.md`: no `- [ ]` left, except tasks that only a release can close (they're
  listed as such). Every "Partly done", "Open", "not run", "pending", "Next:" note in a
  ticked task is resolved by a later note or listed as an explicit carry-over.
- A2. Every quickstart step that tasks.md marks as evidence has a recorded result (date,
  build, how it was started, labeled evidence type).
- A3. `checklists/*.md`: all items checked, or the unchecked ones justified.
- A4. `spec.md` `**Status**` line: `Implemented (PR #a, PR #b)`. The merge date and the
  release aren't known yet; the release mode adds them for firmware.
- A5. Spec `Assumptions` / research items marked "unverified until …" are confirmed (point
  to the evidence) or listed as still unverified in the README. Plans and research describe
  the state at planning time: don't rewrite them, except a short "Outcome" note where a
  decision changed.

**B. Stale markers in code and comments.** Search **comments only, whole words**, in the
changed files plus any file that names the change's contracts:
- B1. `unverified`, `until then`, `not yet`, `pending`, `temporary`, `stub`, `placeholder`,
  `for now`, `will be`, `TODO`, `FIXME`, `XXX`, `HACK`.
- B2. References into the change's past: task IDs (`T0NN`), "PR N of M", "until PR …",
  "wired in …", "replaced in …". Each must still be true, or be reworded to the final state.
- B3. Scaffolding from earlier PRs is gone (stubs, `return false` placeholders, shims,
  commented-out code), and nothing references removed names.
- B4. Verification-route comments on adapters (Principle VI) name the result: "passed
  YYYY-MM-DD (tasks.md Tnnn)", not "unverified".
- B5. `include/*_config.h` defaults and their comments match the spec's final decisions.

**C. Project docs**
- C1. **CLAUDE.md**: the architecture table lists every new or moved library, contract,
  adapter and config header; commands, pitfalls and the endpoint note still hold.
- C2. **README**: new behavior, endpoints and limitations are described; every "verified on
  a lamp" statement matches the recorded evidence; the endpoint list matches the help text
  in `lib/LightWebServer/LightWebServer.h`.
- C3. **CONTRIBUTING.md**: still true if the change touched the workflow, CI, the release
  flow or the PR template.
- C4. Diagrams, tables and examples in docs (JSON samples, serial-log lines, hardware
  descriptions in `docs/`) match the code's actual output.

**D. Tests and build hygiene**
- D1. `pio test -e native` passes, warning-free (no `GMOCK WARNING`); record the count. No
  new `DISABLED_` tests or `GTEST_SKIP()` without a reason.
- D2. `pio run -e nodemcuv2-release` passes; record flash and RAM.
- D3. No build output, logs, coverage reports, photos or secrets are tracked (`git ls-files`
  against `.gitignore` patterns; search the diff for passwords, SSIDs, tokens).

**E. Governance records**
- E1. Constitution Sync Impact Report: follow-ups the change settles are named, so the owner
  can decide on an amendment (propose `/speckit-constitution`; don't amend here).
- E2. Owner's backlog (`feature_backlog/`): findings the change closes or changes are named
  (edit only if asked).
- E3. Bug records (`.specify/bugs/<slug>/`): assess, fix and test files exist and the test
  report says resolved, or the PR says why not.

**F. The PR itself**
- F1. The description follows the CONTRIBUTING.md template and keeps the evidence types
  apart; it says what wasn't run.
- F2. CI's `test-and-build` passes on the PR's last commit.

### 3. Report

One table per section A–F: check, result, evidence, proposed fix. Then:

- **Fixes for this PR:** the edits, file by file.
- **For the owner:** E1/E2 items and decisions only the owner can make.
- **Not checked:** with reasons.

Ask the owner to approve the fixes (they may drop items).

### 4. Act (after approval)

1. Apply the approved fixes on the PR's branch, in small Conventional Commits (`docs:`, or
   `fix:` for a code change, which then needs the evidence rules of CONTRIBUTING.md).
2. Run D1 (and D2 if any code or config changed), push, and update the PR description if
   the evidence changed. Report the PR as ready; don't merge.
3. Tell the owner to run `/feature-wrapup <same input>` again after the merge, for the
   branch cleanup.

## Mode: release (firmware)

The release PR goes from `release/<version>` into `main` (CONTRIBUTING.md, "Releases and
hotfixes"), so the release records go onto that branch and need no extra PR.

1. **Before merge, on `release/<version>`:**
   - Each released spec's `**Status**`: `Released in vX.Y.Z (PRs #a–#b, release PR #c)`.
     The version is the one the PR states from the commit types.
   - Tasks that only the release can close: the release PR's on-device check of the
     candidate firmware (Principle III), recorded with date and build.
   - README statements that the release changes ("verified on a lamp", limitations).
   - Report, get approval, commit, push to the release PR.
2. **After the release is published** (CI tag, GitHub Release, `version.txt`): record the
   field update (the lamp taking the release by OTA, `/build/info`) as a comment on the
   release PR or in the description of the back-merge PR `main` → `develop`. Don't commit it
   to a file: that would need another PR.

## Mode: after merge

Only the branch cleanup. Don't edit docs and don't open a PR.

1. `git fetch --prune origin`; switch to an up-to-date `develop` if the current branch is
   one of the candidates.
2. **Candidates:** the change's PR head branches (including an earlier wrap-up or release
   branch), local and on origin, **only if** their PR is merged **and** the branch tip is in
   `origin/develop` or `origin/main` (`git merge-base --is-ancestor <tip> <base>`), or the PR
   was squash-merged and its head SHA equals the branch tip (so no later commits are lost).
3. **Never candidates:** `main`, `develop`, the current branch, branches of other changes or
   with open PRs, branches with commits not in any merged PR, anything referenced by a stash
   (`git stash list`). List them as "kept" with the reason.
4. **Quick look, read-only:** if a check from the before-merge mode was skipped or something
   stale shows up anyway, list it as a carry-over for the next PR. Don't fix it now.
5. Report the candidates and kept branches, ask for approval, then delete:
   `git branch -d` locally (never `-D` without a separate OK) and
   `git push origin --delete <branch>`. Report each.

## Output

- **Before merge / release:** the report, then the commits pushed to the PR and what is left
  for the owner (merge, then the after-merge run).
- **After merge:** deleted branches, kept branches with reasons, and any carry-overs.
