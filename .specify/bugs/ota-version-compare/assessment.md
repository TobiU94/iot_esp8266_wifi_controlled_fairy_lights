# Bug Assessment: OtaUpdater installs whenever version.txt differs, not only when it is newer

- **Slug**: ota-version-compare
- **Created**: 2026-12-12
- **Source**: pasted text (user request), referencing
  `feature_backlog/repo_constitution_analysis_2026-12-12.md` (finding C1, related G3, G6, I4),
  the URGENT item in `TODO`, and `specs/001-googletest-migration/research.md` R10
- **Verdict**: valid (reproduced against the real `OtaUpdater.cpp`)
- **Severity**: high
- **Scope** (owner decision, question 4): C1 (this bug) **plus G3** (unbounded
  `version.txt` length) in one PR with separate commits. G6 (CI version consistency) is a
  separate follow-up PR: `feature_backlog/release_pipeline_version_consistency.md`.

## Report (verbatim or summarized)

User request:

> please verify that indeed there is a bug in the OtaUpdater with how it handles the
> version.txt (see feature_backlog/repo_constituion_<...>.md and the URGENT topic in TODO).

`TODO` (URGENT):

> OTA version check: OtaUpdater installs whenever version.txt differs (!=), so an empty,
> malformed or older version triggers an install (violates constitution Principle III)

Constitution analysis, finding C1 (rated CRITICAL there as a constitution violation):

> The update check only asks whether `version.txt` differs from the installed version. An
> empty, garbled or older `version.txt` therefore triggers an install. The constitution
> requires unparseable versions to be treated as invalid, never as newer. [...]
> Recommendation: Parse SemVer and install only if strictly newer. Add native tests for
> empty input, garbage and downgrades.

Governing rules:

- Constitution Principle III: "Comparison logic MUST treat unparseable versions as invalid
  (Principle II), never as newer."
- Constitution Principle II names "an empty or non-SemVer `version.txt`" as the example of
  the **Invalid** state that every boundary must define.

## Symptom

`OtaUpdater::checkForUpdate()` calls `IFirmwareInstaller::install()` for **any**
`version.txt` content that is not byte-equal to the running `FIRMWARE_VERSION`: empty,
garbage, HTML, a `v`-prefixed tag, or an *older* version. `getUpdateStatus()` likewise
reports `updateAvailable = true` for all of them. Expected: install (and report an update)
only when `version.txt` parses as SemVer and is strictly greater than the running version;
treat unparseable content as invalid and do nothing.

## Reproduction

Reproduced on the host on 2026-12-12 with a throwaway program (in the session scratchpad,
not committed) that links the unmodified `lib/OtaUpdater/OtaUpdater.cpp` with hand-written
stubs: a version source returning the given string with success, a counting installer,
a fixed clock. `BuildInfo.firmwareVersion = "1.2.3"`. Output:

```text
current=1.2.3 version.txt="1.2.4"                                       install()=1 updateAvailable=1
current=1.2.3 version.txt="1.2.3"                                       install()=0 updateAvailable=0
current=1.2.3 version.txt=""                                            install()=1 updateAvailable=1
current=1.2.3 version.txt="1.2.2"                                       install()=1 updateAvailable=1
current=1.2.3 version.txt="0.0.1"                                       install()=1 updateAvailable=1
current=1.2.3 version.txt="garbage"                                     install()=1 updateAvailable=1
current=1.2.3 version.txt="<!DOCTYPE html><html>captive portal</html>"  install()=1 updateAvailable=1
current=1.2.3 version.txt="v1.2.3"                                      install()=1 updateAvailable=1
current=1.2.3 version.txt="1.2.3-dev.7"                                 install()=1 updateAvailable=1
```

Steps (to be turned into a native GoogleTest by `/speckit-bug-fix`):

1. Construct `OtaUpdater` with `BuildInfo("1.2.3", …)` and a `StrictMock<MockVersionSource>`
   that returns `true` and one of `""`, `"garbage"`, `"1.2.2"`.
2. Call `checkForUpdate()`.
3. Observe `install()` is called once; expected zero calls.

The working tree matches `HEAD` for these files apart from CRLF line endings
(`git diff --ignore-cr-at-eol` is empty), so the reproduction reflects committed code.
No board upload or on-device check was run.

## Suspected Code Paths

- `lib/OtaUpdater/OtaUpdater.cpp:45` (`checkForUpdate()`): `if (availableVersion == _buildInfo.firmwareVersion) return;`
  followed unconditionally by `_firmwareInstaller.install(_firmwareUrl);` (line 49). Plain
  string inequality is the whole install decision. **Root cause.**
- `lib/OtaUpdater/OtaUpdater.cpp:74` (`getUpdateStatus()`): `status.updateAvailable = (status.availableVersion != status.currentVersion);`
  Same comparison; `/ota/status` reports a "newer" version for invalid or older input.
