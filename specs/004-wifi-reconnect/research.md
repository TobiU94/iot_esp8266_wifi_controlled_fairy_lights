# Research: Lamp Finds Its Way Back onto Wi-Fi

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Date**: 2026-12-15

Sources read: `src/main.cpp`, WiFiManager 2.0.17 (`.pio/libdeps/nodemcuv2-release/WiFiManager/`),
ESP8266 core 3.1.2 (`ESP8266WiFi`, `ESP8266mDNS`/LEAmDNS, SDK `user_interface.h`), spec 002
plan and research. Statements about library behavior below are **read from source**, not
measured; each one that matters has an on-device step in [quickstart.md](quickstart.md).

**Outcome (2026-12-21):** those steps have run on a lamp and confirm the source reading
([tasks.md](tasks.md) T033–T036, T045). R1: with the new supervisor the lamp joins once the
router is back, also after a closed setup window (§2 steps 2–3). R3: a phone on the setup
network was not dropped while the saved network was retried (§4, T035), so the fallback was
not needed. R6: failed details kept the old network, or were erased on a lamp never set up
(§3 steps 2 and 4, T034). R7: the self-restart marker survived only software restarts
(§2 step 5, §5 step 4, T045). The sections below keep the state at planning time.

## R1: Why the lamp gets stuck today

**Finding** (source): `autoConnect("FairyLight-Setup")` tries the saved network once
(`WiFi.waitForConnectResult()`, up to 60 s), then calls `startConfigPortal()` in blocking
mode with `_configPortalTimeout = 0`, which never returns until someone saves a network.
`startConfigPortal()` also **switches the station off** when it is not connected
(`_disableSTAConn = true`, no public setter), so the saved network isn't retried while
the portal runs. The restart branch in `initializeNetwork()` is therefore unreachable.

**Consequence**: the fix needs both a bounded portal and a station that keeps trying the
saved network while the portal is open.

## R2: Who owns the timing and the decisions

**Decision**: a new core module `WifiSupervisor` (`lib/WifiSupervisor/`) owns all
decisions and times: first attempt, when to open and close the setup network, retries,
loss counting, self-restart. It drives the hardware through two small contracts
(`IWifiStation`, `ISetupPortal`) plus `IRestartControl`, and reads `IClock` and
`ILightState`. `tick()` is called on every `loop()` pass and never blocks.

**Rationale**: Principle I and VI: every rule in FR-001 to FR-017 becomes testable with a
fake clock in `pio test -e native`. Keeps WiFiManager behind an adapter, so its quirks
(R1, R5) stay out of the rules.

**Alternatives considered**:
- *WiFiManager's own `setConfigPortalTimeout()` + `ESP.restart()` loop*: smallest change,
  but restarts every few minutes while the router is down (lights go off, against Q3),
  reopens the setup network on every cycle (against Q1), and is untestable natively.
- *Blocking `autoConnect()` with a timeout, then a retry loop in `setup()`*: blocks
  `loop()` (Principle VIII), and nothing handles a loss after the first join.

## R3: Retrying the saved network

**Decision**: two layers.
1. The ESP8266 SDK's own auto-reconnect stays on (`WiFi.setAutoReconnect(true)`, the
   default WiFiManager enforces). It reconnects within seconds after short losses.
2. The supervisor adds a **kick** every `RETRY_INTERVAL_MS` = **30 s** while not joined:
   the adapter calls `WiFi.begin()` without arguments (saved network, no flash write).
   This also covers the portal phase, where WiFiManager has switched the station off (R1):
   the adapter switches it back on right after opening the portal (AP+STA mode).

**Rationale**: the 2-minute rejoin bound (FR-003) must not depend on undocumented SDK
retry behavior that is known to stall after long outages. 30 s kick + typical join time
(< 10 s) stays well inside 2 minutes.

