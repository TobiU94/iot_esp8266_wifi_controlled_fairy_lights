# Quickstart: Validating "Lamp Finds Its Way Back onto Wi-Fi"

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md)

Validation guide, not an implementation guide. Each result is recorded with its evidence
type (native test, firmware build, board upload, on-device check, OTA update; constitution
Principle VII). Expected values refer to [data-model.md](data-model.md) and
[contracts/wifi-status.md](contracts/wifi-status.md).

## Prerequisites

- A NodeMCU lamp on USB with a serial monitor (`pio device monitor --baud 115200`).
- A router you can switch off and on (or a phone hotspot as the "home network").
- **Evidence runs use the release times** (5-minute window, 1-hour self-restart): one run
  per case (spec clarification "How many on-device trials"). The rules themselves are
  proven by the native tests.
- For quick trial runs while developing, a debug build with shortened times (research R13):
  ```bash
  PLATFORMIO_BUILD_FLAGS="-D WIFI_PORTAL_WINDOW_MS=60000 -D WIFI_SELF_RESTART_MS=300000" \
    OTA_CHECK_INTERVAL_MS=300000 pio run -e nodemcuv2-debug -t upload
  ```
  Debug-time runs are not evidence for the success criteria.
- Run time of all evidence steps: about 6 hours, mostly waiting (§2 step 5 and §5 step 3
  take 2 hours each).

## §1 Host checks (every PR)

```bash
pio test -e native            # all suites, WifiSupervisor and WifiStatusJson included
pio run -e nodemcuv2-release  # note image size and RAM in the PR
actionlint
```

Expected: exit status 0; image fits the OTA budget (Principle III).

## §2 Power-on paths

1. **Router on**: power the lamp. Log shows `Joined` within ~10 s, no `SetupOpened`. `GET /`
   answers.
2. **Router off, back after 2 min**: power the lamp with the router off. After ~30 s the log
   shows `SetupOpened`. Switch the router on: within 2 minutes `SetupClosed (SavedNetworkBack)`
   and `Joined`. (US1-2, SC-001)
3. **Router off for 15 min**: `SetupClosed (TimedOut)` 5 min after `SetupOpened`, no second
   `SetupOpened`; after the router is back, `Joined` within 2 min. (US1-3, SC-001)
4. **Lights at power-on**: watch the relay during steps 1–3: off from power-on, no switching
   while waiting. Note any click during the first fraction of a second (research R8).
5. **Router off for about 2 hours, lights off**: setup network closes after 5 min;
   `SelfRestart` 1 hour after power-on; the next start-up line says "started by self-restart:
   yes" and no `SetupOpened` follows; switch the router on at **1 h 50 min** (before the
   second hourly restart is due) → `Joined` within 2 min. (US1-3, US1-5,
   SC-001, SC-003, SC-007)

## §3 Setup network

1. **No saved network**: erase it (WiFiManager's erase or `pio run -t erase` + flash). The
   setup network appears and stays beyond 5 min; a phone on it is not dropped (no search
   without a saved network, research R3). Enter the network: `Joined`. (FR-005, SC-005)
2. **Wrong saved password**: configure a wrong password; power-cycle; within the window join
   `FairyLight-Setup`, enter a wrong password again → `NewNetworkFailed`, setup network
   still there; enter the right one → `Joined`. Power-cycle with the router off: the lamp
   still knows the right network (old details kept, FR-009). Also confirm the setup network
   did **not** disappear after the wrong entry (research R6, `setDisableConfigPortal(false)`).
   Log the time from submitting to the result: it stays ≤ 22 s (FR-013 exception).
   (SC-004: total < 5 min)
3. **Connected device doesn't keep the window open**: stay connected to the setup network
   without entering anything: it closes 5 min after it opened, and the lamp keeps trying
   the saved network. (FR-008)
4. **Typo on a lamp never set up**: erase as in step 1, enter a wrong password →
   `NewNetworkFailed`; unplug, plug in again: no first attempt, the setup network opens at
   once and stays beyond 5 min (failed details erased, FR-009, research R6).

## §4 Saved-network retry while the setup network is open (research R3 risk)

During §2 step 2, keep a phone on the setup network for 2 minutes: it must not be dropped.
If it is, record it and switch to the R3 fallback before merging. With the phone connected
and the router back, the lamp joins at the latest 2 minutes after the setup network
closed (FR-003 exception).

## §5 Losses while running

1. **Router restart, lights on, 10 min**: switch lights on, router off for 10 min, then on.
   Lights stay on; log `Lost`, then `Rejoined (≈600 s)` within 2 min of the router; the lamp
   answers under its usual name (mDNS, research R9). (US3, SC-002)
2. **Update check while offline**: with a short OTA interval, let a check fall due while the
   router is off. After rejoin `/ota/status` shows `lastCheck` "could not reach", no install.
   (FR-014)
3. **Router restart, lights on, 2 hours**: no `SelfRestart`, lights stay on the whole time;
   router on → `Rejoined (≈7200 s)` within 2 min. (FR-012, SC-002, SC-007)
4. **Loss with lights off, 70 min**: joined, lights off, router off: `SelfRestart` 1 hour
   after `Lost`; the next start-up line says "started by self-restart: yes" and no
   `SetupOpened` follows; router on → `Joined`. (FR-012, SC-007)

## §6 Full update cycle (release candidate, Principle III)

With the release candidate installed by OTA on a lamp: power-cycle with router off → back
on → lamp joins, checks, and installs the next (test) release. Record as "OTA update"
evidence in the release PR. (SC-008)

## §7 Secrets

Scan the serial log of all steps: the Wi-Fi password never appears. From PR 5 on:
`GET /wifi/status` contains no network name or password.

## §8 Status page (from PR 5 on)

In PR 3 and PR 4 the serial log is the evidence; the status page arrives with PR 5.

1. After a normal start with the router on: `losses: 0`, `lastLossSeconds: null`,
   `firstJoinAfterSeconds` a few seconds, `startedBySelfRestart: false`.
2. Within the same boot, switch the router off for about 5 min, on, wait for `Rejoined`,
   then off again for about 5 min, on: `losses: 2`, `lastLossSeconds` ≈ 300 (within 10 s of
   the log's outage length). (US4, SC-006)
