# Bug Verification: OtaUpdater installs whenever version.txt differs, not only when it is newer

- **Slug**: ota-version-compare
- **Tested**: 2026-12-12
- **Assessment**: ./assessment.md
- **Fix**: ./fix.md
- **Result**: partial
- **Tested commit**: `1e86366` on `feature/ota-version-compare` (clean detached worktree,
  so only committed code was tested)

## Summary

The bug no longer reproduces. The assessment's host reproduction, run against the fixed
`OtaUpdater`, installs only for the newer release `1.2.4`, and the native tests that pin
the decision pass. Putting the old `!=` rule back makes exactly the 25 rows fail that
failed before the fix. No regressions in the native suite or the firmware builds. The
result is **partial**, not verified, because the adapter changes (G3) and the full OTA
cycle have not run on a lamp. The constitution requires that on-device check before
`main` (Principle III), and until then the adapters count as unverified (Principle VI).

## Checks Performed

| Check | Command / Action | Result | Notes |
|-------|------------------|--------|-------|
| Reproduction (post-fix) | Host program from the assessment (session scratchpad, not committed), rebuilt with `g++ -std=c++17 -Wall -Wextra` against the fixed `OtaUpdater.cpp` and `ReleaseVersion.cpp` | pass | Same 9 inputs as the assessment: only `"1.2.4"` installs; `""`, `"1.2.2"`, `"0.0.1"`, `"garbage"`, HTML, `"v1.2.3"`, `"1.2.3-dev.7"` no longer install or report an update |
| Tests detect the bug | Old rule reinserted (`return availableVersion != _buildInfo.firmwareVersion;` at the top of `isUpdate()`) in the disposable worktree only, then `pio test -e native -f test_ota_updater` | pass (tests fail as intended) | Exit 1, 25 rows fail: the 20 older/invalid decision rows, `debug_build_keeps_on_invalid`, and the 4 older/invalid status rows. Same set as the red run in fix.md. Worktree removed afterwards |
| New / updated tests | `pio test -e native -f test_ota_updater -f test_release_version -a "--gtest_filter=*UpdateDecisionTest*:*RunningVersionTest*:*UpdateStatusTest*:*ReleaseVersion*"` | pass | Exit 0, 81 test cases |
| Regression suite | `pio test -e native` | pass | Exit 0, 105 test cases (3 suites), no `GMOCK WARNING` |
| Test order independence | `pio test -e native -a "--gtest_shuffle" -a "--gtest_repeat=10"` | pass | Exit 0, 1050 test cases |
| Firmware build (as CI) | `pio run -e nodemcuv2-release` | pass | No compiler warnings. RAM 32,704 B, flash 492,183 B (47.1%); +124 B / +244 B compared with `develop` (fix.md) |
| Debug firmware build | `OTA_CHECK_INTERVAL_MS=60000 pio run -e nodemcuv2-debug` | pass | No compiler warnings |
| Lint | `actionlint` | pass | Exit 0. No workflow changed; run because CI runs it |
| CI | GitHub Actions `test-and-build` | not-run | CI runs only on pull requests; no PR exists yet |
| Board upload | `pio run -e nodemcuv2-debug -t upload` | not-run | Needs the lamp on USB; not done in this session |
| On-device OTA cycle | Debug build with `OTA_CHECK_INTERVAL_MS=60000` installs the current release by OTA; `GET /ota/status` shows `"availableValid": true` | not-run | Required before `main` (Principle III). Scope fixed by owner decision A |
| On-device invalid `version.txt`, 64-byte cut-off, `/ota/status` buffer | — | skipped | By owner decision A: no way to serve a test `version.txt` to a lamp without reaching the whole fleet; native tests of the core rule are the only evidence |

## Output Excerpts

Reproduction after the fix:

```text
current=1.2.3 version.txt="1.2.4"                                       install()=1 updateAvailable=1
current=1.2.3 version.txt="1.2.3"                                       install()=0 updateAvailable=0
current=1.2.3 version.txt=""                                            install()=0 updateAvailable=0
current=1.2.3 version.txt="1.2.2"                                       install()=0 updateAvailable=0
current=1.2.3 version.txt="0.0.1"                                       install()=0 updateAvailable=0
current=1.2.3 version.txt="garbage"                                     install()=0 updateAvailable=0
current=1.2.3 version.txt="<!DOCTYPE html><html>captive portal</html>"  install()=0 updateAvailable=0
current=1.2.3 version.txt="v1.2.3"                                      install()=0 updateAvailable=0
current=1.2.3 version.txt="1.2.3-dev.7"                                 install()=0 updateAvailable=0
```

Native suite and shuffled run:

```text
native         test_release_version   PASSED    00:00:06.129
native         test_ota_updater       PASSED    00:00:04.595
native         test_relay_controller  PASSED    00:00:02.462
================ 105 test cases: 105 succeeded in 00:00:13.186 ================
=============== 1050 test cases: 1050 succeeded in 00:00:02.009 ===============
```

Old rule reinserted (excerpt of the 25 failures):

```text
UpdateDecisionTest.InstallsOnlyForNewerRelease/older_patch_no_install
UpdateDecisionTest.InstallsOnlyForNewerRelease/empty_no_install
UpdateDecisionTest.InstallsOnlyForNewerRelease/prerelease_no_install
RunningVersionTest.NonReleaseFirmwareIsReplacedOnlyByValidRelease/debug_build_keeps_on_invalid
UpdateStatusTest.ReportsAllFieldsWithoutInstalling/garbage_version
```

## Residual Risks

- **Adapters unverified on hardware.** The bounded read in `Esp8266VersionSource` relies
  on the ESP8266 core's stream copy stopping when the `Print` target is full and can't
  time out. I confirmed that by reading the core source (framework 3.30102.0), not by
  running it. A mistake there would show as lamps rejecting every `version.txt`, which
  means lamps stop updating. The on-device OTA cycle is the check that rules this out
  for a normal `version.txt`.
- **`/ota/status` JSON not checked at runtime.** The new format, `null` and
  `availableValid`, is only compiled. A wrong format would break clients, not the
  update path. Calling `GET /ota/status` during the on-device check covers the valid
  case.
- **Invalid and over-long `version.txt` on a lamp:** only native-tested, by decision A.
- **Remaining reinstall loop:** if CI ever publishes a `version.txt` higher than the
  firmware's baked-in version (G6), every lamp reinstalls daily. Tracked in
  `feature_backlog/release_pipeline_version_consistency.md`.
- **The platform isn't pinned** (`platform = espressif8266`, see `TODO`). A newer
  ESP8266 core could change the stream behavior the bounded read relies on, without
  anyone noticing.

## Recommendation

Hold before `main`, but the change is ready for a draft PR into `develop`. The bug is
fixed in the core logic and locked in by tests that fail under the old rule, with no
regressions. Before this reaches `main`, do the on-device check (flash the debug build,
watch the OTA update to the current release, call `GET /ota/status`), record it in the
PR evidence, and update this report's result to `verified` for the checked scope. The
invalid cases and the G3 changes stay unverified on hardware, as decided.