**Risk** (verify on device, quickstart §4): in AP+STA mode the station's scans can move
the soft AP's channel, which can drop a phone from the setup network. Mitigation, part of
the design: **no kick while a device is connected to the setup network**, and the station
stays on but un-kicked in that phase. This delays a rejoin by at most the 5-minute window,
because a connected device doesn't extend it (FR-008); FR-003 states this exception
(owner decision M1, 2026-12-15). If the on-device check shows the SDK's own
scanning still disturbs the setup network, fallback: switch the station off while a client
is connected (adapter-only change, same contract).

**No search without a saved network** (owner decision N4): `open()` switches the station
back on only if a network is saved. A lamp that was never set up has nothing to find, so
its radio stays on the setup network's channel and can't disturb a phone during first
setup.

## R4: First attempt at power-on

**Decision**: start joining the saved network at once (non-blocking `WiFi.begin()`), wait
up to `FIRST_ATTEMPT_MS` = **30 s**, then open the setup network for `PORTAL_WINDOW_MS` =
**5 min** (Q1). No saved network → open the setup network immediately and keep it open
(FR-005). The router's network typically needs < 10 s to join once it is up; 30 s
avoids opening the setup network for a merely slow join.

## R5: Setup network inside the supervisor's timing

**Decision**: the adapter `Esp8266SetupPortal` uses WiFiManager in **non-blocking** mode
(`setConfigPortalBlocking(false)`, `process()` on every tick) with WiFiManager's own
timeout **off**; the supervisor closes it (`stopConfigPortal()`). "In use" =
`WiFi.softAPgetStationNum() > 0`; it only pauses kicks (R3), it never extends the window
(FR-008). WiFiManager's debug output is switched off
(`setDebugOutput(false)`); the supervisor's events are the log (FR-015).

**Port 80 conflict**: WiFiManager's portal runs its own web server on port 80, as does
`LightWebServer`. Since the setup network only opens **before the first join of a boot**
(Q1, Q2, FR-012), the plan keeps that as an invariant: `LightWebServer` and mDNS start at
the first join, after the portal is closed. A test pins the invariant (portal never opens
after the first join).

**Blocking bound** (Principle VIII): when the owner saves a network, WiFiManager blocks
in `connectWifi()` for up to the save timeout plus its 2 s close delay. The adapter sets
`setSaveConnectTimeout(20)`, so ≤ 22 s. Acceptable: it happens only before the first
join, when the lamp serves nothing else. FR-013 states it as an exception, and quickstart
§3 step 2 measures it.

## R6: Keeping the old network when a new one fails (FR-009)

**Finding** (source): `wifiConnectNew()` sets `WiFi.persistent(true)` before `WiFi.begin(ssid,
pass)`, so the **new details are written to flash before the join is tried**. A failed
entry would overwrite the saved network.

**Decision**: the adapter keeps the previously saved SSID and password in RAM from boot
(read through `WiFi.SSID()`/`WiFi.psk()`, never logged or reported). WiFiManager is set to
report failed saves (`setBreakAfterConfig(true)` with the save callback; the adapter then
checks `WiFi.status()`). **Also `setDisableConfigPortal(false)`**: its default (`true`)
makes WiFiManager shut the portal down after a save, including a *failed* one
(`processConfigPortal()`, break-after-config path), which would break FR-009. With it off,
only the supervisor closes the portal. On a failed save, the adapter writes the old details back
(`WiFi.persistent(true); WiFi.begin(old…); WiFi.persistent(false)`) and reports
`NewNetworkFailed`; the supervisor then gives the setup network a fresh 5-minute window.
Without old details (a lamp that was never set up), the adapter **erases** the failed
details instead (`WiFi.persistent(true); WiFi.disconnect(true); WiFi.persistent(false)`),
so the lamp stays "not set up" and keeps the unlimited setup network, also after the next
power-on (FR-005, FR-009; owner decision N1, 2026-12-15).

**Alternatives considered**: patching WiFiManager (fork to maintain), or setting
`WiFi.persistent(false)` around the portal (WiFiManager forces it on internally).

