# Bug Verification: OtaUpdater throws away the result of a firmware install

- **Slug**: ota-install-result-discarded
- **Tested**: 2026-12-12
- **Assessment**: ./assessment.md
- **Fix**: ./fix.md
- **Result**: partial. The native reproduction no longer reproduces, and four deliberate
  defects (mutations) of the fix are all caught. The on-device reproduction from the
  assessment was **not** run: no board was attached (`/dev/ttyUSB*` absent). The web
  adapter (`/ota/status`) and the installer adapter (`Esp8266FirmwareInstaller`) are
  therefore **unverified** on hardware (constitution Principle VI).
- **Tested commit**: `442f782` on `feature/ota-install-result-discarded`

## Summary

In native tests, an install attempt's outcome and error text now reach `getUpdateStatus()`
and stay there until the next attempt. All 123 native tests pass, also shuffled, and both
firmware builds and `actionlint` are clean. No regressions were found. What a lamp actually
answers on `/ota/status`, and whether the ESP8266 library's error text arrives as expected,
still needs the on-device check below.

## Checks Performed

| Check | Command / Action | Result | Notes |
|-------|------------------|--------|-------|
| Reproduction, native (post-fix) | `pio test -e native -f test_ota_updater` (L1: `InstallOutcomeTest.IsReportedInStatus/*`) | pass | The assessment's native steps (newer version, installer returns `Failed`, then `getUpdateStatus()`) now report `failed` with the error text. Before the fix these 4 rows plus 14 more failed (recorded in fix.md). |
| Reproduction, on a lamp | Assessment "On a lamp" steps | not-run | No board attached. Procedure below, for the owner. |
| New / updated tests | `pio test -e native` | pass | 123 of 123 (105 before the fix, 18 new), exit 0, no `GMOCK WARNING`. |
| Order independence | `pio test -e native -f test_ota_updater -a "--gtest_shuffle" -a "--gtest_repeat=10"` | pass | 780 of 780, exit 0, no warnings. |
| Mutation M1: discard the outcome again (the bug) | Scratch worktree of `442f782`; `checkForUpdate()` back to `_firmwareInstaller.install(_firmwareUrl);` | caught | 18 failed: all L1-L5 tests. |
| Mutation M2: a failed fetch clears the outcome (breaks D2) | Scratch worktree; `_lastInstall = LastInstall{};` in "Case 0" | caught | 1 failed: `OnlyTheNextInstallAttemptReplacesTheOutcome`. |
| Mutation M3: no length limit (breaks D1) | Scratch worktree; `sanitized = error` without `substr` | caught | 2 failed: `ErrorTextTest/over_max_length_cut`, `long_text_cut`. |
| Mutation M4: outcome reported only if the live query succeeds (breaks D4) | Scratch worktree; copy `_lastInstall` only inside `if (status.querySucceeded)` | caught | 1 failed: `OutcomeIsReportedWhenStatusQueryFails`. |
| Firmware build (release, as CI) | `pio run -e nodemcuv2-release` | pass | No warnings. RAM 33,096 / 81,920 bytes; flash 493,975 bytes. |
| Firmware build (debug) | `OTA_CHECK_INTERVAL_MS=60000 pio run -e nodemcuv2-debug` | pass | No warnings. |
| Workflow lint | `actionlint` | pass | No workflow changes on the branch. |
| `/ota/status` JSON | Host-side fill of the extracted template (during the fix) | pass, indirect | Valid JSON; worst case 320 of 335 bytes. A copy of the template, not the running adapter. |
| Board upload, on-device check, OTA cycle | see below | not-run | No board attached. |

The mutations ran in a temporary git worktree under the session scratchpad; the workspace
source was not modified, and the worktree was removed afterwards.

## Output Excerpts

```text
================ 123 test cases: 123 succeeded in 00:01:07.080 ================
================ 780 test cases: 780 succeeded in 00:00:13.095 ================   (shuffle x10)
M1 exit=1  18 failed, 60 succeeded
M2 exit=1   1 failed, 77 succeeded
M3 exit=1   2 failed, 76 succeeded
M4 exit=1   1 failed, 77 succeeded
nodemcuv2-release  SUCCESS
```

