# Implementation Plan: Host Test Suite on GoogleTest and GoogleMock

**Branch**: `feature/001-googletest-migration` (PR 1), then
`feature/001-googletest-restructure` (PR 2), each created from an up-to-date
`develop` | **Date**: 2026-12-12 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/001-googletest-migration/spec.md`

## Summary

Replace Unity with GoogleTest 1.17.0 and GoogleMock for the native test suite,
using PlatformIO's built-in GoogleTest runner. The command
`pio test -e native` and the CI step stay as they are. The host tests are
compiled with `-std=gnu++17`, the same standard as the ESP8266 firmware
(xtensa GCC 10.3.0). A shared `main()` makes the run fail when no test ran.
This closes a gap found in a trial, where an empty run passed with exit 0.

The work comes in two pull requests (spec FR-015):

1. **PR 1, migration**: the 17 tests are migrated one to one, the hand-written
   spies become GoogleMock mocks plus a fake clock, Unity is removed, and the
   docs are updated.
2. **PR 2, restructure and extend**: parameterized tables with readable names
   replace repeated tests, and boundary cases are added that existing tests
   already imply.

No production file changes, and every section of the firmware image keeps
its size. The binary itself is not bit-reproducible: the ESP8266 core embeds
the build time ([research R8](research.md)). Because the tests describe code
that already exists, they can't be written to fail first. Instead, every test
is shown to fail under a deliberate, temporary defect (mutation matrix,
[research R11](research.md), spec FR-016).

## Technical Context

**Language/Version**: C++17 (`-std=gnu++17`). The firmware uses xtensa-lx106
GCC 10.3.0 with `gnu++17`, and the host uses g++ 11.4. See
[research R1](research.md).

**Primary Dependencies**: GoogleTest/GoogleMock 1.17.0 (`google/googletest`
in the PlatformIO registry), PlatformIO Core 6.2.0 (pinned in `uv.lock`).

**Storage**: N/A

**Testing**: `pio test -e native` with `test_framework = googletest`. Unity
is removed.

**Target Platform**: Linux host (dev container, `ubuntu-latest` in CI). The
ESP8266 firmware is not affected.

**Project Type**: Embedded firmware. This feature touches only its host test
harness.

**Performance Goals**: Full native suite in ≤ 30 s on a warm cache (spec
SC-002). The baseline is about 6 s for the test phase.

**Constraints**: No change to `lib/`, `src/`, `include/` or the firmware
environments. Every section of the release image keeps its size (baseline in
[research R8](research.md)). No network
access after the first fetch, and no real-time waits.

**Scale/Scope**: 2 suites, 17 tests, 4 contracts, 2 mock headers. 3 docs
need updates (CLAUDE.md, CONTRIBUTING.md, and `README.md` only if it mentions
Unity; currently it doesn't).

There are no NEEDS CLARIFICATION items left. Research R1–R11 resolved all of
them.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-checked after Phase 1 design.*

| Principle | Check | Status |
|---|---|---|
| I. Hardware and Platform Abstraction | Contracts unchanged. Doubles implement them. Core logic still compiles natively without Arduino headers. Tests include no adapters | PASS |
| II. Safe and Explicit Failure Behavior | No runtime change. Harness failure states are defined: fetch failure, empty run, test failure and build error all give a non-zero exit ([contracts/test-harness.md](contracts/test-harness.md)) | PASS |
| III. Field Updates Keep the Device Recoverable | Firmware unchanged; size is checked (quickstart V10). Pre-existing gap R10 (`!=` version comparison) is recorded, not changed | PASS (follow-up recorded) |
| IV. Network Exposure and Credentials | No endpoints, no secrets. The framework comes from a pinned registry package | PASS |
| V. Incremental and Reversible Change | Two small PRs. Refactor only; no behavior is bundled. Unrelated tracked and untracked files (CRLF noise, owner's folders, stashes) are left alone | PASS |
| VI. Tests and Quality Gates | Command `pio test -e native` is kept, so no amendment is needed. **Test-first exception, reason recorded:** the tests describe behavior that already exists, so they can't fail before the code is written. Replacement: every migrated test and every new row fails under at least one deliberate defect from the mutation matrix ([data-model.md](data-model.md), quickstart V5; spec FR-016, SC-008). No adapter is new or changed, so no adapter verification record is needed | PASS |
| VII. Evidence Is Labeled | PRs report native test and firmware build results separately, and state that upload, on-device and OTA checks were not run, and why | PASS |
| VIII. Embedded Resource and Timing Discipline | Host only. Firmware RAM and Flash unchanged | PASS |
| IX. Clean Design and Simplicity | The framework replaces hand-written spies and the manual `RUN_TEST` list. A fake (not a mock) for the clock, where no expectations are needed. No extra build system | PASS |
| Branching and Integration | `feature/` branches from `develop`, PRs into `develop`, owner merges | PASS |

**Post-design re-check (after Phase 1)**: all items still PASS. The design
adds one shared file (`test/gtest_main.cpp`) and changes only `[env:native]`.
No complexity needs justifying.

## Project Structure

### Documentation (this feature)

```text
specs/001-googletest-migration/
├── spec.md
├── plan.md              # this file
├── research.md          # Phase 0
├── data-model.md        # Phase 1: suites, fixtures, test-to-test mapping
├── quickstart.md        # Phase 1: validation V1–V11
├── evidence.md          # created in tasks: baseline and per-PR evidence, labeled by type
├── contracts/
│   ├── test-harness.md  # command, exit status, config, files, conventions
│   └── test-doubles.md  # MockHal, MockVersionSource, MockFirmwareInstaller, FakeClock
├── checklists/requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks)
```

### Source Code (repository root)

```text
platformio.ini                     # [env:native] only: test_framework, lib_deps, -std=gnu++17
test/
├── gtest_main.cpp                 # NEW: shared main, empty-run guard, C++17 static_assert
├── mocks/
│   ├── MockHal.h                  # REWRITE: gMock MockHal
│   └── MockOtaDependencies.h      # REWRITE: gMock MockVersionSource, MockFirmwareInstaller; FakeClock
├── test_relay_controller/
│   └── test_relay_controller.cpp  # REWRITE: RelayControllerTest (+ RelayPinTest in PR 2)
└── test_ota_updater/
    └── test_ota_updater.cpp       # REWRITE: OtaUpdaterTest (+ parameterized tables in PR 2)
