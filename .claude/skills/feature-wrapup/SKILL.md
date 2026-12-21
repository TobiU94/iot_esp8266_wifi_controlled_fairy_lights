---
name: feature-wrapup
description: Close a fully implemented feature (specs/NNN-*) or bug fix for good. Checks that tasks, spec status, docs, code comments, CLAUDE.md, governance records and the release are up to date, reports every stale item with evidence, fixes them in one docs PR after approval, and removes the feature's merged branches locally and on origin.
user-invocable: true
disable-model-invocation: true
---

# Feature wrap-up

Run this once a feature is merged (and, for firmware features, released and
back-merged). It finds what the feature left out of date, so no stale comment,
status or doc survives the feature. It **reports first and changes nothing**
until the owner approves the fixes.

## User Input

```text
$ARGUMENTS
```

The input names the feature: a spec number or directory (`004`,
`specs/004-wifi-reconnect`), or a bug slug (`.specify/bugs/<slug>`). With no
input, ask which feature; don't guess from the current branch.

## Ground rules

- **Report, then ask, then act.** Phase 1–3 are read-only. Edits, PRs and
  branch deletions happen only in phase 4, after the owner approves the list.
- **Owner's untracked work is off limits** (CLAUDE.md "Pitfalls"): `dev_process/`,
  `feature_backlog/`, `remote_control_app/`, `TODO`, coverage reports, local
  stashes. Report findings that concern them; edit them only if asked.
- **CRLF noise:** never stage files whose diff is only line endings; check with
  `git diff --ignore-cr-at-eol`.
- **Evidence over memory:** every "done" claim in the report cites a PR, commit,
  tasks.md entry, CI run or command output. Say what wasn't checked.
- **Never merge PRs**; open them and report.

## Phase 1: establish the feature's footprint

1. Read `specs/NNN-*/spec.md`, `plan.md`, `tasks.md`, `quickstart.md`,
   `contracts/`, `checklists/`.
2. Find the feature's PRs: `gh pr list --state all --search "<NNN> OR <short-name>"`
   plus the branch names in tasks.md and the release PR. Record number, state,
   head branch, merge commit.
3. Determine the phase: merged into `develop` only, or released (tag and
   GitHub Release that contain the merge commits: `git tag --contains <sha>`).
4. Changed files: the union of the feature PRs' files
   (`gh pr view <n> --json files`). This is the scope for phase 2's code checks.

## Phase 2: checks

Each check yields `pass`, `finding` (with file:line and the proposed fix) or
`not checked` (with the reason).

### A. Spec Kit artifacts
- A1. `tasks.md`: no `- [ ]` left. Every "Partly done", "Open", "not run",
  "pending", "Next:" note in a ticked task is resolved by a later note, or is
  listed as an explicit carry-over (to the backlog or a new spec).
- A2. Every quickstart step that tasks.md marks as evidence has a recorded
  result (date, build, how it was started, labeled evidence type).
- A3. `checklists/*.md`: all items checked, or the unchecked ones justified.
- A4. `spec.md` `**Status**` line matches the phase, in the repo's form:
  `Implemented (PR #a, PR #b; merged YYYY-MM-DD)` or
  `Released in vX.Y.Z (PRs #a–#b, release PR #c; YYYY-MM-DD)`.
