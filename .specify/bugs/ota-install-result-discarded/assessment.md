# Bug Assessment: OtaUpdater throws away the result of a firmware install

- **Slug**: ota-install-result-discarded
- **Created**: 2026-12-12
- **Source**: pasted text (user request), referencing finding **C2** in
  `feature_backlog/repo_constitution_analysis_2026-12-12.md` and the `TODO` entry
  "NEXT OTA safety step: C2 report install failures via /ota/status". No URL was supplied.
- **Verdict**: valid. It is grounded in the code: the return value is never read. No failed
  install has been observed on a lamp, because nothing would show one.
- **Severity**: medium. See "Severity rationale".
- **Branch**: `feature/ota-install-result-discarded` (from `develop` at `6da75b0`)
- **Scope** (owner decisions, see "Decisions"): firmware fix; `/ota/status` reports the last
  install attempt (outcome and error text) and the last check (outcome and age), also in a
  503 JSON body; installer contract changes; README update.

## Report (verbatim or summarized)

User request:

> please assess the bug.

The session had picked finding C2 as the next OTA safety step and decided it belongs in
the bug flow, not in a spec. Finding C2 (constitution analysis, rated CRITICAL as a broken
MUST, actual risk "High"):

> The result of `install()` is thrown away. A failed install only prints to Serial, which
> nobody reads on a lamp. The constitution requires failures to be reported and errors not
> to be silently discarded. [...] Recommendation: Store the last result and show it
> through `/ota/status`.

Constitution rules involved:

- Code quality: "Boundary failures MUST be translated into explicit results (for example
  `FirmwareUpdateResult`); errors MUST NOT be silently discarded."
- Principle II: "Firmware MUST fail visibly (status endpoint, log, or published state)
  rather than silently substituting undocumented values or behavior."

## Symptom

When an OTA install fails (download error, 404, image too large, bad image header, and
after C3 a rejected signature), the lamp keeps running its old firmware. Nothing reachable
over the network shows that an install was attempted or that it failed: `/ota/status` still
reports `updateAvailable: true`, the same as before any attempt. The only trace is a Serial
line. **Expected:** the outcome of the last install attempt is kept in core logic and can
be read through `/ota/status`, so a failed install can be told apart from "not tried yet".

## Reproduction

**Native (code-level, deterministic):**

1. Build an `OtaUpdater` with a running version `1.2.3`, a version source that returns
   `1.2.4`, and an installer that returns `FirmwareUpdateResult::Failed`.
2. Call `checkForUpdate()` (or `checkForUpdateNow()`).
3. Call `getUpdateStatus()`. The returned `OtaStatus` has no field that could carry the
   outcome, and is identical to the status before step 2.

The existing test `InstallerResultTest.IsNotConfusedWithVersionDecision` (O12) already
runs step 2 with all three results and checks only that `install()` was called. It
confirms the result has no effect.

**On a lamp (not run):**

1. Flash a release build whose version is lower than the published release.
2. Make the install fail, for example by pointing `OtaConfig::FIRMWARE_URL` at a missing
   asset (404 → `HTTP_UPDATE_FAILED`, "File Not Found (404)").
3. `POST /ota/check-now`, then `GET /ota/status`: the response shows `updateAvailable: true`
   and nothing about the failed attempt.

An on-device reproduction of the "before" state is not planned: the native test shows the
defect fully, and the fix gets an on-device check with a forced failure (see Risks).

## Suspected Code Paths

- `lib/OtaUpdater/OtaUpdater.cpp:53` (`checkForUpdate()`):
  `_firmwareInstaller.install(_firmwareUrl);` drops the returned `FirmwareUpdateResult`.
  This is the defect.
- `lib/OtaUpdater/OtaUpdater.cpp:40-44` ("Case 0"): a failed `version.txt` fetch during the
  periodic or manual check also returns without a trace. Related, see Open Questions.
- `lib/OtaUpdater/OtaUpdater.h:9-19` (`OtaStatus`): no field for the install outcome.
- `lib/OtaUpdater/OtaUpdater.h:54-55`: there is no member to keep the result in.
- `lib/LightWebServer/LightWebServer.cpp:31-78` (`/ota/status`): builds the JSON from
  `OtaStatus`. It answers 503 (plain text) when the live `version.txt` fetch fails, which
  would hide any stored install result in exactly the situation where the network is bad.
