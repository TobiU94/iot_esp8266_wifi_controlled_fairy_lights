# Bug Verification: OtaUpdater installs whenever version.txt differs, not only when it is newer

- **Slug**: ota-version-compare
- **Tested**: 2026-12-12
- **Assessment**: ./assessment.md
- **Fix**: ./fix.md
- **Result**: verified (on-device scope as decided in assessment point A; see Residual Risks)
- **Tested commit**: `1e86366` on `feature/ota-version-compare` (clean detached worktree,
  so only committed code was tested). On-device check on 2026-12-12 with the same code
  (`4d533a4` only adds this report)

## Summary

The bug no longer reproduces. The assessment's host reproduction, run against the fixed
`OtaUpdater`, installs only for the newer release `1.2.4`, and the native tests that pin
the decision pass. Putting the old `!=` rule back makes exactly the 25 rows fail that
failed before the fix. No regressions in the native suite or the firmware builds, and CI
passes. The on-device check required by Principle III passed on 2026-12-12: the debug
build fetched the real `version.txt` through the new 64-byte read, reported it correctly
in `/ota/status`, and then installed the `v0.2.2` release over the air by itself. The
invalid and over-long `version.txt` cases stay covered by native tests only (assessment
point A).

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
| CI | GitHub Actions `test-and-build` on PR #53 | pass | Commit `4d533a4`, 42 s |
| Board upload | `OTA_CHECK_INTERVAL_MS=300000 pio run -e nodemcuv2-debug -t upload` (dev container, USB passthrough, `/dev/ttyUSB1`) | pass | Done by the owner. Interval 300 s instead of 60 s, so `/ota/status` could be checked before the update |
| On-device: debug build state | `GET /build/info`, `GET /ota/config` | pass | `debugBuild` / `0a1b2c_dummy-hash`; `check_interval_ms: 300000` |
| On-device: `/ota/status` against the real `version.txt` | `curl -i http://<lamp>/ota/status`, then `python3 -m json.tool` | pass | `200 OK`, valid JSON, `"available": "0.2.2"`, `"availableValid": true`, `"updateAvailable": true`. Runs the new 64-byte read, the parser and the new JSON on hardware. About 3.9 s (HTTPS fetch on the lamp) |
| On-device OTA cycle (periodic check) | Boot by RESET at 12:31:13.5, no further interaction | pass | Check due after 300 s; reboot into the new image at 12:36:42, eboot copy (`@cp:B0`) until 12:36:50, Wi-Fi up at 12:36:54. Triggered automatically, not by `check-now` |
| On-device: result | `GET /build/info`, `GET /ota/version` | pass | `0.2.2`, commit `7f451b4`, built `2026-09-14T18:41:32`: matches release `v0.2.2` (tag `v0.2.2` = `7f451b4`) |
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

On the device (serial log with `-f time`; Wi-Fi name redacted):

```text
12:31:13.521 > <boot ROM output>                       (RESET pressed)
12:31:14.421 > Connected to <SSID>
12:31:14.424 > IP address: 192.168.178.43
12:31:14.429 > HTTP server started
                                                       (12:32:37 step 3 checks)
12:36:42.289 >  ets Jan  8 2013,rst cause:2, boot mode:(3,6)
12:36:42.307 > @cp:B0                                  (eboot copies the new image)
12:36:50.506 > ld
12:36:54.079 > Connected to <SSID>
12:36:54.087 > HTTP server started
```

`/ota/status` on the debug build, before the update:

```text
HTTP/1.1 200 OK
Content-Type: application/json

{
  "current": "debugBuild",
  "available": "0.2.2",
  "availableValid": true,
  "updateAvailable": true
}
```

After the update, `/build/info`: `{"firmwareVersion": "0.2.2", "gitCommitHash": "7f451b4",
"buildTimestamp": "2026-09-14T18:41:32"}`. `/ota/status` now has the old format without
`availableValid`, as expected for `v0.2.2`.

## Residual Risks

- **Cut-off path not run on hardware.** The normal case of the bounded read is verified
  on the device (a short `version.txt` is read and accepted). The case where the body
  fills the 64-byte buffer, and the core's stream copy has to stop early, has only been
  checked by reading the core source (framework 3.30102.0), by decision A.
- **`/ota/status` with `"available": null`** (invalid `version.txt`) has not been seen on
  a device; only the valid case was. The format is the same template.
- **Invalid and over-long `version.txt` on a lamp:** only native-tested, by decision A.
- **Remaining reinstall loop:** if CI ever publishes a `version.txt` higher than the
  firmware's baked-in version (G6), every lamp reinstalls daily. Tracked in
  `feature_backlog/release_pipeline_version_consistency.md`.
- **The platform isn't pinned** (`platform = espressif8266`, see `TODO`). A newer
  ESP8266 core could change the stream behavior the bounded read relies on, without
  anyone noticing.

## Recommendation

Close the bug once PR #53 is merged. The fix is locked in by native tests that fail
under the old rule, CI passes, and the full OTA cycle passed on a lamp. The invalid and
over-long `version.txt` cases remain native-test evidence only, as decided. The next OTA
safety step is G6 (`feature_backlog/release_pipeline_version_consistency.md`).
