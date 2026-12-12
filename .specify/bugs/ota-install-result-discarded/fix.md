# Bug Fix: OtaUpdater throws away the result of a firmware install

- **Slug**: ota-install-result-discarded
- **Fixed**: 2026-12-12
- **Assessment**: ./assessment.md
- **Status**: applied (native tests and firmware builds only; no board upload, no on-device
  check, no OTA cycle yet, see "Local Verification")
- **Branch**: `feature/ota-install-result-discarded`, commits `71e6440`..`057c4e0`

## Summary

`OtaUpdater` now keeps the outcome of the last install attempt since boot (result and a
limited, sanitized error text) and `getUpdateStatus()` reports it. `/ota/status` shows it
as a nested `lastInstall` object, also in a 503 reply that now carries the same JSON body.
To get the error text, `install()` returns `{ result, error }` instead of the bare enum.

## Changes

| File | Change | Notes |
|------|--------|-------|
| `lib/OtaUpdater/OtaDependencies.h` | modified | New `FirmwareInstallOutcome { result, error }`; `IFirmwareInstaller::install()` returns it (D1). |
| `lib/Esp8266Ota/Esp8266FirmwareInstaller.h`, `.cpp` | modified | Returns the outcome; on `HTTP_UPDATE_FAILED` the error is `ESPhttpUpdate.getLastErrorString()`. Serial print kept. |
| `lib/OtaUpdater/OtaUpdater.h` | modified | New `LastInstallResult` enum (`None`, `Failed`, `NoUpdate`, `Succeeded`) and `LastInstall { result, error }` with `MAX_ERROR_LENGTH = 64`; `OtaStatus::lastInstall`; member `_lastInstall`. |
| `lib/OtaUpdater/OtaUpdater.cpp` | modified | `checkForUpdate()` stores the install outcome; `sanitizeError()` cuts to 64 characters and replaces non-printable ASCII, `"` and `\` with `?`; `getUpdateStatus()` copies `_lastInstall` in before its live query (D2, D4). |
| `lib/LightWebServer/LightWebServer.cpp` | modified | `/ota/status`: one JSON builder for 200 and 503 (D4), nested `lastInstall { result, error }` (D5), buffer sized at compile time, overflow guard (500) kept. |
| `test/mocks/MockOtaDependencies.h` | modified | Mock returns `FirmwareInstallOutcome`; new action `InstallReturns(result, error = "")`; contract-fidelity note. |
| `test/test_ota_updater/test_ota_updater.cpp` | modified, added tests | 18 new tests (L1-L5); `UpdateStatusTest` also checks `lastInstall` is `None`; `PrintTo` for `LastInstallResult`. |
| `README.md` | modified | `/ota/status` table: JSON 503 body; new `lastInstall` section. |

Commits, in order:

1. `71e6440 refactor: return the error text from the firmware installer`: contract, adapter,
   mock; no behavior change (105 tests green, release build OK).
2. `229d078 fix: keep the last OTA install outcome and report it in OtaStatus`: core and
   tests.
3. `d0e9ea8 docs: reword the LastInstall error comment`: a `//` comment ended in `\`.
4. `f96c39d feat: report the last install attempt in /ota/status`: web adapter.
5. `057c4e0 docs: describe lastInstall and the JSON 503 reply of /ota/status`.

## Diff Highlights

```cpp
// OtaUpdater::checkForUpdate(), Case 2: before, the result was discarded
const FirmwareInstallOutcome outcome = _firmwareInstaller.install(_firmwareUrl);
_lastInstall.result = toLastInstallResult(outcome.result);
_lastInstall.error = sanitizeError(outcome.error);
```

```cpp
// /ota/status: one reply for both cases; the code still tells "unreachable" apart
_server.send(status.querySucceeded ? HTTP_CODE_OK : HTTP_CODE_SERVICE_UNAVAILABLE,
             "application/json", jsonBuffer);
```

Example reply after a failed install while GitHub is reachable:

```json
{
  "current": "0.3.1",
  "available": "0.4.0",
  "availableValid": true,
  "updateAvailable": true,
  "lastInstall": {
    "result": "failed",
    "error": "File Not Found (404)"
  }
}
```

## Tests Added or Updated

All in `test/test_ota_updater/test_ota_updater.cpp`:

