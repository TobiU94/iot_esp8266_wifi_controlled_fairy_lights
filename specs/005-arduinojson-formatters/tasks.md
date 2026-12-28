---
description: "Task list for feature 005: retire the hand-written JSON formatting"
---

# Tasks: Retire the Hand-Written JSON Formatting

**Input**: Design documents from `specs/005-arduinojson-formatters/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md),
[data-model.md](data-model.md), [contracts/json-outputs.md](contracts/json-outputs.md),
[quickstart.md](quickstart.md)

**Tests**: Required. Constitution Principle VI says core logic is test-first, and spec FR-008
requires it. Each test task comes before its implementation task and must **fail for the
intended reason**: a wrong layout, value or result, not a compile error. Where a test needs a
new function, field or overload, an earlier task declares it without logic.

User Story 2 keeps the discovery config's bytes (research R5), so its existing exact tests are
the safety net. Its failing-first tests are the build-time version check (`test_build_info`,
research R6), `configSent` (`test_ha_link`, research R10) and the out-of-memory test. Its
formatter change is a `feat:` commit, because the version's `?` replacement goes (research R6,
Principle V).

**Organization**: tasks are grouped by user story, and the phases follow the PR trajectory in
[plan.md](plan.md#trajectory):

| PR | Branch | Phases |
|---|---|---|
| PR 1 | `feature/005-arduinojson-formatters` (carries the spec documents) | Setup, Foundational, US1 |
| PR 2 | `feature/005-arduinojson-formatters-discovery` | US2 |
| PR 3 | `feature/005-arduinojson-formatters-status` | US3 |
| Release | `develop` → `main` | US4 (release gate), Release and close |

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel (different files, no dependency on an unfinished task).
- **[Story]**: the user story from spec.md (US1–US4).

## Conventions for every task

- **Test runs:** run `pio test -e native` after each task, or one suite with
  `-f test_ota_status_json`. Trust the exit status. Keep runs free of `GMOCK WARNING` and of
  compiler warnings (SC-007, CLAUDE.md).
- **Builds:** local firmware builds set `FIRMWARE_VERSION=0.7.0` (quickstart, Prerequisites),
  except the measurement build of T042. For example:
  `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release`.
- **Code style:**
  - Allman braces, 4-space indents, `#pragma once`.
  - The formatters stay core code: no Arduino headers, and no Arduino `String`
    (constitution 1.1.0, Principle I: ArduinoJson is a pure library).
  - No wrapper around the library (plan, Constitution Check I and IX).
- **Formatter shape:** follow [data-model.md](data-model.md) "Formatter":
  - signature unchanged, plus the test-only allocator overload (`Formatter.Signature`,
    research R3). The 3-argument form builds `JsonDocument doc;`; never pass or default to a
    null allocator;
  - build steps and failure checks (`Formatter.Steps`, research R3);
  - what goes and what stays (`Formatter.Removed`, `Formatter.Kept`);
  - memory freed on return (`Formatter.Lifetime`, FR-012);
  - buffer values from `Formatter.Reply buffers`.
- **Content:** keys in the order of each output's existing contract (FR-002). Result and state
  names and the `null` decisions stay as they are (FR-006).
- **No constant-only tests:** don't add a test that only compares a buffer constant with a
  number; `LargestReplyFits` and the one-byte-too-small test guard the buffer (analysis L1).
- **Line endings:** before editing a file with CRLF line endings, convert it to LF. Stage only
  the intended files, and check with `git diff --ignore-cr-at-eol` (CLAUDE.md).
- **Commits:** small Conventional Commits; a `refactor:` commit never changes behavior.
- **PRs:**
  - Every PR targets `develop`, uses the evidence template from CONTRIBUTING.md, and says
    what wasn't run.
  - PRs 2 and 3 each start from an up-to-date `develop` after the previous PR is merged.
  - Push with an explicit refspec (`git push -u origin <branch>:<branch>`).
  - The owner merges; Claude never does.
- **Evidence:** every PR evidence task follows [quickstart.md](quickstart.md) §1, including
  the `-Wall -Wextra` run, and records the flash and RAM figures that
  `pio run -e nodemcuv2-release` prints, against T001 and against the previous PR (FR-011,
  SC-004: at most +20 KB flash and +1 KB static RAM in total).

---

## Phase 1: Setup (PR 1)

**Purpose**: baseline figures, spec documents on the branch, and the library pin.

- [X] T001 On `feature/005-arduinojson-formatters` (up to date with `develop` at `4e64300`),
  run `pio test -e native`, `PLATFORMIO_BUILD_FLAGS="-Wall -Wextra" pio test -e native` and
  `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release`. Record in this file:
  - the number of test cases;
  - flash and RAM;
  - the warning count of both native runs, and where the `-Wall -Wextra` warnings come from.

  These are the feature's baseline. Flash should equal the plan's 520,569 B and RAM 41,516 B,
  since the constitution change touched no firmware.

  **Result (2026-12-27, native test and firmware build, commit `4e64300`):**
  - `pio test -e native`: 416 test cases, 416 passed, exit 0, 0 warnings.
  - `PLATFORMIO_BUILD_FLAGS="-Wall -Wextra" pio test -e native`: 416 passed, exit 0,
    0 warnings. The flags reach the compiler (checked with `-vvv` on one suite).
  - `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release`: flash **520,577 B** (49.8 %),
    RAM **41,516 B** (50.7 %). The plan's 520,569 B was built without a version; the 8 B are
    the version text. One existing warning, in PubSubClient (`-Wsign-compare`), none in the
    project's code.
- [X] T002 Commit the spec documents `specs/005-arduinojson-formatters/` as
  `docs: specify feature 005 (retire the hand-written JSON formatting)`.
- [X] T003 Prepare and commit the assessment record `.specify/assessments/json-framework/`
  (intake, research, problem, concept, decision).
  - In its `research.md`, replace every scratch path (`/tmp/claude-1000/…`) with "a throwaway
    experiment, not kept", plus one sentence on what it did: `/ota/status` built with
    ArduinoJson in a host program and a firmware build, compared with today's body and
    measured. PR 1's measurement of the real formatter replaces its figures (analysis L6).
  - Check the record for anything that must not be published.
  - Commit as `docs: record the json-framework assessment (go for ArduinoJson)`.

  The spec's Background cites it.
