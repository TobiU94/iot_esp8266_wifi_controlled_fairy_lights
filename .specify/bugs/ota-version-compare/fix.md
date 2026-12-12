# Bug Fix: OtaUpdater installs whenever version.txt differs, not only when it is newer

- **Slug**: ota-version-compare
- **Fixed**: 2026-12-12
- **Assessment**: ./assessment.md
- **Status**: applied (on-device check still to do, see Local Verification)
- **Branch**: `feature/ota-version-compare`, from `develop` at `acc18e1`

## Summary

OtaUpdater now installs only when `version.txt` is a plain release `MAJOR.MINOR.PATCH`
that is strictly newer than the running release, or any valid release when the running
firmware is not a release (debug, empty local version, CI pre-release). An invalid
`version.txt` never installs. `/ota/status` reports the invalid state through a new
`availableValid` field, and G3 is fixed: `version.txt` is read with a 64-byte limit and
the `/ota/status` reply uses a fixed-size buffer.

## Changes

One commit per step (Principle V), on top of the assessment commit `733b3b3`:

| Commit | File | Change | Notes |
|---|---|---|---|
| `eeb3c85` fix: install OTA updates only for a newer release version | `lib/OtaUpdater/ReleaseVersion.h`, `.cpp` | added | Plain-C++ parser for `MAJOR.MINOR.PATCH` (no prefix, suffix, whitespace or leading zeros; `uint32_t` parts; at most 32 characters) and numeric `isNewerThan()` |
| | `lib/OtaUpdater/OtaUpdater.cpp`, `.h` | modified | New private `isUpdate()` used by both `checkForUpdate()` and `getUpdateStatus()` (C1) |
| | `test/test_ota_updater/test_ota_updater.cpp` | updated tests | Decision rows V1-V25, running-version rows R1-R7, status rows S1-S4 |
| | `test/test_release_version/test_release_version.cpp` | added test suite | Parser and comparison |
| `fb53edc` feat: report whether version.txt is a valid release in OtaStatus | `lib/OtaUpdater/OtaUpdater.cpp`, `.h` | modified | `OtaStatus::availableValid` |
| | `test/test_ota_updater/test_ota_updater.cpp` | updated tests | Status rows assert `availableValid` |
| `911c532` fix: read at most 64 bytes of version.txt | `lib/Esp8266Ota/Esp8266VersionSource.cpp` | modified | G3: bounded read, `static_assert(64 > ReleaseVersion::MAX_LENGTH)` |
| `2477b84` fix: build the /ota/status reply in a fixed-size buffer | `lib/LightWebServer/LightWebServer.cpp` | modified | G3: 256-byte buffer instead of a runtime-sized stack array |
| `ca8293f` feat: show invalid version.txt in /ota/status | `lib/LightWebServer/LightWebServer.cpp` | modified | `availableValid` field; `available` is `null` when invalid |
| | `README.md` | modified | Update rule and `/ota/status` responses |

## Diff Highlights

The decision, in `OtaUpdater::isUpdate()`:

```cpp
ReleaseVersion available;
if (!ReleaseVersion::parse(availableVersion, available))
{
    return false; // invalid version.txt: never treated as newer
}

ReleaseVersion running;
if (!ReleaseVersion::parse(_buildInfo.firmwareVersion, running))
{
    return true; // running firmware is not a release: any valid release replaces it
}

return available.isNewerThan(running);
```

The bounded read, in `Esp8266VersionSource`: the body is copied with
`HTTPClient::writeToPrint()` into a `Print` target that holds 64 bytes. Once full, it
reports `availableForWrite() == 0` and `outputCanTimeout() == false`. The ESP8266 core's
stream copy (`Stream::SendGenericPeekBuffer` / `SendGenericRegular` in
`cores/esp8266/StreamSend.cpp`, framework-arduinoespressif8266 3.30102.0, platform
espressif8266 4.2.1) then stops reading at once. An error from the copy is ignored when
the buffer is full, because then the copy stopped on purpose. The body is passed on
trimmed, so a cut-off body (64 bytes, more than 32) is rejected as invalid by the core.

`/ota/status` with an invalid `version.txt`:

```json
{
  "current": "0.2.2",
  "available": null,
  "availableValid": false,
  "updateAvailable": false
}
```

## Tests Added or Updated

All in the native suite (`pio test -e native`):

- `test_ota_updater.cpp::Versions/UpdateDecisionTest.InstallsOnlyForNewerRelease/*`
  (renamed from `InstallsOnlyForDifferentVersion`): O1-O3 unchanged; V1-V5 newer
  releases install (including `1.10.0` vs `1.2.3` and `4294967295.0.0`); V6-V9 older or
  `0.0.0` never install; V10-V25 invalid `version.txt` never installs (empty, garbage,
  HTML, `v` prefix, 2 or 4 parts, empty part, trailing dot, leading zero, minus sign,
  leading space, `-dev.1`, `-rc.1`, `+abc`, `uint32_t` overflow, 64 characters).
- `test_ota_updater.cpp::Versions/RunningVersionTest.NonReleaseFirmwareIsReplacedOnlyByValidRelease/*`
  (new): R1-R5 a debug build, empty version, CI pre-release (also with a higher number)
  and the `BuildInfo` fallback `0.0.0-dev` are replaced by a valid release. R6-R7 they are
  kept when `version.txt` is invalid.
