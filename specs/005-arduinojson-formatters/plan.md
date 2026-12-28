# Implementation Plan: Retire the Hand-Written JSON Formatting

**Branch**: `feature/005-arduinojson-formatters` | **Date**: 2026-12-27 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/005-arduinojson-formatters/spec.md`

## Summary

The lamp's four JSON outputs are hand-written today: text templates, buffer sizes summed by
hand, 64-bit number writers, and three escaping rules. The outputs are `/ota/status`,
`/wifi/status`, `/ha/status` and the HA discovery config. This feature builds all four with
**ArduinoJson 7.4.3**, pinned exactly, and removes that hand-written logic. Readers get the
same information. Only the status bodies' whitespace changes: `\r\n`, and nested objects on
their own lines.

Technical approach (see [research.md](research.md)):

- **Formatters keep their signatures** (`bool format…(input, buffer, size)`). Inside, each one
  fills a local `JsonDocument` and serializes it. The callers and their buffers stay, with one
  plain buffer size per output (R2). The formatter returns `false` if the document overflowed
  or the measured text doesn't fit, so a reply is never sent in part (R3). An overload with an
  `ArduinoJson::Allocator &` lets the tests make memory run out (R3).
- **The discovery config stays byte for byte the same.** A probe showed it matches in 4 of 4
  cases, so its existing exact tests stay unchanged, except one deleted test (R5).
- **A config that can't be built is reported:** the HA link's announce event carries
  `configSent`, and `src/main.cpp` logs it when `false` (R10). The MQTT buffer gets its own
  plain size with a `static_assert` (R11).
- **Text safety:** `sanitizeText()` stays for outside text. The two hand-written escape loops
  go. The compiled-in version gets a compile-time "no control characters" check, because the
  library escapes only `"`, `\` and a few control characters (R6).
- **Tests:** they keep every old case as data and compare by content, parsing both and
  comparing compact forms. One reference case per output pins the new bytes (R7).
- **Memory check:** debug-only serial lines report the heap after each JSON reply and after
  each announce. The release-gate check on the lamp runs 200 requests per endpoint and 10
  broker reconnects, then a real OTA download and install (R8).

## Technical Context

**Language/Version**: C++17 (`-std=gnu++17`) for the firmware and the native tests. Arduino
framework for ESP8266, core 3.1.2 (`framework-arduinoespressif8266` 3.30102.0), xtensa GCC
10.3, `-fno-exceptions`.

**Primary Dependencies**:
- **New:** `bblanchon/ArduinoJson@7.4.3`, MIT, header-only, default configuration, pinned in
  `env:nodemcuv2-base` and `env:native` (R1).
- **Existing pins, unchanged:** `tzapu/WiFiManager@2.0.17`, `knolleary/PubSubClient@2.8`,
  `google/googletest@1.17.0`.

**Storage**: N/A. Nothing is stored. The document lives on the heap only during one
formatter call (R4).

**Testing**: GoogleTest/GoogleMock in `pio test -e native`, with shared test helpers
`test/support/JsonEquivalence.h` and `test/support/LimitedAllocator.h` (R3, R7). Once per PR
also with `-Wall -Wextra` (R1). On-device checks per [quickstart.md](quickstart.md).

**Target Platform**: NodeMCU v2 (ESP8266, 80 KB RAM, 4 MB flash, 1,044,464 B OTA image
budget).

**Project Type**: embedded firmware with a small HTTP API and an MQTT link.

**Performance Goals**:
- **Flash:** at most +20 KB in total against 520,569 B (SC-004). The first step is measured at
  about +6.3 KB (assessment prototype).
- **Static RAM:** at most +1 KB in total against 41,516 B; about +450 B expected from the
  plain buffer sizes (SC-004, R2).
- **Heap per reply:** about 1.1–1.3 KB, freed on return (estimate, R4).
- **Memory after 200 requests per endpoint and 10 broker reconnects:** the largest free block
  within 1 KB of before, and at least 20 KB; then a real update installs (SC-005).

**Constraints**:
- **Plain core code:** the formatters stay core code without Arduino headers (Principle I).
  The library builds natively: 420 of 420 tests, 0 warnings (R1).
- **No lasting heap use:** nothing is kept between replies (FR-012). No `String`, no
  `delay()`.
- **Never a partial output:** the existing 500 texts and the "no config" path stay (FR-005).
- **Content:** fields, key order, status codes, topics and the discovery bytes stay unchanged
  (FR-002, R5).

**Scale/Scope**:
- **Changed formatters:** `lib/OtaStatusJson/`, `lib/WifiStatusJson/`, `lib/HaStatusJson/`,
  `lib/HaLink/HaMessages`.