## R6a: WiFiManager version pinned

**Decision**: pin `tzapu/WiFiManager@2.0.17` exactly in `platformio.ini` (PR 3).
**Rationale**: R1, R3 and R6 work around library internals (`_disableSTAConn`,
save-before-test, the `_disableConfigPortal` default). A floating `^2.0.17` could pull a
newer 2.x into a CI release build and change them unnoticed, on lamps updated without
anyone present (Principle III). Updating becomes a deliberate change with an on-device check.

## R6b: No accidental flash writes

**Finding**: the ESP8266 core defaults to `WiFi.persistent(true)`, which writes the Wi-Fi
mode and settings to flash on every change. AP+STA switching at power-on and an hourly
self-restart could write repeatedly.
**Decision**: `WiFi.persistent(false)` once at start (in `Esp8266WifiStation`). Flash is
written only on purpose: by WiFiManager when a network is submitted, and by the R6 restore.

## R7: Self-restart without reopening the setup network (FR-012)

**Decision**: `Esp8266RestartControl` writes a marker (magic word + reason) to RTC user
memory (`ESP.rtcUserMemoryWrite`) before `ESP.restart()`. At boot it reads and clears it,
and only accepts it when `ESP.getResetInfoPtr()->reason == REASON_SOFT_RESTART`. RTC
memory survives a software restart, not a power cut, so a power-on always counts as
power-on. An OTA restart leaves no marker and counts as a normal start (setup window if
needed, as the spec's state table says).

**Rationale**: no flash writes for a frequent event; clear semantics per reset reason.

## R8: Lights from power-on (FR-010)

**Decision**: `relay.begin()` moves to the start of `setup()`, before anything network
related. Today it runs after the network is up, so during the wait the pin is an unset
input.

**Limit** (Principle II, can't be fixed in firmware): between power-on and `setup()`
(boot ROM and core start, roughly 100–300 ms) the pin's level is set by the hardware, not
the firmware. Documented as a known limitation; the on-device check observes whether the
relay clicks at power-on.

## R9: mDNS and web server after a rejoin

**Finding** (source): LEAmDNS registers a network-interface status callback in `begin()`
and re-announces after every interface change (`_restart()`), so the lamp's name comes back
after a rejoin and with a new address. `ESP8266WebServer` listens on all interfaces and
keeps working across a rejoin.

**Decision**: no code for this; verified on device (quickstart §5).

## R10: Update checks while offline (FR-014)

**Finding**: spec 002 measured a lookup without name resolution at < 0.1 s; it fails as
"could not reach" and enters 002's retry schedule. An install can only follow a successful
check.

**Decision**: `OtaUpdater` stays unchanged; FR-014 holds by construction. A native test
documents it at the composition level only if `OtaUpdater` ever gets a "network up" input;
for now the evidence is quickstart §5 (status shows the failed check after rejoin).

## R11: Shared clock contract

**Decision**: move `IClock` from `lib/OtaUpdater/OtaDependencies.h` to `lib/Hal/IClock.h`
(refactor commit, no behavior change); `OtaDependencies.h` includes it. Both `OtaUpdater`
and `WifiSupervisor` depend on it without depending on each other (Principle IX).

## R12: Where the connection record is reported (FR-016)

**Decision**: new read-only endpoint `GET /wifi/status` (JSON), built by a pure formatter
`lib/WifiStatusJson/` like `OtaStatusJson`. **Rationale**: `/ota/status` is about updates;
mixing Wi-Fi in would blur it. Documented in the help text and README (Principle IV).
Contract: [contracts/wifi-status.md](contracts/wifi-status.md).

## R13: Configurable times for on-device tests

**Decision**: `include/wifi_config.h` holds the four times (first attempt 30 s, retry
30 s, portal 5 min, self-restart 1 h) with `#ifndef` defaults, so the debug build can
shorten them by `-D` without being required to (unlike `OTA_CHECK_INTERVAL_MS`, finding I4).
The release build uses the defaults.
