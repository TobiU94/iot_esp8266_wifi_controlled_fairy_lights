# Research: Retire the Hand-Written JSON Formatting

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md)

The library choice itself was researched in the assessment
(`.specify/assessments/json-framework/research.md`, follow-up section, 2026-12-27). This
file records the design decisions the plan adds on top of it. Evidence is labeled as in the
constitution (Principle VII).

## R1. The library and how it's pinned

- **Decision**: ArduinoJson `bblanchon/ArduinoJson@7.4.3`, pinned exactly in `lib_deps` of
  both `env:nodemcuv2-base` (firmware) and `env:native` (tests). Each pin gets a comment
  stating why and that an update needs an on-device check (FR-010). The project's defaults
  stay: no `ARDUINOJSON_*` configuration macros.
- **Rationale**:
  - The firmware and the tests must compile the same library version.
  - The defaults already give what is needed (assessment research, Blocker 1):
    - 64-bit integers (`ARDUINOJSON_USE_LONG_LONG` is 1 on 32-bit CPUs);
    - no exceptions;
    - `std::string` support.
- **Evidence**:
  - **Native test**, 2026-12-27, throwaway worktree of `develop` at `5d05323` with the pin
    added to `env:native`: `pio test -e native` passed all 420 test cases, with **0 warnings**
    in the whole log. The run included the R5 probe suite. `lib_compat_mode = strict`
    accepted the library.
  - **Firmware build:** the assessment's `/ota/status` prototype built in
    `nodemcuv2-release` without library warnings. The ESP8266 core compiles with `-Wall`
    (`platformio-build.py:89`).
  - **Limit of that evidence:** `env:native` sets no warning flags, so "0 warnings" there
    means only the compiler's defaults. Each PR therefore also runs the native tests once with
    `PLATFORMIO_BUILD_FLAGS="-Wall -Wextra"` and records the result (analysis M3, SC-007).
    Switching these flags on permanently for `env:native` is a separate follow-up idea,
    outside this feature: existing code may produce warnings unrelated to JSON.
- **Alternatives considered**: a version range (`^7.4.3`): the build could change under the
  lamps without an on-device check, which the project rules out for every library. Copying
  the library into `lib/`: it loses the registry pin and its metadata.

## R2. Formatter interface and reply buffers

- **Decision**: the four formatter functions keep their signatures,
  `bool format…(const Input &, char *buffer, std::size_t size)`, and their callers keep
  their buffers: the `static` buffers in `LightWebServer` and the stack buffer in
  `HaLink::announce`. Each gets one **overload** with an extra
  `ArduinoJson::Allocator &allocator` parameter, used only by the tests (R3).
  - The hand-computed `BUFFER_SIZE` / `CONFIG_BUFFER_SIZE` sums and their `MAX_…` parts are
    replaced by **one plain size per output**:

    | Output | Today (computed) | New (plain) | Difference |
    |---|---|---|---|
    | `/ota/status` | 786 B | 1,024 B | +238 B |
    | `/wifi/status` | 186 B | 256 B | +70 B |
    | `/ha/status` | 371 B | 512 B | +141 B |
    | HA config | 510 B | 512 B | +2 B (stack, only while announcing) |

  - A native test pins that the longest possible output fits.
  - **Static RAM:** the three `static` buffers in `LightWebServer` grow by about **+450 B**
    in total. SC-004 caps the feature's static RAM growth at 1 KB, against 41,516 B on
    `develop` (50.7 % of 81,920 B), and every PR reports RAM against it (analysis M2,
    Principle VIII).
- **Rationale**:
  - **Callers unchanged:** `LightWebServer` and `HaLink` need no change beyond the constant's
    value, so the adapters keep their verification.
  - **No heap for the text:** the reply text needs no heap, since only the document is on the
    heap (R4).
  - **Failure path kept:** "too long → `false` → 500, or no config" stays (FR-005).
  - **Spec fit:** removing the arithmetic meets FR-001 and SC-001. The one plain constant is
    allowed by SC-001.