- **Other changes:**
  - `include/BuildInfo.h` (the compile-time check);
  - `lib/HaLink/HaLink.h/.cpp` (`configSent`, R10) and `src/main.cpp` (its log line and the
    debug heap line after an announce);
  - `lib/Esp8266Ha/Esp8266BrokerClient.h` (own MQTT buffer size, R11);
  - `lib/LightWebServer/LightWebServer.cpp` (the debug heap line);
  - `platformio.ini`, the four suites plus `test_ha_link`, the two test helpers, four
    contracts in specs 002–004, `CLAUDE.md`.
- **No new contract interfaces and no new adapters.**

No NEEDS CLARIFICATION items remain. The assessment settled the library and the accepted
costs, and research R1–R11 settled the design, including the 15 decisions of the analysis
review (2026-12-27). The spec's open questions are settled as
follows:

| Open question | Answer |
|---|---|
| Does the discovery config match byte for byte? | Yes (R5) |
| Does the library build in the native runner without warnings? | Yes (R1) |
| How much flash do the other bodies add? | Measured per PR (FR-011) |
| Do any readers compare bytes? | None known; an accepted assumption (spec) |
| Is reading JSON planned? | Out of scope (FR-015) |

## Constitution Check

*GATE: checked before Phase 0, re-checked after Phase 1 design (below).*

| Principle | How the plan complies | Gate |
|---|---|---|
| I. Platform abstraction | ArduinoJson is a **pure library** under constitution 1.1.0, so core logic may use it without a contract. It meets all four conditions:<br>• **No side effects:** it only formats data, with no I/O, hardware, network, storage or timing; its heap use falls under VIII.<br>• **Portable:** it builds and behaves the same natively and in the firmware, with no Arduino header on the host (R1: 420 of 420 tests, 0 warnings).<br>• **Pinned:** exactly `7.4.3` in both environments, with a reason (R1).<br>• **Costed:** flash measured, heap estimated (R4), and measured on the lamp before release (quickstart §5).<br>No wrapper contract (Principle IX). | Pass |
| II. Explicit failure behavior | One boundary-like failure is added, memory running out while building. It maps to visible failures: 500 with its text, or, for the discovery config, no config published **and a log line** (contract json-outputs.md, R3, R10). Each formatter's out-of-memory path has a native test. Text validity is guaranteed per source (data model). | Pass |
| III. Recoverable field updates | No change to OTA, Wi-Fi provisioning, flash layout or startup, so the full update cycle isn't mandatory. It is exercised anyway: after the load, the lamp downloads and installs a published release by OTA (quickstart §5, R8). Flash is reported per PR and stays far inside the budget. | Pass, needs the on-device check |
| IV. Network exposure | No new endpoint, topic or field. No secret enters any output: the broker password was never a field and still isn't (spec US3 scenario 2). | Pass |
| V. Incremental change | Three PRs, one output (or two small ones) each, each leaving `develop` releasable (trajectory below). No refactor bundled with a behavior change: the layout change *is* the specified behavior, and the discovery config's switch is a `feat:` because it drops the version's `?` replacement (R6). The debug heap lines are their own commit. | Pass |
| VI. Tests and gates | Test-first per output: the converted suite fails against the old formatter before the new one is written, because of the pinned new layout or a new failure test. US2's first failing test is the build-time check's (R6), and `configSent`'s (R10). Every old case is kept by content, except the one deleted test (R7). Adapter changes are recorded below. | Pass |
| VII. Labeled evidence | PRs follow the evidence template. The release PR records the HA check, the memory check and the install, with their evidence types, and says that the install started from a USB-flashed `0.6.0` (quickstart §6). | Pass |
| VIII. Resource discipline | Memory and flash use are documented before any hardware claim: flash measured per PR, static RAM capped at +1 KB (R2), heap estimated (R4) and measured on the lamp in quickstart §5, including the announce. The heap use is short-lived and freed per call. The library's limits (escaping, no fixed memory) are recorded in R6 and R4. | Pass |
| IX. Simplicity | It removes custom code. What it adds is small and test-only or debug-only: two test helpers, one allocator overload per formatter, one event field, two debug lines. No wrapper around the library, and no production allocator unless the measurement needs one (YAGNI). | Pass |

### Adapter verification records (Principle VI)