- `lib/Esp8266Ota/Esp8266VersionSource.cpp:31-34`: accepts any HTTP 200 body, only
  `trim()`s it; no length or format check. Not the root cause (core logic must not trust
  the adapter anyway), but it lets arbitrary text reach the comparison, and an unbounded
  length feeds G3 (below).
- `test/test_ota_updater/test_ota_updater.cpp:202-207, 235-240`: the decision tables only
  cover fetch failure, equal and newer (`O1`-`O6`). No row covers empty, malformed or older
  input. (Per R10 no test pins the `!=` behavior for such input, so the new rows do not
  contradict existing tests. Row `O3` `"newer_version_installs"` stays valid.)
- `include/BuildInfo.h:4-6` and `platformio.ini:33, 45`: the *running* version can itself be
  non-SemVer: `"debugBuild"` in the debug env, `""` in a local release build without the
  env variable (I4). Any fix must define what happens then.

## Root Cause Hypothesis

`checkForUpdate()` and `getUpdateStatus()` decide "update available" with string
inequality instead of parsing both versions as SemVer and comparing precedence. Nothing
upstream validates `version.txt` either, so every non-equal string (including the empty
string and older releases) is treated as an update. Confidence: **high** (read in code,
reproduced against the real implementation).

### Field impact (why "high")

Every merge to `main` is installed unattended on every lamp, so this decision runs on the
whole fleet with nobody watching:

- **Empty or wrong `version.txt` → daily reinstall loop.** `version.txt` is written from
  the third-party output `steps.create_tag.outputs.new_version` (`ci.yml:103`), not checked
  by actionlint. If it is ever empty, or differs from the version baked into the firmware
  (G6), every lamp downloads and flashes the same `firmware.bin` at each check (24 h), and
  `ESPhttpUpdate` reboots it. `RelayController::begin()` switches the relay **off** at
  boot, so lamps that are on turn off once a day, and flash wears needlessly.
- **Downgrade.** If the `releases/latest` release is ever an older one (latest release
  deleted, a re-run, or an older release manually marked "latest"), every lamp installs
  the older firmware.
- **Garbage / HTML body.** Any HTTP 200 body (proxy, captive portal, GitHub error page,
  or a MITM given `setInsecure()`, C3) triggers a download of `firmware.bin`. The ESP8266
  updater's image checks should reject a non-firmware download, so this mostly costs a
  blocking download in `loop()` (C5), not a brick.
- **USB-flashed builds.** A lamp running a `-dev.N`, `debugBuild` or empty-version build
  is overwritten by the release at the next check.

Not rated critical: no path found that leaves a lamp unrecoverable. A failed install keeps
the old image, and a downgrade lands on a released, previously working firmware. The
constitution analysis rated it CRITICAL because it breaks a MUST in Principle III; that
rating stands as a governance finding.

## Proposed Remediation

**Preferred** (updated after the owner's decisions on questions 1 and 2, see Open
Questions): Add a small, plain-C++ **release version** parser in core logic (for example
`lib/OtaUpdater/ReleaseVersion.h/.cpp`, no Arduino headers, `std::string` only). It
accepts only a plain `MAJOR.MINOR.PATCH` (SemVer 2.0.0 numeric identifiers: digits, no
leading zeros), and rejects empty input, a leading `v`, any `-prerelease` or `+build`
suffix, non-numeric or missing parts, numbers that overflow, and anything over a fixed
maximum length (e.g. 32 chars). Compare numerically, part by part. Pre-release ordering is
never needed. Then in `OtaUpdater`, use one private helper for both callers so the
install decision and the status report cannot diverge:

- `version.txt` not a plain `X.Y.Z` → **invalid**: no install, `updateAvailable = false`.
- Running version is a plain `X.Y.Z` → install only if `version.txt` is **strictly
  greater**. Equal or older → no install, `updateAvailable = false`.
- Running version is anything else (`debugBuild`, empty, `-dev.N` pre-release, garbage)
  → install any valid `version.txt`, even a lower number.

Keep the `IVersionSource` / `IFirmwareInstaller` / `IClock` contracts unchanged.

Make the Invalid state visible (question 3, owner decision): add `bool availableValid` to
`OtaStatus`, and have `/ota/status` return it as an additional JSON field. When
`version.txt` is invalid, `available` is `null` instead of the raw remote text. Existing
fields keep their meaning; unreachable stays HTTP 503. Document the field in the README
endpoint list (Principle IV).

**Alternatives**:

- *Validate in `Esp8266VersionSource` (return `false` for bad input).* Also bounds the
  string length (helps G3), but puts the rule in an adapter that native tests cannot
  cover, against Principle I. Worth doing **in addition** as defense in depth (length cap),
  not instead.
