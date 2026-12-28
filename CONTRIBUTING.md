# Contributing to iot_esp8266_wifi_controlled_fairy_lights

Thanks for contributing. This guide explains how work moves from an idea to
`develop` and then to a firmware release. The rules themselves are set by the
[project constitution](.specify/memory/constitution.md), and they are binding.
If this guide and the constitution disagree, the constitution wins; please
open a pull request that fixes this guide.

## Branching model: GitFlow with short-lived branches

```text
main      ●──────────────────────────────●──────────   released firmware only (tagged vX.Y.Z by CI)
           \                            / \
release/*   \                 ●───●────●   \           optional, only when a release needs stabilizing
             \               /              \
develop   ────●───●───●───●─●───●───●───●────●────   integration branch
               \ /     \ /       \ /
feature/*       ●       ●         ●                    short-lived, one PR each
```

| Branch | Created from | Merged into (by PR only) | Purpose |
| --- | --- | --- | --- |
| `main` | — | — | Released firmware only. Every merge creates a release. |
| `develop` | — | `main` | Integration; always buildable with passing native tests |
| `feature/<NNN>-<short-name>` | `develop` | `develop` | Spec-driven feature work |
| `feature/<short-name>` | `develop` | `develop` | Other changes (docs, tooling, CI, small fixes) |
| `release/<version>` | `develop` | `main` and `develop` | Optional release preparation |
| `hotfix/<short-name>` | `main` | `main` and `develop` | Urgent fixes to released firmware |

Core rules:

- **Never push directly to `develop` or `main`.** Every change reaches them
  through a pull request on GitHub, including small ones and your own.
- **Treat a merge into `main` as shipping.** CI tags the merge, publishes
  `firmware.bin` and `version.txt` as a GitHub Release, and lamps in the field
  pick that up through their OTA update check. Nothing goes to `main` that you
  wouldn't flash onto your own lamps.
- **Keep branches short-lived.** A feature branch covers one specification
  increment or a smaller, independently testable slice, and should be merged
  within days. Split a large feature into several small pull requests instead
  of keeping one long-running branch.
- **Integrate often.** Bring the latest `develop` into your branch regularly
  and always before merging, so conflicts are solved on your branch and not
  on `develop`.
- **Delete merged branches** on the remote.

## Day-to-day workflow

### 1. Start a branch from an up-to-date `develop`

```bash
git switch develop
git pull --ff-only origin develop
git switch -c feature/<short-name>     # only for work without a spec
```

For spec-driven work, stop after the `git pull` and run `/speckit-specify`:
it creates the `feature/<NNN>-<short-name>` branch for you (see below).

### 2. Specify and plan (for behavioral changes)

Features are developed spec-first with [Spec Kit](https://github.com/github/spec-kit).
Its commands are installed for Claude Code as skills in `.claude/skills/`:

1. `/speckit-specify`: what the feature does and why. Before it writes the
   spec, the Spec Kit `git` extension's `before_specify` hook creates and
   switches to `feature/<NNN>-<short-name>`. It branches from whatever is
   checked out, so start on an up-to-date `develop`. The spec goes to
   `specs/<NNN>-<short-name>/`.
2. `/speckit-clarify`: resolve open questions.
3. `/speckit-plan`: technical design, including the Constitution Check.
4. `/speckit-tasks` and `/speckit-analyze`: small, ordered tasks and a consistency check.
5. `/speckit-implement`: implement task by task.
6. `/feature-wrapup <NNN>`: run it **before** the feature's last PR is
   merged. It finds stale tasks, statuses, comments and docs and commits the
   approved fixes into that PR, so no separate docs PR is needed. For a
   firmware release, run it on the `release/<version>` branch to record the
   released status. Run it again **after** the merge: then it only deletes
   the merged branches.

Changes that don't alter behavior (docs, tooling, CI, refactors without
behavior change) don't need a spec. They still follow the branch and PR rules.

### 3. Implement test-first in small commits

- Write a native test that fails for the intended reason, make it pass with
  the smallest change, then refactor.
- Keep core logic (`lib/RelayController/`, `lib/OtaUpdater/`,
  `lib/OtaStatusJson/`, `lib/WifiSupervisor/`, `lib/WifiStatusJson/`) free of
  Arduino and ESP8266 headers. It depends only on the contracts
  (`lib/Hal/IHal.h`, `lib/Hal/ILightState.h`, `lib/Hal/IClock.h`,
  `lib/OtaUpdater/OtaDependencies.h`, `lib/WifiSupervisor/WifiDependencies.h`),
  the C++ standard library and pure libraries, so it runs in native tests
  against the doubles in `test/mocks/`. A pure library has no side effects,
  builds natively, is pinned exactly and has its cost documented
  (constitution Principle I). It may be used in core logic without a
  contract. Libraries that reach hardware, the network or storage stay
  behind contracts and adapters. Board code
  belongs in the adapters (`lib/Hal/Esp8266Hal.h`, `lib/Esp8266Ota/`,
  `lib/Esp8266Wifi/`, `lib/LightWebServer/`) and `src/main.cpp`, which native
  tests never include.