- [X] T004 In `platformio.ini`, add `bblanchon/ArduinoJson@7.4.3` to `lib_deps` of
  `env:nodemcuv2-base` and of `env:native`, each with a comment:
  - an exact pin, why it is used (the JSON formatters, spec 005);
  - that an update needs the on-device check of `specs/005-arduinojson-formatters/quickstart.md`
    §5 (research R1, data-model.md "Pinned library", FR-010).

  Then:
  - Run all native tests: they pass with no new warnings.
  - Do a release build: flash is unchanged, since nothing includes the library yet.
  - Commit as `build: pin ArduinoJson 7.4.3 for the JSON formatters`.

---

## Phase 2: Foundational (PR 1, blocks US1–US3)

**Purpose**: the shared test helpers (research R3, R7).

- [X] T005 Create `test/support/JsonEquivalence.h`, header-only, plain C++ with ArduinoJson.
  - `std::string compactJson(const std::string &json)` parses `json` with `deserializeJson`.
    On a parse error it reports a GoogleTest failure that names the error, and returns `""`.
    Otherwise it returns the compact form (`serializeJson`).
  - `void expectSameJson(const std::string &expected, const std::string &actual)` does
    `EXPECT_EQ(compactJson(expected), compactJson(actual))`.

  Document at the top that:
  - this compares keys, key order, values, types and `null`, but not whitespace;
  - reading JSON in tests doesn't conflict with FR-015, which concerns the firmware.
- [X] T006 Create `test/support/LimitedAllocator.h`, header-only: a class derived from
  `ArduinoJson::Allocator` that is constructed with a byte limit.
  - `allocate(n)` returns `nullptr` once the bytes handed out would exceed the limit;
    otherwise it uses `malloc` and adds `n` to its count.
  - `reallocate` follows the same rule for the growth; `deallocate` frees and doesn't lower
    the count (simple and deterministic).
  - It exposes the bytes handed out and the number of refused requests.

  Document at the top why it exists (research R3: tests of the out-of-memory path) and why it
  isn't in `test/mocks/` (plan, Structure Decision).
- [X] T007 Create the suite `test/test_json_support/test_json_support.cpp`, which tests T005
  and T006. Expected results:

  | Case | Expected |
  |---|---|
  | the same object written pretty with `\n`, pretty with `\r\n`, and compact | equal |
  | the same keys in another order | not equal |
  | `null` against `0` | not equal |
  | `"1"` against `1` | not equal |
  | a missing key | not equal |
  | invalid JSON | reported as a failure (use `EXPECT_NONFATAL_FAILURE`) |
  | 18446744073709551615 | survives the round trip |
  | a `JsonDocument` on a `LimitedAllocator` with a limit of 0, given one string value | `doc.overflowed()` is `true`, and the allocator counts a refusal |
  | the same with a generous limit | not overflowed |

  Commit T005–T007 together as `test: add helpers that compare JSON and limit its memory`.

**Checkpoint**: the helpers are trusted, so the story phases can use them.

---

## Phase 3: User Story 1, `/ota/status` without hand-written JSON (Priority: P1) 🎯 MVP

**Goal**: `/ota/status` is built with the library. There's no text template, size sum or
number writer, and the content is the same as before.

**Independent Test**: `pio test -e native -f test_ota_status_json` passes. Every former case
equals the old body by content, one reference case pins the new bytes, and running out of
memory gives `false`. The release build succeeds, with flash and RAM reported.

### Tests for User Story 1 (write first)

- [X] T008 [US1] In `lib/OtaStatusJson/OtaStatusJson.h` and `.cpp`, declare the test overload
  `bool formatOtaStatus(const OtaStatus &, char *buffer, std::size_t size,
  ArduinoJson::Allocator &allocator)` (data-model.md `Formatter.Signature`). For now it ignores
  the allocator and calls the existing formatter. Commit together with T011.
- [X] T009 [US1] In `test/test_ota_status_json/test_ota_status_json.cpp`, turn every existing
  test's exact comparison into a content comparison with `expectSameJson`
  (`test/support/JsonEquivalence.h`). The old expected bodies stay in the test as the
  reference text.

  This covers `ValidNewerRelease`, `InvalidVersionTxtIsReportedAsNull`,
  `FailedLookupIsReportedAsNull`, `FailedInstallCarriesItsErrorAndAge`, both parameterized
  suites, `FailedFetchCarriesItsReasonAndFailureCount`, `EventTimesAreWrittenAsIsoUtc`,
  `EventTimeIsNullWhileUnknown`, `NextCheckInSecondsIsWritten` and
  `WaitingUpdateCarriesItsVersion`.

  They still pass against the old formatter, since the content is the same. Commit as `test:`.
