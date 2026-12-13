# Bug Verification: OtaUpdater throws away the result of a firmware install

- **Slug**: ota-install-result-discarded
- **Tested**: 2026-12-12 (native), 2026-12-13 (on a lamp; release `v0.4.0` on a lamp)
- **Assessment**: ./assessment.md
- **Fix**: ./fix.md
- **Result**: verified. The bug reproduces on the unfixed firmware (`v0.3.0`) and no longer
  with the fix, both natively and on a lamp. A forced install failure shows up in
  `/ota/status` with the library's error text, and the changed installer still installs a
  release. After the release, a lamp updated by OTA from `v0.3.1` to `v0.4.0`, the release
  build with this fix inside, and reports `lastInstall` correctly (step 8). Not run on the
  lamp: the 503 reply with JSON body (step 6, skipped by the owner; covered natively).
- **Status**: closed. Released in `v0.4.0` (release PR #62, merge commit `84376f0`).
- **Tested commit**: `442f782` (native checks and mutations); firmware flashed from
  `68e9b10` (docs-only commits on top of `442f782`)

## Summary

In native tests, an install attempt's outcome and error text reach `getUpdateStatus()` and
stay there until the next attempt; all 123 native tests pass, also shuffled, four
mutations of the fix are caught, and both firmware builds and `actionlint` are clean. On a
NodeMCU lamp, the unfixed `v0.3.0` showed no trace of install attempts, while the fixed
debug build reported `none` before any check and `failed` / `"File Not Found (404)"` after
a forced failure, matching the Serial log, and then installed release `v0.3.1` over the air.
No regressions were found.

## Checks Performed

| Check | Command / Action | Result | Notes |
|-------|------------------|--------|-------|
| Reproduction, native (post-fix) | `pio test -e native -f test_ota_updater` (L1: `InstallOutcomeTest.IsReportedInStatus/*`) | pass | The assessment's native steps (newer version, installer returns `Failed`, then `getUpdateStatus()`) now report `failed` with the error text. Before the fix these 4 rows plus 14 more failed (recorded in fix.md). |
| Reproduction, on a lamp, before the fix | `curl -i /ota/status` on the lamp's `v0.3.0` | reproduced | 200 with only `current`, `available`, `availableValid`, `updateAvailable`: nothing can show an install attempt. |
| Reproduction, on a lamp, after the fix | Steps 1-5 below (debug build, forced 404) | pass | `none` before any check; `failed` with `"File Not Found (404)"` after a manual and a periodic check, the same text as on Serial. |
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
| Board upload | `pio run -e nodemcuv2-debug -t upload --upload-port /dev/ttyUSB1` (twice) | pass | "Hash of data verified." both times. |
| 503 with JSON body on a lamp (step 6) | cut the router's internet | skipped | Owner decision; covered by native test L4 and mutation M4. |
| Success path of the changed installer (step 7) | debug build with the real URL, periodic check | pass | Installed release `v0.3.1` (commit `11a8b51`) by itself and rebooted. |
| Full OTA cycle with this fix inside (step 8) | lamp on `v0.3.1` updates to release `v0.4.0` | pass | `/build/info`: `0.4.0`, `84376f0`, built `2026-12-13T01:29:21`; `/ota/status`: `200`, `updateAvailable: false`, `lastInstall` `none`. |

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

## On-device check (2026-12-13)

Run by Claude from the dev container with the owner's board attached (NodeMCU v2, CH340 on
`/dev/ttyUSB1`, Wi-Fi from the WiFiManager portal kept in flash; lamp at `192.168.178.43`).
Serial output was logged by a small pyserial script with timestamps; the board was reset
through RTS so the boot time is known. The relay was switched by `/off` and `/on` once.

0. **Before the fix, on the lamp's existing firmware** (`/build/info`: `0.3.0`, commit
   `4ae3077`): `GET /ota/status` → `200`,
   `{"current": "0.3.0", "available": "0.3.1", "availableValid": true, "updateAvailable": true}`.
   No field for an install attempt: the original symptom.
1. **Forced failure:** `FIRMWARE_URL` in `include/ota_config.h` temporarily changed to end
   in `/download/firmware-missing.bin` (one line, CRLF endings kept, original saved and
   restored byte for byte afterwards; never committed).
2. **Flashed** the debug build (`OTA_CHECK_INTERVAL_MS=120000`): "Hash of data verified."
   A first run already logged `Update failed: File Not Found (404)` at each periodic check
   (01:06:05, 01:08:03, 01:10:02), but its status query came too late for step 3, so the
   board was reset and steps 3-5 repeated.
3. **Before any check** (boot 01:10:26, query 01:10:26): `HTTP/1.1 200 OK`,
   `Content-Type: application/json`:
   ```json
   {"current": "debugBuild", "available": "0.3.1", "availableValid": true,
    "updateAvailable": true, "lastInstall": {"result": "none", "error": null}}
   ```
4. **Manual check:** `POST /ota/check-now` at 01:10:40 → `202 Accepted`,
   "Manual OTA update check started". Serial at 01:10:49:
   `Update failed: File Not Found (404)`. `GET /ota/status` (answered at 01:10:52, after
   the install attempt finished) → `200`:
   ```json
   {"current": "debugBuild", "available": "0.3.1", "availableValid": true,
    "updateAvailable": true, "lastInstall": {"result": "failed", "error": "File Not Found (404)"}}
   ```
   The error text matches Serial and the ESP8266 core source. `/off` → "LIGHTS OFF",
   `/on` → "LIGHTS ON": the lamp keeps working after a failed install.