(PlatformIO prints "79 test cases" for the 78 tests of the suite in the mutation runs; the
exit status is what counts, see CLAUDE.md.)

## On-device check (to be run by the owner)

Not run in this session. Expected results are from the code and the ESP8266 core source;
record what actually happens.

1. **Force a failing install (temporary, never commit).** In `include/ota_config.h`, change
   `FIRMWARE_URL` to end in `/download/firmware-missing.bin`. The URL can't be overridden by
   a build flag.
2. **Flash the debug build:** `OTA_CHECK_INTERVAL_MS=60000 pio run -e nodemcuv2-debug -t upload`,
   then `pio device monitor --baud 115200`. Its version `debugBuild` isn't a release, so any
   valid release counts as an update.
3. **Before any check:** within the first minute, `curl -i http://<lamp-ip>/ota/status`.
   Expected: `HTTP/1.1 200`, `Content-Type: application/json`, `"updateAvailable": true`,
   `"lastInstall": { "result": "none", "error": null }`.
4. **Failed install:** `curl -i -X POST http://<lamp-ip>/ota/check-now` (202), wait for
   the Serial line `Update failed: ...`, then `curl -i http://<lamp-ip>/ota/status`.
   Expected: 200 with `"result": "failed"` and the same text as on Serial in `"error"`,
   probably `"File Not Found (404)"` (GitHub redirects the missing asset to a 404). The
   lamp keeps working (`/on`, `/off`).
5. **Repeated attempts:** wait for the periodic check (60 s). A debug build treats every
   valid release as an update, so that check attempts and fails again; `lastInstall` shows
   the same failure. This is **not** a D2 check (a check that installs nothing can't be
   produced with a debug build); D2 is covered by the native test
   `OnlyTheNextInstallAttemptReplacesTheOutcome` and mutation M2 only.
6. **503 with JSON (D4), optional:** cut the router's internet uplink (Wi-Fi stays up), then
   `curl -i http://<lamp-ip>/ota/status`. Expected: `HTTP/1.1 503`, JSON body with
   `"available": null`, `"availableValid": false` and `lastInstall` still `failed`.
7. **Success path of the changed installer:** undo the edit from step 1 (by hand, so the
   file's other line endings stay as they are), flash the debug build again and wait for
   the periodic check. Expected: the lamp installs the latest release (`v0.3.1`), reboots
   (the relay switches off) and `/ota/version` answers `0.3.1`. This proves the changed
   installer adapter still installs; the lamp then runs the release *without* this fix.
8. **Full OTA cycle N to N+1 with this fix inside** can only happen once a release
   contains it. Record it on the release PR (the Safety section requires an on-device check
   there).

Record per step: date, command, HTTP status line and body, Serial excerpt.

## Residual Risks

- **Adapters unverified on hardware:** the `/ota/status` JSON layout, the 503 body, the
  `MAX_CURRENT_LENGTH` guard and the installer's error mapping are not covered by native
  tests (G5). The actual library texts are assumed from the core source (3.1.2), not
  observed.
- **`succeeded` and `noUpdate` are not observable on a lamp** as things stand: success
  reboots before the status can be read, and GitHub doesn't answer 304. Both are covered by
  native tests only.
- **RAM only:** the outcome is lost on every reboot; a lamp switched off nightly may never
  show anything (G4, in `feature_backlog/ota_check_observability.md`).
- **OTA reach:** once merged into `main`, every lamp installs this firmware unattended;
  the success path of the changed installer is only shown by step 7 above, and the full
  cycle only by the next release.

## Recommendation

Hold the bug open until the on-device check above is recorded here, at least steps 1-5
and 7. If they match the expectations, mark this report **verified** and open the PR into
`develop` (draft earlier for CI feedback is fine). If the error text or the reply
differs, record it and rerun `/speckit-bug-assess` with that evidence. The native evidence
alone (red-first record, 123 green, four mutations caught) supports opening a draft PR now.