- Use [Conventional Commits](https://www.conventionalcommits.org/), e.g.
  `feat: add MQTT telemetry`, `test: cover relay toggle`,
  `docs: document lamp wiring`.
- Only commit intended changes. Leave unrelated or untracked work alone.
- Never commit credentials or other secrets.

### 4. Stay current with `develop`

```bash
git fetch origin
git merge origin/develop      # or: git rebase origin/develop, if the branch is not shared
```

### 5. Verify before opening a pull request

These are the checks CI runs:

```bash
pio test -e native                        # host-side tests
pio run -e nodemcuv2-release              # ESP8266 firmware build
sh scripts/test-check-release-version.sh  # tests of the release version checks
```

Outside the dev container, prefix the commands with `uv run` so the
PlatformIO version pinned in `uv.lock` is used.

The host-side tests use GoogleTest and GoogleMock (pinned in `[env:native]`
of `platformio.ini`) and are compiled as C++17, like the firmware. Each folder
`test/test_<module>/` is one suite; tests register themselves, and the only
`main()` is `test/gtest_main.cpp`. Test doubles live in `test/mocks/`: mocks
of the contracts (used as `StrictMock`) and the fakes in `HalFakes.h`
(`FakeClock`, `FakeLightState`). They must honor the
contracts they replace. To run only part of the suite, or in random order:

```bash
pio test -e native -f test_ota_updater                                       # one suite
pio test -e native -f test_ota_updater -a "--gtest_filter=OtaUpdaterTest.*"  # some tests
pio test -e native -a "--gtest_shuffle" -a "--gtest_repeat=10"              # one flag per -a
```

The exit status is what counts: it is non-zero when a test fails or when no
test ran.

Upload and on-device checks are only needed when your change affects hardware
or network behavior (relays, Wi-Fi, web server, OTA). The debug build expects
`OTA_CHECK_INTERVAL_MS` to be set. `OTA_RETRY_BASE_MS`, the wait before the
first retry after a failed check, is optional (default 60 s):

```bash
OTA_CHECK_INTERVAL_MS=60000 pio run -e nodemcuv2-debug -t upload
OTA_CHECK_INTERVAL_MS=300000 OTA_RETRY_BASE_MS=10000 pio run -e nodemcuv2-debug -t upload
pio device monitor --baud 115200
```

### 6. Open a pull request into `develop`

```bash
git push -u origin feature/001-mqtt-telemetry
gh pr create --base develop
```

CI runs on pull requests, not on pushes to work branches. For early feedback
while the work is unfinished, open the pull request as a draft
(`gh pr create --base develop --draft`). Before merging, the branch must be up
to date with `develop`; use "Update branch" on the pull request or merge
`origin/develop` locally, and CI runs again.

In the description, keep the four kinds of evidence separate and say honestly
what was **not** run:

```markdown
## What and why
<summary, link to specs/<NNN>-<short-name>/ if applicable>

## Evidence
- Native tests: `pio test -e native`: pass / fail / not run
- Firmware build: `pio run -e nodemcuv2-release`: pass / fail / not run
- Board upload: done / not done
- On-device verification: <what was observed> / unverified

## Known limitations or pre-existing failures
<e.g. a failing environment and its impact>
```

A passing build or native test is not hardware verification, so don't call it
that. Pull requests are not merged while required checks fail unless the
failure has been explicitly reviewed.

### 7. Merge and clean up

After approval, merge the PR on GitHub, delete the remote branch, and update
your local `develop`:

```bash
git switch develop
git pull --ff-only origin develop
git branch -d feature/001-mqtt-telemetry
```

## Releases and hotfixes

Version numbers follow SemVer and are **calculated and tagged by CI**, so
don't create release tags by hand. See
"Versioning & Release Conventions" in the [README](README.md) for details. CI picks the bump
from the Conventional Commit types since the last release: any `feat:` makes
it a `MINOR` release, a breaking change (`!` or `BREAKING CHANGE:`) a `MAJOR`
one, otherwise it is a `PATCH`. Hashtags such as `#minor` in a title have no
effect.

- **Release:** when `develop` is ready, open a pull request from `develop`
  into `main`, and state in it the version the commit types give. Before merging,
  flash the `develop` state onto a lamp and record the on-device check in the
  PR. When the release needs extra work first (docs, version-specific fixes),
  branch `release/<version>` from `develop`, finish it there, merge it into
  `main` by PR, and then merge `main` back into `develop` by PR. Releasing a
  spec'd feature is such a case: `/feature-wrapup` records the released status
  (`Released in vX.Y.Z`) on the release branch. The field update after
  publishing (the lamp taking the release by OTA) goes into a comment on the
  release PR or the back-merge PR's description, not into a file.
- **Hotfix:** branch `hotfix/<short-name>` from `main`. Merge the fix into
  `main` by PR (CI tags and publishes it), and then merge `main` back into
  `develop` by PR so the fix isn't lost.

CI calculates the version once and uses it for the firmware, the tag and
`version.txt`. [scripts/check-release-version.sh](scripts/check-release-version.sh)
stops the release if the version is empty or malformed, if its tag already
exists, or if the firmware image, the tag and `version.txt` don't match. A
mismatch would make every lamp reinstall the release at each update check.
Release runs on `main` run one after another; if several merges queue up, a
newer waiting run replaces an older one, and the newer commit contains the
older changes.

### Recovering a failed release

Re-running a release job only helps if the job failed **before** the "Create
Git Tag" step. After the tag is pushed, the tag action finds no new commits,
calculates no version, and the re-run stops at "Check firmware version" with
"the version is empty" (or "the tag ... already exists").

If a release job failed after its tag was pushed and no GitHub Release
exists for that tag:

1. Find the cause in the job log and fix it on `develop` if it's in the
   repository.
2. Delete the orphaned tag: `git push origin --delete vX.Y.Z` (and
   `git tag -d vX.Y.Z` locally).
3. Re-run the job, or merge the fix into `main`. CI calculates the version
   again and publishes it.

Never publish a release or upload `version.txt` by hand: the checks above
only run in CI.

## Dependency updates (Dependabot)

Dependabot ([.github/dependabot.yml](.github/dependabot.yml)) opens grouped
pull requests into `develop` for GitHub Actions (weekly), the Python tooling
in `uv.lock` (weekly) and the dev container features (monthly). It waits 7
days after a release before proposing it. Treat its PRs like any other:
CI must pass, and the project owner merges them.

When you review a Dependabot PR:

- **Release-only actions need a manual check.** The tag and GitHub Release
  steps in `ci.yml` run only on a push to `main`, so a green PR check doesn't
  exercise them. Read the release notes of every action they use, and check
  that the outputs `ci.yml` relies on (for example `new_tag`, `new_version`,
  `changelog`) still exist. actionlint doesn't check third-party outputs.
- **A PlatformIO bump changes the firmware toolchain.** A passing build is
  not working hardware: flash the `develop` state onto a lamp before the next
  release, as the release steps above require anyway.

Dependabot doesn't cover the ESP8266 platform or the libraries in
`platformio.ini`, nor the actionlint version in
`scripts/install-actionlint.sh`. Update those by hand.

## Repository settings (maintainers)

The rules above are easiest to keep when GitHub enforces them. Recommended
branch protection for `develop` and `main`:

- Require a pull request before merging.
- Block force pushes and branch deletion.
- Require the `CI / test-and-build` status check to pass.
- Require branches to be up to date before merging.
- Automatically delete head branches after merge.

## Dev environment

The repository ships a dev container (`.devcontainer/`) with PlatformIO
(managed by uv) and Claude Code preinstalled. To flash the board from inside
the container, the USB serial port has to be passed through from the host. See
[dev_process/how_to_flash.md](dev_process/how_to_flash.md) for flashing and
serial monitor commands.

The container is allowed to open USB serial adapters (`/dev/ttyUSB*`, device
major 188; `runArgs` in `.devcontainer/devcontainer.json`), but Docker doesn't
create the device node for an adapter that is passed through after the
container started. Create it after each container start (the rule only takes
effect after "Dev Containers: Rebuild Container"):

```bash
cat /sys/class/tty/ttyUSB*/dev          # e.g. 188:0 for ttyUSB0
sudo mknod /dev/ttyUSB0 c 188 0         # use the numbers printed above
sudo chgrp dialout /dev/ttyUSB0
sudo chmod 660 /dev/ttyUSB0
pio device list                         # the board should be listed
```

The rule grants access to USB serial adapters only. Don't use `--privileged`
instead: it would give the container (with passwordless `sudo`) access to all
host devices.

Before every push, a git hook (`.githooks/pre-push`, enabled by the dev
container) runs [actionlint](https://github.com/rhysd/actionlint) on the
GitHub Actions workflows and stops the push if one is broken. Run it by hand
with `actionlint`; CI runs the same check. The actionlint version is pinned in
`scripts/install-actionlint.sh`.