5. **Periodic check** (2 min after boot): Serial at 01:12:31
   `Update failed: File Not Found (404)`; `GET /ota/status` at 01:12:32 → `200`, same
   `lastInstall` (`failed`, `"File Not Found (404)"`). As noted before, a debug build
   attempts an install at every check, so this is not a D2 check; D2 stays covered by the
   native test `OnlyTheNextInstallAttemptReplacesTheOutcome` and mutation M2.
6. **503 with JSON body:** skipped (owner decision). Covered by native test L4 and
   mutation M4; the adapter's 503 branch is unverified on hardware.
7. **Success path:** `ota_config.h` restored (`cmp` identical to the saved original), debug
   build flashed again (`OTA_CHECK_INTERVAL_MS=60000`, hash verified), reset at 01:16:14,
   boot 01:16:17. The periodic check downloaded and installed the release: reboot at
   01:17:45 (`rst cause:2`), image copy by the bootloader (`@cp:B0`), Wi-Fi back at
   01:17:57. Afterwards `GET /ota/version` → `0.3.1`; `GET /build/info` →
   `{"firmwareVersion": "0.3.1", "gitCommitHash": "11a8b51", "buildTimestamp": "2026-12-12T22:12:01"}`,
   matching tag `v0.3.1` (commit `11a8b51`). `/ota/status` → `200` without `lastInstall`,
   as expected for a release without the fix. The Serial line "Update OK - rebooting..."
   didn't appear: the ESP8266 library reboots inside `update()` before returning (as
   stated in the assessment), so the adapter never sees `Succeeded`.
8. **Full OTA cycle N to N+1 with this fix inside** (after release PR #62): see "Release
   check (2026-12-13)" below.

## Release check (2026-12-13)

- **Release run** [49051324325](https://github.com/TobiU94/iot_esp8266_wifi_controlled_fairy_lights/actions/runs/49051324325)
  (push to `main`, merge commit `84376f0` of #62): "Calculated Version: 0.4.0" at
  01:29:21; `OK: release version 0.4.0`, `OK: tag v0.4.0 is unused`,
  `OK: ... firmware.bin contains version 0.4.0`,
  `OK: version.txt and tag v0.4.0 match version 0.4.0`. Release `v0.4.0` published at
  01:30:14 with `firmware.bin` and `version.txt`.
- **Published assets** (downloaded with `gh release download v0.4.0`): `version.txt` is
  exactly `0.4.0\n`; `firmware.bin` contains the string `0.4.0`.
- **Lamp update:** the lamp that ran `v0.3.1` (step 7) installed `v0.4.0` over the air.
  The owner triggered it with `POST /ota/check-now` (outside this session), so this
  release was installed through the manual path; the periodic 24 h check was not waited
  for. The periodic path installed a release in step 7 (debug build, 60 s interval).
- **Lamp after the update** (the owner's browser, and `curl` from the dev container at
  01:39:18):
  - `GET /build/info` → `{"firmwareVersion": "0.4.0", "gitCommitHash": "84376f0", "buildTimestamp": "2026-12-13T01:29:21"}`:
    the CI release build (commit and the second of the version calculation match the
    run).
  - `GET /ota/status` → `HTTP/1.1 200 OK`,
    `{"current": "0.4.0", "available": "0.4.0", "availableValid": true, "updateAvailable": false, "lastInstall": {"result": "none", "error": null}}`.
    No further install is attempted, and the restart after the successful install reset
    `lastInstall` to `none`, as documented.
- **Not checked after the update:** switching the relay (`/on`, `/off`); the release
  didn't change relay code.

The lamp is left running release `v0.4.0`, with its Wi-Fi settings unchanged.

## Residual Risks

- **503 branch of `/ota/status` unverified on hardware** (step 6 skipped). The core part
  (outcome kept when the live query fails) is covered natively; the adapter's 503 status
  with the JSON body was only checked on a host-side copy of the template.
- **`MAX_CURRENT_LENGTH` guard (500 reply)** not exercised on a lamp; real versions are far
  shorter.
- **`succeeded` and `noUpdate` are not observable on a lamp:** success reboots inside the
  library (seen in step 7), and GitHub doesn't answer 304. Both are covered by native tests
  only. Other failure texts (for example "Not Enough space") were not produced on a lamp.
- **D2 on a lamp:** not demonstrable with a debug build; native test and mutation only.
- **RAM only:** the outcome is lost on every reboot; a lamp switched off nightly may never
  show anything (G4, in `feature_backlog/ota_check_observability.md`).
- **OTA reach:** every lamp installs `v0.4.0` unattended. One lamp was observed updating
  and running it (step 8); other lamps were not watched.

## Recommendation

Close the bug: verified natively, on a lamp, and with the published release `v0.4.0`
updating a lamp over the air. Remaining gaps (503 body on hardware, `succeeded` and
`noUpdate` not observable on a lamp) are recorded above and covered by native tests.
Follow-ups live elsewhere: the last check and first-check timing (D3, G4) in
`feature_backlog/ota_check_observability.md`, and signed images (C3) as the next OTA
safety step.
