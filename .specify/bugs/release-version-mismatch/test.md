# Bug Verification: CI can publish a release whose version.txt differs from the firmware's version

- **Slug**: release-version-mismatch
- **Tested**: 2026-12-12
- **Assessment**: ./assessment.md
- **Fix**: ./fix.md
- **Result**: verified (updated 2026-12-12 after release v0.3.1). It was "partial"
  until the release path had run on `main`; see "Release verification (v0.3.1)". Not
  reproduced: the Path A race itself (it would need overlapping pushes to `main`). It
  is prevented by construction and by serialized release runs.
- **Tested at**: `be38a77` on `feature/ci-release-version-check` (PR #57). The release
  path was tested at `11a8b51` on `main` (PR #59, release v0.3.1).

## Summary

The bug's reproduction can't be run before merging: it needs pushes to `main`. Its
automated equivalents show that the fix holds:
- The check script rejects every mismatch the bug could produce.
- Its tests catch 6 of 7 deliberate breakages of the script.
- The workflow's version-check step stops Path B and a taken tag with a clear message.
- The PR's CI run on GitHub passes all new steps and the unchanged regression suite.

One small test gap: no test pins the "version is empty" message. See Residual Risks.

## Release verification (v0.3.1)

PR #59 (`develop` → `main`) was merged on 2026-12-12 as `11a8b51`. Release run
[`49032833183`](https://github.com/TobiU94/iot_esp8266_wifi_controlled_fairy_lights/actions/runs/49032833183)
concluded **success**. This was the first run of the new release steps on `main`.

| Check | Result | Evidence |
|-------|--------|----------|
| Single version calculation | pass | `Calculated Version: 0.3.1` (dry run, 22:12:00Z), used unchanged by "Create Git Tag" (22:12:46Z) |
| "Test release version checks" | pass | `All 52 cases passed` |
| "Check firmware version" (release mode) | pass | `OK: release version 0.3.1`, `OK: tag v0.3.1 is unused` |
| Regression: native tests | pass | `105 test cases: 105 succeeded` |
| "Check version in firmware image" | pass | `OK: .pio/build/nodemcuv2-release/firmware.bin contains version 0.3.1` |
| "Create Git Tag" with `custom_tag` | pass | `refs/tags/v0.3.1` points at `11a8b51`, the merged commit. Release notes were still generated (changelog since `v0.3.0`). |
| "Verify release files" | pass | `OK: version.txt and tag v0.3.1 match version 0.3.1` |
| Publish | pass | Release "Firmware v0.3.1" with the assets `firmware.bin` and `version.txt` |
| Published `version.txt` | pass | Exactly `0.3.1\n` (`od -c`), also through the lamps' URL `releases/latest/download/version.txt` |
| Published `firmware.bin` | pass | `tr '\0' '\n' < firmware.bin \| grep -cxF 0.3.1` gives `1` |
| Concurrency group (Path A guard) | not exercised | A single merge has nothing to overlap with. It relies on GitHub's documented `concurrency` behavior. |
| Path B on GitHub (re-run after tagging) | not run | Optional manual re-run, not done. Covered by the local replay of the workflow step (below). |

Release PR #59 recorded the owner's on-device check of the `develop` debug build:
the relay, `/build/info` and `/ota/status` all as expected. Lamps install v0.3.1
unattended; its firmware code is identical to v0.3.0.

## Checks Performed

| Check | Command / Action | Result | Notes |
|-------|------------------|--------|-------|
| Reproduction, Path A (two pushes to `main`) | Not runnable: needs real overlapping pushes to `main` (`act` isn't installed, and the release steps must not run outside `main`) | not-run | Prevented by construction: one calculation (`custom_tag`) plus serialized `main` runs. Detection is covered by `release-files` (a higher, lower or empty `version.txt` fails). |
| Reproduction, Path B (no eligible commits) | The workflow's "Check firmware version" step, extracted from `ci.yml` and replayed with `IS_RELEASE=true FIRMWARE_VERSION=""` | pass | Exit 1 before the build, with the "nothing to release" message and a pointer to the recovery section. |
| Taken tag (re-run after tagging) | Same replay with `FIRMWARE_VERSION=0.3.0` (`v0.3.0` exists) | pass | Exit 1: "the tag v0.3.0 already exists". |
| Good release | Same replay with `FIRMWARE_VERSION=0.3.1` | pass | Exit 0: format OK, tag unused. |
| New tests | `sh scripts/test-check-release-version.sh` | pass | `All 50 cases passed`, exit 0. Before the fix it exited 1 (fix.md). |
| Mutation checks | Seven deliberate breakages of a scratch copy of the check script, then the test script | 6/7 caught | See Output Excerpts. The survivor only affects the error message, not the result. |
| PR CI on GitHub | `test-and-build`, run `49029501859` on `be38a77` | pass | New steps: "Test release version checks", "Check firmware version" (`OK: dev version 0.3.1-08587e1-dev.144`) and "Check version in firmware image" all pass. The 4 release steps were skipped (PR). |
| Regression: native tests | `pio test -e native` (in the CI run above, and locally during the fix) | pass | `105 test cases: 105 succeeded`. No firmware code changed. |
| Regression: firmware build | `pio run -e nodemcuv2-release` (CI run above) | pass | `nodemcuv2-release SUCCESS`. The binary check found the version in the CI-built image. |
| Lint | `shellcheck scripts/*.sh`, `actionlint` | pass | Clean on `be38a77`. The pre-push actionlint hook also passed. |
| Release path on `main` | Next push to `main` | not-run | Can't be run from a PR (CLAUDE.md: don't widen the release condition). See Recommendation. |
| Board upload, on-device check | n/a | skipped | No firmware changed. |

## Output Excerpts

Path B and the taken tag, replayed through the workflow's own step:

```text
== IS_RELEASE=true FIRMWARE_VERSION=""
check-release-version: the version is empty. The tag action calculates no version when
there are no eligible commits since the last tag (for example a re-run after the tag was
pushed), so there is nothing to release. See CONTRIBUTING.md, "Recovering a failed release".
step exit=1

== IS_RELEASE=true FIRMWARE_VERSION="0.3.0"
OK: release version 0.3.0
check-release-version: the tag v0.3.0 already exists. [...]
step exit=1

== IS_RELEASE=true FIRMWARE_VERSION="0.3.1"
OK: release version 0.3.1
OK: tag v0.3.1 is unused
step exit=0
```

Mutation checks (test script exit status and the first failing cases):

```text
[version.txt not compared]  exit=1 :: 5 of 50 cases failed :: version.txt higher (reinstall loop) ...
[no NUL boundary in binary] exit=1 :: 1 of 50 cases failed :: binary contains only a longer string
[empty version accepted]    exit=0 :: All 50 cases passed
[tag not compared]          exit=1 :: 3 of 50 cases failed :: tag without v prefix ...
[leading zeros allowed]     exit=1 :: 3 of 50 cases failed :: release leading zero ...
[tag-unused ignores tags]   exit=1 :: 1 of 50 cases failed :: tag v0.3.0 already exists
[dev suffix unchecked]      exit=1 :: 3 of 50 cases failed :: dev without sha (old documented form) ...
```

PR CI run `49029501859` (`be38a77`):

```text
All 50 cases passed
OK: dev version 0.3.1-08587e1-dev.144
OK: .pio/build/nodemcuv2-release/firmware.bin contains version 0.3.1-08587e1-dev.144
================ 105 test cases: 105 succeeded in 00:00:11.391 ================
nodemcuv2-release  SUCCESS   00:00:12.311
```

## Residual Risks

- **The release path is unproven** until the next push to `main`:
  - `custom_tag` produces `new_tag = v<version>`. This was checked only against the
    action's source at `v7` (`83c71bb`).
  - "Verify release files" and publishing work with the new inputs.
  - The `concurrency` group serializes release runs.

  If any of these misbehave, the job fails before publishing, or at worst leaves an
  orphaned tag. CONTRIBUTING.md, "Recovering a failed release", covers that case. A
  mismatched release can't reach lamps.
- **The concurrency group is the only guard against one combination.** If two `main`
  runs ever did overlap (for example if the group were removed later), run B would check
  out before run A tags. Then `tag-unused` passes, `custom_tag` finds `v0.3.1` already
  on A and doesn't move it, and B's binary would be attached to A's release. The versions
  would still match (both `0.3.1`), so **no reinstall loop** results, but the release's
  tag and binary would come from different commits. Keep the `concurrency` block when
  editing `ci.yml`.
- **Test gap: the empty-version message isn't pinned.** Removing the script's explicit
  empty check still fails an empty version (through the format rule), but with the
  generic "not a plain MAJOR.MINOR.PATCH" message instead of the "nothing to release"
  hint. A one-line assertion on the message (for example `grep -q 'nothing to release'`
  on the output for `format release ""`) would close it. This command doesn't change
  source, so it's left as a follow-up for this PR.
  **Closed (2026-12-12)** by the follow-up commit "test: pin the message for an empty
  release version": two `expect_message` cases check for "nothing to release" (release
  and dev). The suite now has 52 cases and all pass. With the empty-check mutation
  applied again, 2 of 52 fail (exit 1), so 7 of 7 mutations are caught.
- **The actions can change under us.** A Dependabot bump of `mathieudutour/github-tag-action`
  or `softprops/action-gh-release` may change outputs. The check steps turn such a change
  into a red job, and CONTRIBUTING.md asks reviewers to recheck release-only actions.

## Recommendation

**Update 2026-12-12: close the bug.** The release path ran on `main` with release v0.3.1
and every check passed (see "Release verification (v0.3.1)"). The original
recommendation follows for the record.

Ready to merge into `develop` (the test-gap follow-up is in). Keep the bug open until the **next release on `main`** completes the
verification:
- In the job log: "Check firmware version", "Check version in firmware image" and
  "Verify release files" print `OK`, and "Create Git Tag" pushes `v<version>`.
- In the release assets: `version.txt` equals the tag without `v`, and
  `tr '\0' '\n' < firmware.bin | grep -xF <version>` matches.

Record the result here or in the release PR, then upgrade the result to **verified** and
mark G6 fixed in the constitution analysis.
