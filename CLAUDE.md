# CLAUDE.md

ESP8266 firmware for WiFi-controlled fairy light bottle lamps: a relay switched
over HTTP, Wi-Fi set up through a WiFiManager captive portal, and unattended
over-the-air (OTA) updates from GitHub Releases. Built with PlatformIO (Arduino
framework). The lamp is a Wemos D1 mini with a relay shield that switches 230 V
([docs/hardware.md](docs/hardware.md)); the build targets PlatformIO's
`nodemcuv2` board, which has the same pins.

## Governing documents: read before changing anything

- [.specify/memory/constitution.md](.specify/memory/constitution.md) holds the
  binding rules. It wins over every other document, this one included. Its
  Sync Impact Report (the comment at the top) lists open follow-ups.
- [CONTRIBUTING.md](CONTRIBUTING.md) explains the branching model, the
  workflow, the PR evidence template and releases.
- [README.md](README.md) describes versioning and the release flow.

The constitution's key consequence: **every merge into `main` is installed by
OTA on lamps in the field, with nobody present.** A broken OTA path can leave
a lamp unrecoverable without a USB cable.

## Commands

Inside the dev container, `pio` is on `PATH`. Outside it, prefix the commands
with `uv run` (PlatformIO is pinned in `uv.lock`).

```bash
pio test -e native            # host-side unit tests (GoogleTest/GoogleMock), ~30 s, no hardware
pio test -e native -f test_ota_updater -a "--gtest_filter=OtaUpdaterTest.Manual*"  # one suite / some tests
pio test -e native -a "--gtest_shuffle" -a "--gtest_repeat=10"   # random order; one flag per -a
pio run -e nodemcuv2-release  # ESP8266 firmware build, as CI builds it
actionlint                    # check GitHub Actions workflows (also runs as pre-push hook)
OTA_CHECK_INTERVAL_MS=60000 pio run -e nodemcuv2-debug -t upload   # debug build needs this variable
OTA_CHECK_INTERVAL_MS=300000 OTA_RETRY_BASE_MS=10000 pio run -e nodemcuv2-debug -t upload   # optional: first retry wait (default 60 s)
PLATFORMIO_BUILD_FLAGS="-D WIFI_PORTAL_WINDOW_MS=60000 -D WIFI_SELF_RESTART_MS=300000" OTA_CHECK_INTERVAL_MS=300000 pio run -e nodemcuv2-debug -t upload   # optional: short Wi-Fi times for trial runs
pio device monitor --baud 115200
```

CI runs `actionlint`, `pio test -e native` and `pio run -e nodemcuv2-release`.
Run the same before opening a PR. The release build gets `FIRMWARE_VERSION`,
`GIT_COMMIT_HASH` and `BUILD_TIMESTAMP` from CI; locally they are empty.

## Architecture

Core logic is separated from the hardware by contracts, so it runs in native
tests (constitution Principle I):