| Adapter | Change | Verification |
|---|---|---|
| `LightWebServer` | Buffer constants take their new plain values; a `SERIAL_DEBUG`-only heap line after each JSON reply | Not natively testable (ESP8266WebServer). Bodies come from the natively tested formatters. On-device: quickstart §3, §5. Unverified until then. |
| `HaLink` (core, not an adapter) | Uses `HaMessages::CONFIG_BUFFER_SIZE`, which takes a new plain value; the announce event carries `configSent` (R10) | Native suite `test_ha_link`: existing tests unchanged, plus a test-first case for `configSent`. |
| `Esp8266BrokerClient` | `BUFFER_SIZE` becomes its own plain value, 576 B (about 569 today, +7 B on the heap while connected), with a `static_assert` against the config buffer, MQTT header and topic (R11) | Not natively testable (PubSubClient). Firmware build (the `static_assert`), `LongestConfigFitsTheBuffer` (native), and the HA check on the lamp (quickstart §4). Unverified until then. |
| `src/main.cpp` (composition) | Logs `configSent == false`; a `SERIAL_DEBUG`-only heap line after each announce | Not natively testable. Firmware builds with and without `SERIAL_DEBUG`; serial log during quickstart §5. |

## Trajectory

Three feature PRs into `develop`, then one release. Each PR starts with tests that fail for
the intended reason, keeps all other suites green, and leaves `develop` releasable on its own.

```text
PR 1: pin + /ota/status ──> PR 2: discovery config ──> PR 3: /wifi/status + /ha/status ──> Release
      (US1)                       (US2)                        (US3)                          (US4 gate)
```

### PR 1: The library and `/ota/status` (User Story 1)

- **Pin and helpers:**
  - `platformio.ini`: pin `bblanchon/ArduinoJson@7.4.3` in `env:nodemcuv2-base` and
    `env:native`, with comments (R1).
  - `test/support/JsonEquivalence.h`: parse two texts, compare their compact forms (R7).
  - `test/support/LimitedAllocator.h`: memory up to a set number of bytes, then none (R3).
- **Tests first:** `test_ota_status_json` is rewritten.
  - Every former case is kept as content equivalence.
  - One reference case pins the new bytes (`\r\n`, expanded `waitingUpdate`).
  - The longest body fits `BUFFER_SIZE`; a too-small buffer gives `false`; running out of
    memory gives `false`; a call without an allocator works.
  - They fail against the old formatter for the intended reason, the new layout or the
    memory failure.
- **Formatter:** `OtaStatusJson` builds a `JsonDocument`. Removed: `FORMAT`, the `MAX_…` sums,
  `writeUnsigned`, and the text helpers. Kept: the result names and the `null` decisions.
  `BUFFER_SIZE` becomes one plain value. The comment says the running version must have no
  control characters (R6).
- **Docs:** a note in `specs/002-…/contracts/ota-status.md` pointing to this feature's
  json-outputs contract.
- **Spec documents:** `specs/005-arduinojson-formatters/` travels with this PR.
- **Evidence:** native tests (also once with `-Wall -Wextra`), release build with flash
  against 520,569 B (expected about +6.3 KB) and RAM against 41,516 B, and on-device
  quickstart §3 for `/ota/status` if a board upload is done.

### PR 2: The discovery config (User Story 2)

- **Build-time check:** `include/BuildInfo.h` gets a `constexpr` check and a `static_assert`
  that `FIRMWARE_VERSION` has no character below 0x20 (R6), plus a native test of the
  `constexpr` function.
- **Formatter:** `HaMessages::formatDiscoveryConfig` builds the config with the library
  (compact). Removed: `CONFIG_FORMAT` and the version escape loop. Kept: the version ≤ 64 and
  address ≤ 15 checks. `CONFIG_BUFFER_SIZE` becomes one plain value. Committed as `feat:`
  (R6).
- **Tests:** `test_ha_messages`'s byte-exact tests stay **unchanged** and must pass (R5),
  except `ReplacesControlCharactersInTheVersion`, which is deleted. New: a too-small buffer and
  running out of memory give `false`; a call without an allocator works.
- **Config failure reported:** `LinkEvent::configSent`, test-first in `test_ha_link`, and its
  log line in `src/main.cpp` (R10).
- **MQTT buffer:** `Esp8266BrokerClient::BUFFER_SIZE` its own plain value with a
  `static_assert` (R11).
- **Docs:** a note in `specs/003-…/contracts/mqtt-topics.md`.
- **Evidence:** native tests (also with `-Wall -Wextra`), release build with flash and RAM, and
  on-device quickstart §4 if a board upload is done (HA still shows the lamp).

### PR 3: `/wifi/status` and `/ha/status` (User Story 3)

- **Tests first:** both suites are rewritten as in PR 1. `/ha/status` gets one case each for
  the broker address and for no broker, and a check that no password appears.
- **Formatters:**
  - `WifiStatusJson`: removed `FORMAT`, the sums and `writeUnsigned`.
  - `HaStatusJson`: removed `FORMAT`, `BROKER_FORMAT`, `escapeAddress`, the sums and its
    number writer.
- **Debug heap lines:** in `LightWebServer` and after each announce in `src/main.cpp`, their
  own commit (R8).