- **Alternatives considered**:
  - **Serialize into `std::string`:** grows by reallocation on the heap, adds a second heap
    block per reply, and changes every caller.
  - **Stream into `ESP8266WebServer`:** moves JSON into the adapter, where native tests can't
    reach it (Principle I), and needs chunked replies.
  - **Return the `JsonDocument` to the caller:** the same objection, and it widens the core
    boundary.

## R3. Detecting a document that can't be built or doesn't fit

- **Decision**: each formatter builds a local `JsonDocument` and returns `false` in two
  cases. Otherwise it serializes into the buffer and returns `true`.
  1. `doc.overflowed()` is true, meaning memory ran out while building.
  2. `measureJson(doc)` (or `measureJsonPretty(doc)`) + 1 > `size`.

  The existing length limits stay, since they are validation rather than JSON: version ≤ 64,
  address ≤ 15 in the discovery config.
- **Rationale**: `serializeJson` into a too-small buffer writes a cut-off text and only
  reports its length. Measuring first makes "never send a partial output" (FR-005) testable
  and certain.
- **Evidence**: the assessment harness: a too-small buffer gave `false`, the 786-byte
  buffer gave `true`. **Native host program**, not the device.
- **Testing the out-of-memory path** (analysis H3):
  - Each formatter has two public overloads. The one the callers use builds
    `JsonDocument doc;` with the library's normal memory. The one the tests use builds
    `JsonDocument doc(&allocator);` from an `ArduinoJson::Allocator &` it is given. Both call
    the same internal function that fills the document and serializes it.
  - The tests pass `test/support/LimitedAllocator.h`, a fake that hands out memory up to a
    set number of bytes and then returns `nullptr`. They expect `false`.
  - **Trap:** the library doesn't accept a null allocator as "use the normal one":
    `JsonDocument(Allocator *alloc = DefaultAllocator::instance())` stores the pointer as it
    is (`Document/JsonDocument.hpp:24`, `Memory/ResourceManager.hpp:31`), so `nullptr`
    crashes at the first allocation. The assessment prototype had exactly that default and
    only ran with a real allocator passed in. Passing a **reference** in the test overload
    rules it out. A test also calls each formatter through the callers' overload.
- **Alternatives considered**:
  - Comparing `serializeJson`'s return value with `size - 1`: it is ambiguous when the output
    exactly fills the buffer.
  - An optional `Allocator *` parameter defaulting to `nullptr`: it crashes as described
    above.
  - Not testing the path, and recording why: rejected by the owner. The path guards against
    a silent wrong `200` reply (analysis H3).

## R4. Memory: where the document lives and what it costs