- `lib/LightWebServer/LightWebServer.cpp:128-134` (`/ota/check-now`): replies 202 *before*
  the check runs (C5), so the HTTP response of the trigger can't carry the outcome.
  `/ota/status` is the only place it can show up.
- `lib/Esp8266Ota/Esp8266FirmwareInstaller.cpp`: maps `t_httpUpdate_return` to
  `FirmwareUpdateResult` correctly. It prints `getLastErrorString()` to Serial and discards
  `getLastError()`. Not part of the defect, but the place to change if the error detail is
  wanted (see Alternatives).

Facts from the ESP8266 core in use (framework-arduinoespressif8266 3.30102.0,
`ESP8266httpUpdate.cpp`):

- `rebootOnUpdate` defaults to `true`: on success `update()` calls `ESP.restart()` itself
  (line 342) and **never returns `HTTP_UPDATE_OK`** to our code. So on a lamp `Succeeded`
  is never observed by `OtaUpdater`; only `Failed` and `NoUpdate` are.
- `HTTP_UPDATE_NO_UPDATES` happens only on an HTTP 304 (line 356). GitHub Releases doesn't
  send one for a plain GET, so in practice the result is `Failed`.
- Failures carry a code from `getLastError()`: negative values are HTTP client or
  `HTTP_UE_*` errors (`-100` not enough space, `-102` 404, `-104` wrong HTTP code, ...),
  positive values are `Updater` errors, including `UPDATE_ERROR_SIGN` (12), which C3 will
  start producing.
- A failed install doesn't touch the running image: the new image goes to free flash and
  is only activated after a successful `Update.end()`. The lamp keeps working.

## Root Cause Hypothesis

`OtaUpdater::checkForUpdate()` calls `install()` as if it returned `void`. The installer
contract was designed with an explicit result (`FirmwareUpdateResult`), as the constitution
asks, but the core logic was never extended to keep it, and `OtaStatus` has no field to
expose it. The adapter's Serial print was the only reporting and is invisible on a lamp.
Confidence: **high** (direct reading of a four-line function, confirmed by the existing O12
test).

## Severity rationale

Medium rather than high:

- **No wrong behavior on the lamp.** A failed install leaves the old firmware running, the
  relay keeps its state, and the next check (24 h, or manual) tries again. No data or
  hardware risk.
- **What it costs is visibility.** A permanent failure (asset missing, image too large,
  G7) repeats once a day on every lamp, silently. The owner learns of it only by noticing
  that a lamp's `/ota/version` never moves.
- **It gets worse with C3.** Signed updates add a failure that is *meant* to happen (bad or
  missing signature). Without this fix a lamp that rejects every release can't be told
  apart from one that hasn't tried. This is why C2 comes before C3.
- The constitution analysis rated it CRITICAL by its rule "a broken MUST counts as
  CRITICAL". The adapter does write a Serial log, which meets the letter of "log" in
  Principle II, but the core logic still discards an explicit boundary result, which the
  code quality rule forbids outright.


## Proposed Remediation