- A5. Spec `Assumptions` / research items marked "unverified until …" are either
  confirmed (point to the evidence) or listed as still unverified in the README.
  Plans and research describe the state at planning time: don't rewrite them,
  except a short "Outcome" note where a decision changed (for example a
  fallback that was or wasn't needed).

### B. Stale markers in code and comments
Search **comments only, whole words**, in the feature's changed files plus any
file that names the feature's contracts (avoid hits like a `_pending` member):
- B1. Verification and state words: `unverified`, `until then`, `not yet`,
  `pending`, `temporary`, `stub`, `placeholder`, `for now`, `will be`,
  `TODO`, `FIXME`, `XXX`, `HACK`.
- B2. References that point into the feature's past: task IDs (`T0NN`),
  "PR N of M", "until PR …", "wired in …", "replaced in …". Each must still be
  true, or be reworded to the final state.
- B3. Temporary scaffolding from intermediate PRs is gone (stub classes,
  `return false` placeholders, compatibility shims, commented-out code), and
  nothing references removed names.
- B4. Verification-route comments on adapters (constitution Principle VI) name
  the result: "passed YYYY-MM-DD (tasks.md Tnnn)", not "unverified".
- B5. `include/*_config.h` defaults and their comments match the spec's
  final decisions (times, URLs, limits).

### C. Project docs
- C1. **CLAUDE.md**: the architecture table lists every new or moved library,
  contract and adapter, and the config headers; commands, pitfalls and the
  endpoint note still hold. (Example: after spec 004 it still placed `IClock` in
  `OtaDependencies.h` and didn't mention `lib/WifiSupervisor/`,
  `lib/Esp8266Wifi/`, `lib/WifiStatusJson/` or `include/wifi_config.h`.)
- C2. **README**: new behavior, endpoints and limitations are described; every
  "verified on a lamp" statement matches the recorded evidence (no "not yet"
  left for things that have run); the endpoint list matches the help text in
  `lib/LightWebServer/LightWebServer.h` (all methods and paths).
- C3. **CONTRIBUTING.md**: still true if the feature changed the workflow, CI,
  the release flow or the PR template.
- C4. Diagrams, tables and examples in docs (JSON samples, serial-log lines)
  match the code's actual output.

### D. Tests and build hygiene
- D1. `pio test -e native` passes, warning-free (no `GMOCK WARNING`); record the
  count. No new `DISABLED_` tests or `GTEST_SKIP()` without a reason.
- D2. `pio run -e nodemcuv2-release` passes; record flash and RAM.
- D3. No build output, logs, coverage reports or secrets are tracked
  (`git ls-files` against `.gitignore` patterns; search the feature's diff for
  passwords, SSIDs, tokens).

### E. Governance records
- E1. Constitution Sync Impact Report: follow-ups the feature settles are named,
  so the owner can decide on an amendment (propose `/speckit-constitution`;
  don't amend in this skill).
- E2. Owner's backlog (`feature_backlog/`): findings the feature closes or
  changes are named in the report (edit only if asked).
- E3. Bug records (`.specify/bugs/<slug>/`): assess, fix and test files exist
  and the test report says resolved.

### F. Release and field (firmware features)
- F1. Release published; its CI release checks printed `OK`; published
  `version.txt` equals the tag.
- F2. Back-merge `main` → `develop` merged; `git log origin/develop..origin/main`
  is empty.
- F3. The OTA check of the release is recorded (tasks.md or the back-merge PR):
  `/build/info` shows the release, new endpoints answer.

### G. Branches and open work
- G1. No open PRs of the feature.
- G2. Candidate branches to delete: the feature PRs' head branches, local and
  on origin, **only if** their PR is merged **and** the branch tip is contained
  in `origin/develop` (`git merge-base --is-ancestor <tip> origin/develop`) or
  the PR was squash-merged (then compare the PR's head SHA with the branch tip:
  delete only if equal, so no later commits are lost).
- G3. Never candidates: `main`, `develop`, the current branch, branches of other
  features or with open PRs, branches with commits not in any merged PR, and
  anything referenced by a stash (`git stash list`). List them as "kept" with
  the reason.
- G4. Stale remote-tracking refs: `git fetch --prune`.

## Phase 3: report

One table per section A–G: check, result, evidence, proposed fix. Then:

- **Fixes for the docs PR:** the edits, file by file.
- **Branches to delete:** local and remote, each with the PR and why it's safe.
- **For the owner:** E1/E2 items, decisions only the owner can make.
- **Not checked:** with reasons.

Ask the owner to approve the fixes and the branch list (they may drop items).

## Phase 4: act (after approval)

1. Branch `feature/<NNN>-wrapup` from an up-to-date `develop`.
2. Apply the approved fixes; small Conventional Commits (`docs:`, or `fix:`
   for a code change, which then needs the evidence rules of CONTRIBUTING.md).
3. Run D1 (and D2 if any code or config changed), then open the PR to `develop`
   with the CONTRIBUTING.md template; report it. Don't merge.
4. Delete the approved branches: `git branch -d` locally (never `-D` without a
   separate OK), `git push origin --delete <branch>` on origin. Report each.
5. After the owner merges the wrap-up PR, delete its own branch the same way.

## Output

The phase 3 report, then after phase 4: PR link, deleted branches, and what is
left for the owner.
