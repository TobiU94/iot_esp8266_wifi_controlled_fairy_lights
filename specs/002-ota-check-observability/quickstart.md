# Quickstart: validating reliable, observable update checks

**Feature**: [spec.md](spec.md) | **Status format**: [contracts/ota-status.md](contracts/ota-status.md)

How to prove the feature works, from the host to the lamp. Evidence types stay apart
(CONTRIBUTING.md): a native test, a firmware build, a board upload (USB), an on-device check
and an OTA update are different evidence.

## 1. Host checks (every PR)

```bash
pio test -e native            # all native tests, incl. the new schedule/check/time/light tests
pio run -e nodemcuv2-release  # firmware builds; note the flash size in the PR (Principle III)
actionlint
```

Expected: exit status 0, no `GMOCK WARNING`. The native suites cover, with a fake clock:
first check at the first `tick()`; backoff 1, 2, 4 … minutes capped at the interval; reset
after success; manual checks leave the schedule alone; status queries change nothing
(SC-006); wrap-around of the internal clock; waiting update on/off/fallback; time
plausibility and ISO formatting.

## 2. On-device check (debug build, short timings)

Prerequisites: board on USB, serial logger running, lamp reachable at its IP (`<lamp>`).

```bash
OTA_CHECK_INTERVAL_MS=300000 OTA_RETRY_BASE_MS=10000 pio run -e nodemcuv2-debug -t upload
pio device monitor --baud 115200
```

The debug build's version (`debugBuild`) is not a release, so every reachable check finds
an "update". To keep the lamp on the debug build during the check, temporarily point
`FIRMWARE_URL` in `include/ota_config.h` at a missing file (`firmware-missing.bin`): installs
then fail harmlessly with a 404. Restore the file afterwards, byte-identical.

| # | Action | Expected in `GET http://<lamp>/ota/status` and the serial log |
|---|---|---|
| 1 | Start the lamp 10 times: at least 3 real power cycles (unplug), the rest resets; query status at once after Wi-Fi is up | Each time, `Fetching version.txt` logged within 10 s of Wi-Fi up (SC-001); `lastCheck.result` `updateFound`, `lastInstall` `failed`, 404 |
| 2 | Query status 20 times | `lastCheck`, `consecutiveFailures`, `nextCheckInSeconds` unchanged apart from ages counting (SC-006) |
| 3 | Wait ~1 min, query | `lastCheck.at` and `lastInstall.at` filled with a plausible UTC time, including for events before the time arrived (FR-008) |
| 4 | Make `version.txt` unreachable (e.g. block the lamp's internet at the router), reset | `fetchFailed` with a reason; retries at 10, 20, 40 … s; `consecutiveFailures` counts up; `nextCheckInSeconds` matches |
| 5 | Unblock | Next retry succeeds; `consecutiveFailures` 0; `nextCheckInSeconds` ≈ 300 |
| 6 | `/on`, wait for an automatic check | `waitingUpdate` `{"version": …}`; no install; relay stays on (SC-008) |
| 7 | `/off` | Install starts within 10 s (404 → `lastInstall` `failed`); `waitingUpdate` `null` |
| 8 | `/on`, two automatic checks | First postpones, second installs anyway (fallback, FR-023) |
| 9 | `/on`, `/ota/check-now` | Installs at once; `nextCheckInSeconds` not reset (FR-015, FR-025) |
| 10 | Time `/on` and `/off` (`curl -w '%{time_total}'`) with NTP reachable; then block NTP only (or start without internet) and time them again; query status | `/on` and `/off` answer within 1 s both ways; `at` fields `null` while blocked; checks on schedule (SC-007) |
| 11 | Time a version lookup from the serial log (`Fetching version.txt` to the check's result): normal; router without internet; update server not answering (e.g. a firewall rule that drops traffic to GitHub) | Each within the limit in [plan.md](plan.md) (≤ ~100 s); measured in PR 1: 3.1–3.8 s normal, < 0.1 s unresolvable name, 15.0 s silent server; record the three values in the PR (Principle VIII) |

Then restore `include/ota_config.h`, rebuild, and confirm `git diff --ignore-cr-at-eol` shows
no change to it.

## 3. Full OTA path (before the release)

With the real `FIRMWARE_URL`, let the debug build install the latest release from GitHub
(as for `v0.3.1` in the C2 check): proves the changed check path still installs. Record
how long the install blocked, from the start of the download to the restart (research
R11). After the
release, confirm the lamp reports the new version in `/build/info` and a sensible
`/ota/status` (`lastCheck.result` `upToDate`, `nextCheckInSeconds` ≈ 86400), and record it
in the back-merge PR.