- [X] T010 [US1] In the same file, add `MatchesTheNewLayoutExactly`. It pins the exact bytes of
  one full reply in the layout of
  [contracts/json-outputs.md](contracts/json-outputs.md#layout):
  - `\r\n` line endings, two-space indent, `": "`;
  - an expanded `waitingUpdate`;
  - every field set, and the largest 64-bit age.

  It must **fail** against the old formatter on the line endings.
- [X] T011 [US1] In the same file, add or adjust the buffer, memory and edge-case tests
  (FR-005, FR-008, research R2, R3):

  | Test | Checks |
  |---|---|
  | `LargestReplyFits` | kept: the largest reply fits `BUFFER_SIZE` |
  | `BufferOneByteTooSmallFails` | `false` with a buffer one byte shorter than that reply needs |
  | `RunningOutOfMemoryFails` | `false` with a `LimitedAllocator` whose limit is too small for the largest reply; the buffer is large enough (fails until T013, since T008 ignores the allocator) |
  | `EnoughMemorySucceeds` | `true` with a `LimitedAllocator` with a generous limit |
  | `WorksWithoutAnAllocator` | the 3-argument form, as `LightWebServer` calls it, returns `true` and the expected content |
  | `RunningVersionFarTooLongDoesNotFit` | kept |
  | `QuotesAndBackslashesInTheRunningVersionAreEscaped` | `current` = `1.0"x\y` gives valid JSON with that value (spec Edge Cases) |
  | `EmptyRunningVersionIsWrittenAsEmptyString` | an empty `current` is written as `""` |

  Commit T008, T010 and T011 as `test: pin the new /ota/status layout and its failure paths`.
  The layout and memory tests fail until T013.

### Implementation for User Story 1

- [X] T012 [US1] In `lib/OtaStatusJson/OtaStatusJson.h`:
  - Remove `FORMAT`, `MAX_CURRENT_LENGTH` and every `MAX_…` constant that only fed the sum.
  - Set `BUFFER_SIZE = 1024`, a plain value, with a comment: the longest reply is guarded by
    `LargestReplyFits` (data-model.md `Formatter.Kept`, `Formatter.Reply buffers`).
  - Move the content description of the old `FORMAT` comment into the function comment, which
    points to `specs/002-ota-check-observability/contracts/ota-status.md` and
    [contracts/json-outputs.md](contracts/json-outputs.md).
  - The function comment also says: the running version must contain no control characters;
    the built-in one is checked at build time (`include/BuildInfo.h`, from PR 2; research R6,
    analysis L5).
  - Document that the allocator overload is for tests.
  - Include `<ArduinoJson.h>` in the header only as far as the overload's
    `ArduinoJson::Allocator` needs it.
- [X] T013 [US1] Rewrite `lib/OtaStatusJson/OtaStatusJson.cpp` per data-model.md "Formatter".
  - One internal function takes a `JsonDocument &` and fills it in the contract's key order;
    the 3-argument form builds `JsonDocument doc;`, the overload `JsonDocument doc(&allocator);`.
  - Keep `checkResultName` and `lastInstallResultName`.
  - Replace the text helpers (`writeUnsigned`, `writeAge`, `writeAt`, `writeError`) with small
    helpers that set a value or `nullptr`. `at` is formatted with `UtcTime::formatIso` into a
    local array, then set.
  - Return `false` on `doc.overflowed()` or if `measureJsonPretty(doc) + 1 > size`.
    Otherwise `serializeJsonPretty` into `buffer` (research R3).

  The text sources keep their guarantees (data-model.md "Text sources": error texts, release
  versions, times, running version). T009–T011 pass. Commit with T012 as
  `feat: build /ota/status with ArduinoJson`.
- [X] T014 [US1] In `lib/LightWebServer/LightWebServer.cpp`, update the comment above the
  `/ota/status` buffer (around lines 104–110). It now says:
  - the body is built by the `OtaStatusJson` formatter with ArduinoJson;
  - the buffer has a plain size, guarded by a test of the longest reply;
  - the 500 reply stays.

  The code is unchanged, and the 503 path uses the same formatter. The `static` buffer grows
  from 786 to 1,024 B: note it for T016's RAM figure. Commit as `docs:`.
- [X] T015 [P] [US1] In `specs/002-ota-check-observability/contracts/ota-status.md`, add a
  short note under "Body":
  - since feature 005 the body is built with ArduinoJson;
  - it has `\r\n` line endings, and `waitingUpdate` spreads over several lines;
  - the content is unchanged; see `specs/005-arduinojson-formatters/contracts/json-outputs.md`
    (FR-014).

  Commit as `docs:`.

### PR 1 evidence

- [X] T016 [US1] PR 1, per [quickstart.md](quickstart.md) §1–§3:
  1. Run `pio test -e native`: record the count against T001, and that there are no warnings.
  2. Run `PLATFORMIO_BUILD_FLAGS="-Wall -Wextra" pio test -e native`: record that `lib/`,
     `test/` and ArduinoJson produce no warning (SC-007).
  3. Run `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release`: record flash (expected about
     +6.3 KB) and RAM (the static buffer +238 B, minus the old format string), against T001.
  4. Run `actionlint`.
  5. Grep `lib/OtaStatusJson/` for `snprintf`, `FORMAT`, `writeUnsigned` and `MAX_`, and record
     that none remain (SC-001).
  6. Optional board upload (quickstart §3): `/ota/status` parses with `jq` and shows `\r\n`.
     Record whether it was done.

  Then push and open PR 1 with the evidence template: what was run, and what wasn't (no
  on-device memory check yet: US4). Report to the owner that it's ready.

  **Result (2026-12-27, branch at `abf5cb3`):**
  - Native test: 432 test cases, 432 passed, exit 0, 0 warnings (T001: 416).
  - Native test with `-Wall -Wextra`: 432 passed, 0 warnings.
  - Firmware build (`FIRMWARE_VERSION=0.7.0`, release): flash **526,925 B** (50.4 %),
    **+6,348 B** against T001; RAM **41,624 B** (50.8 %), **+108 B**. Only the existing
    PubSubClient warning.
  - `actionlint`: exit 0.
  - SC-001 grep: no `snprintf`, `FORMAT` or `writeUnsigned` left in `lib/OtaStatusJson/`. One
    `MAX_` remains: `MAX_CURRENT_LENGTH = 64`, kept as the running version length the buffer
    guarantees (data-model.md `Formatter.Kept` allows it); it feeds no size sum.
  - Longest reply: 768 B plus `'\0'`, in the 1,024 B buffer (scratch host program).
  - Board upload: not done.

**Checkpoint**: User Story 1 is complete and releasable on its own: `/ota/status` has no
hand-written JSON.

---

## Phase 4: User Story 2, Home Assistant still finds the lamp (Priority: P2)

**Goal**: the discovery config is built with the library, byte for byte as before. A
compile-time check guarantees that the running version has no control characters. A config
that can't be built is reported in the log.

**Independent Test**: `pio test -e native -f test_ha_messages` passes with its exact tests
unchanged (one deleted), and `test_build_info` and `test_ha_link` pass. Home Assistant still
shows the lamp (quickstart §4, if a board upload is done).

- [X] T017 [US2] After PR 1 is merged, branch `feature/005-arduinojson-formatters-discovery`
  from an up-to-date `develop`.

### Build-time version check

- [X] T018 [US2] In `include/BuildInfo.h`, declare
  `constexpr bool hasNoControlCharacters(const char *text)`, returning `true` for now, without
  logic (data-model.md "Text sources", running version, research R6). Don't add a
  `static_assert` yet.
- [X] T019 [US2] Create the suite `test/test_build_info/test_build_info.cpp`, which tests the
  function at run time (`EXPECT_*`), and at compile time for the `true` cases only
  (`static_assert`, so the suite still compiles while the function is a stub):

  | Input | Expected |
  |---|---|
  | `"0.7.0"`, `""`, `"debugBuild"`, `"0.0.0-dev"` | `true` |
  | `"1.0\n"`, `"\x01"`, `"1.0\x1f"` | `false` |
  | `"\x7f"` | `true`: the rule is "below 0x20", matching what the library escapes and what JSON forbids |

  It must **fail** on the `false` cases. This is US2's first failing test for the rule that
  replaces the version's `?` replacement. Commit T018 and T019 as `test:`.
