# Bug Assessment: CI can publish a release whose version.txt differs from the firmware's version

- **Slug**: release-version-mismatch
- **Created**: 2026-12-12
- **Source**: pasted text (user request), referencing finding **G6** in
  `feature_backlog/repo_constitution_analysis_2026-12-12.md`, the backlog note
  `feature_backlog/release_pipeline_version_consistency.md` and the `TODO` entry
  "NEXT OTA safety step, G6". No URL was supplied.
- **Verdict**: valid. It is grounded in the workflow and in the source of the two
  third-party actions. It has **not** been observed in a real release: v0.3.0 is
  consistent (see Reproduction).
- **Severity**: medium. It is unlikely, but when it happens every lamp reboots once a day.
  See "Severity rationale".
- **Branch**: `feature/ci-release-version-check` (from `develop` at `1a1c5e7`)
- **Scope** (owner decisions, see "Decisions"): CI-only fix + `docs:` commits; no firmware
  change; firmware note goes to the backlog item.

## Report (verbatim or summarized)

User request:

> please pick up the finding G6 an agent found in a previous session. Get back to me with
> an assessment please.

Finding G6 (constitution analysis, rated MEDIUM, category "Gap (CI)"):

> The version baked into the firmware comes from a dry run of the tag action, and
> `version.txt` comes from a second, real run. Nothing checks that the two match. If they
> ever differ, every lamp sees a mismatch at each check and reinstalls the same firmware
> forever. [...] Recommendation: Fail the release step if the two versions differ.

`TODO`:

> NEXT OTA safety step, G6: CI must check that version.txt matches the firmware's
> baked-in version before publishing a release (only a *higher* version.txt still causes
> a daily reinstall loop)

The backlog note lists the suspected divergence paths as "to verify, not observed". This
assessment verifies them against the actions' source (pinned majors `v7` and `v3`).

## Symptom

A release on `main` can carry a `firmware.bin` that reports one version and a
`version.txt` that announces another. If `version.txt` is higher, or the firmware's
version doesn't parse, every lamp installs the release, still sees an "update", and
installs it again at every check (every 24 h). Each install reboots the lamp and switches
the relay off. **Expected:** every published release has `version.txt` equal to the
version compiled into its `firmware.bin`, and that version is a plain `X.Y.Z`.

## Reproduction