- **Decision**: the `JsonDocument` is a local variable of the formatter function, with the
  default allocator (the tests' overload passes their own, R3). Its pool and copied strings are freed when the function returns, before
  the reply is sent (FR-012). Keys are string literals, which the library links rather than
  copies. Values from `std::string` and `char` arrays are copied.
- **Rationale**: this is the smallest and clearest lifetime, and nothing outlives the call.
- **Figures** (assessment research, Blocker 2):
  - The ESP8266 compiler reports 8-byte slots, 128-slot pools (1,024 bytes) and a 64-byte
    document.
  - Estimated peak per `/ota/status` reply: about 1.1–1.3 KB, in up to 8 allocations.
  - The other outputs are smaller.
  - The HA discovery config is built while the MQTT client's own buffer (about 570 B, R11)
    is on the heap, so that is the tightest moment; R8 measures it.
  - **Measured on the lamp (on-device check, T042, 2026-12-28):** the peak per reply was not
    measured; the heap lines are printed after a reply is sent, when its memory is already
    freed. What the lamp shows is that the replies leave no lasting cost: across 600 status
    replies and 11 broker reconnects, free heap stayed at 31,016–31,944 B and the largest
    block ended 648 B below its value before (31,688 B → 31,040 B). The 1.1–1.3 KB above stays
    the estimate for the peak.
- **Alternatives considered**: a static-buffer allocator over a fixed array: no heap use,
  but about 20 lines of custom code and a fixed cap. It is out of scope unless the on-device
  check shows a need (spec, User Story 4, scenario 3).

## R5. The Home Assistant discovery config stays byte for byte the same

- **Decision**: build the config with the keys in today's order and `serializeJson`'s
  compact output. The existing byte-exact tests in `test/test_ha_messages/` stay
  **unchanged** and are the proof (FR-002, User Story 2). The one exception is
  `ReplacesControlCharactersInTheVersion`, which is deleted because its rule moves to the
  build-time check of R6 (owner decision, analysis H1; spec SC-007).
- **Evidence** (**native test**, 2026-12-27, probe suite `test_json_probe` in the R1 worktree,
  since removed):
  - The library's config equals `HaMessages::formatDiscoveryConfig`'s bytes in 4 of 4 cases:
    version `0.6.0` with address `192.168.178.42`; an empty version; version `1.0"x\y`;
    a 64-character version with address `255.255.255.255`.
  - Values built by string concatenation (`"fairylights/" + id`, `"http://" + address + "/"`)
    are plain text assembly, not JSON logic.
- **Consequence**: settles the spec's open question "does the discovery config match byte for
  byte". Home Assistant sees no change at all, so SC-006 depends only on the lamp running.

## R6. Text that reaches JSON, and the running version

- **Decision**:
  - **Kept:** `sanitizeText()` in `OtaUpdater` stays as it is. It cuts error texts to 64
    characters and replaces non-printable characters, `"` and `\` with `?`. That is outside
    text from the update path (FR-004).
  - **Removed:** the hand-written escape loops in `HaStatusJson` (`escapeAddress`) and
    `HaMessages` (the version). The library escapes `"` and `\`.
  - **Broker address:** validated on input as letters, digits, `.` and `-`, with control
    characters rejected (`BrokerSettings.cpp`). It needs nothing new.
  - **Running version:** it appears in `/ota/status` (`current`) and in the discovery config
    (`sw`), and it is compiled in. It is the CI's SemVer, `"debugBuild"` or `"0.0.0-dev"`. It
    gets a **compile-time check** next to its definition in `include/BuildInfo.h`: a
    `constexpr` function and a `static_assert` that the version has no character below 0x20.
    That replaces today's runtime `?` replacement in `HaMessages`, and also covers `current`,
    which today isn't escaped at all.
  - **What the guarantee covers:** only the built-in version. The formatters still accept any
    text as a version. Their comments say that the version must have no control characters
    and where that is checked (analysis L5).
  - **Commit type:** removing the runtime replacement changes the formatter's behavior for a
    version with a control character (`1.0\n` gave `1.0?`, now gives an escaped `\n`), even
    though the build no longer allows such a version. So that commit is a `feat:`, not a
    `refactor:` (Principle V, analysis C2). The test that fails first for this change is the
    build-time check's own test (`test_build_info`).
- **Rationale**: the library escapes only `"`, `\`, `\b`, `\f`, `\n`, `\r` and `\t`, so other
  control characters would come out raw (assessment research, Blocker 1). Every text is either
  cleaned at its source or guaranteed at build time. That meets "no output may contain a raw
  control character" (FR-004) without any JSON code of our own.
- **Alternatives considered**:
  - Keep the `?` replacement for the version: hand-written text handling, the thing this
    feature removes.
  - Pass the version through `sanitizeText()`: it would turn `"` into `?` where today's config
    escapes it, which changes the bytes R5 keeps.
  - Configure the library to escape all control characters: 7.4.3 has no such option
    (`Json/EscapeSequence.hpp`).

## R7. Tests: the new layout and the old content

- **Decision**: two layers per output.
  1. **Layout pin:** at least one reference case pins the exact new bytes, including `\r\n`
     and the expanded nested objects. The spec accepts that layout, and the contracts show it.
  2. **Content equivalence:** every case of the old suite is kept as data. The test parses the
     old expected text and the new output (with `deserializeJson`), serializes both
     compactly, and compares the strings. That checks keys, key order, values, types and
     `null` in one comparison (FR-002, SC-002).

  3. **Failure paths:** the longest output fits; a buffer one byte too small gives `false`;
     memory running out gives `false` (R3); a call through the callers' overload works.

  The helpers live in `test/support/` (`JsonEquivalence.h`, `LimitedAllocator.h`), next to
  `test/mocks/`, and are shared by the suites. The discovery config keeps its byte-exact tests
  unchanged, except for the one deleted test (R5). A test that only compares a buffer constant
  with a number isn't written: it guards nothing that `LargestReplyFits` doesn't (analysis L1).
- **Rationale**:
  - The old tests' expected strings are the best record of "same information as before".
  - Comparing compact re-serializations is exact about order, which object equality isn't.
  - Reading JSON in *tests* doesn't conflict with FR-015, which concerns the firmware.
- **Alternatives considered**:
  - **Pin only the new bytes:** loses the link to the old content.
  - **Keep the old formatters alongside the new ones during a step:** dead code, and two
    formatters for one output (Principle IX).

## R8. Measuring the heap on the lamp

- **Decision**:
  - **Debug log lines:** the debug build (`SERIAL_DEBUG`) gets one serial line with
    `ESP.getFreeHeap()` and `ESP.getMaxFreeBlockSize()`:
    - after each JSON reply in `LightWebServer`;
    - after each announce in `src/main.cpp`, when it logs a `Connected` or `Reannounced`
      link event (analysis M4).

    Both are compiled only under `SERIAL_DEBUG`, so the release image is unchanged.
  - **No macro use today:** `SERIAL_DEBUG` is defined by `env:nodemcuv2-debug`, but no code
    uses it yet (grep of `src/`, `lib/`, `include/`, 2026-12-27). These lines would be its
    first use.
  - **Which build to measure:** the measurement build is the **release environment** with
    `PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG"` and `FIRMWARE_VERSION=0.6.0`, flashed by USB.
    - The debug environment's version `debugBuild` isn't a release, and the updater replaces
      any non-release at the next check (`OtaUpdater.cpp:264-269`).
    - `0.6.0` is older than the published `0.7.0` on purpose: the check ends with a real
      install of `0.7.0` (analysis H2).
  - **Internet blocked during the load:** the lamp would install `0.7.0` at its first check,
    right after joining. So before it boots, its internet access is blocked in the FRITZ!Box
    (per-device access profile "gesperrt"), while it stays on the home network. The HTTP
    requests and the MQTT broker (Home Assistant on the LAN) still work; the update checks
    fail and are logged, which is expected.
  - **Check procedure** ([quickstart.md](quickstart.md) §4 and §5), in this order:
    1. The Home Assistant check (SC-006) first: discovery, switching, state, with the
       candidate; then the candidate is flashed again as `0.6.0`, internet blocked.
    2. Heap before; 200 requests to each status endpoint; heap after.
    3. 10 broker restarts (Mosquitto add-on), so the lamp reconnects and announces each time;
       heap after each announce from the debug line.
    4. Internet unblocked, without restarting the lamp; `/ota/check-now`; the lamp downloads
       and installs `0.7.0` and reports it in `/ota/status` (SC-005).
- **Rationale**:
  - The firmware has no heap reporting today; spec 003's figures came from a temporary build.
  - Permanent debug-only lines make the check repeatable for later library updates. FR-010
    asks for an on-device check on each update.
  - The JSON code is identical in the debug and release builds.
  - `/ota/check-now` alone only reads `version.txt`. The download is what needs the HTTPS
    client's large block, and it runs after the JSON load, which is the worst realistic case.
- **Alternatives considered**:
  - **A heap field in a status endpoint:** changes an output's fields, which FR-002 rules out.
  - **A temporary, uncommitted build:** not repeatable.
  - **Watching the install only after the release:** too late, the firmware is
    already in the field.
- **Scope note**: Principle III's full update cycle is mandatory only for changes to OTA,
  Wi-Fi provisioning, flash layout or startup, and this feature changes none of them. The
  check still runs a real download and install, after the load, by owner decision. The
  release PR says so, and that the install came from a USB-flashed `0.6.0`, not from a lamp
  that took the release by OTA (Principle VII).

## R9. Order of the work

- **Decision**: three feature PRs, then one release:
  1. `/ota/status`, together with the library pin and the test helper.
  2. The discovery config, with `BuildInfo`'s compile-time check, the reported config
     failure (R10) and the MQTT buffer's own size (R11).
  3. `/wifi/status` and `/ha/status`.
- **Rationale**:
  - **PR 1:** it is the largest body and has a prototype, so it proves the approach first. It
    also carries the pin, which the others need.
  - **PR 2:** it is the output a machine depends on, and R5 already shows it can stay
    unchanged. It brings `BuildInfo`'s compile-time check because it removes the version's
    `?` replacement. PR 1 doesn't depend on that check: `current` was never escaped, and
    with PR 1 the library escapes its `"` and `\`, so `current` only gets safer.
  - **PR 3:** the two smallest bodies, done last.

  Each PR leaves `develop` buildable and releasable (Principle V). The release waits for
  User Story 4.
- **Version bump**: default patch. No field, endpoint or behavior is added; only whitespace
  changes. The owner can choose `#minor` in the release PR.
  - **Correction (2026-12-28):** this was wrong. The tag action picks the bump from the
    commit types, and hashtags have no effect, so the `feat:` commits of #95–#97 made the
    release a minor one: `v0.8.0`, not the `v0.7.1` the owner chose. The owner kept `v0.8.0`;
    README and CONTRIBUTING are corrected.

## R10. A discovery config that can't be built is reported

- **Decision** (analysis C1): when `formatDiscoveryConfig` returns `false`, `HaLink::announce`
  still sends availability and state, as today, and the link reports it:
  - The `LinkEvent` returned for the announce (`Connected` on a new connection,
    `Reannounced` after HA comes back) gets a field `configSent`, `true` by default.
  - `announce()` returns whether the config was published; `tick()` sets `configSent` from
    it. No extra event type and no use of `_held`, so the event order stays as today.
  - `src/main.cpp`'s `logHaEvent` writes one line when `configSent` is `false`, for example
    `HA: discovery config not sent (could not be built)`.
- **Test first** (`test/test_ha_link/`): a link with a 65-character running version, which
  `formatDiscoveryConfig` rejects today already. The test expects a `Connected` event with
  `configSent == false`, and no publish on the config topic. It fails today because the field
  doesn't exist.
- **Rationale**: today the failure is silent, which Principle II forbids; with the library
  there is a second cause, running out of memory. Reporting it fits how the link already
  reports everything else. The next announce (reconnect or HA restart) tries again anyway.
- **Alternatives considered**:
  - A `/ha/status` field: adds a field, which FR-002 rules out.
  - A retry of the config: new state-machine logic for a rare case.
  - Documenting it as a limitation: leaves the constitution conflict.

## R11. The MQTT buffer gets its own size

- **Decision** (analysis M1): `Esp8266BrokerClient::BUFFER_SIZE` becomes a plain value,
  `576`, instead of `CONFIG_BUFFER_SIZE + MQTT_MAX_HEADER_SIZE + 2 + sizeof(Topics::config)`
  (about 569 today, `lib/Esp8266Ha/Esp8266BrokerClient.h:44`). A `static_assert` next to it
  keeps the old sum as a lower bound, so a config buffer that outgrows the MQTT buffer stops
  the build.
- **Rationale**: the MQTT buffer is the adapter's own setting and shouldn't change silently
  when a formatter constant changes; the `static_assert` keeps the safety the sum gave.
- **Verification**: the firmware build (the `static_assert`), `LongestConfigFitsTheBuffer`
  (native), and the Home Assistant check on the lamp (SC-006). The plan's adapter records
  list it.
- **Alternatives considered**: keeping the sum (the owner chose to decouple); keeping
  `CONFIG_BUFFER_SIZE` at 510 to avoid any change.