| Layer | Files | Rules |
|---|---|---|
| Contracts | `lib/Hal/IHal.h`, `lib/Hal/ILightState.h`, `lib/Hal/IClock.h`, `lib/OtaUpdater/OtaDependencies.h` (`IVersionSource` returning `VersionFetch`, `IFirmwareInstaller`, `IWallClock`), `lib/WifiSupervisor/WifiDependencies.h` (`IWifiStation`, `ISetupPortal` returning `PortalResult`, `IRestartControl`), `lib/Hal/ILightControl.h`, `lib/Hal/IInstallListener.h` (told before each firmware install), `lib/BrokerSettings/BrokerSettingsDependencies.h` (`ISettingsStorage`), `lib/HaLink/HaLinkDependencies.h` (`IBrokerClient`, `IBrokerMessageHandler`), `lib/HttpRedirect/HttpRedirectDependencies.h` (`IResponseHeadSource`, one HTTPS GET that returns only the status and `Location`) | Plain C++, no Arduino headers |
| Core logic | `lib/RelayController/`, `lib/OtaUpdater/` (with `UtcTime`), `lib/OtaStatusJson/` (the `/ota/status` body, built with ArduinoJson), `lib/WifiSupervisor/` (Wi-Fi state machine: join, setup window, retries, self-restart), `lib/WifiStatusJson/` (the `/wifi/status` body, built with ArduinoJson), `lib/BrokerSettings/` (broker settings: validation, flash record codec, `BrokerSettingsService` with the save limits), `lib/HaSettingsPage/` (the `/ha/settings` form), `lib/HaLink/` (HA link state machine `HaLink`, MQTT topics and discovery config in `HaMessages`, the config built with ArduinoJson, `LampIdentity` from the MAC), `lib/HaStatusJson/` (the `/ha/status` body, built with ArduinoJson), `lib/HttpRedirect/` (`ResponseHeadParser` reads a response head byte by byte without storing header lines, `HttpsUrl`, `RedirectFollower` follows only `github.com`'s redirects, whose 4 KB header the core's HTTP client can't store) | Depends only on contracts, the standard library and pure libraries (no side effects, builds natively, pinned exactly, cost documented; constitution Principle I; ArduinoJson is one, used directly, without a wrapper), never on a library that reaches hardware, network or storage; `std::string`, not Arduino `String`; must compile with `-e native` |
| Adapters | `lib/Hal/Esp8266Hal.h`, `lib/Esp8266Ota/` (`Esp8266VersionSource`, `Esp8266FirmwareInstaller`, `Esp8266ResponseHeadSource`, `Esp8266Clock`, `Esp8266WallClock`), `lib/Esp8266Wifi/` (`Esp8266WifiStation`, `Esp8266SetupPortal` on WiFiManager, `Esp8266RestartControl`), `lib/Esp8266Ha/` (`Esp8266SettingsStorage` on EEPROM, `Esp8266BrokerClient` on PubSubClient), `lib/LightWebServer/` | ESP8266/Arduino code; never included by native tests |
| Composition | `src/main.cpp` | Constructs the adapters and injects them by reference |
| Config | `include/ota_config.h` (update URLs, check interval, `REDIRECT_HOST`), `include/wifi_config.h` (Wi-Fi times, each overridable with `-D WIFI_<NAME>`), `include/ha_config.h` (HA link times, each overridable with `-D HA_<NAME>`), `include/BuildInfo.h` (version macros) | |
| Tests | `test/test_*/`, shared `main()` in `test/gtest_main.cpp`, doubles in `test/mocks/` (`HalFakes.h` with `FakeClock` and `FakeLightState`; the contract mocks in `MockHal.h`, `MockOtaDependencies.h`, `MockWifiDependencies.h`, `MockBrokerSettingsDependencies.h`, `MockHaDependencies.h`, `MockHttpRedirectDependencies.h`), JSON helpers in `test/support/` (`JsonEquivalence.h` compares JSON by content, `LimitedAllocator.h` makes the formatters run out of memory) | GoogleTest/GoogleMock, C++17 like the firmware; no `main()` in suites; contract mocks used as `StrictMock`, which must honor the contracts |

- **HTTP endpoints:** they're listed in `LightWebServer.h`. They are
  unauthenticated and can switch the relay, trigger an OTA check or change
  the broker settings.
- **Relay state:** it is the *commanded* state (there is no feedback). Never
  present it as measured.
- **Wi-Fi credentials:** they live in the device's flash, set through the
  WiFiManager portal (`FairyLight-Setup`). Never commit them or any other
  secret.
- **Wi-Fi behavior:** `WifiSupervisor` decides when to join, open or close
  the setup network, and restart (spec 004); `loop()` calls its `tick()`, and
  `src/main.cpp` logs its events. HTTP, mDNS and update checks start only after
  the first join of a boot. The adapters never decide.
- **Home Assistant link:** `HaLink` decides when to connect, announce,
  report and retry (spec 003); `loop()` ticks it after the web server and
  before the update check, `src/main.cpp` logs its events, and `OtaUpdater`
  tells it before each install. It switches the relay only on an HA command.
  The broker password lives in flash (`/ha/settings`); never log, commit or
  show it.
- **`loop()` must not block:** HTTP, mDNS and Wi-Fi share it. Use `IClock`
  with overflow-safe interval arithmetic, not `delay()`.

## Code style

Follow the surrounding code:
- Allman braces and 4-space indents.
- `#pragma once` in headers.
- Interfaces prefixed with `I`, and private members prefixed with `_`.
- Dependencies are injected as references that the class doesn't own.

## Workflow

- **Spec first.** Behavioral changes start with a Spec Kit spec:
  `/speckit-specify` → `/speckit-clarify` → `/speckit-plan` → `/speckit-tasks`
  → `/speckit-analyze` → `/speckit-implement`. Use `/speckit-assess-*` to
  assess an idea first, and `/speckit-bug-*` for bugs.
- **Wrap-up, docs in the same PR.** Docs, statuses and comments go into the PR
  that changes the behavior, never into a separate docs PR. Before the
  change's last PR is merged, the owner runs `/feature-wrapup <NNN>`: it
  reports stale tasks, statuses, comments and docs and, after approval,
  commits the fixes into that PR. For a firmware release it does the same on
  the `release/<version>` branch. Run after the merge, it only deletes the
  merged branches.
- **Test-first.** The Bug Triage skills add tests together with the fix, but
  Principle VI still requires a native test that fails because of the bug
  *first*.
- **Branches.** Create every branch from an up-to-date `develop`:
  `feature/<NNN>-<short-name>` for spec-driven work, `feature/<short-name>`
  otherwise. Hotfixes branch from `main`. `/speckit-specify` creates the
  `feature/<NNN>-…` branch itself (git extension's `before_specify` hook)
  from the current `HEAD`, so be on an up-to-date `develop` before running it.
- **Commits.** Use Conventional Commits (`feat:`, `fix:`, `docs:`, `ci:`,
  `build:`, `test:`…), in small commits that contain only the intended
  changes.
- **Pull requests only.** Rulesets block direct pushes to `develop` and
  `main`. The required check is `test-and-build`, and branches must be up to
  date with their base.
- **CI runs on pull requests.** Pushes to work branches don't run CI; open a
  draft PR (`gh pr create --base develop --draft`) for early feedback.
- **The project owner merges.** Open the PR with `gh`, report when it is
  ready, and do not merge it yourself.
- **Evidence.** PR descriptions follow the template in CONTRIBUTING.md and
  keep the evidence types apart: native test, firmware build, board upload,
  on-device check. Say what was *not* run. A passing build is not working
  hardware, and a USB flash is not an OTA update.

## Pitfalls in this checkout

- **Test results: trust the exit status.** `pio test` fails when any test
  fails or when no test ran. PlatformIO's "N test cases" count can be too low
  after a `GMOCK WARNING` (the warning swallows the next result line), so keep
  runs warning-free. PlatformIO also reports a plain exit code 1 as
  "Program received signal SIGHUP"; no signal was sent.

- **CRLF noise.** Many source files under `lib/`, `src/`, `test/` and
  `include/` show as modified, but only their line endings differ (CRLF in
  the working tree, LF in git). Never commit that. Check with
  `git diff --ignore-cr-at-eol`, and stage only the files you changed.
- **Executable bit.** `core.filemode` is `false`. For a new script or hook,
  run `chmod +x` *and* `git add --chmod=+x`. Git skips a hook that isn't
  executable on disk.
- **Untracked work belongs to the owner.** That includes `dev_process/`,
  `feature_backlog/`, `remote_control_app/`, coverage reports, `TODO`
  (gitignored) and `docs/photos/` (the owner's hardware photos: large, and
  their metadata holds the location). Leave them alone unless asked.
  The same goes for local `git stash` entries, which hold paused work.
- **Third-party action outputs.** actionlint doesn't check the outputs of
  third-party actions (for example `mathieudutour/github-tag-action` in the
  release steps). Review those references by hand.
- **Release steps.** The tag and release steps in `ci.yml` run only for a
  push to `main`; don't widen that condition.
