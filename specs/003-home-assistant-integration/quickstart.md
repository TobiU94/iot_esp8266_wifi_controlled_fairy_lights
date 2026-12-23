# Quickstart: Validate the HA Link

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md)

How to check the feature on the host and on a lamp. Each step names the requirement it
proves. Record results in `tasks.md` with the evidence type (native test, firmware build,
board upload, on-device check; constitution Principle VII). Times below are the release
values.

## Prerequisites

- **Host**: the dev container (`pio` on `PATH`), plus `mosquitto-clients`
  (`mosquitto_sub`, `mosquitto_pub`) to watch and send broker messages.
- **Lamp**: on USB with the serial logger, set up as for spec 004 (Wi-Fi joined). Flash local
  builds with `FIRMWARE_VERSION` set to the latest release, or the updater replaces the
  test firmware at once.
- **HA**: the owner's Home Assistant with the Mosquitto broker add-on and the MQTT
  integration; an HA user for the lamps (spec "Assumptions"). The owner sets this up before
  PR 5 (decision 2026-12-21); PRs 1–4 don't need it. Write down the broker's IP address, a
  working login, and a second login that is wrong. Never paste the password into a log or a
  PR. Reference setup (2026-12-22): HA OS at `192.168.178.44` (web on port 80), Mosquitto on
  port 1883, lamp login `fairylights`, a second login `observer` for watching the broker.
- **Watching the broker**: `mosquitto_sub -h <broker> -u <user> -P <pw> -v -t 'fairylights/#' -t 'homeassistant/light/#' -t 'homeassistant/status'`
  in a second terminal throughout.

## §1 Host checks

1. `pio test -e native`: exits 0 and prints no `GMOCK WARNING`.
2. `pio run -e nodemcuv2-release`: succeeds. Record flash and RAM against the baseline in
   research R13 (FR-018).

## §2 No broker settings: unchanged lamp (FR-017, SC-006, Story 4 scenario 3)

On a lamp whose settings record was never written:

1. Serial log: no `[ha …]` line except `Off` at start. `mosquitto_sub` shows nothing from the
   lamp.
2. `GET /ha/status`: `"state":"off"`, `"broker":null`.
3. `/on`, `/off`, `/ota/status`, `/wifi/status`, `/build/info` answer as before (FR-010).
4. `GET /`: shows the suffix (it matches the end of the lamp's MAC and its router name
   `ESP-<suffix>`) and the three new lines.

## §3 Settings and discovery (Story 5 scenarios 1–2 and 4, Story 1 scenarios 1 and 4, SC-001, FR-003)

1. Open `/ha/settings` in a browser: empty address, port 1883, empty password field, "none
   stored".
2. Enter address, port, user, password; save. Within 60 s: serial `Connected`;
   `mosquitto_sub` shows config, `online`, `OFF`, all retained.
3. In HA: a new device "Fairy Lights <suffix>" with one light, without any HA file edited.
   The device page shows the firmware version and links to the lamp (FR-003).
4. Reopen `/ha/settings`: address and user shown, password field empty, "stored; leave empty
   to keep". Save again with the password field empty: still `Connected` after the
   reconnect (FR-020b).
5. In HA, rename the lamp and put it in a room. Restart the lamp (RTS reset): it reconnects
   with the stored settings, and HA keeps the name and room (Story 1 scenario 5).
6. With a second lamp, if available: a second device with its own suffix; switching one
   leaves the other alone (Story 1 scenario 4).

## §4 Switching both ways (Story 1 scenarios 2–3, Story 2 scenario 1, SC-002, SC-003, FR-005–FR-009, FR-013b)

1. Switch on and off in the HA app 20 times. The lamp reads a command and switches the relay
   in the same pass, so one serial `Command` line marks both its arrival and the switch: check
   that every command HA sent has its `Command` line and the relay followed (SC-002). Record how
   long HA takes to show the state (end to end, not pass/fail).
2. Switch 20 times with `/on` and `/off`: the web log line and `StateReported` are within 2 s
   (SC-003). HA follows.
3. `mosquitto_pub -t fairylights/<id>/set -m BLINK`: relay unchanged; serial
   `CommandIgnored`; the state is published again (FR-008).
4. `/on` while on: no visible change; HA stays on (edge case "Repeated on").
5. FR-009: stop the broker connection (§5 step 3), then
   `mosquitto_pub -r -t fairylights/<id>/set -m ON` while the lamp is off it, with the lights
   off. When the lamp reconnects, the relay stays off, and `mosquitto_sub` shows the retained
   command deleted.

## §5 Availability (Story 3, Story 2 scenarios 2–3, SC-004, SC-008, FR-011, FR-012)

