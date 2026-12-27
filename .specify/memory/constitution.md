<!--
Sync Impact Report (1.1.0, 2026-12-27):
- Version change: 1.0.2 -> 1.1.0 (MINOR: Principle I materially expanded with
  an explicit, conditional allowance; no principle removed, no rule tightened)
- Modified principles: I. Hardware and Platform Abstraction (title
  unchanged):
  - The separation now names "the third-party libraries that reach" the
    platform, instead of all third-party libraries.
  - Core logic may also depend on the C++ standard library and on pure
    libraries.
  - New definition of a pure library: no side effects, portable, pinned,
    costed. Boundary-reaching libraries stay behind contracts. Wrapping a pure
    library needs a substitution need (Principle IX).
  - Rationale: the separation exists for side-effecting boundaries (native
    tests, board swaps). A side-effect-free library that builds natively needs
    no contract. Triggered by spec 005 (ArduinoJson), whose plan recorded
    direct use as a Complexity Tracking exception under the old wording.
- Added or removed sections: none
- Templates reviewed: plan-template.md, spec-template.md, tasks-template.md,
  checklist-template.md (no change; they read the constitution at runtime)
- Dependent documents corrected in the same change (Governance):
  - CONTRIBUTING.md, "Implement test-first": core logic depends on the
    contracts, the C++ standard library and pure libraries
  - CLAUDE.md architecture table, core logic row: the same rule
- Follow-up TODOs (not part of this amendment):
  - specs/005-arduinojson-formatters/plan.md: drop the Complexity Tracking
    entry and rephrase the Principle I gate row, which this amendment
    resolves
- Follow-up TODO still open from 1.0.2: README.md known limitation for the
  unauthenticated HTTP endpoints (Principle IV)

Sync Impact Report (1.0.2, 2026-12-21):
- Version change: 1.0.1 -> 1.0.2 (PATCH: follow-up bookkeeping; no principle
  or rule changes)
