# Feature Specification: Host Test Suite on GoogleTest and GoogleMock

**Feature Branch**: `feature/001-googletest-migration` (PR 1),
`feature/001-googletest-restructure` (PR 2)

**Created**: 2026-12-12

**Status**: Implemented (PR #49, PR #50; merged 2026-12-12)

**Input**: User description: "instead of using those platform.io native test schemes I want to make use of GoogleTest and GoogleMock instead (probably C++17, should be consistent with the embedded firmware c++ version, it probably will be C++17 right? Or anything newer)? How could we get there?? With hardware abstraction and so on, I think mocking and making full use of GTests TestFixtures, parameterized tests and many more of its nice feature is probably a great extension here, right?"

## Clarifications

### Session 2026-12-12

- Q: How much should this feature rewrite and extend the tests, and in how many
  pull requests? → A: Two pull requests: first a one-to-one migration, then
  restructure with fixtures and parameterized tests and add new boundary
  cases (FR-015).

### Session 2026-12-12 (after `/speckit-analyze`)

- Q: How is each test shown to catch a defect, given that the code already
  exists (test-first exception, Principle VI)? → A: Every migrated test and
  every new table row is shown to fail under at least one deliberate,
  temporary defect in production code (mutation matrix in data-model.md)
  (FR-016).
- Q: Must CI itself be shown failing on a broken test? → A: No. Local evidence
  that the unchanged CI command exits non-zero is enough (SC-007).
- Q: One commit or several for the migration? → A: One commit for harness,
  mocks and migrated tests, so every commit stays green.
- Q: Firmware-side C++ standard drift? → A: Out of scope; caught on the host
  only. Pinning the ESP8266 platform is a follow-up (Edge Cases).
- Q: How is "firmware unchanged" proven, given that the binary is not
  reproducible (the ESP8266 core embeds the build time)? → A: Equal section
  sizes plus no change to production files or firmware configuration
  (FR-012, SC-005).
- Q: Speed and offline use? → A: Record the measured duration; the offline
  claim rests on the exact version pin and is labeled as reasoning, not as
  tested (SC-002).

## Context

The host-side ("native") test suite currently uses the Unity framework that
PlatformIO offers by default. It holds 17 tests in two suites
(`test_relay_controller`: 3, `test_ota_updater`: 14) and two hand-written spy
classes (`MockHal`, `MockOtaDependencies`). Every test builds its own objects,
and every test function must also be listed by hand in `main()`.

The people affected are the **maintainers and contributors** who write and run
these tests, and the **project owner** who reviews pull requests. The lamps in
the field are affected only indirectly: this feature changes no firmware
behavior, and the release firmware image must not change because of it.

**Language standard (answer to the question in the input).** The firmware is
built by the ESP8266 toolchain (GCC 10.3) with `-std=gnu++17`. C++17 is
therefore the newest standard the code under test can rely on; a newer standard
in host tests would let code pass the native tests that then fails to compile
for the lamp. The host test build must use the same standard as the firmware.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Existing tests run on the new framework with the same command (Priority: P1)

A contributor runs the native test suite with the same single command as today
(locally in the dev container and in CI). The suite runs on GoogleTest, covers
at least every behavior the 17 current tests cover, and reports each test by
name with pass or fail. Unity is no longer used.

**Why this priority**: This is the migration itself. Without it nothing else in
this feature has value, and with it alone the project already gets a framework
that registers tests automatically and gives clearer failure output.

**Independent Test**: Run the native test command on a clean checkout: every
test passes and is listed by name, and no Unity header or runner is used
anywhere in the test tree.

**Acceptance Scenarios**:

1. **Given** a clean checkout in the dev container, **When** the contributor
   runs the native test command, **Then** all tests run on GoogleTest and the
   command exits successfully.
2. **Given** the migrated suite, **When** a reviewer maps each of the 17
   original tests to its replacement, **Then** every original behavior check
   has at least one replacement that asserts the same outcome.
3. **Given** a pull request, **When** CI runs, **Then** the required check
   `test-and-build` runs the migrated suite and fails if any test fails.
4. **Given** a test that is deliberately broken, **When** the suite runs,
   **Then** the output names the failing test, the expected value and the
   actual value, and the command exits with a failure status.

---

### User Story 2 - Interactions with boundaries are checked with mock objects (Priority: P2)

A contributor who tests core logic against a contract (`IHal`,
`IVersionSource`, `IFirmwareInstaller`, `IClock`) states the expected calls,
arguments, call counts and return values declaratively, instead of reading
counters from a hand-written spy. An unexpected call or a missing expected call
fails the test.

**Why this priority**: The hardware abstraction exists to make core logic
testable; mock objects make that testing precise (for example "install is
never called when the version fetch fails") and remove spy code that has to be
maintained by hand.

**Independent Test**: Remove or alter one expected interaction in core logic
(for example, call the installer when versions match) and confirm a mock-based
test fails and names the unexpected or missing call.

**Acceptance Scenarios**:

1. **Given** a mock of a contract, **When** core logic makes a call the test
   did not expect, **Then** the test fails and names the call.
2. **Given** a test expecting a call exactly once, **When** core logic makes it
   zero or two times, **Then** the test fails.
3. **Given** a contract with a stated failure result (for example a version
   fetch that fails, or an installer returning a failure), **When** the mock is
   set to return it, **Then** the test can check the core logic's reaction to
   that failure.

---

### User Story 3 - Shared setup and table-driven cases (Priority: P3)

A contributor adds a new case (for example another version pair, or another
clock value around the 32-bit rollover) by adding one row of data, not by
copying a whole test function. Tests that share the same setup get it from one
place.

**Why this priority**: The OTA tests repeat the same setup many times, and the
interval and rollover checks are naturally a table of inputs and expected
outcomes. Fixtures and parameterized tests make the suite shorter and make
boundary cases (Principle II) cheap to add.

**Independent Test**: Add one new row to a parameterized test and confirm it
runs as its own named test case without any other change.

**Acceptance Scenarios**:

1. **Given** a parameterized test, **When** the contributor adds one data row,
   **Then** the suite runs one more test case and names it in a readable form.
2. **Given** a test group with shared setup, **When** any test in the group
   runs, **Then** it starts from freshly constructed objects, independent of
   the order in which tests run.

---

### Edge Cases

- **Framework not available offline**: if the test framework cannot be
  fetched (no network on first run, registry outage), the test command fails
  with a visible error; it must never report success with zero tests run.
- **Zero tests discovered**: a test run that discovers no tests (for example a
  misconfigured filter or build) must fail, not pass.
- **Standard drift**: if the host test build's C++ standard ever differs from
  C++17, the build must fail. Drift on the *firmware* side (an update of the
  unpinned `espressif8266` platform) is not detected by this feature; pinning
  the platform is a follow-up outside this feature, because it changes the
  firmware build.
- **Firmware image unaffected**: the test framework must not be linked into,
  or change the sections of, the release firmware image (OTA flash budget,
  Principle III). The binary is not bit-reproducible: two builds of the same
  code differ in 9 bytes, which hold the build date and time the ESP8266 core
  embeds. A hash comparison therefore cannot prove anything.
- **Mocks that break contracts**: a mock that returns values outside a
  contract's stated range or failure semantics would make tests pass falsely
  (Principle IX, Liskov); mocks must honor the contracts.
- **Test order**: tests must pass when run in random order and when a single
  test is run on its own.
- **Real-time waits**: no test may sleep or wait on the wall clock; time comes
  only from the clock contract (Principle VI).

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The native test suite MUST run on GoogleTest, with GoogleMock
  available for mock objects; Unity MUST no longer be used by any test.
- **FR-002**: The native suite MUST keep running through the existing native
  test command (`pio test -e native`), both in the dev container and in CI, so
  the constitution (Principle VI), CLAUDE.md and the CI required check keep
  naming the same command.
- **FR-003**: The host test build MUST compile with the same C++ language
  standard as the ESP8266 firmware build (currently C++17 with GNU
  extensions), stated explicitly in the configuration rather than left to the
  host compiler's default.
- **FR-004**: The test framework version MUST be pinned, so that every
  developer and CI run use the same version.
- **FR-005**: Every behavior checked by the 17 current tests MUST still be
  checked after the migration; the plan MUST contain a mapping from each
  original test to its replacement(s).
- **FR-006**: Tests MUST register themselves; adding a test MUST NOT require
  editing a central list of tests.
- **FR-007**: Mocks of the contracts (`IHal`, `IVersionSource`,
  `IFirmwareInstaller`, `IClock`) MUST be available for tests, MUST fail a
  test on unexpected or missing calls where the test states expectations, and
  MUST honor each contract's ranges and failure semantics. A simple fake
  (for example a settable clock) MAY be kept where a test needs state rather
  than call expectations.
- **FR-008**: Tests that share setup MUST be able to share it through a
  fixture that constructs fresh objects for every test.
- **FR-009**: Table-like cases (version comparisons, interval boundaries,
  32-bit clock rollover) MUST be expressible as parameterized tests whose
  cases carry readable names in the test output.
- **FR-010**: A failing assertion MUST report the test name, the expected
  value and the actual value; the test command MUST exit with a failure status
  when any test fails or when no test was run.
- **FR-011**: Tests MUST pass in any order and individually; no test may
  depend on state left by another.
- **FR-012**: The migration MUST NOT change any production source file
  (`lib/`, `src/`, `include/`) or any firmware environment in
  `platformio.ini`, and every memory section of the release firmware image
  MUST keep its size. If a production file must change to become testable,
  that change MUST be a separate, behavior-preserving refactor listed in the
  plan (Principle V). Temporary defects made for FR-016 are undone before any
  commit.
- **FR-013**: Core logic MUST still compile for the host without Arduino
  headers (Principle I); test code and mocks MUST NOT be included by the
  firmware build.
- **FR-014**: Contributor documentation (CLAUDE.md, CONTRIBUTING.md, README if
  it mentions Unity) MUST describe the new framework, how to run a single test
  or test group, and where mocks live.
- **FR-015**: The feature MUST be delivered in two pull requests into
  `develop`, in this order:
  1. **Migration (User Stories 1 and 2):** each of the 17 original tests is
     moved one to one to GoogleTest, with GoogleMock mocks replacing the
     hand-written spies, and Unity is removed. No test is merged, split or
     added, so the test-to-test mapping (FR-005) is one to one.
  2. **Restructure and extend (User Story 3):** fixtures and parameterized
     tests replace repeated setup and copied test functions, and new boundary
     cases (Principle II) are added. Every check from step 1 stays covered,
     and the mapping is updated to show where each one moved.

  Step 2 starts only after step 1 is merged; each pull request passes CI on
  its own.
- **FR-016**: Every migrated test and every new table row MUST be shown to
  fail under at least one deliberate, temporary defect in the production code
  it covers. The defects, and the tests each one must make fail, are listed
  in data-model.md ("Mutation matrix"). The result for each defect is recorded
  as native test evidence. This replaces failing-first for tests that
  describe existing behavior (Principle VI, test-first exception).

### Key Entities

- **Test suite**: a group of tests for one core module (relay controller, OTA
  updater). Has a name, shared setup (fixture) and individual tests.
- **Test case**: one named check of one behavior; parameterized tests produce
  one case per data row.
- **Contract mock**: a stand-in for one contract (`IHal`, `IVersionSource`,
  `IFirmwareInstaller`, `IClock`) that records calls and returns values set by
  the test, within the contract's semantics.
- **Test-to-test mapping**: the record linking each original Unity test to its
  replacement(s), used as review evidence for FR-005.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: 100% of the 17 original behavior checks are covered by the
  migrated suite, as shown by the test-to-test mapping.
- **SC-002**: The full native suite runs in at most 30 seconds on a warm cache
  in the dev container (baseline: about 6 seconds of test time), measured
  from PlatformIO's reported duration. It needs no hardware. That it needs no
  network after the first fetch follows from the exact version pin; this is
  stated as reasoning, not as a tested result.
- **SC-003**: Adding a new table-driven case takes one added data row and no
  other edit.
- **SC-004**: When one expected boundary interaction is removed from core
  logic, at least one test fails and its message names the missing or
  unexpected call.
- **SC-005**: Every memory section of the local release firmware build
  (`.text`, `.text1`, `.irom0.text`, `.rodata`, `.data`, `.noinit`, `.bss`)
  has the same size before and after each pull request.
- **SC-006**: The suite passes 10 consecutive runs in random test order.
- **SC-007**: CI's required check passes on the pull request with the migrated
  suite. A deliberately broken test makes the same command that CI runs exit
  non-zero locally; CI fails any step that exits non-zero, so this is not
  repeated in CI.
- **SC-008**: Under the mutation matrix, every migrated test and every new
  table row fails under at least one deliberate defect (FR-016).

## Constitution Check

- **I. Hardware and Platform Abstraction**: unchanged contracts; mocks build
  on them. Core logic keeps compiling without Arduino headers (FR-013).
- **II. Failure behavior**: no runtime behavior changes. The test tooling's
  own failure states are defined: framework unavailable or zero tests run is a
  visible failure, never a pass (Edge Cases, FR-010).
- **III. Field updates**: no firmware change; firmware section sizes
  unchanged (SC-005). No on-device or OTA check is needed, and the pull request must say
  that none was run and why.
- **IV. Network and credentials**: no new endpoint or secret. The framework is
  fetched from a pinned public source.
- **V. Incremental change**: a tooling refactor with no behavior change
  (FR-012), split into two pull requests: one-to-one migration, then
  restructure and extend (FR-015).
- **VI. Tests and quality gates**: Principle VI names `pio test -e native`;
  FR-002 keeps that command, so no amendment is needed. Mocks must honor the
  contracts. **Test-first exception (recorded reason):** these tests describe
  behavior that already exists, so they cannot fail before the code is
  written. Instead every migrated test and every new row is shown to fail
  under a deliberate, temporary defect (FR-016, SC-008).
- **VII. Evidence**: the pull request reports native test results and the
  firmware build separately and states that no board upload, on-device or OTA
  check was run, because firmware is unchanged.
- **VIII. Resources**: no effect on the device; the framework is host-only.
- **IX. Simplicity**: the framework replaces hand-written spies and manual test
  registration rather than adding a layer on top of them.

## Assumptions

- The ESP8266 toolchain stays at GCC 10.3 with `-std=gnu++17`; C++20 or newer
  is out of reach for the code under test, and the test build matches C++17.
- PlatformIO's built-in support for GoogleTest is used, so the native test
  command and CI step stay the same; a separate CMake/CTest build is not
  needed. (Confirmed in research.md R2.)
- The latest GoogleTest release that supports C++17 is used, pinned to an
  exact version.
- Unity is removed completely in the first pull request; the two frameworks
  never coexist on `develop`.
- Out of scope: tests for adapters (`Esp8266Hal`, `lib/Esp8266Ota/`,
  `LightWebServer`), on-device or hardware-in-the-loop tests, code-coverage
  reporting (paused work in a local stash), and any firmware behavior change.
- The uncommitted line-ending changes in `lib/`, `src/`, `test/` and
  `include/` are noise and are not part of this feature.