- `Results/InstallOutcomeTest.IsReportedInStatus/{failed_with_error, failed_without_error, no_update, succeeded}` (L1): after a manual check that installs, `getUpdateStatus()` reports the installer's result and error text. **The test that fails because of the bug.**
- `OtaUpdaterTest.PeriodicCheckRecordsInstallOutcome` (L2): the periodic path records it too.
- `OtaUpdaterTest.OnlyTheNextInstallAttemptReplacesTheOutcome` (L3, D2): a failed install survives checks that end in fetch failure, invalid, same and older `version.txt`; the next attempt (`NoUpdate`) replaces result and error.
- `OtaUpdaterTest.OutcomeIsReportedWhenStatusQueryFails` (L4, D4): reported with `querySucceeded == false`.
- `Texts/ErrorTextTest.IsLimitedAndSanitized/*` (L5, D1), 11 rows: plain text kept; exactly 64 kept; 65 and 300 cut to 64; `"`, `\`, `\n` `\t` `\r`, NUL, DEL and UTF-8 bytes replaced; the printable bounds (space, `~`) kept.
- `Versions/UpdateStatusTest.ReportsAllFieldsWithoutInstalling/*` (updated): `lastInstall` is `None` with an empty error when no install was attempted.
- `Results/InstallerResultTest.IsNotConfusedWithVersionDecision/*`, `UpdateDecisionTest`, `RunningVersionTest` (updated): only the mock action changed (`InstallReturns(...)`).

Test-first record (Principle VI):

- **Red first:** the 18 new tests were added after the contract refactor (commit 1) and
  the new `LastInstall` type (default `None`, nothing storing it), and run against the
  unchanged `checkForUpdate()`. All 18 failed for the intended reason: `lastInstall.result`
  was `None` (and the error empty) after an install attempt, e.g. "Expected equality ...
  c.expectedResult `<01-00 00-00>` ... status.lastInstall.result `<00-00 00-00>`". The
  `UpdateStatusTest` additions passed before and after (no install, so `None` is right).
- **Green:** after the fix all 123 native tests pass.

## Local Verification

- Commands run:
  - `pio test -e native` → **123 test cases: 123 succeeded** (105 before), exit 0, no
    `GMOCK WARNING`, no compiler warnings.
  - `pio test -e native -f test_ota_updater -a "--gtest_shuffle" -a "--gtest_repeat=10"` →
    780 of 780 succeeded, exit 0, no warnings.
  - `pio run -e nodemcuv2-release` → SUCCESS, no warnings. RAM 33,096 of 81,920 bytes
    (+372 from 32,724 after commit 1: the longer format string and new strings sit in RAM
    on the ESP8266); flash 493,975 bytes (+1,692).
  - `OTA_CHECK_INTERVAL_MS=60000 pio run -e nodemcuv2-debug` → SUCCESS.
  - `actionlint` → no findings (no workflow changes).
- Manual checks:
  - The `/ota/status` JSON template was extracted from `LightWebServer.cpp` and filled on
    the host (Python) for three cases: a failed install, the 503 case with nothing
    attempted, and the worst case (64-character `current`, 32-character `available`,
    `succeeded`, 64-character error). All three parse as JSON; the worst case is 320 bytes
    against a 335-byte buffer. This checks a copy of the template, not the running adapter.
- **Not run:** board upload, on-device check, OTA cycle. The web adapter and the ESP8266
  installer adapter are not covered by native tests; their behavior on a lamp is
  **unverified** (constitution Principle VI). Planned for `/speckit-bug-test`:
  1. Flash the debug build, `GET /ota/status` → 200 with `lastInstall.result: "none"`,
     `error: null`.
  2. Force a failed install (debug build with `FIRMWARE_URL` pointing at a missing release
     asset) → `POST /ota/check-now`, then `GET /ota/status` shows `failed` with the 404
     text ("File Not Found (404)").
  3. Make `version.txt` unreachable (for example unplug the router's uplink) → `503` with
     the JSON body, `lastInstall` still `failed`.
  4. Full OTA cycle N → N+1 still works (release build from this branch updating to a
     newer one), as the Safety section requires for OTA changes.

## Deviations from Assessment

- **Buffer size of `/ota/status`.** The assessment asked to use `strlen()` of the running
  version in the size calculation. Instead the buffer has a fixed compile-time size with a
  64-character allowance for `current` (`MAX_CURRENT_LENGTH`); a longer running version
  gives the existing 500 reply instead of a cut-off one. Reason: no variable-length array
  on the stack (the pattern the G3 fix removed), and real versions are about 20
  characters (`0.3.1-1a1c5e7-dev.42`). The size is 335 bytes instead of the assessment's
  "around 384".
- **Error text when the result isn't `Failed`.** The core stores the sanitized error for
  every result and relies on the contract ("empty unless Failed"), which the adapter and
  the mock honor; the web layer prints `error` only for `failed` (`null` otherwise). No test
  feeds a contract-breaking outcome, because the StrictMocks must honor the contract
  (CLAUDE.md).
- **Unknown `t_httpUpdate_return`.** The adapter's fallback after the `switch` now returns
  `Failed` with the text "Unknown update result", so it is visible instead of an empty
  error.
- **Line endings.** `OtaDependencies.h`, `Esp8266FirmwareInstaller.h` and `.cpp` had CRLF
  only in the working tree; they were converted to LF before editing, so the commits hold
  only real changes. The other CRLF-only files were left alone.

## Follow-ups

- `/speckit-bug-test slug=ota-install-result-discarded`, including the on-device steps
  above and the OTA cycle.
- Last check outcome and timing (D3), "lastCheck" TODO item and G4: spec, see
  `feature_backlog/ota_check_observability.md`. Add the `lastCheck` object to the
  `/ota/status` buffer size when it comes.
- C3 (signed images): signature rejection will show up as
  `"error": "Update error: ..."`; check the exact text then.
- G5: a verification record for the changed adapters (`Esp8266FirmwareInstaller`,
  `/ota/status` in `LightWebServer`), to be written in `test.md`.
- C6: README "Known limitations" section still missing; `lastInstall` adds update outcomes
  to the unauthenticated data.
- `feature_backlog/repo_constitution_analysis_2026-12-12.md`: mark C2 fixed (in
  `develop` once merged) in its status section.