- Modified principles: none
- Added or removed sections: none
- Templates reviewed: none affected (no rule changed)
- Follow-up TODOs of 1.0.0 closed (evidence):
  - CI triggers renamed to `develop`: `ci.yml` runs on pushes to `main` and
    `develop` and on pull requests (PR #38, later #40)
  - "Once the constitution is ratified" is no longer in CONTRIBUTING.md
  - `main` merged back into `develop` by pull request (first PR #55, then
    after every release: #58, #60, #63, #69, #77)
  - Relay state after power-up, reset, OTA reboot and loss of connectivity
    is specified (Principle II): spec 004 FR-010 (off from power-on and after
    any restart, power or update, until a command) and FR-011 (unchanged on a
    loss of connectivity), with its failure-state table; released in v0.6.0
    and verified on a lamp
- Follow-up TODOs still open (not part of this amendment):
  - README.md: record the unauthenticated HTTP endpoints (`/on`, `/off`,
    `/ota/*`, `/wifi/status`) as a known limitation (Principle IV); partly
    done, to be revisited

Sync Impact Report (1.0.1, 2026-12-12):
- Version change: 1.0.0 -> 1.0.1 (PATCH: wording)
- Modified principles: IV. Network Exposure and Credentials: dropped the
  example of an untracked secrets header; the firmware no longer uses one
  (Wi-Fi credentials come from the WiFiManager portal)
- Added or removed sections: none
- Templates reviewed: none affected
- Follow-up TODOs: none new

Sync Impact Report (1.0.0, 2026-12-11):
- Version change: template (unversioned) -> 1.0.0 (initial ratification)
- Modified principles: none (all placeholders replaced)
- Added principles:
  - I. Hardware and Platform Abstraction
  - II. Safe and Explicit Failure Behavior
  - III. Field Updates Keep the Device Recoverable
  - IV. Network Exposure and Credentials
  - V. Incremental and Reversible Change
  - VI. Tests and Quality Gates
  - VII. Evidence Is Labeled and Documentation Follows It
  - VIII. Embedded Resource and Timing Discipline
  - IX. Clean Design and Simplicity
- Added sections: Safety and Release Constraints, Development Workflow,
  Branching and Integration, Governance
- Removed sections: none
- Templates reviewed: plan-template.md, spec-template.md, tasks-template.md,
  checklist-template.md (no change required; they reference the constitution
  at runtime)
- Follow-up TODOs (not part of this amendment):
  - [closed in 1.0.2] .github/workflows/ci.yml: triggers name
    `development`; change to `develop` so pull requests into `develop` run
    the required checks (Branching and Integration)
  - [closed in 1.0.2] CONTRIBUTING.md: drop "Once the constitution is
    ratified"; it now is
  - [closed in 1.0.2] Merge `main` back into `develop` once by pull request
    so both share history before the first hotfix (Branching and Integration)
  - [closed in 1.0.2] Specify the relay's state after power-up, reset and OTA
    reboot (Principle II); the current code turns it off in begin(), but no
    specification approves that
  - [open] README.md: record the unauthenticated HTTP endpoints (`/on`, `/off`,
    `/ota/*`) as a known limitation (Principle IV)
-->
# WiFi-controlled Fairy Lights Bottle Lamps Constitution

## Core Principles

### I. Hardware and Platform Abstraction
Lamp behavior (switching decisions, state tracking, update scheduling, version
comparison, and the meaning of web or MQTT commands) MUST be separated from
the ESP8266 Arduino core, board pins, network stacks, and the third-party
libraries that reach them. Capability-focused contracts MUST describe each
side-effecting boundary: digital output (`IHal`), firmware version source,
firmware installer, clock, and any future boundary such as a message broker or
persistent storage. Core logic MUST depend only on these contracts, the C++
standard library, and pure libraries as defined below, and MUST compile on the
host without Arduino headers; it uses standard C++ types (for example
`std::string`, not Arduino `String`).

The purpose of this separation is the side-effecting boundary, not the library
as such. A third-party library that reaches hardware, the network, storage or
time (for example WiFiManager, PubSubClient, the HTTP client, EEPROM) MUST stay
behind a contract and its adapter. A third-party library MAY be used directly
in core logic, without a contract, only if it is a **pure library**: it meets
all of the following:

- **No side effects**: it only computes on data passed to it, and performs no
  I/O, hardware or network access, storage, timing, or changes to global
  state. Using the heap is not a side effect in this sense, but it falls under
  Principle VIII.
- **Portable**: it builds and behaves the same in the native tests and in the
  firmware build, and needs no Arduino header on the host.
- **Pinned**: it is pinned to an exact version in `platformio.ini` (in every
  environment that builds it), with a comment stating why it is used and which
  checks an update needs.
- **Costed**: its flash, RAM and heap use is documented (Principle VIII)
  before hardware claims are made.

Wrapping a pure library in a contract of our own is not required, and SHOULD
NOT be done without an identified substitution need (Principle IX).
For example, ArduinoJson, planned for the JSON formatters in spec 005, is
such a library.

Concrete adapters (`Esp8266Hal`, `lib/Esp8266Ota/`, the web server) MUST be
constructed at the composition boundary (`src/main.cpp`) and passed in. Core
logic MUST NOT construct adapters or reach hardware through globals.

Swapping the board, relay module, or transport SHOULD require only adapter and
configuration changes, not a rewrite of core logic. Contracts MUST state units,
ranges, and failure semantics where they apply. A contract does not imply
support for a new board; each new target needs its own build and on-device
verification.

### II. Safe and Explicit Failure Behavior
Every feature that touches a boundary (relay output, Wi-Fi, HTTP, OTA
download and install, version lookup, clock, broker, storage) MUST define its
normal, degraded, unavailable, and invalid states:

- **Normal**: the boundary works as intended and delivers plausible results.
- **Degraded**: the boundary works with reduced function or information (for
  example, Wi-Fi connected but the update server unreachable).
- **Unavailable**: the device or service does not respond or cannot be
  reached.
- **Invalid**: the boundary responds, but with a malformed or implausible
  result (for example, an empty or non-SemVer `version.txt`).

The specification MUST state the firmware's reaction to each state. Where
firmware cannot detect a state, it MUST say so and state the consequence. The
relay has no feedback, so the reported light state is the commanded state,
not a measured one; features MUST NOT present it as measured.

Firmware MUST fail visibly (status endpoint, log, or published state) rather
than silently substituting undocumented values or behavior. The relay's state
after power-up, reset, reboot after an OTA update, and loss of connectivity
MUST be defined in a specification. Electrical safety (relay rating, supply,
wiring, isolation of switched power) belongs in the hardware documentation and
verification plan; firmware MUST NOT be described or assumed to provide
electrical protection.

### III. Field Updates Keep the Device Recoverable
Lamps install released firmware unattended over the air, so every release
reaches real devices without a person present. Therefore:

- A release MUST keep the OTA update path working: the device MUST still
  connect, check `version.txt`, and install the next release. Changes to OTA,
  Wi-Fi provisioning, flash layout, or startup MUST include an on-device check
  of a full update cycle before reaching `main`.
- An interrupted or failed download or install MUST leave the device running
  its previous firmware and report the failure; it MUST NOT leave the device
  unrecoverable without a USB cable.
- Version numbers MUST follow SemVer and MUST be calculated by CI. Comparison
  logic MUST treat unparseable versions as invalid (Principle II), never as
  newer.
- Firmware MUST fit the OTA flash budget: the new image has to fit beside the
  running one. Size growth that threatens this MUST be reported in the plan.

### IV. Network Exposure and Credentials
The device runs on a home network and exposes control and update endpoints.
Wi-Fi credentials, broker passwords, and other secrets MUST NOT be committed,
compiled into published release binaries, or written to logs or HTTP
responses. Secrets live in device storage (for example the WiFiManager
portal) or in untracked files.

Every new endpoint, topic, or service MUST document what it exposes, whether
it changes device state, and who can reach it. Firmware MUST download updates
only from the configured release location. Weaker protection on existing
endpoints MUST be documented as a known limitation rather than left
implicit; specifications that add state-changing endpoints MUST address
authentication or state why it is not needed.

### V. Incremental and Reversible Change
Changes SHOULD be small, independently testable, and preserve existing behavior
unless a specification intentionally supersedes it. Pin assignments, timing
constants, intervals, URLs, and prototype sketches (for example in
`remote_control_app/`) are implementation guidance until a specification
approves them. Refactors MUST NOT bundle behavior changes, and work MUST NOT
move or alter unrelated tracked or untracked files.

### VI. Tests and Quality Gates
Core logic MUST run in native tests (`pio test -e native`) without hardware,
network access, or real-time waits; time comes from the clock contract.
New or changed logic MUST have focused tests, including boundary and failure
cases from Principle II. When behavior can be automated before
implementation, test-driven development MUST start with a test that fails for
the intended reason; implement the smallest change that passes, then refactor
with tests passing. When test-first is impractical (for example an exploratory
hardware or network experiment), the reason MUST be recorded and the
applicable tests MUST accompany the change before merge.

The plan MUST contain a verification record for every new or changed adapter:
how it is tested (native contract test with mocks, explicitly selected
hardware test, or on-device procedure), or why automated testing is not
feasible and which evidence replaces it. Until that evidence exists, the
adapter's behavior MUST be reported as unverified.

Native tests, the firmware builds required by Branching and Integration, and
configured quality checks MUST pass before merge without regressions. A
pre-existing failure or a check that could not run MUST be reported with its
impact and explicitly reviewed; it MUST NOT be presented as passing. Hardware
tests MUST be explicitly selected and MUST NOT run in the default native
suite.

### VII. Evidence Is Labeled and Documentation Follows It
Every reported result MUST say whether it comes from a native test, a firmware
build, a board upload, or on-device verification. A passing build or native
test SHALL NOT be reported as working hardware, and a working USB flash SHALL
NOT be reported as a working OTA update.

Documentation (README, `dev_process/`, integration guides) MUST distinguish
plans, experiments, build results, and verified device behavior. Feature
claims, endpoint lists, wiring notes, and known limitations SHALL be updated
when evidence changes. Planned or prototype behavior MUST stay labeled as such
until verified.

### VIII. Embedded Resource and Timing Discipline
The ESP8266 has limited RAM, a software watchdog, and a single cooperative
loop that also serves HTTP, mDNS, and Wi-Fi. Code in `loop()` and request
handlers MUST NOT block beyond a documented bound; long work MUST be split,
scheduled, or yield. Periodic work MUST use the clock contract with
overflow-safe interval arithmetic rather than `delay()`. Hot paths SHALL avoid
unneeded heap allocation and Arduino `String` concatenation that fragments the
heap. Pin usage, timing assumptions, memory and flash use, and library
constraints MUST be documented before hardware claims are made.

### IX. Clean Design and Simplicity
**DRY:** Shared rules and knowledge (versions, URLs, pin assignments, state
names) MUST have a single source of truth. Repeated code MAY stay separate until
a shared concept justifies extraction; avoiding duplication MUST NOT justify
speculative abstractions.

**SOLID**, applied to modules and boundaries:

- **Single responsibility:** Modules MUST have one cohesive purpose (for
  example, `OtaUpdater` decides when and whether to update; installers only
  install).
- **Open/closed:** Contracts SHOULD allow anticipated substitutions (board,
  relay, transport) through new adapters, not changes to core logic. Do not
  generalize for hypothetical cases.
- **Liskov substitution:** Implementations, including test mocks, MUST honor
  their contracts, including ranges and failure semantics.
- **Interface segregation:** Contracts MUST expose focused capabilities rather
  than forcing consumers to depend on operations they do not use.
- **Dependency inversion:** Core logic MUST depend on contracts, not concrete
  adapters (Principle I).

Functions SHOULD be small, with intention-revealing names and simple control
flow. Follow YAGNI: an abstraction MUST address an identified need. A hardware
or network boundary that enables native testing or substitution is such a
need even with one implementation; frameworks and indirection without a need
are not. Boundary failures MUST be translated into explicit results (for
example `FirmwareUpdateResult`); errors MUST NOT be silently discarded.

## Safety and Release Constraints

Changes that affect relay switching, power-up behavior, OTA, Wi-Fi
provisioning, or network exposure SHALL include the failure-state design from
Principle II and an on-device verification procedure. Consequential product
decisions (default relay state, update policy and interval, which endpoints
exist and who may use them, broker integration behavior) MUST be approved in a
specification rather than inferred from existing constants or code.

Because a merge into `main` publishes firmware to lamps in the field, a
release pull request MUST record an on-device check of the candidate firmware,
and MUST state when OTA behavior was not exercised.

## Development Workflow

1. Before editing, read the applicable governing documents (this
   constitution, `CONTRIBUTING.md`), existing specifications, plans, tasks,
   and the relevant implementation and tests. Identify existing behavior,
   conflicting artifacts, and work to preserve.
2. Before implementing a behavioral change, update its specification and
   acceptance evidence, and update affected contracts, plan, and tasks.
   Record consequential design decisions and their rationale.
3. If the path is clear, proceed without routine confirmation. Ask the project
   owner when requirements conflict or a consequential product, safety,
   security, or architecture trade-off needs a decision; do not invent it.
4. Implement small tasks test-first (Principle VI). Identify hardware and
   network assumptions, resource limits, and verification steps in the plan.
5. Run native tests and firmware builds before hardware work, and configured
   quality checks before merge. Report commands and results, known baseline
   failures, and remaining build, upload, OTA, or on-device verification
   separately (Principle VII).

Work MUST preserve unrelated tracked and untracked changes. When a commit is
requested, include only intended changes and use a descriptive Conventional
Commit message. Branch creation, commits, and pushes require the appropriate
task authorization; choose branch bases and merge targets as defined in
Branching and Integration.

## Branching and Integration

The project follows GitFlow with short-lived feature branches:

- `main` MUST contain only released firmware. CI tags every merge into `main`
  with the next SemVer version and publishes `firmware.bin` and `version.txt`;
  release tags MUST NOT be created by hand. `#minor` or `#major` in the pull
  request title or merge commit selects a larger bump than the default patch.
- `develop` is the integration branch and MUST stay buildable with passing
  native tests. "Buildable" means every firmware environment that CI builds
  (currently `nodemcuv2-release`) builds successfully. An environment known to
  fail MUST be documented as a known limitation, with its reason, in
  `README.md` (Principle VII).
- New work MUST start on a branch created from an up-to-date `develop`.
  Spec-driven features SHOULD be named `feature/<NNN>-<short-name>` to match
  `specs/<NNN>-<short-name>`; other work uses `feature/<short-name>`.
- Feature branches MUST be short-lived and scoped to one specification
  increment or a smaller, independently testable slice (Principle V). They
  SHOULD be merged within days; larger features SHOULD reach `develop` as a
  sequence of small pull requests.
- Feature branches SHOULD integrate the latest `develop` regularly and MUST
  do so before merge, so conflicts are resolved on the feature branch.
- Changes MUST reach `develop` and `main` only through a pull request on the
  remote repository. Direct pushes, and local merges pushed to `develop` or
  `main`, are prohibited.
- A pull request MUST state the evidence required by Principles VI and VII
  (native tests, firmware build, upload, on-device and OTA checks: run or not
  run) and MUST NOT be merged while required checks fail without explicit
  review.
- A release is a pull request from `develop` into `main`. When a release needs
  preparation, a `release/<version>` branch is created from `develop`. Urgent
  fixes use `hotfix/<short-name>` branches from `main`. Both are merged into
  `main` by pull request and then back into `develop` by pull request.
- Merged branches SHOULD be deleted from the remote.

Rationale: small, frequently integrated branches keep reviews focused and
keep `develop` releasable, and since every merge into `main` reaches devices,
only reviewed and verified changes may arrive there.

## Governance

This constitution supersedes other repository conventions for planning and
implementation decisions within its scope; `CONTRIBUTING.md` explains it for
contributors and MUST be corrected where it disagrees. Amendments require a
documented rationale, a semantic version update, and review of affected
specifications, plans, tasks, and `CONTRIBUTING.md`. Principle removals or
incompatible redefinitions require a MAJOR version; new or materially expanded
principles or sections require a MINOR version; wording and clarifications
require a PATCH version.

Specifications and plans MUST include a Constitution Check. Violations require
an explicit justification in the plan or a constitution amendment before
implementation. Reviews SHALL verify test coverage, failure behavior, OTA
recoverability, secret handling, evidence labeling, documentation alignment,
and preservation of existing work.

**Version**: 1.1.0 | **Ratified**: 2026-12-11 | **Last Amended**: 2026-12-27
