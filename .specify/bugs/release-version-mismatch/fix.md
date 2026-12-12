# Bug Fix: CI can publish a release whose version.txt differs from the firmware's version

- **Slug**: release-version-mismatch
- **Fixed**: 2026-12-12
- **Assessment**: ./assessment.md
- **Status**: applied (locally verified; the release path itself is only exercised by the
  next push to `main`, see Local Verification)
- **Branch**: `feature/ci-release-version-check`

## Summary

The release version is now calculated **once**, by the dry run, and used for the
firmware, the tag (`custom_tag`) and `version.txt`. Pushes to `main` are serialized. A
new script, `scripts/check-release-version.sh`, stops the job when the version is empty
or malformed, when its tag already exists, when `firmware.bin` doesn't contain it, or
when `version.txt` or the tag differ from it. Each of these checks runs before anything
lamps can see is published.

## Changes

| File | Change | Notes |
|------|--------|-------|
| `scripts/test-check-release-version.sh` | added (executable) | 50 table-driven cases, POSIX `sh`, no framework. Written and committed first, and failed while the check script didn't exist. |
| `scripts/check-release-version.sh` | added (executable) | Modes `format release\|dev`, `tag-unused`, `in-binary`, `release-files`. Exit status 0 = pass, 1 = check failed, 2 = usage error. |
| `.github/workflows/ci.yml` | modified | A `concurrency` group for pushes to `main` only, and the `IS_RELEASE` env. Steps "Test release version checks", "Check firmware version" (before the build), "Check version in firmware image" (after the build, every run) and "Verify release files" (before publishing, `main` only). "Create Git Tag" uses `custom_tag`, and `version.txt` is written from `FIRMWARE_VERSION`. |
| `README.md` | modified | The real dev version form `X.Y.Z-<sha7>-dev.N` (also for `develop` pushes), and a sentence about the release checks. |
| `CONTRIBUTING.md` | modified | The script tests in "These are the checks CI runs", a paragraph on the release checks and concurrency, and a new "Recovering a failed release" section. |
| `feature_backlog/release_pipeline_version_consistency.md` | modified (untracked, owner's file, not committed) | The decision-4 note, written during the assessment at the owner's request. |

Commits (on top of `develop` at `1a1c5e7`):

1. `87fa67a test: add cases for the release version checks`
2. `5062817 ci: add release version check script`
3. `a924b07 ci: calculate the release version once and check it before publishing`
4. `72e71ed docs: describe the real dev version format and the release checks`
5. `5b1fa86 docs: document the release checks and how to recover a failed release`

Only these files were staged. The CRLF-only changes under `lib/`, `src/` and `include/`
were left out.

## Diff Highlights

```yaml
concurrency:
  group: ${{ github.ref == 'refs/heads/main' && github.event_name == 'push' && 'release-main' || format('run-{0}', github.run_id) }}
  cancel-in-progress: false
```

```yaml
      - name: Create Git Tag
        ...
        with:
          github_token: ${{ secrets.GITHUB_TOKEN }}
          custom_tag: ${{ env.FIRMWARE_VERSION }}

      - name: Create version file
        run: printf '%s\n' "$FIRMWARE_VERSION" > version.txt

      - name: Verify release files
        env:
          NEW_TAG: ${{ steps.create_tag.outputs.new_tag }}
        run: sh scripts/check-release-version.sh release-files "$FIRMWARE_VERSION" version.txt "$NEW_TAG"
```

```sh
# in-binary: split at NUL bytes, match the whole string (0.3.1 must not match 10.3.1)
tr '\000' '\n' <"$binary" | LC_ALL=C grep -aqxF -- "$version"
```

## Tests Added or Updated

`scripts/test-check-release-version.sh`, grouped by mode:

- **`format release`:** accepts `0.3.1`, `0.0.0`, `10.20.30`, a `uint32` maximum part,
  and exactly 32 characters. Rejects empty (Path B), `v` prefix, 2 or 4 parts, leading
  zeros, pre-release, build metadata, trailing space or newline, empty part, a part
  above `uint32`, 11 digits, and the dev form.
- **`format dev`:** accepts `0.3.0-1a1c5e7-dev.141`. Rejects empty, `-dev.141` without a
  base (Path B outside `main`), the old documented `0.3.0-dev.141`, a missing run
  number, a short or uppercase SHA, a leading zero, a plain release, and an unknown kind.
- **`tag-unused`:** in a scratch git repository. An unused tag passes, an existing
  `v0.3.0` fails.
- **`in-binary`:** a NUL-terminated match passes. Only a longer string (`10.3.1`), another
  version, a missing file, or an empty version fail.
- **`release-files`:** a match passes. A `version.txt` that is higher (the reinstall
  loop), lower, empty, lacks its newline, has an extra line or is missing fails. A tag
  without `v`, for another version, or empty (no action output) fails.
- **Usage errors:** no arguments, an unknown mode, a missing version.

No native test applies: no firmware or core logic changed (recorded in the assessment,
Principle VI). The native suite was run anyway.

## Local Verification

- **Test-first:** `sh scripts/test-check-release-version.sh` exited **1** before the check
  script existed: the 9 "pass" cases failed. Now it prints `All 50 cases passed` and
  exits 0, under both `sh` (dash) and `bash`.
- **Lint:** `shellcheck scripts/*.sh` is clean, and `actionlint` is clean.
- **Native tests:** `pio test -e native` reports `105 test cases: 105 succeeded`,
  exit 0.
- **Firmware build:**
  `FIRMWARE_VERSION=0.3.0-641d38c-dev.999 ... pio run -e nodemcuv2-release` succeeded.
  `in-binary` found the version in the fresh `firmware.bin`.
- **Real release binary:** `in-binary 0.3.0` passes on the published v0.3.0
  `firmware.bin`. The NUL-split search finds exactly one `0.3.0` and no `0.3.1`.
- **Release-path simulation** against this repository's real tags: `format release 0.3.1`
  passes, `tag-unused 0.3.1` passes, `tag-unused 0.3.0` fails with the "already exists"
  message, and `release-files 0.3.1 version.txt v0.3.1` passes.
- **Not run:**
  - The tag, verify and publish steps in GitHub Actions: they run only on a push to
    `main`.
  - `concurrency` and `custom_tag` behavior on GitHub: checked against the action's
    source at `v7` (`83c71bb`) only.
  - No board upload or on-device check was done, because no firmware changed.

## Deviations from Assessment

1. **The final verify is split in two.** The assessment had one verify mode before
   publishing, covering `version.txt`, the tag and the binary. The binary check
   (`in-binary`) now runs right after the build **on every run**, so PRs exercise it
   with the dev version and a `main` run fails before tagging. `release-files` (the
   `version.txt` and the tag) still runs on `main` just before publishing.
2. **The 32-character limit can't be exceeded on its own.** Three parts of at most 10
   digits plus two dots are at most 32 characters, so the assessment's "33+ characters"
   case is caught by the per-part rule. The test became a boundary case: exactly 32
   characters passes. The script keeps the explicit length check, to mirror the
   firmware.
3. **Added: a workflow-level `IS_RELEASE` env**, used by the new "Check firmware
   version" step. The existing `if:` conditions were left unchanged, to keep the diff
   small.
4. **Removed `default_bump: patch` from "Create Git Tag".** It has no effect together
   with `custom_tag`. The dry run keeps it.
5. **Bug found during the fix, fixed before committing:** `check_release_core` assigned
   the shared `version` variable (POSIX sh has no `local`), so a passing dev check
   printed `OK: dev version 0.3.0`. The result was right, the message wasn't. It now uses
   its own variable name.

## Follow-ups

- **Verify the next real release** (the next `develop` → `main` merge, the first real
  run of these steps):
  - In the job log: "Check firmware version", "Check version in firmware image" and
    "Verify release files" print `OK`.
  - "Create Git Tag" pushes `v<version>`.
  - The release assets: `version.txt` equals the tag without `v`, and
    `tr '\0' '\n' < firmware.bin | grep -xF <version>` matches.

  Record this in `test.md` or the release PR.
- **Done when** (backlog note): met by construction for Path A, and by an early failure
  for Path B. The PR-run part is exercised by the draft PR's CI run.
- **Optional cleanups, not done here:**
  - Use `IS_RELEASE` in the existing `if:` conditions.
  - Add `actionlint` to CONTRIBUTING's "These are the checks CI runs" list (it was
    already missing before this change).
- **Owner's files:** the constitution analysis still says "Release C1/G3 to `main` soon",
  but v0.3.0 contains them. G6 can be marked fixed there once this is merged.