- *Keep `!=` but reject empty/non-SemVer strings.* Smaller change, but still allows
  downgrades; does not meet "install only if newer".

**G3, in scope (separate commits in the same PR):**

- `Esp8266VersionSource`: read at most 64 bytes of the response instead of
  `http.getString()` on the whole body, then `trim()` as today and pass the result on
  with `true` (owner decision, point B: truncate, don't report a failed fetch). The core
  parser accepts at most 32 characters, so any cut-off body is rejected as **invalid**
  (`/ota/status`: 200, `availableValid: false`), never as unreachable (503). The read
  limit MUST stay larger than the parser's limit; document that relationship at both
  constants. Accepted edge case: a valid version followed only by whitespace (e.g.
  `0.2.3` + 10 KB of spaces) trims to the valid version.
- `/ota/status` handler: replace the runtime-sized stack buffer (`char jsonBuffer[bufferSize]`,
  a variable-length array) with a fixed-size buffer; the values it prints are bounded
  after the fix (`current` from `BuildInfo`, `available` only when valid, else `null`).
  Check `snprintf`'s return value for truncation.
- Evidence: these are adapters, so no native test can cover them (Principle I). Evidence is
  the firmware build plus the on-device check, and the PR must say so explicitly. The
  core-side length cap in the parser **is** native-tested.

**Files likely to change**:

- `lib/OtaUpdater/OtaUpdater.cpp`, `lib/OtaUpdater/OtaUpdater.h`
- `lib/OtaUpdater/SemVer.h`, `lib/OtaUpdater/SemVer.cpp` (new)
- `test/test_ota_updater/test_ota_updater.cpp`
- `test/test_semver/test_semver.cpp` (new suite, if the parser is a separate unit)
- `lib/LightWebServer/LightWebServer.cpp` (`/ota/status`: new `availableValid` field,
  `available: null` when invalid; fixed-size buffer, G3)
- `lib/Esp8266Ota/Esp8266VersionSource.cpp` (bounded read, G3)
- `README.md` (document the `/ota/status` response)

**Tests to add or update** (Principle VI: they must fail on the current code first):

- `UpdateDecisionTest` rows: `""`, `"garbage"`, `"v1.2.4"`, `"1.2"`, `"1.2.3.4"`,
  `"01.2.4"`, over-long string, older `"1.2.2"` and `"0.9.9"` → no install. Newer major /
  minor / patch (`"2.0.0"`, `"1.3.0"`, `"1.2.4"`) → install. Pre-release or build
  suffix in `version.txt` (`"1.2.4-dev.1"`, `"1.3.0-rc.1"`, `"1.2.4+abc"`) → no install.
  Numeric, not lexical: running `"1.9.0"`, `version.txt` `"1.10.0"` → install.
- `StatusTest` rows mirroring the above for `updateAvailable`, plus `availableValid`:
  `true` for any valid plain `X.Y.Z`, `false` for every invalid row, and
  `updateAvailable == false` whenever `availableValid == false`.
- Running version not a plain release (`BuildInfo("debugBuild", …)`, `BuildInfo("", …)`,
  `BuildInfo("1.2.3-dev.7", …)`, `BuildInfo("1.2.5-dev.7", …)`) with `version.txt`
  `"1.2.3"` → install; with an invalid `version.txt` → no install.
- A `ReleaseVersion` unit suite for parse/compare edge cases (leading zeros, overflow,
  length cap, whitespace, numeric comparison).

## Risks & Considerations

- **OTA path is the recovery path.** If the comparison is wrong the other way (e.g.
  rejects valid CI versions), lamps stop updating and only USB can fix them. The fix needs
  the constitution's on-device check of a full update cycle (N → N+1 via OTA) before
  reaching `main`, and the first release with the fix must still be installable by the
  *old* `!=` logic in the field (it is: any new version string differs).
- **CI format must match the parser.** `version.txt` and `FIRMWARE_VERSION` come from
  `mathieudutour/github-tag-action` `new_version` (no `v` prefix, tags are `v0.2.2`).
  Confirm that by hand (actionlint does not check third-party outputs), and consider G6
  (fail release if the two differ) in the same OTA-safety track.
- **Dev/debug builds keep today's behavior.** A USB-flashed `debugBuild`, empty-version
  or `-dev.N` lamp is still replaced by the current release at the next check (questions
  1 and 2). Bench testing uses USB flashing, which never goes through `version.txt`.
- **Code size / stack.** Parser must be tiny, allocation-light, bounded; fits the OTA
  budget easily, but report size in the PR.
- **Related, out of scope here:** G6 (CI publishes a `version.txt` that may not match the
  firmware's baked-in version). After this fix a *higher* mismatched `version.txt` still
  causes a daily reinstall loop. Tracked in
  `feature_backlog/release_pipeline_version_consistency.md`; ideally merged right after
  this fix. C2 (install result discarded) and C3 (`setInsecure()`, unsigned images) are
  separate features.
- **On-device check for the PR** (Principle III, OTA change): at least a full N → N+1 OTA
  cycle with the fixed firmware running, plus `/ota/status` showing `availableValid`.
  Checking invalid or over-long `version.txt` on the device needs a test URL, but
  `OtaConfig::VERSION_URL` is a fixed constant in `include/ota_config.h` (no build-flag
  override today).
  **Resolved 2026-12-12 (owner): option (a).** Native tests are the only evidence for the
  invalid `version.txt` cases. The on-device check covers the normal update cycle (debug
  build → current release, per CONTRIBUTING.md) and `/ota/status` showing
  `availableValid: true`. The PR MUST state explicitly that the invalid cases and the G3
  changes (bounded read, fixed-size buffer) were **not** checked on the device; their
  only evidence beyond native tests of the core is the firmware build. Rejected for now:
  a debug-only `version.txt` URL override with test files in Gists (b), and a test
  release channel in a fork (c).

## Open Questions

- **Resolved 2026-12-12 (owner): option (b).** An unparseable **running** version
  (`debugBuild`, empty local build) ranks below every valid SemVer release: any valid,
  newer-by-rule `version.txt` is installed ("a proper semantic version always supersedes
  any debug build or custom local flash"). An unparseable `version.txt` still never
  installs. Implement as an explicit, named rule with its own native tests, not as a
  `0.0.0` fallback value. Keeps the documented debug on-device OTA check
  (CONTRIBUTING.md, `OTA_CHECK_INTERVAL_MS=60000`) working.
  Considered and rejected for this fix: a runtime "pause OTA" endpoint (a RAM flag is lost
  on reboot, while a flag kept in flash can silently strand a later release; it is also an
  unauthenticated way to disable updates). A possible follow-up: a build-time pause flag
  for debug builds, under its own spec.
- **Resolved 2026-12-12 (owner): 2a + 2b as recommended.**
  - 2a: `version.txt` is valid only as a plain `X.Y.Z`. A `-prerelease` or `+build`
    suffix makes it invalid, so it is never installed.
  - 2b: a running pre-release (e.g. a hand-flashed CI build `0.2.3-dev.45`) is treated
    like `debugBuild`: any valid release replaces it, even a lower number.
  - Why: `version.txt` reaches the whole fleet unattended. CI publishes only plain
    `X.Y.Z` from `main`, and GitHub's `releases/latest` skips releases flagged as
    pre-release, so a pre-release there can only be a mistake. Bench testing is not
    affected: USB flashing (and a possible future ArduinoOTA) never reads `version.txt`,
    and there is no endpoint that installs an arbitrary URL. The firmware never has to
    order pre-releases, which keeps the risky code small.
- **Resolved 2026-12-12 (owner): option (b).** `/ota/status` gets an additional
  `availableValid` field; when `version.txt` is invalid, `available` is `null` (raw remote
  text is never echoed) and `updateAvailable` is `false`. Existing fields keep their
  meaning; unreachable stays HTTP 503. Three states, told apart: unreachable (503),
  invalid (200, `availableValid: false`), valid (200, `availableValid: true`).
  Why: constitution "MUST fail visibly" (Principle II); without the field, invalid looks
  exactly like "up to date". Side effect: no unescaped remote text in the JSON (a `"` in
  `version.txt` would break it today). Rejected: keep the format (a); HTTP 502 for invalid
  (c), which mixes it up with unreachable; a raw-text excerpt field (needs escaping code,
  `curl` on the GitHub URL shows the same).
  Example: `{"current": "0.2.2", "available": null, "availableValid": false, "updateAvailable": false}`
- **Resolved 2026-12-12 (owner): option (b).** This bug and G3 in one PR, as separate
  commits (same untrusted string, same `/ota/status` handler, one shared on-device OTA
  check). G6 is its own `ci:` PR, filed as
  `feature_backlog/release_pipeline_version_consistency.md`. Rejected: C1 alone (would
  leave a known crash in the handler being changed, and need a second on-device check);
  the whole OTA track in one PR (mixes firmware and release pipeline, against Principle V).
- **Resolved 2026-12-12 (owner): point B, option (1).** An over-long `version.txt` is cut
  off at 64 bytes in `Esp8266VersionSource` and rejected as invalid by the core parser
  (limit 32 characters). Rejected: reporting it as a failed fetch (503), which would mix
  "invalid" with "unreachable" again (question 3) and move the length rule into an
  adapter no native test reaches. Details in "G3, in scope" above.