1. Lights on, power cut (unplug the USB): HA shows unavailable within 60 s; the broker
   publishes `offline`. Note the time.
2. Power back: after the Wi-Fi join, HA shows the lamp available and **off** within 60 s
   (FR-012, Story 2 scenario 3).
3. Stop the Mosquitto add-on for 5 minutes: the lamp's lights unchanged; serial `Failing
   unreachable` once; `/ha/status` counts failures; `/on` and `/off` keep answering. Start it
   again: `Connected` within 60 s, without a lamp restart (Story 3 scenario 3).
4. Restart HA (not the broker), lights on: after HA is back it shows the lamp on within 60 s,
   with serial `Reannounced` (SC-008, Story 2 scenario 2).
5. Wi-Fi loss while running (spec 004 quickstart method): the lights stay as they are;
   after the rejoin, `Connected` and HA available again.

## §6 Failure states and the settings page (Story 4 scenario 4, Story 5 scenarios 3, 5–7, FR-020, FR-021)

1. Save a wrong password: serial `Failing loginRefused`; retries every 5 minutes (no new log
   line, `failuresInARow` grows); `/on` keeps working (Story 4 scenario 4).
2. Invalid forms, each rejected with its message and the previous settings kept, the link
   unchanged: port 0, port 70000, a password with an empty user, `homeassistant.local`, a
   64-character user, a 128-character password, a changed user with the password field empty
   (Story 5 scenario 5, FR-020b, FR-020c). A 127-character password is accepted.
3. Change the address to another broker, if one is available, or to an unused IP: the old
   broker shows `offline` at once; the lamp tries the new one at once; the Wi-Fi stays joined
   (`/wifi/status` shows no loss) (Story 5 scenario 3).
4. Clear the address: `offline` on the broker, serial `Off`, no more attempts; HA keeps the
   device, unavailable. Enter the address again: the same device comes back with its name and
   room (Story 5 scenario 6, Q5).
5. `/ha/status` in each state of steps 1–4 shows state, reason, counters, address; never
   user or password (Story 5 scenario 7).
6. A form saved with `<script>` in the user field shows it as text when the page is reopened
   (research R8).
7. Wear limits (FR-020f, research R14):
   - save the same settings again: "No changes; reconnecting now"; while the link is failing,
     serial `Connecting (retry requested)` and an attempt at once;
   - two saves with a change within 10 s: the second answers `429`, "Please wait…";
   - after 20 written saves since the last restart, the next one answers `429`, "restart the
     lamp…"; after an RTS reset, saving works again.

## §7 Broker outage and update checks (Story 4 scenarios 1–2, SC-005, FR-013, FR-013a, FR-016)

1. Debug build with a short check interval (`OTA_CHECK_INTERVAL_MS=300000`). With the link
   connected: an update check runs (serial); afterwards the link is still `Connected`
   without a reconnect, and a command sent during the check is applied when it ends
   (FR-013a).
2. Release build, broker stopped for one hour (SC-005): every `/on` and `/off` is answered
   within 1 s of its arrival (serial uptimes), except while an update check runs; the lamp
   completes its update check after start-up during the outage. Where a newer release
   exists, it installs it.
3. Address set to an IP on which nothing answers (host off): serial timestamps around each
   attempt show ≤ 0.3 s per attempt (research R2).

## §8 No secrets (SC-007, FR-022)

1. `grep` the whole serial log of §3–§7, the bodies of `/ha/settings` and `/ha/status`, and a
   `mosquitto_sub -v -t '#'` capture for the password: no match.
2. `strings .pio/build/nodemcuv2-release/firmware.bin | grep <password>`: no match. `git grep`
   the repository: no match.

## §9 Full update cycle with the link active (SC-009, Principle III; release PR)

The first release with the link can't update *from* a release that has it, so SC-009 is
covered in two parts:

1. **Before merge (release PR)**: flash the candidate built with an older version number than the latest
   published release (for example the release before it), with broker settings stored and the link `Connected`. Lock the lamp out of the router, power-cycle,
   let it back in (spec 004 method). It must install the published release by itself
   (lights off): serial shows the link `Connected` before the check, then the install and
   the restart. When the install starts, HA shows the lamp unavailable at once and the broker
   shows `offline` (FR-016a). This proves the update path works with the link active
   (Principle III).
2. **After the release**: that lamp now runs the previous release, with the settings still in
   flash (research R7). It updates to the new release by itself, then re-appears in HA as
   the same device with the new firmware version, lights off, settings kept (`/ha/settings`),
   and the name and room given in HA kept.
3. **Next release with the link** (recorded then): a lamp with the link active installs it
   and re-appears in HA with the new version. That is SC-009 in full.