**Preferred** (shaped by the owner's decisions, see "Decisions" below): keep the outcome of
the last install attempt **and** of the last check in `OtaUpdater`, in RAM, and report both
in `/ota/status`, also when the live `version.txt` fetch fails.

1. **Installer contract** (`OtaDependencies.h`, D1): `install()` returns a small struct
   instead of the bare enum, for example
   `struct FirmwareInstallOutcome { FirmwareUpdateResult result; std::string error; }`.
   `error` is empty unless `result == Failed`. Plain C++ (`std::string`, no Arduino
   `String`), so the contract still compiles natively.
2. **ESP8266 adapter** (`Esp8266FirmwareInstaller.cpp`): on `HTTP_UPDATE_FAILED`, fill
   `error` from `ESPhttpUpdate.getLastErrorString()`. Keep the Serial print.
3. **Core: install outcome** (`OtaUpdater`, D1, D2): a member keeps the last install
   attempt since boot: "none" until the first attempt, then the outcome and the error text.
   The text is limited to 64 characters, and every character outside printable ASCII, plus
   `"` and `\`, is replaced (for example with `?`), so the web layer can print it into
   JSON without escaping logic. Sanitizing in the core makes it natively testable. Only a
   new install attempt overwrites it (D2); checks that install nothing leave it alone.
4. **Core: check outcome** (`OtaUpdater`, D3): `checkForUpdate()` records how it ended
   (`fetchFailed`, `invalidVersion`, `upToDate`, `updateFound`) and the `IClock` time of
   the check. Both the periodic check and `checkForUpdateNow()` record it;
   `getUpdateStatus()` (the live query behind `/ota/status`) does **not**, so looking at
   the status never overwrites what it reports. The age is computed on request as
   `_clock.millis() - lastCheckMs` with unsigned wrap-around, like the periodic timer. The
   periodic check runs at least once per interval (24 h), far below the 49.7-day wrap, so
   the age is unambiguous. Before the first check: `none` and no age.
5. **`OtaStatus`** gets the four values. `getUpdateStatus()` fills them whether or not its
   live fetch succeeds.
6. **`/ota/status`** (`LightWebServer.cpp`, D4, D5): one JSON builder for both cases. Live
   fetch OK → 200 as today; live fetch failed → **503 with the same JSON body**
   (`available: null`, `availableValid: false`, `updateAvailable: false`) instead of plain
   text. New fields as nested objects:

   ```json
   {
     "current": "0.3.1",
     "available": "0.4.0",
     "availableValid": true,
     "updateAvailable": true,
     "lastInstall": {
       "result": "failed",
       "error": "File Not Found (404)"
     },
     "lastCheck": {
       "result": "updateFound",
       "agoMs": 3600000
     }
   }
   ```

   `lastInstall.result`: `none` | `failed` | `noUpdate` | `succeeded`;
   `lastInstall.error`: string or `null` (`null` unless `failed`).
   `lastCheck.result`: `none` | `fetchFailed` | `invalidVersion` | `upToDate` |
   `updateFound`; `lastCheck.agoMs`: integer or `null` (`null` when `none`).
   The response buffer must grow (see Risks).
7. **README**: document the new fields, the 503 body, and that everything is "since boot"
   (a successful install reboots, so `succeeded` is normally never seen, and
   `updateFound` is normally followed by `failed` or a reboot).

**Alternatives** (considered with the owner, not chosen):

- Outcome only, no reason (D1 option A): smallest fix, no contract change; reason deferred
  to C3.
- Integer error code from `getLastError()` instead of text (D1 option B): no sanitizing
  needed, but the meanings of the codes live in the ESP8266 core.
- Reset `lastInstall` on every check (D2 option B): a quiet or failed check would wipe the
  evidence of a failed install.
- `lastCheck` without a time, or out of scope (D3 options A, B).
- Plain-text 503 (D4 option A), or always 200 with a flag (D4 option C, reverses the C1
  decision that "unreachable" is a 503).
- Flat fields `lastInstall`, `lastInstallError`, `lastCheck`, `lastCheckAgoMs`
  (D5 option A).
- Separate endpoint, persistence across reboots: rejected (spec territory, see Risks).

**Files likely to change**:

- `lib/OtaUpdater/OtaDependencies.h` (installer contract)
- `lib/OtaUpdater/OtaUpdater.h`, `lib/OtaUpdater/OtaUpdater.cpp`
- `lib/Esp8266Ota/Esp8266FirmwareInstaller.h`, `lib/Esp8266Ota/Esp8266FirmwareInstaller.cpp`
- `lib/LightWebServer/LightWebServer.cpp` (`/ota/status` JSON, 503 body)
- `test/mocks/MockOtaDependencies.h` (new return type; contract-fidelity note: `error` is
  empty unless `Failed`)
- `test/test_ota_updater/test_ota_updater.cpp`
- `README.md` (`/ota/status` fields and the 503 body)

**Tests to add or update** (native, written first and failing, Principle VI):

- Before any check: status reports `lastInstall` "none" (no error) and `lastCheck` "none"
  (no age).
- **The failing-first test:** update available, installer returns `Failed` with an error
  text → `getUpdateStatus()` reports `failed` and that text. Parameterized over `Failed`,
  `NoUpdate`, `Succeeded` (error empty for the last two). Extends O12.
- Error sanitizing: text over 64 characters is cut to 64; `"`, `\`, control characters
  and non-ASCII bytes are replaced; an empty error on `Failed` stays empty.
- D2: after a failed install, a later check ending in `fetchFailed`, `invalidVersion` or
  `upToDate` leaves `lastInstall` unchanged; a new install attempt overwrites it.
- D3: each check ending is recorded (`fetchFailed`, `invalidVersion` for the invalid
  rows, `upToDate` for same and older, `updateFound` for newer), for both
  `checkForUpdateNow()` and `checkForUpdateIfDue()`; a periodic check that isn't due
  records nothing.
- D3: `getUpdateStatus()` doesn't change `lastCheck`, even though it fetches.
- D3: the age is `now - lastCheckMs`, including across the `uint32_t` wrap (check at
  `UINT32_MAX - 10`, status at `20` → age 31).
- D4: the stored values are reported when the live fetch in `getUpdateStatus()` fails.
- Existing `UpdateStatusTest` and decision rows keep passing; their mocks return the new
  struct.
- Not natively testable (adapters): the JSON layout, the 503 body and the adapter's error
  mapping. They need the on-device check below.

## Risks & Considerations

- **Scope grew beyond C2** (owner decisions D1, D3, D4): a contract change, a second
  stored state with a time, and a changed 503 body. It stays a bug fix because it adds
  reporting only, on an existing endpoint, and changes no update policy (what is installed,
  when, or how often). Retry behavior, persistence and a real-time timestamp stay out; they
  are update policy or new stored state and need a spec.
- **Response buffer.** The current 256-byte stack buffer won't fit the nested JSON with a
  64-character error and a version of up to 32 characters (about 370 bytes for the longest
  response with a 32-character `current`, measured with a mock-up of the layout). Size it from the format and the known maxima at compile time,
  as `/ota/config` does, and keep the overflow guard that answers 500. Mind the ESP8266's
  4 KB stack; a buffer around 512 bytes is fine, a `static` buffer is the alternative.
- **The running version's length isn't bounded.** `current` comes from `FIRMWARE_VERSION`
  (CI or the `0.0.0-dev` fallback). The size calculation must use `strlen()` of it, not
  an assumed maximum.
- **Error text sanitizing.** The texts are fixed strings from the ESP8266 core, not
  network data, but the core forms some of them at runtime (`Update.printError`). The core
  logic limits and sanitizes them, so the web layer never needs to escape.
- **503 body change.** Clients that read the plain-text sentence would break. Nothing is
  known to do so (own API, no consumers yet); the status code is unchanged.
- **API change on an unauthenticated endpoint.** The new fields reveal update outcomes and
  library error texts, no secrets (Principle IV). The README should list them with the
  other unauthenticated data (C6).
- **RAM only.** Everything resets on reboot, including the reboot after a successful
  install. A lamp that is power-cycled daily (G4) has its first check only after 24 h of
  uptime, so it may always show `none`. That is G4's problem, not this fix's.
- **Firmware change reaches every lamp by OTA.** It touches the OTA path. Per the Safety
  section the fix needs an on-device check: a full OTA cycle (N → N+1) still works, and a
  forced failure (for example `FIRMWARE_URL` pointing at a missing asset in a debug build)
  shows `failed` with the 404 text, `lastCheck` `updateFound` and a growing `agoMs`. The PR
  must say which of these ran.
- **Retry behavior is unchanged on purpose.** A failed install is retried at the next
  check.

## Decisions (owner, 2026-12-12)

Each question was explained with options and a recommendation; the owner chose:

- **D1, error detail: outcome plus error text** (recommended: outcome only, reason with
  C3). `install()` returns the outcome and the library's error text, which is limited and
  sanitized before it reaches JSON. Investigated while deciding: the ESP8266 core's error
  texts are fixed library strings, not data copied from the server, which makes this less
  risky than echoing `version.txt` (the C1 concern).
- **D2, keeping the result: keep until the next install attempt** (as recommended).
  `lastInstall` is "the last install attempt since boot"; checks that install nothing
  don't clear it, so a failure can't vanish silently.
- **D3, check outcome: record it, with the time since the check** (recommended: out of
  scope). Defaults stated to the owner and not objected to: the periodic check and
  `/ota/check-now` count as checks, `/ota/status` does not; the time is uptime-based
  (`IClock`), since the lamp has no real-time clock.
- **D4, unreachable `version.txt`: 503 with the JSON body** (as recommended). The status
  code keeps the C1 meaning (unreachable = 503, invalid = 200 with
  `availableValid: false`, valid = 200).
- **D5, field layout: nested objects** `lastInstall { result, error }` and
  `lastCheck { result, agoMs }` (recommended: flat fields). Values as proposed:
  `lastInstall.result` `none | failed | noUpdate | succeeded`, `lastCheck.result`
  `none | fetchFailed | invalidVersion | upToDate | updateFound`. `upToDate` instead of
  `noUpdate` keeps a check's "nothing newer" apart from the server's 304 (`noUpdate`).

## Open Questions

None. All were resolved by the owner (see "Decisions").
