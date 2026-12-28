# Feature Specification: Retire the Hand-Written JSON Formatting

**Feature Branch**: `feature/005-arduinojson-formatters`

**Created**: 2026-12-27

**Status**: Released in v0.8.0 (PRs #95–#97, release PR #100; 2026-12-28)

**Input**: User description: "Retire the hand-written JSON formatting: build the firmware's four JSON outputs with ArduinoJson 7 (7.4.3, pinned exactly). Input: the go decision of assessment json-framework, .specify/assessments/json-framework/decision.md (section "If go — Handoff to /speckit-specify"), backed by research.md, problem.md and concept.md in the same folder. Problem: every JSON body is hand-written: three escaping rules, and format strings, buffer-size arithmetic and 64-bit number writers repeated per body. The owner wants this messy custom formatting gone for maintainability. […] Accepted: the library's layout (\r\n line endings, nested objects expanded) as long as each body parses to the same JSON; about 1 KB of short-lived heap per reply; one more pinned dependency. Out of scope: reading JSON; changing fields, meanings or endpoints; a custom writer to keep the old bytes; a static-buffer allocator unless the on-device check needs one; nlohmann/json; the enum-to-name functions and the value-or-null logic."

**Background**: assessment `json-framework`
(`.specify/assessments/json-framework/`, verdict **go** for Option C on 2026-12-27). The
owner chose an established JSON library over the hand-written formatters for
maintainability: "I want to avoid this messy custom json formatting." The library is
**ArduinoJson 7**. Its fit, flash cost and output were checked in that assessment's
follow-up research, with a working prototype of `/ota/status`.

## Overview

The lamp sends four pieces of JSON:

| Output | Sent to | Built in |
|---|---|---|
| `/ota/status` | people and scripts on the home network (update state) | `lib/OtaStatusJson/` |
| `/wifi/status` | people and scripts on the home network (connection history) | `lib/WifiStatusJson/` |
| `/ha/status` | people and scripts on the home network (Home Assistant link state) | `lib/HaStatusJson/` |
| HA discovery config | Home Assistant, over MQTT, so the lamp appears as a light | `lib/HaLink/HaMessages` |

Today each one is written by hand:
- a text template with `%s` placeholders;
- buffer sizes worked out by hand;
- a hand-written writer for 64-bit numbers;
- three different ways of putting text into JSON (replace with `?`, escape with `\`, or rely
  on the input never needing it).

Adding one field means editing the template, the size sum and the argument list.

After this feature, all four are built with one established JSON library, and none of that
hand-written JSON logic remains. **Readers get the same information:** the same fields, values
and meanings. Only the whitespace of the three status bodies changes: line endings and how
nested objects are laid out.

Every merge into `main` reaches lamps in the field by unattended OTA (constitution
Principle III). So the change goes one output at a time, each step tested on its own, and the
release waits for one check on a real lamp.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - `/ota/status` without hand-written JSON (Priority: P1)

The maintainer opens the `/ota/status` formatter and finds no JSON text template, no
buffer-size sum and no number writer: the body is built field by field with the library.
Someone reading `/ota/status` gets the same information as before.

**Why this priority**: it is the largest body, with nested objects, texts and 64-bit
numbers, and the assessment's prototype covers it. If it works here, the approach works for
the others. On its own it already removes the biggest hand-written formatter.

**Independent Test**: the native tests of `/ota/status` pass against the new layout. For
each test case, the new body parses to the same JSON value as the old body. The firmware
builds, and its flash size is reported.

**Acceptance Scenarios**:

1. **Given** any lamp status (fresh boot with everything `null`; a failed check with a
   64-character error; an update waiting; the largest possible numbers), **When**
   `/ota/status` is requested, **Then** the body parses to the same JSON value as before:
   same keys, same key order, same values, same types, `null` where it was `null`.
2. **Given** the version lookup failed, **When** `/ota/status` is requested, **Then** the lamp
   still answers 503 with the same body as before.
3. **Given** the body can't be built completely, **When** `/ota/status` is requested,
   **Then** the lamp answers with the existing 500 error text, never with a cut-off body.
4. **Given** the maintainer reads the formatter, **When** they look for JSON text templates,
   quoting, escaping or number writers, **Then** there are none.

---

### User Story 2 - Home Assistant still finds the lamp (Priority: P2)

After the update, Home Assistant still shows the lamp as the same light: same name, same
device, same entity, still switchable. The discovery config is built with the library.

**Why this priority**: it is the only output a machine depends on without a person in
between. A broken discovery config makes the lamp disappear from Home Assistant. It is also
the output most likely to stay byte for byte the same, since it has no whitespace. So it
should be checked early.

**Independent Test**: the native tests of the discovery config pass. The new config is
compared with the old one for the same lamp and version: identical bytes, or the differences
listed and accepted. On a lamp, Home Assistant still discovers it and switches it.

**Acceptance Scenarios**:

1. **Given** a lamp identity, a firmware version and an address, **When** the discovery
   config is built, **Then** it parses to the same JSON value as before and contains no
   whitespace.
2. **Given** a firmware version with `"` or `\`, **When** the config is built, **Then** the
   version is escaped and the config is valid JSON.
3. **Given** a version or address longer than allowed, or a config that can't be built
   completely (not enough memory), **When** the lamp announces itself, **Then** it publishes
   no config, as today, and still publishes its availability and state. **New:** the serial
   log says that the config wasn't sent (constitution Principle II: no silent failure).
4. **Given** a lamp updated to this release, **When** Home Assistant restarts or the lamp
   reconnects, **Then** Home Assistant shows the same light and can switch it on and off.

---

### User Story 3 - `/wifi/status` and `/ha/status` without hand-written JSON (Priority: P3)

The two remaining status bodies are built with the library too. Their readers get the same
information.

**Why this priority**: they are small and flat, so the gain per body is smaller. Doing them
completes the goal that no hand-written JSON remains.

**Independent Test**: their native tests pass against the new layout. Each new body parses
to the same JSON value as the old one for each test case.

**Acceptance Scenarios**:

1. **Given** any connection record (no join yet, joined, losses, a self-restart), **When**
   `/wifi/status` is requested, **Then** the body parses to the same JSON value as before.
2. **Given** any link status (off, connecting, connected, failed with a reason, a broker
   address set), **When** `/ha/status` is requested, **Then** the body parses to the same JSON
   value as before. The broker address is written correctly, and the password never appears.
3. **Given** either body can't be built completely, **When** it is requested, **Then** the
   lamp answers with the existing 500 error text.

---

### User Story 4 - Lamps stay healthy after the change (Priority: P1, release gate)

Before the release reaches lamps in the field, the owner checks on a real lamp that building
JSON with the library leaves its memory healthy. The lamp still answers, still switches, and
still installs updates.

**Why this priority**: the library borrows memory for each reply, where today's code uses a
fixed buffer. Downloading an update needs one large free block of memory. A lamp that can't
install an update can't receive a fix. This check is the condition for releasing stories 1–3.

**Independent Test**: on a lamp with the new firmware:
1. many status requests are sent in a row;
2. the lamp reconnects to the Home Assistant broker several times;
3. the free memory and the largest free block are read and compared with the values before;
4. the lamp then downloads and installs a real release by OTA.

**Acceptance Scenarios**:

1. **Given** a lamp with the new firmware, **When** each status endpoint is requested many
   times in a row and the lamp reconnects to the broker repeatedly, **Then** afterwards the
   free memory and the largest free block are about what they were before (see SC-005), and
   the lamp still answers and switches.
2. **Given** the same lamp right after that, with a newer release published, **When** an
   update check runs, **Then** the lamp downloads and installs that release and runs it.
3. **Given** either fails, **When** the owner reviews it, **Then** the release waits. A fixed
   memory area for the library, kept out of scope until now, becomes the next step.

---

### Edge Cases

- **Largest numbers:** a 64-bit age of 18446744073709551615 and a 32-bit count of 4294967295
  must be written exactly, not rounded or cut off.
- **Empty texts:** an empty running version (a local build without CI values) is written as
  `""`, as today.
- **Quotes and backslashes:** a running version containing `"` or `\` is escaped, in
  `/ota/status` and in the discovery config.
- **Control characters:** the library escapes only some of them. Every text that can come
  from outside the firmware keeps being shortened and cleaned before it is written, as
  today. Texts from restricted sources (release versions, validated broker addresses, times,
  IDs from the MAC) need nothing new.
- **Not enough memory:** if memory runs out while an output is being built, the lamp sends
  no partial output. The status endpoints answer 500; the discovery config isn't published,
  and the log says so.
- **Nested objects** (`lastCheck`, `lastInstall`, `waitingUpdate`, `broker`, `dev`) keep their
  keys and key order. Only their layout changes.
- **Longer bodies:** the new layout makes the status bodies longer (`\r\n`, nested objects on
  their own lines). Each output's longest body must fit its new buffer. A body that still
  doesn't fit, for example with a far too long running version, fails with the existing error
  instead of being cut off.
- **`null` and `0`:** a missing value stays `null` and is never written as `0`.

## Requirements *(mandatory)*

### Functional Requirements

**Building the outputs**

- **FR-001**: The four outputs (`/ota/status`, `/wifi/status`, `/ha/status`, the HA
  discovery config) MUST be built with the established JSON library chosen in the assessment
  (ArduinoJson 7). After the feature, none of them may contain hand-written JSON logic:
  - no JSON text templates;
  - no hand-written quoting or escaping;
  - no hand-written number writers;
  - no buffer-size arithmetic for JSON text.
- **FR-002**: Each output MUST carry the same information as before, for every possible
  input: the same keys in the same order, the same values and types, and `null` where it was
  `null`. Equivalently, the new output parses to the same JSON value as the old one. The
  feature MUST NOT add, remove or rename fields. It MUST NOT change their meanings, the
  endpoints, the HTTP status codes or the MQTT topics.
- **FR-003**: Layout:
  - The three status bodies MUST stay human-readable: multi-line and indented. The library's
    own layout is accepted, with `\r\n` line endings and nested objects on their own lines.
  - The discovery config MUST stay without whitespace, as its contract requires.
  - No custom writer may be built only to keep the old bytes.
- **FR-004**: Every output MUST be valid JSON for every value its fields can hold:
  - the library escapes `"` and `\`;
  - no output may contain a raw control character;
  - texts that can come from outside the firmware (error texts from the update path) MUST
    keep being shortened and cleaned before they are written, under the existing rule.
- **FR-005**: An output that can't be built completely (not enough memory, or a value longer
  than allowed) MUST NOT be sent in part:
  - the status endpoints answer with their existing 500 error texts;
  - the lamp publishes no discovery config, but still publishes its availability and state,
    as today, and its serial log says that the config wasn't sent (Principle II).
- **FR-006**: The parts that aren't JSON logic MUST stay as they are: the names of results
  and states (`"fetchFailed"`, `"connecting"` …), and the decision whether a value is present
  or `null`.

**Quality and process**

- **FR-007**: The formatters MUST stay plain core code that builds and is tested in the host
  test environment, without device headers (constitution Principle I). The library MUST
  build there and in the firmware build without warnings, so no test result gets hidden.
- **FR-008**: Each output MUST be pinned by native tests against its new layout. The tests
  MUST cover the cases the old tests covered, including the extremes: everything `null`, the
  longest texts, and the largest numbers. Each test MUST also check that the output is valid
  JSON with the expected values. Each output MUST also have a test in which memory runs out
  while it is being built, expecting `false` and no output.
- **FR-009**: The outputs MUST be converted one at a time, each step tested and buildable on
  its own (constitution Principle V). Order:
  1. `/ota/status`;
  2. the discovery config, with its byte comparison;
  3. `/wifi/status` and `/ha/status`.
- **FR-010**: The library MUST be pinned to one exact version (7.4.3), with a comment stating
  why and that an update needs an on-device check, like the project's other pinned libraries.
- **FR-011**: Every step MUST report the firmware's flash and static memory use against the
  baseline. The image MUST keep fitting the OTA budget (constitution Principle III).
- **FR-012**: Memory the library borrows for an output MUST be returned once the output is
  sent: nothing may be kept between replies.
- **FR-013**: Before release, an on-device check MUST show that the lamp's memory stays
  healthy after many status requests and repeated broker reconnects, and that the lamp then
  downloads and installs a real release by OTA (User Story 4, constitution Principle III). It
  MUST also show that Home Assistant still discovers and switches the lamp.
- **FR-014**: The documents that describe these outputs MUST be updated to the new layout and
  to the library:
  - the contracts `ota-status.md` (spec 002), `wifi-status.md` (spec 004), `ha-http.md` and
    `mqtt-topics.md` (spec 003);
  - the architecture notes in `CLAUDE.md`.
- **FR-015**: The feature MUST NOT add JSON reading. It builds the four outputs only.

### Key Entities

- **JSON output**: one of the four pieces of JSON the lamp sends. Its content (keys, order,
  values, `null`) is fixed by its contract, and its layout is either readable or compact.
- **Formatter**: the core code that turns a lamp status (update state, connection record,
  link status, lamp identity) into one JSON output. It stays the only place that knows the
  output's fields.
- **Pinned library**: the JSON library, at one exact version. It is updated only with an
  on-device check.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Hand-written JSON logic in the four outputs drops to zero: no JSON text
  templates, escape loops, number writers or buffer-size arithmetic. The baseline is four
  templates, three escaping rules, three number writers, and four buffer sizes summed from
  field maximums. One plain reply-buffer size per output may stay, pinned by a test of the
  longest output (plan research R2).
- **SC-002**: In 100 % of the test cases, each new output parses to the same JSON value as
  the old output for the same input.
- **SC-003**: Adding a field to an output takes one change in its formatter, plus its test.
  Today it takes three: the template, the size sum and the argument list.
- **SC-004**: The firmware image grows by no more than 20 KB in total against the baseline of
  520,569 bytes, and it keeps fitting the OTA budget of 1,044,464 bytes. The first step is
  expected at about +6.3 KB. Static RAM grows by no more than 1 KB in total against the
  baseline of 41,516 bytes; about +450 B is expected from the larger reply buffers.
- **SC-005**: On a lamp, after at least 200 requests in a row to each status endpoint and 10
  reconnects to the Home Assistant broker, all of these hold:
  - the largest free memory block is within 1 KB of its value before, and at least 20 KB;
  - the lamp still answers and switches;
  - an update check then downloads and installs a published release by OTA, and the lamp
    runs it.
- **SC-006**: After the update, Home Assistant shows the same light (name, device,
  manufacturer and model unchanged) and switches it on and off. No reconfiguration is needed.
- **SC-007**: The host tests and the firmware build finish with no warnings caused by the
  library. The host tests are also checked once per PR with `-Wall -Wextra`. Every existing
  test case has a counterpart in the new tests, except tests of behavior this feature removes
  on purpose. The only such test is `ReplacesControlCharactersInTheVersion`, whose rule moves
  to a build-time check.

## Assumptions

- **No byte-comparing readers.** The readers of the status endpoints parse JSON rather than
  compare bytes or lines. Home Assistant reads the discovery config as JSON. None is known
  (assessment research); changing whitespace is accepted.
- **Memory per reply.** The library borrows about 1.1–1.3 KB per reply (estimate, plan
  research R4) and returns it right away. The estimate comes from the sizes reported by the
  device compiler, and User Story 4 measures it on the device. If a check failed anyway, the
  lamp keeps its firmware and retries.
- **Flash budget.** The 20 KB ceiling of SC-004 is a budget, not a measurement: the first
  output measured +6.3 KB, and the others are expected to share most of the library code.
- **One release.** The feature ships as one release, after the on-device check. Its steps may
  be merged into `develop` one by one. CI calculates the version.
- **Library facts from the assessment.** The library needs no C++ exceptions, builds without
  device headers, and writes 64-bit numbers exactly. Its escaping covers `"`, `\` and some
  control characters, so the existing cleaning of outside texts stays.
- **Reading JSON isn't planned for this feature** (owner: "not sure yet"). If it comes later,
  it can use the same library.