- **Docs:**
  - notes in `specs/004-…/contracts/wifi-status.md` and `specs/003-…/contracts/ha-http.md`;
  - `CLAUDE.md`: the architecture table names ArduinoJson in the formatter rows and in the
    pins.
- **Evidence:** native tests (also with `-Wall -Wextra`), release build with the total flash and
  RAM (SC-004), quickstart §3, and a throwaway dummy field in one formatter that shows adding a
  field takes one change (SC-003).

### Release (User Story 4 gate)

- **Release PR:** `develop` → `main`, default patch bump (R9).
- **Records:** quickstart §4 (HA) and §5 (memory, reconnects, real install) on the candidate,
  with evidence types and dates. It says the install started from a USB-flashed `0.6.0`
  measurement build, not from a lamp that took this release by OTA.
- **Afterwards:** the back-merge `main` → `develop`, and the owner runs `/feature-wrapup 005`.

**Why this order:**
- PR 1 proves the approach on the hardest body and brings the pin.
- PR 2 protects the one machine reader early, at no risk, since its bytes don't change.
- PR 3 finishes the smallest bodies. Any PR can wait without blocking the others' value.

## Project Structure

### Documentation (this feature)

```text
specs/005-arduinojson-formatters/
├── plan.md              # This file
├── research.md          # Phase 0: R1–R11
├── data-model.md        # Phase 1: outputs, formatter shape, text sources
├── quickstart.md        # Phase 1: host and on-device validation
├── contracts/
│   └── json-outputs.md  # layout, validity, failure and memory rules of the four outputs
├── checklists/requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks; not created here)
```

### Source Code (repository root)

```text
platformio.ini                       # pin ArduinoJson in nodemcuv2-base and native (PR 1)
include/BuildInfo.h                  # compile-time check of FIRMWARE_VERSION (PR 2)
lib/
├── OtaStatusJson/                   # built with the library (PR 1)
├── HaLink/HaMessages.h/.cpp         # discovery config built with the library (PR 2)
├── HaLink/HaLink.h/.cpp             # LinkEvent::configSent (PR 2)
├── Esp8266Ha/Esp8266BrokerClient.h  # own MQTT buffer size + static_assert (PR 2)
├── WifiStatusJson/                  # built with the library (PR 3)
├── HaStatusJson/                    # built with the library (PR 3)
└── LightWebServer/LightWebServer.cpp  # debug heap line (PR 3); buffer constants follow
src/main.cpp                         # logs configSent (PR 2); debug heap line after announce (PR 3)
test/
├── support/JsonEquivalence.h        # new shared helper (PR 1)
├── support/LimitedAllocator.h       # new shared helper (PR 1)
├── test_json_support/               # tests of the two helpers (PR 1)
├── test_build_info/                 # build-time version check (PR 2)
├── test_ha_link/                    # + configSent case (PR 2)
├── test_ota_status_json/            # rewritten (PR 1)
├── test_ha_messages/                # unchanged exact tests, one deleted, new failure cases (PR 2)
├── test_wifi_status_json/           # rewritten (PR 3)
└── test_ha_status_json/             # rewritten (PR 3)
```

**Structure Decision**: no new module. The formatters stay where they are, in the core layer
of CLAUDE.md, and only their insides change. The test helpers go in a new `test/support/`:
`JsonEquivalence.h` isn't a test double, and `LimitedAllocator.h` is a fake of a library
interface, not of one of the project's contracts, which is what `test/mocks/` holds.

## Post-design Constitution Re-check

The design artifacts ([data-model.md](data-model.md),
[contracts/json-outputs.md](contracts/json-outputs.md), [quickstart.md](quickstart.md))
introduce no violation:
- No new contract interface, endpoint, topic or field.
- Every failure maps to a visible reaction; the one silent case (no discovery config) now
  logs (R10).
- Every text in every output has a named guarantee (data model, "Text sources").
- Memory use is estimated, short-lived, capped for static RAM, and has an on-device
  measurement before release, including the announce and a real install.
- The adapter changes are plain constants and debug-only lines, each recorded above.

Open risk, not a violation: the heap figure is an estimate until quickstart §5 runs. The
fallback, a static-buffer allocator, is known and small (research R4).

**Outcome (2026-12-28):** quickstart §5 met the memory criteria (tasks.md T042), so the
static-buffer fallback wasn't needed. The per-reply peak stays an estimate (research R4).

## Complexity Tracking

No violations. The plan's earlier exception (direct use of a third-party library in core
logic) is resolved by constitution 1.1.0, which allows pure libraries (Principle I).

## Follow-up ideas (not part of this feature)

- Switch on `-Wall -Wextra` permanently for `env:native` in `platformio.ini`, as its own small
  change: existing code may produce warnings unrelated to JSON (analysis M3).