- `test_ota_updater.cpp::Versions/UpdateStatusTest.ReportsAllFieldsWithoutInstalling/*`:
  every row now asserts `availableValid`. S1-S4 (new): older, empty, garbage and
  pre-release `version.txt` give `updateAvailable == false`. Only the older release gives
  `availableValid == true`.
- `test_release_version.cpp` (new suite): P1-P6 valid parses, I1-I22 invalid input leaves
  the output untouched (including embedded NUL and `uint64_t` overflow), L1-L2 length
  limit, C1-C9 numeric ordering and equality.

Test-first record (Principle VI):

- **Red first:** the decision, running-version and status rows were added before the fix
  and run against the unchanged `OtaUpdater`. 25 rows failed for the intended reason:
  `install()` was called ("Expected: to be never called, Actual: called once"), or
  `updateAvailable` was `true` for an older or invalid `version.txt`. R1-R5 and R7 passed
  before the fix, because the `!=` rule happens to match them; they pin the decision for
  question 1.
- **`availableValid`:** the assertions were added first and failed to compile ("no member
  named `availableValid`") before the field existed.
- **Exception, `test_release_version`:** the suite was written together with
  `ReleaseVersion`, since it can't compile without the class. Instead, two temporary
  mutations were applied to `ReleaseVersion.cpp` and reverted (as in R11 of
  `specs/001-googletest-migration/research.md`):
  1. Dropping the leading-zero rule fails `leading_zero_major`, `leading_zero_minor`,
     `leading_zero_patch` and `UpdateDecisionTest/leading_zero_no_install`.
  2. Changing `patch > other.patch` to `>=` fails `ReleaseVersionEqualTest.EqualIsNotNewer`,
     `same_version_no_install`, `UpdateStatusTest/same_version`, the manual and periodic
     check tests and others.

## Local Verification

- `actionlint` → exit 0.
- `pio test -e native` → exit 0, 105 test cases passed (`test_ota_updater`,
  `test_relay_controller`, `test_release_version`). Baseline on `develop`: 30 passed. No
  `GMOCK WARNING` in the output.
- `pio test -e native -a "--gtest_shuffle" -a "--gtest_repeat=10"` → exit 0, 1050 test
  cases passed.
- `pio run -e nodemcuv2-release` → success, no compiler warnings. RAM 32,704 bytes,
  flash 492,183 bytes. `develop` (`acc18e1`, same command in a temporary worktree): RAM
  32,580 bytes, flash 491,939 bytes. That's +124 bytes RAM and +244 bytes flash, at
  47.1% of the 1 MB application flash, so the OTA budget is unaffected (Principle III).
- `OTA_CHECK_INTERVAL_MS=60000 pio run -e nodemcuv2-debug` → success, no compiler
  warnings.
- **Board upload:** not done.
- **On-device check:** not done. Principle III requires it before the change reaches
  `main`. Planned scope, per owner decision A in the assessment:
  1. Flash the debug build (`OTA_CHECK_INTERVAL_MS=60000`) and watch the lamp install the
     current release over the air within about a minute. This is the full update cycle,
     run by the new `OtaUpdater` and `Esp8266VersionSource`.
  2. Before it installs, or on a lamp running a debug build with a long interval, call
     `GET /ota/status` and see `"availableValid": true` and the release in `available`.
- **Not verified on a device (by decision A):** the invalid `version.txt` cases, the
  64-byte cut-off and the fixed `/ota/status` buffer. Their evidence is the native tests
  of the core rule and the firmware builds only. The adapter code is reported as
  **unverified** until then (Principle VI verification record).

## Deviations from Assessment

- **README:** the assessment says to document the field "in the README endpoint list".
  The README has no endpoint list (finding I2). I added a short section on the update
  rule and the three `/ota/status` responses only, not a full endpoint list.
- **`/ota/status` buffer overflow guard:** not in the assessment. If the reply doesn't
  fit the 256-byte buffer, the handler answers HTTP 500 instead of sending a truncated
  JSON. With the bounded values this can only happen if `FIRMWARE_VERSION` is longer
  than about 170 characters.
- **Raw text in `OtaStatus`:** the core still stores the (at most 64-byte) raw
  `version.txt` in `OtaStatus::availableVersion` when it is invalid. Only the JSON
  replaces it with `null`. This keeps the core's status complete for future callers and
  keeps the existing status tests unchanged.
- **Core change split in two commits** (`eeb3c85` decision, `fb53edc` `availableValid`),
  one more than the assessment's outline, to keep each commit focused.

## Follow-ups

- Do the on-device check above and record it in the PR, before merging into `main`.
- G6, release pipeline version consistency:
  `feature_backlog/release_pipeline_version_consistency.md`. Ideally the next PR. It
  stops the remaining reinstall loop when `version.txt` is higher than the baked-in
  version.
- I4, give local release builds a valid version and make the debug build a SemVer
  pre-release (for example `0.0.0-debug`). The fix handles them, but a clean value makes
  `/ota/status` clearer.
- Optional build-time OTA pause for debug builds (from question 1), under its own spec.
- C2 (install result discarded), C3 (`setInsecure()`, unsigned images), C5 (blocking
  checks) remain open.
- Endpoint authentication: `feature_backlog/endpoint_authentication_signed_requests.md`.
