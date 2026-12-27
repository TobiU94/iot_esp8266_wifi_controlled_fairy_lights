# Idea Research: Use an established C++ JSON library

- **Slug**: json-framework
- **Created**: 2026-12-27
- **Evidence confidence (overall)**: high for the questions the decision blocked on (see
  "Follow-up research", 2026-12-27, which supersedes the earlier ASSUMPTION entries about
  ArduinoJson); medium for the first round

## Users & Demand

- The only person asking is the project owner, and the request is a question ("does it make
  sense"), not a reported problem. [source: intake.md] (confidence: high)
- No issue, bug record or spec names a defect caused by malformed JSON. The three bug records
  under `.specify/bugs/` are about OTA results and version comparison. JSON appears in them
  only as the place where results are reported. [source: `.specify/bugs/*/assessment.md`,
  `git log --grep=json --grep=escap`] (confidence: medium: searched by keyword only)
- The consumers of the JSON are Home Assistant (MQTT discovery config) and people or scripts
  that read `/ota/status`, `/wifi/status` and `/ha/status`. [source: `lib/HaLink/HaMessages.cpp`,
  `lib/LightWebServer/`] (confidence: high)

## Prior Art

- **Inside this project: the JSON is generated only, never parsed.**
  - `version.txt` is plain text. [source: `lib/Esp8266Ota/Esp8266VersionSource.cpp`, `include/ota_config.h:18`]
  - The MQTT command payload is the plain string `ON` or `OFF`. [source: `lib/HaLink/HaMessages.h:17-18`]
  (confidence: high)
- **Four hand-written formatters, about 410 lines in total**, each pure core code with a
  native test suite:

  | Formatter | Lines | `TEST` macros |
  |---|---|---|
  | `OtaStatusJson.cpp` | 166 | 15 |
  | `HaStatusJson.cpp` | 135 | 10 |
  | `WifiStatusJson.cpp` | 58 | 6 |
  | `HaMessages.cpp` | 52 | 10 |

  They write with `snprintf` into fixed-size buffers whose maximum sizes are computed as
  constants (`MAX_UINT64_DIGITS`, `MAX_QUOTED_ERROR_LENGTH`, `BROKER_BUFFER_SIZE` …).
  [source: `wc -l`, `grep -c TEST`, `lib/*StatusJson/*.cpp`] (confidence: high)
- **Escaping is done in three different ways:**
  - **Replacing:** `sanitizeText()` replaces `"`, `\` and non-printable characters with `?`
    (`lib/OtaUpdater/OtaUpdater.cpp:22-38`). Spec 002 chose to reuse it on purpose, to keep
    "one rule for all texts that reach JSON" (`specs/002-ota-check-observability/research.md` R3).
  - **Escaping:** the broker address is escaped with a backslash and control characters are
    replaced (`lib/HaStatusJson/HaStatusJson.cpp:76-100`), and so is the firmware version in
    the discovery config (`lib/HaLink/HaMessages.cpp:25-46`).
  - **None needed:** release versions are digits and dots only
    (`lib/OtaStatusJson/OtaStatusJson.cpp:113`).

  (confidence: high)
- The JSON bodies were added step by step, one pure formatter per feature (commits `0b5c582`,
  `88a7e65`, `184022b`, `eceec07`). Spec 004 copied the `OtaStatusJson` pattern on purpose
  (`specs/004-wifi-reconnect/research.md:194`). [source: git log, spec 004 research]
  (confidence: high)
- No earlier spec, plan or research note looked at a JSON library and rejected it: searching
  for "ArduinoJson", "nlohmann" and "json librar" finds nothing in `specs/`, `.specify/memory/`,
  `README.md` or `CONTRIBUTING.md`. [source: grep] (confidence: high)
- **Libraries outside the project (not fetched, from general knowledge):**
  - **ArduinoJson** (bblanchon) is the usual JSON library on Arduino and ESP8266. It is
    header-only and also builds on a normal host, so the native tests could use it. Version 7
    allocates on the heap; version 6 also had fixed-size documents. [ASSUMPTION] (confidence: medium)
  - **nlohmann/json** is header-only and built for desktop C++. It reports errors with
    exceptions unless `JSON_NOEXCEPTION` is set, stores each value as a separate heap object
    (`std::map`, `std::vector`, `std::string`), and is generally seen as large for an MCU with
    about 80 KB of RAM. [ASSUMPTION] (confidence: medium)
  - Parser-only libraries such as jsmn exist, but the project parses no JSON (see above).
    [ASSUMPTION] (confidence: low)

## Market & Context

- **What happens if nothing changes:** the four formatters and their tests stay as they are.
  The cost shows up when the next JSON body or new field is added: a new formatter, a buffer
  size worked out by hand, and an escaping choice. That has happened four times in four
  features. [source: git log above] (confidence: medium)
- **The project limits outside dependencies.** Every firmware library is pinned to an exact
  version, with a comment that an update needs an on-device check:
  - WiFiManager 2.0.17 [source: `platformio.ini:19-26`]
  - PubSubClient 2.8 [source: `platformio.ini:19-26`]
  - GoogleTest 1.17.0, used only for the native tests [source: `platformio.ini:63-64`]

  A JSON library would be a fourth pin under the same rule. (confidence: high)

## Data & Constraints

- **Flash:** 519,225 of 1,044,464 bytes are used, about 49.7 % after spec 003. The constitution
  requires the new image to fit beside the running one (Principle III).
  [source: `specs/003-home-assistant-integration/research.md:283-291`,
  `.specify/memory/constitution.md:131-132`] (confidence: high for the figures at that date)
- **Heap:** 35.7 KB free, with a largest free block of 29.4 KB at idle, dropping to 20.1 KB
  after an HTTPS check. The TLS client needs about 17 KB in one block. Any extra heap use on the
  status or MQTT paths reduces that margin. [source: same research, line 291] (confidence: high)
- **Constitution Principle VIII:** "Hot paths SHALL avoid unneeded heap allocation and Arduino
  `String` concatenation that fragments the heap". Memory, flash use and library constraints
  "MUST be documented before hardware claims are made". [source: `constitution.md:192-200`]
  (confidence: high)
- **Constitution Principle I:** core logic depends on contracts, not on third-party libraries.
  A JSON library used inside core formatters must therefore build in `-e native` without
  Arduino headers. [source: `constitution.md:73-74, 220`; CLAUDE.md] (confidence: high)
- **The firmware builds without C++ exceptions.** The ESP8266 core adds `-fno-exceptions` and
  links `stdc++` without exception support unless `PIO_FRAMEWORK_ARDUINO_ENABLE_EXCEPTIONS` is
  defined. Turning exceptions on would make the image larger. [source:
  `~/.platformio/packages/framework-arduinoespressif8266/tools/platformio-build.py:258-271`,
  core 3.30102.0; the size effect of exceptions is an ASSUMPTION] (confidence: high for the
  flag)
- **The output is part of what other systems rely on.** Home Assistant reads the discovery
  config's keys (`mdl` and others in `HaMessages.cpp`), and tests check the exact bodies. A
  library may change the key order or whitespace. [source: `test/test_*json*`,
  `test/test_ha_messages`; whether those changes matter to HA is an ASSUMPTION] (confidence: medium)

## Evidence Against the Idea

- **No problem has been shown.** The project parses no JSON, and no bug has been traced to
  the generated JSON. The formatters are small, already written and tested (41 `TEST` macros).
  (high)
- **nlohmann/json is a poor fit for this platform:** it uses exceptions, which the build turns
  off, and allocates a heap object per value, which Principle VIII warns against, on an MCU
  where the TLS client already needs most of the largest free block. [ASSUMPTION about the
  library's behavior; the platform facts are cited] (medium)
- **Any library costs flash and heap,** adds another pinned dependency that needs on-device
  checks, and every lamp receives the change by OTA (CLAUDE.md, Principle III). (medium)
- **A rewrite could change the bytes that Home Assistant and the tests rely on** without
  fixing any reported fault. (medium)

## Evidence For the Idea

- **Escaping is inconsistent:** two different rules (replacing with `?` or escaping with `\`)
  plus places that rely on the input never needing escaping. A library escapes every string the
  same way. (high, from the code)
- **Every new body repeats the same manual work:** the buffer-size arithmetic, `snprintf` format
  strings and escaping helpers have been written four times. (high)

## Gaps & Open Questions

- [NEEDS CLARIFICATION: Is any upcoming work (new endpoints, a remote-control app, MQTT JSON
  payloads, parsing a JSON release manifest) expected to add JSON, especially parsing? The
  untracked `remote_control_app/` and `feature_backlog/` may hold such plans; they weren't
  read (they belong to the owner).]
- [NEEDS CLARIFICATION: The current flash, RAM and heap figures for `develop`: the last
  measurement is from 2026-12-22, before spec 004 was merged.]
- [NEEDS CLARIFICATION: How much flash and heap ArduinoJson (and nlohmann with
  `JSON_NOEXCEPTION`) would add when rendering these four bodies on this toolchain. This needs
  a measured build, not published numbers.]
- [NEEDS CLARIFICATION: Whether a library could keep the current bodies byte for byte (key
  order, no whitespace, `null` handling, numbers up to 64 bits).]
- [NEEDS CLARIFICATION: The library facts above should be checked against the libraries'
  current documentation.]

## Sources

- Repository files cited inline (read-only): `lib/`, `include/`, `platformio.ini`, `specs/002`,
  `specs/003`, `specs/004` research, `.specify/memory/constitution.md`, `.specify/bugs/`,
  `test/`, git history.
- ESP8266 core build script: `~/.platformio/packages/framework-arduinoespressif8266/tools/platformio-build.py`
  (local package, read-only).
- https://github.com/bblanchon/ArduinoJson (host: github.com, policy: allowlisted, **fetch
  skipped**: the available fetch tool can't pin or report the connected address, so the
  research skill's connection-safety rule refuses it) — `[UNVERIFIED — fetch skipped]`
- https://github.com/nlohmann/json (host: github.com, policy: allowlisted, **fetch skipped**,
  same reason) — `[UNVERIFIED — fetch skipped]`

---

## Follow-up research (2026-12-27): the decision's three blockers

This section answers the blocking questions in `decision.md`. It replaces the ASSUMPTION
entries about ArduinoJson above with checked facts.

**Method:**
- **Library source:** ArduinoJson came from the PlatformIO registry
  (`pio pkg install bblanchon/ArduinoJson`) and was read locally. No web page was fetched.
- **Experiment:** in a throwaway git worktree of `develop` at `5d05323`, `/ota/status` was
  rebuilt with the library. The worktree has since been removed and the checkout wasn't
  touched.
- **Harness:** a host program, built with `g++ -std=gnu++17 -fno-exceptions`, compared both
  outputs, counted heap use with a counting `ArduinoJson::Allocator`, and fed every control
  byte through the serializer.

### Blocker 1: library facts (confidence: high, cited from the package)

- **Release:** version 7.4.3, published 2026-03-02, MIT license, 7,124 GitHub stars, used by 534
  registry packages. [source: `pio pkg show bblanchon/ArduinoJson`]
- **No exceptions needed.** The `src/` tree has no `throw`, `try`, `typeid` or `dynamic_cast`.
  The library built and ran with `-fno-exceptions` on both the host and xtensa GCC.
  [source: grep of the package; both builds below]
- **Builds without Arduino.** It detects `std::string` and `std::string_view` support with
  `__has_include`. The host harness built without any Arduino header, so the native tests could
  use it under Principle I. [source: `ArduinoJson/Configuration.hpp`; harness build]
- **Heap only, no fixed-size memory.** Version 7 always allocates through an `Allocator`
  (`malloc` by default):
  - In 7.4.3, `StaticJsonDocument<N>` is only a deprecated alias of the heap-allocating
    `JsonDocument`.
  - Memory comes in pools of `ARDUINOJSON_POOL_CAPACITY` slots. The ESP8266's compiler gives
    128 slots of 8 bytes, so 1,024 bytes per pool, and a `JsonDocument` of 64 bytes.
  - A custom allocator, for example over a static buffer, is possible through the public
    `Allocator` interface.

  [source: `compatibility.hpp:62-71`, `Memory/Allocator.hpp`, `Configuration.hpp`; sizes read
  from xtensa-lx106-elf-g++ with a `sizeof` probe]
- **Incomplete escaping.** The serializer escapes only `"`, `\`, `\b`, `\f`, `\n`, `\r`, `\t`
  (and NUL in sized strings). **26 of the 31 control characters 0x01–0x1F come out raw**,
  0x01–0x07, 0x0B and 0x0E–0x1F among them. RFC 8259 requires them to be escaped, so such
  output is invalid JSON. Today's hand-written escapers replace every byte below 0x20 with `?`,
  which is stricter. `/` and UTF-8 pass through unchanged, which is valid JSON.
  [source: `Json/TextFormatter.hpp:55-65`, `Json/EscapeSequence.hpp:35`; harness output
  "raw control bytes in output: … (26 of 31)"]
  - **Correction (2026-12-27): no such byte can reach the JSON today,** so this needs no extra
    logic. Every string field is generated, validated or sanitized before it is formatted:
    - Release versions are digits and dots (`ReleaseVersion`).
    - Error texts go through `sanitizeText()`, which stays anyway because it also cuts them to
      64 characters (`lib/OtaUpdater/OtaUpdater.cpp:22-38`).
    - Broker addresses are letters, digits, `.` and `-`, and control characters are rejected
      on input (`lib/BrokerSettings/BrokerSettings.cpp:27-40`).
    - The device name and ID come from the MAC; times are generated by `UtcTime`.
    - The running version comes from CI (`BuildInfo.h`).

    The library takes over `"` and `\`. The only remaining case is a future field that carries
    unchecked outside text: it would need the existing `sanitizeText()`, not new logic.
    [source: the files named] (confidence: high)
- **64-bit numbers are fine:** `18446744073709551615` and `-9223372036854775808` were written
  correctly. [source: harness]

### Blocker 2: flash and heap cost (confidence: high for flash, medium for heap)

- **Baseline on `develop` at `5d05323`** (`pio run -e nodemcuv2-release`): flash 520,569 of
  1,044,464 bytes (49.8 %), RAM 41,516 of 81,920 bytes (50.7 %). This replaces the 2026-12-22
  figures. [source: build output]
- **With `/ota/status` built by ArduinoJson** (one body, the other three unchanged): flash
  526,881 bytes (50.4 %), so **+6,312 bytes**. RAM 41,372 bytes, so **−144 bytes static**: the
  hand-written format string no longer sits in RAM. The image still fits the OTA budget with a
  wide margin. [source: build output]
- **The cost of the other three bodies isn't measured.** Most of the 6.3 KB is likely shared
  library code that the other bodies would reuse. [ASSUMPTION] (confidence: medium)
- **Heap, measured on the host (64-bit):** 4,115–4,322 bytes at the peak, in 2–7 allocations
  per reply, all freed afterwards. [source: harness]
- **Heap, estimated for the ESP8266:** about 1.1–1.3 KB at the peak per `/ota/status` request,
  in up to 8 separate `malloc` calls (one 1,024-byte pool plus one block per copied string),
  freed at the end of the request. Today the formatter uses no heap at all: it writes into a
  static 786-byte buffer.
  - Basis: the xtensa sizes above, the 38 slots this body needs (19 members, one key and one
    value each, which fits one pool), and the host's allocation pattern.
  - Not measured on the lamp. [ASSUMPTION based on cited sizes] (confidence: medium)
- **No overlap with the HTTPS check.** The handler finishes `getUpdateStatus()`, including any
  live version lookup, before it formats. So the document's heap doesn't coexist with the TLS
  client's roughly 17 KB block in the same request. The many small allocations can still
  fragment the heap. [source: `lib/LightWebServer/LightWebServer.cpp:101-112`; the
  fragmentation effect is an ASSUMPTION] (confidence: medium)
- **Correction (2026-12-27): the heap risk is low, and its worst case is recoverable.**
  - **Running out:** about 1.2 KB against about 30 KB free isn't a realistic risk.
  - **Fragmentation:** the document's blocks are borrowed for one request, a few milliseconds,
    and all freed together, so the gaps they leave close again.
  - **Worst case:** if a 17 KB block were ever missing, the HTTPS version check fails. The lamp
    keeps its firmware, records `fetchFailed` and retries with backoff
    (`lib/OtaUpdater/OtaUpdater.cpp:123-162`, constitution Principle III).

  `decision.md`'s claim that heap trouble could leave lamps unable to fetch a fixing release
  overstated this for a transient 1 KB. One on-device check settles it: many `/ota/status`
  requests in a row, then the free heap and largest free block, and an update check that
  succeeds. [ASSUMPTION about fragmentation, cited for the failure path] (confidence: medium)

### Blocker 3: identical output (confidence: high)

- **`/ota/status` can't be reproduced byte for byte with the library's own serializers.**
  `serializeJsonPretty` ends lines with `\r\n` (hard-coded), where today's body uses `\n`. It
  also expands the nested `"waitingUpdate": {"version": "…"}` over three lines.
  - Keys, key order, values, `null`, booleans, indentation (2 spaces) and `": "` match.
  - The two bodies parse to the same JSON.
  - All 3 test cases differed in bytes. All 15 `TEST` cases of `test_ota_status_json` pin exact
    bytes, so they would fail or need rewriting.

  [source: harness output, `od -c`; `Json/PrettyJsonSerializer.hpp:25-57`]
- **`/wifi/status` and `/ha/status` use the same `\n` pretty layout**, so the same differences
  apply. [source: `lib/WifiStatusJson/WifiStatusJson.h:17-24`, `lib/HaStatusJson/HaStatusJson.h:15-23`]
- **The HA discovery config is compact,** and its contract says "sent without whitespace".
  `serializeJson`'s compact output may match it byte for byte. Not tested.
  [source: `lib/HaLink/HaMessages.h:32-35`, `specs/003-home-assistant-integration/contracts/mqtt-topics.md:67`]
  (confidence: low)
- **Readers.** A JSON parser such as Home Assistant's, `jq` or a browser doesn't care about
  `\r\n` or the nesting layout. A reader that compares bytes or uses line-based tools (`grep`,
  `sed`) would notice. No such reader is known. [ASSUMPTION] (confidence: medium)

### What this changes in the evidence

- **For C:**
  - Flash cost is small and measured.
  - No exceptions needed, and the library builds natively.
  - Output parses the same.
- **Against C** (corrected 2026-12-27; the first version listed the escaping gap as an
  objection, which the correction under Blocker 1 removes):
  - **Heap:** about 1 KB per request, borrowed and returned at once, where today's formatter
    uses none. That is a small, recoverable risk (see the correction under Blocker 2), and an
    accepted heap use rather than an "unneeded" one under Principle VIII, if the owner accepts
    it for the standard approach.
  - **Output:** the exact bytes of three bodies change (`\r\n`, nested layout), and their
    byte-exact tests have to be rewritten.
  - **Dependency:** one more pinned library, with an on-device check before release.
- **What C removes** (hand-written code that would go):
  - the escape loops in `HaStatusJson.cpp:76-100` and `HaMessages.cpp:25-46`;
  - the 64-bit number writers;
  - the format strings and the buffer-size constants.

  It doesn't remove the enum-to-name functions or the "value or `null`" decisions: those aren't
  JSON logic. The experiment's version of `/ota/status` was about 120 lines against 166.
- **Extra logic C would need:** none, if its layout and heap use are accepted. Otherwise:
  - a custom allocator over a static buffer, about 20 lines, to avoid the heap;
  - or a custom writer, to keep the old bytes (not worth it).
- **Still open:**
  - Peak heap and fragmentation on the lamp: the on-device check above.
  - Whether the HA discovery config matches byte for byte.
  - Whether JSON parsing is planned (owner: "not sure yet").

### Sources (follow-up)

- PlatformIO registry package `bblanchon/ArduinoJson@7.4.3` (via `pio pkg`; registry metadata
  names https://github.com/bblanchon/ArduinoJson.git; policy: package manager download, read
  locally as untrusted data, no web page fetched)
- Local builds: `nodemcuv2-release` of `develop` at `5d05323`, with and without the experiment;
  host harness; `xtensa-lx106-elf-g++` size probe. These were a throwaway experiment, not
  kept: `/ota/status` was built with ArduinoJson in a host program and in a firmware build,
  compared with today's body, and its flash and heap use measured. Feature 005 measures the
  real formatter in its first PR, and those figures replace these.