CLAUDE.md                          # Commands/Architecture: Unity → GoogleTest, single-test command
CONTRIBUTING.md                    # how to run one suite or test, where mocks live
```

Not touched: `lib/`, `src/`, `include/`, `.github/workflows/ci.yml` (the step
stays the same), and the firmware environments in `platformio.ini`.

**Structure Decision**: Keep the existing `test/test_<module>/` layout, which
PlatformIO needs (one program per folder). Add one shared root file for
`main()`. Mocks stay in `test/mocks/`, and headers keep their names so that
includes don't churn.

## Phase plan

### PR 1: migration (User Stories 1 and 2)

1. **Branch**: create `feature/001-googletest-migration` from an up-to-date
   `develop`. Commit the spec artifacts first (`docs:`).
2. **Harness**: in `[env:native]` add `test_framework = googletest`,
   `lib_deps = google/googletest@1.17.0` and `-std=gnu++17`, and add
   `test/gtest_main.cpp`. First show the guard working: with no GoogleTest
   tests in place yet, `pio test -e native` must fail with "no tests ran".
   This is the first failing check.
3. **Doubles**: rewrite `MockHal.h` and `MockOtaDependencies.h` according to
   [contracts/test-doubles.md](contracts/test-doubles.md).
4. **Relay suite**: migrate R1–R3 to `RelayControllerTest`, with
   `StrictMock<MockHal>` and `InSequence` where order is asserted.
5. **OTA suite**: migrate O0–O13 to `OtaUpdaterTest` one to one, following
   the [mapping](data-model.md). O12 keeps its loop.
6. **One commit for steps 2–5** (`test:`), decided by the owner: the Unity
   tests stop compiling as soon as the framework changes, so splitting would
   leave red commits. Every commit on the branch stays green.
7. **Prove the tests bite**: run the PR 1 part of the mutation matrix
   (quickstart V5; M01–M05, M10–M23 and M26), plus quickstart V4 (a broken test
   fails). Each defect is temporary, restored byte for byte, and never
   committed. Record the failing tests for each defect.
8. **Docs** (`docs:`): update CLAUDE.md (Unity → GoogleTest; the test-row
   rules; single-test and shuffle commands) and CONTRIBUTING.md.
9. **Validate**: quickstart V1–V8, V10 and V11. Push, then open the PR to
   `develop` with the CONTRIBUTING template, the mapping table, the mutation
   results, and the evidence types kept apart. If `develop` has moved, merge
   `origin/develop`, rerun the tests and push before asking for the merge.

### PR 2: restructure and extend (User Story 3)

1. **Branch**: create `feature/001-googletest-restructure` from `develop`
   after PR 1 is merged.
2. Parameter structs with `PrintTo` and name generators (research R7).
3. Replace O1–O3 with `UpdateDecisionTest`, O4–O6 with `UpdateStatusTest`,
   O7–O9 with `PeriodicCheckDueTest`, and O12 with `InstallerResultTest`.
4. Add `ElapsedSinceLastCheckTest` and `RelayPinTest`, complete O13 (the
   missing call at 201 ms), and add the boundary rows in the
   [data-model](data-model.md). Each new row must pass against unchanged
   code. A row that fails reveals a behavior question: stop and ask the
   owner; don't change production code.
5. Run the PR 2 part of the mutation matrix (M24, M25, and the listed
   reruns of M01–M22 for the new rows), so that every new row has failed at
   least once.
6. Update the mapping in the PR description (where each of the 17 checks
   lives now). Run quickstart V1–V11, including V9. If `develop` has moved,
   merge `origin/develop`, rerun the tests and push before asking for the
   merge.

## Risks

| Risk | Mitigation |
|---|---|
| PlatformIO undercounts cases after a GoogleMock warning (R5) | `StrictMock`, the zero-warning rule, and the count check in quickstart V2. Exit status is the gate |
| An empty run passes silently (R4) | Post-run guard in `gtest_main.cpp`, checked by quickstart V6 |
| Stricter mocks fail on existing behavior | It would be reported as a finding and loosened only with the owner's agreement. Analysis of `RelayController` and `OtaUpdater` expects none |
| Registry outage on CI | CI caches `.pio`. A fetch failure gives a non-zero exit, never a false pass |
| Floating firmware toolchain changes the standard | `static_assert` in the test `main`. Follow-up: pin `platform = espressif8266` |
| CRLF noise gets committed | Stage only the intended files, and check with `git diff --cached --ignore-cr-at-eol` |
| A temporary defect (mutation) is left in or committed | Back up to `.pio/mutation/`, restore with `cp`, confirm with `cmp`, and check `git diff --ignore-cr-at-eol -- lib/` is empty before every commit |
| Firmware binary not reproducible, so a hash can't prove "unchanged" | Compare section sizes and check that production files are unchanged (research R8) |

## Follow-ups (outside this feature)

- **R10**: The install decision uses `!=`, so an empty, malformed or older
  `version.txt` triggers an install. This conflicts with Principle III. Next
  step: `/speckit-bug-assess`.
- **Pin `platform = espressif8266`** to an exact version, so that the firmware
  toolchain and its C++ standard can't change unnoticed. This changes the
  firmware build and needs its own PR and an on-device check.
- **Reproducible firmware builds**, so that "unchanged" can be proven by
  hash. Today the ESP8266 core embeds the build time (research R8).
- **Retry after a failed periodic fetch**: today the next try waits a full
  interval. This is unspecified; decide it in a spec.

## Complexity Tracking

No constitution violations. Nothing to justify.