- [X] T020 [US2] Implement `hasNoControlCharacters` in `include/BuildInfo.h` (a loop that is
  valid in a `constexpr` function under C++17). Add `static_assert`s for the `false` cases to
  T019's suite. Add `static_assert(hasNoControlCharacters(FIRMWARE_VERSION), "...")` next to
  the `FIRMWARE_VERSION` fallback, with a message that names spec 005 research R6.
  - Check that the release build (with an empty `FIRMWARE_VERSION` and with `0.7.0`), the
    debug build and the native build all compile.
  - T019 passes.

  Commit as `feat: check at build time that the firmware version has no control characters`.

### Config failure reported (research R10)

- [X] T021 [US2] In `lib/HaLink/HaLink.h`, add `bool configSent = true;` to `LinkEvent`, with a
  comment (data-model.md `LinkEvent.configSent`). No logic yet.
- [X] T022 [US2] In `test/test_ha_link/`, add `ConfigThatCannotBeBuiltIsReported`: a link
  whose running version has 65 characters, which `formatDiscoveryConfig` rejects already
  today. On connect, expect:
  - a `Connected` event with `configSent == false`;
  - availability and state published, and no publish on the config topic.

  Add the matching case for `Reannounced` (HA's status topic back online), and a check that a
  normal connect gives `configSent == true`. The `false` cases **fail**, since the field is
  never set. Use the suite's existing `StrictMock` style. Commit T021 and T022 as `test:`.
- [X] T023 [US2] In `lib/HaLink/HaLink.cpp`, let `announce()` return whether the config was
  published, and set `configSent` from it on the `Connected` and `Reannounced` events. No new
  event type, no use of `_held`; the event order stays as it is. T022 passes; every other
  `test_ha_link` test passes unchanged.
- [X] T024 [US2] In `src/main.cpp` `logHaEvent`, write one line when a `Connected` or
  `Reannounced` event has `configSent == false`, for example
  `HA: discovery config not sent (could not be built)`, in the style of the existing HA log
  lines. Check the release and debug builds. Commit T023 and T024 as
  `feat: report a Home Assistant discovery config that could not be built`.

### Discovery config with the library

- [X] T025 [US2] In `lib/HaLink/HaMessages.h` and `.cpp`, declare the test overload of
  `formatDiscoveryConfig` with a last parameter `ArduinoJson::Allocator &allocator`
  (data-model.md `Formatter.Signature`). For now it ignores the allocator.
- [X] T026 [US2] In `test/test_ha_messages/test_ha_messages.cpp`:
  - Remove `ReplacesControlCharactersInTheVersion`. Leave a one-line comment in its place:
    control characters in the version are now ruled out at build time (`include/BuildInfo.h`,
    research R6; spec SC-007's exception).
  - Add `RunningOutOfMemoryFails` (a too-small `LimitedAllocator` gives `false`),
    `EnoughMemorySucceeds`, and `WorksWithoutAnAllocator` (the form `HaLink` calls, with
    today's exact bytes).
  - Every other test stays **unchanged**, including `ExactDiscoveryConfig`,
    `EscapesQuotesAndBackslashesInTheVersion`, `LongestConfigFitsTheBuffer` and
    `BufferStaysBelowTheResearchEstimate`.

  `RunningOutOfMemoryFails` **fails** until T028. Commit T025 and T026 as `test:`.
- [X] T027 [US2] In `lib/HaLink/HaMessages.h`:
  - Remove `CONFIG_FORMAT`.
  - Set `CONFIG_BUFFER_SIZE = 512`, a plain value (data-model.md `Formatter.Reply buffers`).
  - Keep `VERSION_MAX` and `ADDRESS_MAX`: they are validation (data-model.md `Formatter.Kept`).
  - Move the content description (no whitespace, abbreviated keys, `"name": null`) into the
    function comment. Say that `"` and `\` are escaped by the library, and that the version
    must contain no control characters, which the build checks for the built-in one
    (`include/BuildInfo.h`; research R6, analysis L5).
- [X] T028 [US2] Rewrite `HaMessages::formatDiscoveryConfig` in `lib/HaLink/HaMessages.cpp`
  with a local `JsonDocument`, shaped like T013 (one internal function, two public forms).
  - Use the keys in today's order: `~`, `name` (`nullptr`), `uniq_id`, `cmd_t`, `stat_t`,
    `avty_t`, `ic`, then `dev` with `ids` (an array of one), `name`, `mf`, `mdl`, `sw`, `cu`.
  - Keep the version and address length checks.
  - Return `false` on overflow or if `measureJson(doc) + 1 > size`; otherwise `serializeJson`
    (research R3, R5).
  - Remove the escape loop.

  All tests in `test_ha_messages` and `test_ha_link` pass. Commit T027 and T028 as
  `feat: build the HA discovery config with ArduinoJson`. The message says: the bytes are
  unchanged for every version the build allows; control characters in the version are no
  longer replaced at run time but ruled out at build time (research R6, analysis C2).
- [X] T029 [US2] In `lib/Esp8266Ha/Esp8266BrokerClient.h` (around line 44), replace the summed
  `BUFFER_SIZE` with the plain value `576` (data-model.md `Esp8266BrokerClient.BUFFER_SIZE`,
  research R11). Next to it, add a `static_assert` that `BUFFER_SIZE` is at least
  `HaMessages::CONFIG_BUFFER_SIZE + MQTT_MAX_HEADER_SIZE + 2` plus the config topic's size,
  using the same terms as today's sum, with a message that names spec 005 research R11.
  - Check that the release build compiles, and that it fails with a temporary
    `BUFFER_SIZE = 500` (then revert).
  - Commit as `refactor: give the MQTT buffer its own size` (the buffer grows by 7 B; no
    behavior changes).
- [X] T030 [P] [US2] In `specs/003-home-assistant-integration/contracts/mqtt-topics.md`, add a
  short note to the discovery config section:
  - since feature 005 it is built with ArduinoJson, byte for byte unchanged;
  - control characters in the version are ruled out at build time;
  - a config that can't be built is logged (research R10);
  - see `specs/005-arduinojson-formatters/contracts/json-outputs.md` (FR-014).

  Commit as `docs:`.
- [X] T031 [US2] PR 2 evidence (quickstart §1, §2, and §4 if uploaded):
  1. Native tests, with the count and no warnings; the `-Wall -Wextra` run.
  2. Release build: flash and RAM against T016 and T001.
  3. `actionlint`.
  4. Grep `lib/HaLink/HaMessages.cpp` for `snprintf` of JSON, `CONFIG_FORMAT` and the escape
     loop: none remain (SC-001). The topic `snprintf`s in `makeTopics` aren't JSON and stay.
  5. Optional board upload: Home Assistant still shows the light with the same name and
     device, and switches it; no "discovery config not sent" line in the log (quickstart §4).
     Record whether it was done.

  Then push and open PR 2. Its description names the adapter changes (`Esp8266BrokerClient`,
  `src/main.cpp`) and how they were verified (plan, adapter records).

  **Result (2026-12-27, branch at `54e8151`):**
  - Branch: stacked on PR 1's branch (`feature/005-arduinojson-formatters`, PR #95, not yet
    merged), not on `develop`, at the owner's request; PR 2 targets PR 1's branch and is
    retargeted to `develop` once #95 is merged (T017).
  - Native test: 442 test cases, 442 passed, exit 0, 0 warnings (T016: 432; +5
    `test_build_info`, +3 `test_ha_link`, +3 and −1 `test_ha_messages`).
  - Native test with `-Wall -Wextra`: 442 passed, 0 warnings.
  - Firmware build (`FIRMWARE_VERSION=0.7.0`, release): flash **529,509 B** (50.7 %),
    **+2,584 B** against T016 and **+8,932 B** against T001; RAM **41,540 B** (50.7 %),
    **−84 B** against T016 and **+24 B** against T001. Only the existing PubSubClient warning.
  - Build-time check: the release build with an empty `FIRMWARE_VERSION` and with `0.7.0`, and
    the debug build, compile. `g++ -fsyntax-only` with `FIRMWARE_VERSION` `"1.0\n"` and
    `"1.0\x01"` stops at the `static_assert`. (Through `pio run`, `FIRMWARE_VERSION='1.0\n'`
    arrives as a backslash and an `n`, two printable characters, so that build passes.)
  - MQTT buffer: `BUFFER_SIZE = 500` stops the build at the new `static_assert`; 576 compiles
    (lower bound now 571).
  - Longest discovery config: 497 B plus `'\0'`, in the 512 B buffer (scratch host program).
  - `actionlint`: exit 0.
  - SC-001 grep: no `CONFIG_FORMAT`, escape loop or JSON `snprintf` left in
    `lib/HaLink/HaMessages.*`. The `snprintf`s that remain build topics, the topic base `~`
    and the `cu` URL: plain text, not JSON.
  - Board upload: not done (quickstart §4 runs in T041).

**Checkpoint**: User Stories 1 and 2 are complete. Home Assistant sees identical bytes, and a
config that can't be built is visible.

---

## Phase 5: User Story 3, `/wifi/status` and `/ha/status` without hand-written JSON (Priority: P3)

**Goal**: the last two bodies are built with the library, and no hand-written JSON logic is
left (SC-001).

**Independent Test**: `pio test -e native -f test_wifi_status_json` and
`-f test_ha_status_json` pass. Each converted case equals the old body by content, one
reference case per output pins the new bytes, and running out of memory gives `false`.

- [X] T032 [US3] After PR 2 is merged, branch `feature/005-arduinojson-formatters-status` from
  an up-to-date `develop`.

### Tests for User Story 3 (write first)

- [X] T033 [P] [US3] `/wifi/status`:
  - In `lib/WifiStatusJson/WifiStatusJson.h` and `.cpp`, declare the allocator overload; for
    now it ignores the allocator.
  - In `test/test_wifi_status_json/test_wifi_status_json.cpp`:
    - Turn `MatchesTheContractExampleExactly`, `NoLossYetGivesNullAndZero` and
      `NotJoinedGivesNullJoinTimes` into content comparisons (`expectSameJson`).
    - Add `MatchesTheNewLayoutExactly`, with the exact bytes of the contract example in the new
      layout ([contracts/json-outputs.md](contracts/json-outputs.md#layout) shows it).
    - Add `RunningOutOfMemoryFails`, `EnoughMemorySucceeds` and `WorksWithoutAnAllocator`, as
      in T011.
    - Keep `LongestReplyFitsTheBuffer`, `BufferOneByteTooSmallFails` and
      `ContainsNoNetworkNameAddressOrPassword`.

  The layout and memory tests **fail** against the old formatter. Commit as `test:`.
- [X] T034 [P] [US3] `/ha/status`:
  - In `lib/HaStatusJson/HaStatusJson.h` and `.cpp`, declare the allocator overload; for now it
    ignores the allocator.
  - In `test/test_ha_status_json/test_ha_status_json.cpp`:
    - Turn `MatchesTheContractExampleExactly`, `OffHasNoReasonTimesOrBroker`,
      `ConnectedShowsHowLongAndNoLastUp`, `ConnectingBeforeTheFirstConnect`,
      `EachReasonHasItsName`, `InvalidSettingsHaveNoBroker` and
      `EscapesQuotesAndBackslashesInTheAddress` into content comparisons.
    - Add `MatchesTheNewLayoutExactly`, with a connected link and a broker, so `broker` expands
      over several lines.
    - Add `RunningOutOfMemoryFails`, `EnoughMemorySucceeds` and `WorksWithoutAnAllocator`.
    - Keep `TheLongestReplyFitsTheBuffer`, `ATooSmallBufferReturnsFalse` and
      `HasNoUserOrPasswordField` (spec US3 scenario 2).

  The layout and memory tests **fail** against the old formatter. Commit as `test:`.

### Implementation for User Story 3

- [X] T035 [P] [US3] Rewrite `lib/WifiStatusJson/WifiStatusJson.h` and `.cpp` per data-model.md
  "Formatter", shaped like T013:
  - Remove `FORMAT`, the `MAX_…` constants and `writeUnsigned`.
  - `writeOptional` becomes a helper that sets a value or `nullptr`.
  - Set `BUFFER_SIZE = 256`, a plain value (data-model.md `Formatter.Reply buffers`).
  - Apply the R3 failure checks; keep the key order of
    `specs/004-wifi-reconnect/contracts/wifi-status.md`.

  T033 passes. Commit as `feat: build /wifi/status with ArduinoJson`.
- [X] T036 [P] [US3] Rewrite `lib/HaStatusJson/HaStatusJson.h` and `.cpp` per data-model.md
  "Formatter", shaped like T013:
  - Remove `FORMAT`, `BROKER_FORMAT`, `escapeAddress`, its number writer and the `MAX_…` sums.
  - Keep `stateName` and the reason names.
  - The broker is a nested object, or `null`, as in
    `specs/003-home-assistant-integration/contracts/ha-http.md`. The address is set as text,
    and the library escapes it (data-model.md "Text sources", broker address).
  - Set `BUFFER_SIZE = 512`, a plain value (data-model.md `Formatter.Reply buffers`).

  T034 passes. Commit as `feat: build /ha/status with ArduinoJson`.
- [X] T037 [US3] Add the debug heap lines (research R8):
  - In `lib/LightWebServer/LightWebServer.cpp`, under `#ifdef SERIAL_DEBUG` only: after each of
    the three JSON replies (`/ota/status`, `/wifi/status`, `/ha/status`), print one serial line
    with the route, `ESP.getFreeHeap()` and `ESP.getMaxFreeBlockSize()`, using
    `Serial.printf_P(PSTR(...))` like the existing route logs. A small local function avoids
    repeating it.
  - In `src/main.cpp` `logHaEvent`, under `#ifdef SERIAL_DEBUG` only: the same line after a
    `Connected` or `Reannounced` event, labeled `announce` (analysis M4).
  - Update the comments above the other two `LightWebServer` buffers, as in T014.

  Check that the release build without `SERIAL_DEBUG` has **the same flash** as before this
  task, and that a build with `PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG"` compiles. Commit on
  its own as `feat: log free heap after each JSON reply and announce in debug builds`.
- [X] T038 [P] [US3] Add short notes, like T015, to
  `specs/004-wifi-reconnect/contracts/wifi-status.md` and
  `specs/003-home-assistant-integration/contracts/ha-http.md` (FR-014). Commit as `docs:`.
- [X] T039 [P] [US3] Update `CLAUDE.md`:
  - In the architecture table, the four formatter entries (`OtaStatusJson`, `WifiStatusJson`,
    `HaStatusJson`, and `HaMessages` in `lib/HaLink/`) say they build their output with
    ArduinoJson, a pure library.
  - Name `test/support/` (`JsonEquivalence.h`, `LimitedAllocator.h`) in the Tests row.

  Check `README.md` for JSON examples or wording that implies the old layout, and adjust only
  what is wrong. Commit as `docs:`.

### PR 3 evidence

- [X] T040 [US3] PR 3 evidence (quickstart §1–§3):
  1. Native tests, with the count and no warnings; the `-Wall -Wextra` run.
  2. Release build: flash and RAM against T031 and T001. The total growth is at most 20 KB
     flash and 1 KB static RAM (SC-004), and the image fits 1,044,464 B.
  3. A build with `-D SERIAL_DEBUG`.
  4. `actionlint`.
  5. Grep all four formatters (`lib/OtaStatusJson/`, `lib/WifiStatusJson/`, `lib/HaStatusJson/`,
     `lib/HaLink/HaMessages.*`) for JSON `snprintf`s, `FORMAT`, `writeUnsigned`, escape loops
     and buffer sums: record that none remain (SC-001).
  6. **Adding a field (SC-003, analysis L2):** in a throwaway change, add a dummy field to
     `WifiStatusJson` (for example `"rssi": -61`). Count the places touched in the formatter,
     record the count and the diff in the PR description, then discard the change
     (`git restore`). Nothing of it is committed.
  7. Optional board upload (quickstart §3). Record whether it was done.

  Then push and open PR 3.

  **Result (2026-12-27, branch at `7c5b69d`):**
  - Branch: stacked on PR 2's branch (`feature/005-arduinojson-formatters-discovery`, PR #96),
    not on `develop`, at the owner's request (T032).
  - Native test: 450 test cases, 450 passed, exit 0, 0 warnings (T031: 442; +1
    `test_wifi_status_json`, +7 `test_ha_status_json`, from new layout, memory and
    no-allocator tests).
  - Native test with `-Wall -Wextra`: 450 passed, 0 warnings.
  - Firmware build (`FIRMWARE_VERSION=0.7.0`, release): flash **529,757 B** (50.7 %),
    **+248 B** against T031 and **+9,180 B** against T001; RAM **41,596 B** (50.8 %), **+56 B**
    against T031 and **+80 B** against T001. Within SC-004 (+20 KB, +1 KB). Only the existing
    PubSubClient warning.
  - Debug heap lines (T037): the release build without `SERIAL_DEBUG` has the same flash
    before and after (529,757 B); with `PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG"` and
    `FIRMWARE_VERSION=0.6.0` it compiles (flash 531,829 B, RAM 41,596 B).
  - Longest replies (scratch host programs): `/wifi/status` 181 B in 256 B, `/ha/status` 373 B
    in 512 B.
  - `actionlint`: exit 0.
  - SC-001 grep of the four formatters: no JSON `snprintf`, `FORMAT`, `writeUnsigned`, escape
    loop or buffer sum left. What remains: `MAX_CURRENT_LENGTH` (kept, T016), and the
    `snprintf`s in `HaMessages.cpp` that build topics, `~` and the `cu` URL (plain text).
  - SC-003, adding a field: in a throwaway worktree, `doc["rssi"] = -61;` in
    `WifiStatusJson.cpp` was the only change, **1 line in 1 place** (before: the text template,
    the size sum and the `snprintf` arguments, 3 places). The reply grew to 197 B and still
    fits. Discarded, nothing committed. Diff:
    `+        doc["rssi"] = -61; // dummy field (SC-003 experiment)`
  - `/ha/status` address test: a line break in the address is now escaped instead of
    replaced with `?`, like the version in PR 2 (research R6); the broker address can't
    contain one (validation).
  - Board upload: not done (US4 runs it).

**Checkpoint**: all four outputs are built with the library. `develop` is ready for the release
gate.

---

## Phase 6: User Story 4, lamps stay healthy after the change (Priority: P1, release gate)

**Goal**: the on-device evidence that releasing is safe (FR-013).

**Independent Test**: quickstart §4 and §5 on the owner's lamp, with `develop` after PR 3, in
that order.

- [X] T041 [US4] With the owner, run [quickstart.md](quickstart.md) §4 with the release
  candidate (`develop` after PR 3, release build, no debug lines, `FIRMWARE_VERSION=0.7.0`).
  Home Assistant shows the same light (name, device, manufacturer, model) with no duplicate,
  switches it on and off, and the log has no "discovery config not sent" line (SC-006).
  Record it in this file, labeled as an on-device check.

  **Result (on-device check, 2026-12-27, 18:20–18:27 UTC, 19:20–19:27 German time):**
  - Board: lamp ESP-7AD611 (MAC bc:dd:c2:7a:d6:11), on `/dev/ttyUSB1` through usbipd. A
    second CH340 board on the same PC (an Arduino Uno of another project, `ttyUSB0`) was told
    apart by its output (9600 baud fan-controller log) and not used.
  - Board upload: `develop` at `d3f695f`, `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release
    -t upload --upload-port /dev/ttyUSB1`; flash 529,757 B, hash verified. `/build/info` shows
    `0.7.0`.
  - The lamp joined and connected to the broker (192.168.178.44:1883). `/ota/status`,
    `/wifi/status` and `/ha/status` parse as JSON and have `\r\n` line endings.
  - The owner restarted Home Assistant: the serial log shows `HA restarted: announced again`
    (18:25:09 UTC) and no "discovery config not sent" line. Same device, no duplicate (owner).
  - Switching from HA works (owner): the log shows `command -> on/off` and `state reported:
    ON/OFF` for two on/off pairs (18:26:49–18:26:59 UTC).
  - Observation, not caused by this feature: one `version.txt` fetch from `/ota/status` failed
    with `HTTP 302` (18:23:10 UTC); the automatic check before it (18:22:07, `upToDate`) and
    the next fetch (18:27:26, ok) succeeded. The update code is unchanged by feature 005.
- [X] T042 [US4] With the owner, run quickstart §5 on the lamp, with the same `develop`:
  1. Internet blocked for the lamp in the FRITZ!Box, LAN still working.
  2. Measurement build flashed by USB:
     `FIRMWARE_VERSION=0.6.0 PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG"`, release environment.
  3. Before: free heap and largest free block, from the announce and the first JSON reply.
  4. 200 requests to each status endpoint; the heap line after them.
  5. 10 Mosquitto restarts; the announce heap line after each.
  6. After: the same two values.
  7. Internet unblocked, no restart; `/ota/check-now`; the lamp installs `0.7.0` by OTA.
     Record `/build/info` and `/ota/status` afterwards.

  Record all values, with times in UTC and German time, in this file, labeled as on-device
  check and OTA update.

  **Partial result (on-device check, 2026-12-27, 18:31–18:58 UTC, 19:31–19:58 German time):
  steps 1–6 pass, step 7 (OTA install) fails twice; T042 stays open.**
  - Measurement build: release environment, `FIRMWARE_VERSION=0.6.0
    PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG"`, `develop` at `d3f695f`, flash 531,829 B, flashed
    by USB to `/dev/ttyUSB1` (MAC bc:dd:c2:7a:d6:11), hash verified. Internet blocked in the
    FRITZ!Box; the first update check failed (`connection failed`), as intended.
  - Before: announce after start, free 32,888 B, largest block 32,720 B; first JSON replies,
    free 32,400–32,440 B, largest block 26,448 B (a one-off dip, gone at the next reply).
  - HTTP load: 200 requests each to `/ota/status`, `/wifi/status`, `/ha/status` (18:34:22–
    18:35:08 UTC), all answered (200, or 503 for `/ota/status` without internet). Over the 600
    replies: free 32,320–32,464 B, largest block 26,432–32,120 B; after the load 32,440 B and
    32,080 B.
  - Broker restarts (owner, 18:40–18:50 UTC): 11 reconnects. Each `Connected` announce: free
    32,016–32,040 B, largest block **31,568 B every time**; each `HA restarted` announce: free
    32,688–32,712 B, largest block **32,216 B every time**. No drift; no "discovery config not
    sent" line.
  - After: `/ota/status` free 32,400 B, largest block 26,640 B once (one-off, like before),
    then 31,960–32,064 B over the next five replies. `/`, `/on`, `/off` work.
  - Memory criteria (SC-005): met. The largest block stays within 1 KB of before and above
    20 KB, with no downward drift.
  - Step 7, real install: internet unblocked without a restart; `POST /ota/check-now` at
    18:54:13 and 18:57:21 UTC. Each time `version.txt: ok`, then `Update failed: Wrong HTTP
    Code` about 3 s later; the lamp stays on `0.6.0` and `/ota/status` reports
    `lastInstall: failed`. The TLS connection was made (a reply came), with a largest block of
    about 32 KB before. GitHub's chain for `firmware.bin` (checked with curl): two redirects,
    the last to `release-assets.githubusercontent.com` with a signed URL of about 900
    characters; curl gets `200`. The exact code the lamp received isn't logged. The update
    code is unchanged by feature 005 (`lib/Esp8266Ota/`, last changed in `61e1865`).
    **Stopped and reported to the owner, as this task requires.**

  The failed install had its own cause: GitHub's 4 KB redirect header (bug
  `.specify/bugs/ota-update-failure`, fixed in PR #98).

  **Result of the rerun (on-device check and OTA update, 2026-12-28, 00:06–00:43 UTC,
  01:06–01:43 German time), `develop` at `f23dc21` (feature 005 and the fix): steps 1–6 pass;
  step 7 passes on the 7th attempt.**
  - Measurement build: release environment, `FIRMWARE_VERSION=0.6.0
    PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG"`, flash 545,081 B, static RAM 42,560 B, flashed by
    USB to `/dev/ttyUSB1` (MAC bc:dd:c2:7a:d6:11), hash verified. Internet blocked in the
    FRITZ!Box; the first update check failed (`connection failed`), as intended.
  - Before: announce after start, free 31,944 B, largest block 31,688 B; first JSON replies,
    free 31,600–31,640 B, largest block 31,208–31,256 B.
  - HTTP load: 200 requests each to `/ota/status`, `/wifi/status`, `/ha/status` (00:08:01–
    00:08:43 UTC), all answered (`/wifi/status` and `/ha/status` 200; `/ota/status` 503, by
    design while the last check failed, with a complete body). Over the 600 replies the
    largest block was 30,544–31,376 B, once 24,496 B on `/ota/status` (a one-off dip); after
    the load 31,192–31,336 B.
  - Broker restarts (owner, 00:09–00:20 UTC): 11 reconnects. Each `Connected` announce: free
    31,016–31,240 B, largest block 30,704–30,896 B; each `HA restarted` announce: free
    31,720–31,912 B, largest block 31,352–31,544 B. No drift; no "discovery config not sent"
    line.
  - After: `/ota/status` free 31,432 B, largest block 31,040 B (648 B below before). `/`,
    `/on`, `/off` work.
  - Memory criteria (SC-005): met.
  - Step 7, real install: internet unblocked without a restart; 7 attempts between 00:26 and
    00:42 UTC, by `POST /ota/check-now` and automatically:
    - attempts 1–3: `Update failed: HTTP error: connection failed` 14–16 s into the download
      connection (a stalled TLS handshake);
    - attempts 4–6: `Exception (29)` a few seconds into the download, the lamp restarted;
    - attempt 7 succeeded; the lamp restarted at 00:42:48 UTC into the published `0.7.0`
      (`/build/info`: `0.7.0`, `01c97c8`).

    The cause is the lamp's heap during TLS sessions (a few hundred bytes to about 1.5 KB
    free), not feature 005; see `.specify/bugs/ota-update-failure/fix.md`. A failed install
    after a successful check waits for the next regular check (24 h in normal use); after a
    crash the lamp checks again at once. The owner accepted this for the release on
    2026-12-28 and will look into hardware with more memory.
  - Afterwards `develop` was flashed back by USB as `0.7.0` (00:45 UTC); its first check
    succeeded.

  Pass: the largest free block is within 1 KB of before and at least 20 KB, with no drift
  across the announces; the lamp still switches; the install succeeds (SC-005). **If it fails,
  stop and report to the owner.** The fallback, a static-buffer allocator, is a new decision
  (spec US4 scenario 3, research R4). Afterwards the lamp runs the published `0.7.0`; T045
  brings it the new release.
- [X] T043 [US4] Update research R4 with the measured heap figures from T042, replacing the
  estimate (analysis L3). Commit as `docs:` in a small PR into `develop` before the release PR.

---

## Phase 7: Release and close

- [X] T044 Open the release PR `develop` → `main` (quickstart §6).
  - The default bump is patch (research R9); ask the owner whether to use `#minor` instead.
  - The description records T041 and T042 with their evidence types, and the flash and RAM of
    each PR.
  - It states that the install of T042 started from a USB-flashed `0.6.0` measurement build
    and installed the published `0.7.0`; a lamp taking this release by OTA is watched in T045
    (research R8, Principle III).

  The owner merges.

  **Result:** release PR #100 (2026-12-28), CI passed; the owner chose a patch. Merged at
  01:09 UTC. CI published **`v0.8.0`**, not `v0.7.1`: the tag action picks the bump from the
  commit types (`feat:` → minor), and the patch default of research R9 was wrong. The owner
  kept `v0.8.0`; README and CONTRIBUTING are corrected.
- [X] T045 After the owner merges:
  - Open the back-merge PR `main` → `develop`.
  - Watch the lamp take the release by OTA: `/build/info` shows the new version, the three
    status endpoints parse with `jq`, and Home Assistant still shows the light.
  - Record it in the back-merge PR and in this file.

  **Result (on-device check and OTA update, 2026-12-28, 01:12–01:18 UTC, 02:12–02:18 German
  time):** back-merge PR #101, merged. The lamp ran `develop` as `0.7.0` (flashed by USB at
  00:45 UTC). `POST /ota/check-now`: attempts 1 (01:12:24) and 2 (01:14:37) failed with
  `Update failed: HTTP error: connection failed` after about 15 s (the known heap limit, see
  `.specify/bugs/ota-update-failure/fix.md`); attempt 3 (01:16:21) succeeded, and the lamp
  restarted at 01:17:27 UTC. `/build/info`: `0.8.0`, `dd03821`. `/ota/status`, `/wifi/status`
  and `/ha/status` parse as JSON; the HA link reconnected at 01:17:30 UTC. Home Assistant
  shows the light and switches it (owner).
- [X] T046 Tick the tasks in this file with their results. Report to the owner that:
  - the feature is done and the assessment `json-framework` is carried out;
  - `/feature-wrapup 005` is the next step;
  - the follow-up idea of switching on `-Wall -Wextra` for `env:native` is open (plan,
    Follow-up ideas).

---

## Dependencies & Execution Order

### Phase dependencies

- **Setup (T001–T004)**: first, on the spec branch.
- **Foundational (T005–T007)**: after T004, since it needs the library in `env:native`. It
  blocks US1–US3, which use the helpers.
- **US1 (T008–T016)**: after Foundational. It's the MVP, and PR 1 contains everything up to
  T016.
- **US2 (T017–T031)**: after PR 1 is merged, since it needs the pin and the helpers. Within it,
  the three groups (version check, config failure, config formatter) touch different files;
  T028's commit message relies on T020, and T029 follows T027.
- **US3 (T032–T040)**: after PR 2 is merged. The order is the plan's (R9), not a technical
  need: only the pin and the helpers are prerequisites. T037 needs `logHaEvent`'s change from
  T024.
- **US4 (T041–T043)**: after PR 3 is merged, on `develop`. T041 before T042, because T042 ends
  by installing `0.7.0` over the candidate.
- **Release (T044–T046)**: after US4 passes.

### Within each story

- Declarations without logic (T008, T018, T021, T025, and the overloads in T033–T034) come
  first, so the tests compile and fail for the intended reason.
- The tests (T009–T011, T019, T022, T026, T033–T034) come before their implementation
  (T012–T013, T020, T023, T027–T028, T035–T036).
- Evidence tasks (T016, T031, T040) come last in their PR.

### Parallel opportunities

- T015 (contract note) can run alongside T012–T014.
- In US2: T030 alongside the code tasks; the version-check group (T018–T020) and the
  config-failure group (T021–T024) touch different files.
- In US3: T033 ∥ T034 (different suites), then T035 ∥ T036 (different formatters), with T038
  and T039 alongside them.
- T041 and T042 need the lamp and the owner, so they run one after the other.

### Parallel example: User Story 3

```text
Together: T033 test_wifi_status_json    |  T034 test_ha_status_json
Then:     T035 WifiStatusJson rewrite    |  T036 HaStatusJson rewrite
Along:    T038 contract notes            |  T039 CLAUDE.md / README
Then:     T037 debug heap lines (LightWebServer, main.cpp; after T035–T036)
```

---

## Implementation Strategy

### MVP first (User Story 1)

1. T001–T007: baseline, documents, pin, test helpers.
2. T008–T016: `/ota/status` on the library, then PR 1.
3. **Stop and validate:** the native tests and the build prove the approach on the largest
   body. `develop` stays releasable, though the release waits for US4.

### Incremental delivery

- PR 2 (US2) keeps Home Assistant's bytes identical, so it carries no risk for the one machine
  reader, and makes the one silent failure visible.
- PR 3 (US3) finishes the last two bodies and adds the heap lines.
- The release follows only after the on-device gate (US4). If the gate fails, the merged PRs
  stay on `develop`, and the owner decides on the allocator fallback before any release.

### Size of the work

- 46 tasks: 4 setup, 3 foundational, 9 for US1, 15 for US2, 9 for US3, 3 for US4, 3 release.
- Native suites:
  - changed: `test_ota_status_json`, `test_ha_messages` (one test removed),
    `test_ha_link` (`configSent`), `test_wifi_status_json`, `test_ha_status_json`;
  - new: `test_json_support`, `test_build_info`.