Not reproduced end to end: the release steps run only on a push to `main` and can't be
run from a PR (CLAUDE.md: don't widen that condition). Evidence gathered instead:

1. **The current release is consistent.** In run `48978153915` (push to `main`, release
   v0.3.0) the log shows `Calculated Version: 0.3.0` and `echo "0.3.0" > version.txt`. The
   release asset `version.txt` is `0.3.0\n`, and `strings firmware.bin` contains `0.3.0`.
2. **The window between the two runs.** In the same run, "Calculate SemVer Version"
   ended at 13:10:31 and "Create Git Tag" started at 13:11:24, a window of about **55 s**
   with a warm PlatformIO cache. It is longer on a cache miss.
3. **Path A, two pushes to `main` in the window** (derived from `ci.yml` and the action's
   `src/action.ts@v7`):
   1. `ci.yml` has no `concurrency:`, so two push runs on `main` can overlap.
   2. Runs A and B both dry-run against the latest tag `v0.3.0` and both bake `0.3.1`
      into their firmware.
   3. Run A's real run pushes `v0.3.1` on commit A.
   4. Run B's real run reads the tags again from the API. The latest stable tag is now
      `v0.3.1`, and the commits A..B aren't empty, so it calculates **`0.3.2`**. It pushes
      `v0.3.2` and writes `version.txt = 0.3.2` beside firmware that reports `0.3.1`.
   5. Release v0.3.2 becomes "latest". Lamps install it, report `0.3.1`, see `0.3.2` as
      newer, and reinstall daily.
4. **Path B, no eligible commits:** a re-run of a `main` job after its tag was pushed, or
   only `[no-release]`/`[skip-release]` commits since the last tag.
   1. The action logs "No eligible commits. Skipping version creation." and returns
      **before setting any output** (`action.ts`, the `if (!commits.length && !force)`
      branch).
   2. `FIRMWARE_VERSION` becomes empty on `main`, and the firmware is built with
      `-D FIRMWARE_VERSION=""`.
   3. The real run also returns without outputs, so `version.txt` is written as a bare
      newline.
   4. "Publish firmware to Github Releases" gets an empty `tag_name`. On a branch ref,
      `softprops/action-gh-release@v3` throws "GitHub Releases requires a tag"
      (`src/run.ts:10`), so **no release is published**. The job fails late, after
      building a firmware with an empty version, and gives no clear reason.
5. **Re-running a partly failed release doesn't work.** If the tag was pushed but
   publishing failed (for example an upload error), a re-run hits Path B: nothing is
   published and nothing explains why. There is no documented recovery.

## Suspected Code Paths

- `.github/workflows/ci.yml`, step "Calculate SemVer Version" (`tag_version`, dry run):
  the source of `FIRMWARE_VERSION`. Its outputs aren't checked for being empty or well
  formed.
- `.github/workflows/ci.yml`, step "Set Firmware Version env": appends `-dev.N` outside
  `main` and doesn't validate anything.
- `.github/workflows/ci.yml`, step "Create Git Tag" (`create_tag`): a **second,
  independent** calculation of the version, the root of Path A.
- `.github/workflows/ci.yml`, step "Create version file":
  `echo "${{ steps.create_tag.outputs.new_version }}" > version.txt`. Uses the second
  calculation and doesn't check it.
- `.github/workflows/ci.yml`, top level: no `concurrency:` for pushes to `main`.
- `platformio.ini:33`: `-D FIRMWARE_VERSION=\"${sysenv.FIRMWARE_VERSION}\"`. An empty
  variable compiles silently.
- `lib/OtaUpdater/OtaUpdater.cpp:90-107` (`isUpdate`): **correct, not to be changed
  here**. It explains the impact: a higher valid `version.txt` is "newer", and a running
  version that doesn't parse makes *any* valid release an update. Both lead to a loop
  that only CI can prevent.

## Root Cause Hypothesis

The release version is calculated **twice**, about a minute apart, by two runs of
`mathieudutour/github-tag-action@v7`. Each reads the tags live from the GitHub API, and
nothing compares their results or checks that either is a non-empty, well-formed `X.Y.Z`.
The firmware gets the first result and `version.txt` and the tag get the second, so any
tag change in between (Path A), or an empty result (Path B), produces an inconsistent or
broken release. Confidence: **high** for the mechanism, which comes from the actions'
source. **Medium** for Path A happening in practice: it needs two merges into `main`
about a minute apart.

## Severity rationale

- **Impact if it happens:** every lamp reboots once a day, so the lamps switch off once a
  day, and OTA traffic repeats daily.
- **Recoverable without USB:** yes. The next correct release (a higher, matching version)
  ends the loop. This keeps it from being high or critical.
- **Likelihood:** low today. Path A needs overlapping pushes to `main`, which can happen
  for example with a release PR followed quickly by a hotfix PR. Path B fails before
  publishing and only costs a red job and a confusing recovery.
- **Detection:** nothing in CI flags it. In the field it shows only as `/ota/status`
  reporting `updateAvailable: true` right after an install.

## Additional findings (outside G6's wording)

1. **The second loop case.** A release firmware whose version doesn't parse, together
   with a valid `version.txt`, loops as well, not only a "higher" `version.txt` as `TODO`
   and the backlog note say. Validating `FIRMWARE_VERSION` on `main` in CI covers this
   case on the CI side.
2. **The documented dev version format is wrong.** The README (line 43) says that
   non-`main` builds are `X.Y.Z-dev.<run_number>` (for example `0.1.1-dev.42`). The
   action's preview mode inserts the short SHA first: runs `48977870823` and
   `48977876271` produced `0.3.0-1a1c5e7-dev.141` and `0.3.0-b799f04-dev.142`. The
   format check has to accept the real form `X.Y.Z-<sha7>-dev.N`. (The firmware rightly
   treats both forms as "not a release".)

## Proposed Remediation

**Preferred: calculate once, prevent overlaps, validate early, check before
publishing.**

1. **Use one version everywhere.** "Create Git Tag" passes
   `custom_tag: ${{ steps.tag_version.outputs.new_version }}`. The action still builds
   `new_tag` as `tag_prefix + custom_tag` (`v0.3.1`) and still generates the changelog
   from the commits since the previous tag (`action.ts@v7`, lines 134 and 208-213).
   "Create version file" writes `FIRMWARE_VERSION`, not a second output. This removes
   Path A by construction.
2. **No overlapping releases.** Add a `concurrency:` group so that pushes to `main` run
   one after another, with `cancel-in-progress: false`. Run B then dry-runs only after
   run A has tagged.
   - With `custom_tag` but without serializing, run B would find `v0.3.1` already on
     commit A. The action skips the push, and the release step would then attach B's
     binary to A's tag.
   - GitHub keeps only one *pending* run per group, so a third quick push replaces the
     waiting one. That is acceptable, because the later commit contains the earlier one.
3. **Validate early, on every run** (new script `scripts/check-release-version.sh`, run
   right after "Set Firmware Version env", before the tests and the build):
   - On a push to `main`, `FIRMWARE_VERSION` must be a plain release version
     `^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$`, at most 32 characters,
     each part ≤ 4294967295. That's the same rule as the firmware's
     `ReleaseVersion::parse` (`lib/OtaUpdater/ReleaseVersion.cpp`). `v<version>` must not
     already exist as a tag on another commit.
   - On any other run it must match `X.Y.Z-[0-9a-f]{7}-dev.[0-9]+`.
   - Empty fails with a clear message (Path B: "no eligible commits since the last tag;
     nothing to release").

   Because the check also runs on PRs, its non-release branch is exercised before it
   reaches `main`.
4. **Final check before publishing** (the same script, in a "verify" mode, after "Create
   version file", on `main` only):
   - `version.txt` must be exactly `FIRMWARE_VERSION`.
   - `create_tag`'s `new_tag` must be `v` + `FIRMWARE_VERSION`.
   - `firmware.bin` must contain `FIRMWARE_VERSION` (`grep -aF`).

   Any difference fails before "Publish firmware to Github Releases".

**Alternatives**:
- **Compare and fail only** (the backlog note's option 2): keep both calculations and
  fail when they differ. It's smaller, but in Path A the tag is already pushed when it
  fails, which leaves a tag without a release that has to be cleaned up by hand. It
  detects the problem instead of preventing it. Rejected as the primary fix, but step 4
  keeps the check as a second safety net.
- **Tag with `git` directly instead of the action's real run** (`git tag` + `git push`
  with the dry-run version): fully under our control, but we lose the action's existing-tag
  handling and its changelog output, which the release body uses. Not worth it.

**Files likely to change**:
- `.github/workflows/ci.yml`: `concurrency:`, `custom_tag`, `version.txt` from
  `FIRMWARE_VERSION`, two script steps, and a step that runs the script tests.
- `scripts/check-release-version.sh` (new, POSIX `sh`, shellcheck-clean, executable:
  `chmod +x` and `git add --chmod=+x`).
- `scripts/test-check-release-version.sh` (new: table-driven cases, exit status
  non-zero on any failure).
- `README.md`: the dev version format (line 43). Optionally a sentence on the release
  checks.
- `CONTRIBUTING.md`: how to recover from a partly failed release (tag pushed, no
  release). A re-run doesn't help (Path B). Delete the tag, then re-run, or publish by
  hand.

**Tests to add or update** (test-first: the test script is written and fails
before `check-release-version.sh` exists):
- Release mode accepts `0.3.1` and `10.20.30`, and rejects `""`, `v0.3.1`, `0.3`,
  `01.2.3`, `0.3.1-dev.5`, `0.3.1+abc`, a value with a trailing space or newline, 33+
  characters, and a part above `4294967295`.
- Dev mode accepts `0.3.0-1a1c5e7-dev.141`, and rejects `""`, `0.3.0-dev.141` (the
  outdated documented form, to decide: see Open Questions), and `0.3.0-1a1c5e7`.
- Verify mode: a matching `version.txt`, tag and binary pass. A differing `version.txt`
  (higher, lower or empty), a tag without `v` or with a different version, and a binary
  without the string all fail.
- `pio test -e native` doesn't apply: no firmware or core logic changes. That reason is
  recorded here, as Principle VI requires when native tests don't apply. The native
  suite still runs unchanged in CI.

## Risks & Considerations

- **The real release path stays unproven until the next merge into `main`.** The PR has
  to say so (CLAUDE.md evidence rules). Verify the next release afterwards: the job log,
  then `version.txt` against `strings firmware.bin` on the release assets.
- **Third-party contract.** `custom_tag`, `new_tag`, `new_version` and `changelog` are
  checked against `action.yml` and `src/action.ts` at tag `v7` (commit `83c71bb`).
  actionlint doesn't check them. A Dependabot bump of either action has to repeat this
  check (CONTRIBUTING.md already says so). The verify step turns an output change that
  goes unnoticed into a red job instead of a bad release.
- **`custom_tag` and an existing tag.** If `v<version>` already exists (for example a
  re-run after a successful tag), the action doesn't move it (no `force_update`). The
  early check in step 3 fails first, with a message, so this never reaches the release
  step.
- **Concurrency side effect.** A pending run on `main` can be replaced by a newer one, so
  not every merge commit gets its own release. That is acceptable and should be noted in
  CONTRIBUTING.md. PR and `develop` runs are not grouped (Decision 2).
- **Permissions.** No change: `contents: write` stays, and nothing new needs a token.
- **Path B is now a deliberate failure.** A `main` push with nothing to release fails
  early with a clear message. If an empty release push should instead *skip* publishing
  with a green job, that's a design decision (see Open Questions).
- **No firmware change.** That means no on-device check is needed for this PR.
  CONTRIBUTING's on-device check for releases still applies to the next `develop` →
  `main` PR as usual.

## Decisions (owner, 2026-12-12)

All open questions were answered by the owner, following the recommendations below.

1. **Remediation shape: the full fix.** Calculate once (`custom_tag`), serialize `main`,
   validate early, verify before publishing. *Why:* compare-and-fail only notices the
   mismatch after the tag is pushed, which leaves a tag without a release. The full fix
   prevents the mismatch at little extra cost. The final verify stays as a safety net
   for changes in third-party outputs (for example after a Dependabot bump).
2. **Concurrency: only pushes to `main` are serialized.** For example
   `group: ${{ github.ref == 'refs/heads/main' && 'release-main' || github.run_id }}`
   with `cancel-in-progress: false`. Every other run gets its own group, so PR and
   `develop` runs behave as before. *Why:* the change stays small and unbundled
   (constitution, Development Workflow). Cancelling outdated PR runs, if wanted, is a
   separate `ci:` PR.
3. **"Nothing to release" on `main`: the job fails**, early and with a clear message that
   points to the recovery steps. *Why:* every push to `main` comes from a release or
   hotfix PR, so no eligible commits means a re-run or a mistake. A green job without a
   release would hide that the lamps never got it (Principle II: explicit failure).
4. **Firmware side of the second loop case: no firmware change.** Instead, a note in
   `feature_backlog/release_pipeline_version_consistency.md`. *Why:* "a running version
   that doesn't parse installs any valid release" is intended (README, "a lamp running
   something that is not a release ... installs the current release") and is the
   recovery path for debug, local and dev builds. The loop needs a *release* with an
   unparseable version, which the CI validation now prevents.
5. **Documentation goes into this PR, as separate `docs:` commits:**
   - README: the real dev version format `X.Y.Z-<sha7>-dev.N`, which the new check
     enforces.
   - CONTRIBUTING.md: how to recover from a partly failed release (delete the orphaned
     tag, then re-run), and that a pending `main` run can be replaced by a newer one.

   *Why:* the docs have to agree with the checks from the moment the checks exist.
