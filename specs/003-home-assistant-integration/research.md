# Research: Control the Lamps from Home Assistant

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Date**: 2026-12-21

Sources read: `src/main.cpp`, `lib/` on `develop` at `831fe7c`; PubSubClient 2.8
(`knolleary/pubsubclient`, tag `v2.8`, `src/PubSubClient.{h,cpp}`); ESP8266 core 3.1.2
(`ESP8266WiFi` `WiFiClient.cpp` and `include/ClientContext.h`, `EEPROM`, the linker script
`eagle.flash.4m1m.ld` that `nodemcuv2` uses); the planning note
`HOME_ASSISTANT_MQTT_INTEGRATION.md` (untracked, the owner's); specs 002 and 004. Statements
about library behavior below are **read from source, not measured**. Each one that matters
has an on-device step in [quickstart.md](quickstart.md). Statements about Home Assistant's
MQTT discovery come from its documented behavior and are checked on the owner's HA instance
(quickstart §3).

## R1: MQTT client library

**Decision**: `knolleary/PubSubClient`, pinned exactly to `2.8`, behind a new contract
`IBrokerClient` with the adapter `Esp8266BrokerClient` (`lib/Esp8266Ha/`). It uses the
plain `WiFiClient` (no TLS, spec: unencrypted on the home network).

**Rationale**: the most used MQTT client for the ESP8266 Arduino core; small (an estimated
5–8 KB flash); synchronous, so it fits the single cooperative `loop()` without callbacks from
the network stack's context. Its blocking points are bounded and known from the source (R2,
R3). Exact pin, as for WiFiManager in spec 004: the bounds below depend on this version's
internals.

**Alternatives considered**:

- *AsyncMqttClient* (on ESPAsyncTCP): connects without blocking, but its callbacks run in
  the network stack's context, so every message would need handing over to `loop()`;
  larger; ESPAsyncTCP is archived. More complexity than the gain (R2).
- *arduino-mqtt* (256dpi, lwmqtt): its reply timeout is set in milliseconds, which would
  remove the 1 s floor of R2. Not chosen because the stalled-broker case it improves is
  rare (R2) and its source wasn't reviewed for this plan. The owner accepted the 1.6 s case
  instead (2026-12-21), so it stays a fallback should the limitation ever matter.
- *Hand-written MQTT 3.1.1 subset*: no dependency, but a protocol implementation to own and
  test; rejected (Principle IX).

## R2: How long one connection attempt blocks (FR-014)

**Finding** (source): `PubSubClient::connect()`:

1. resolves a host name with `WiFi.hostByName(host, ip, _timeout)` and opens TCP with
   `ClientContext::connect()`, which waits with `esp_delay(_timeout_ms, …)`. Both are
   bounded by the `WiFiClient` timeout (default 5000 ms, settable with `setTimeout()`);
2. writes CONNECT (small; a stalled send is also bounded by the same timeout);
3. waits for the broker's reply (CONNACK) in a loop bounded by `socketTimeout`, which is set
   in **whole seconds** (`setSocketTimeout(uint16_t)`); 1 s is the smallest useful value.
   The loop calls `WiFiClient::available()`, which yields (`optimistic_yield(100)`), so the
   Wi-Fi stack keeps running and the watchdog is fed.

**Decision**: `WiFiClient::setTimeout(300)` ms and `setSocketTimeout(1)`. The documented
bound for one attempt:

| Broker situation | Blocks for |
|---|---|
| Broker up | a few ms (LAN round trips) |
| Host up, broker stopped (port closed) | a few ms (TCP reset) |
| Host off or not on the network | ≤ 0.3 s (TCP connect timeout), plus ≤ 0.3 s for a host name the router can't resolve |
| Broker accepts TCP but never answers (overloaded, starting up) | ≤ 1.6 s (0.3 + 0.3 + 1.0) |

Attempts are at least 5 s apart (30 s after the first minute, FR-015), so a web request waits
at most one attempt. This meets FR-013 ("answer within 1 s while the broker is unreachable")
in every row except the last, which exceeds it by up to 0.6 s. **Owner decision
(2026-12-21)**: accepted; the spec states the exception in FR-013 and FR-014, and the README
lists it as a known limitation.

**Rationale for 300 ms**: TCP connects on the home LAN take milliseconds; 300 ms leaves room
for a Wi-Fi hiccup. A connect that times out in a longer hiccup (SC-007: 1–2 % of requests
take 1–3 s) fails that attempt only, and the next one follows after 5 s.

**Outcome (2026-12-23):** on a lamp, an attempt against an address where no host answers
blocked 303 ms (tasks.md T062), and one against a port that refuses at most 66 ms
(T071, temporary probe). The 1.6 s case (a broker that accepts but never answers) was not
produced; it stays a source reading.

## R3: Keepalive: surviving a 15 s block, and 60 s to "unavailable" (FR-011, FR-013a)

**Finding** (source, `PubSubClient::loop()`): when nothing has been sent or received for the
keepalive interval K, it sends a PINGREQ and sets `lastInActivity` to now; if a ping is still
outstanding when K has passed again, it closes the connection itself. MQTT 3.1.1 brokers drop
a client that sends nothing for 1.5 × K, then publish its last will.

**Analysis**:

- *Lamp side*: after a block of B seconds, `loop()` closes the link itself only if a ping was
  outstanding and B > K. So the lamp tolerates any B < K.
- *Broker side*: in the worst case the block starts just before a ping is due, so the broker
  hears nothing for K + B. It must stay ≤ 1.5 × K, so **K ≥ 2B**; for B = 15 s, K ≥ 30 s.
- *Power cut*: the broker notices after at most 1.5 × K.

**Decision**: K = **30 s**. Blocks up to 15 s never drop the link (FR-013a). A power cut or
network loss shows the lamp unavailable within 45 s, under FR-011's 60 s. Blocks between
15 and 30 s may or may not drop it, and longer ones do (the known limitation of FR-013a).

**Verification**: the 15 s case comes from this source reading and the arithmetic above; the
on-device checks produce only normal update checks (3–6 s). **Owner decision (2026-12-21)**:
it ships as unverified, and the PR says so. If HA ever shows short unexplained "unavailable"
blips, the keepalive is the first thing to check.

**Outcome (2026-12-23):** an update check of 3.2 s while connected kept the link, and a
command sent during it was applied right after (T062); the broker published `offline` 46 s
after the lamp was held in reset (T061). The 15 s case is still unverified.

## R4: Commands sent while the lamp was away (FR-009)

**Finding**: PubSubClient's message callback gets topic and payload but **not the retain
flag**, so the lamp can't tell a retained command from a new one.

**Decision**:

- Connect with a clean session (PubSubClient's default), so the broker doesn't queue
  messages for the lamp while it's away. Subscribe with QoS 0.
- Right after each connect, **before** subscribing, publish an empty retained message to the
  lamp's command topic. This deletes any retained command someone may have left there, so
  none is delivered on subscribe. The broker handles one client's packets in order.
- HA publishes light commands without the retain flag by default, so normal use leaves
  nothing to delete.

**Consequence**: the lamp's broker login needs write access to its command topic (true for
an HA user on the Mosquitto add-on; noted in the README).

**Outcome (2026-12-22):** confirmed on a lamp: a retained `ON` left while the lamp was held in
reset was deleted on connect and not applied; the lights stayed off (T059).

## R5: How the lamp appears in HA (FR-001, FR-003, FR-007, Q3)

**Decision**: MQTT discovery as an HA **light** with the default schema and no brightness or
color topics, which HA treats as on/off only. One retained config message per lamp; exact
topics and fields in [contracts/mqtt-topics.md](contracts/mqtt-topics.md):

- The entity name is null, so HA uses the device name "Fairy Lights <suffix>".
- `device`: identifiers (the lamp ID, R6), name, firmware version, model, and
  `configuration_url` (the lamp's address, so the HA device page links to its help page).
  The model text says the state is the last command, not measured (FR-007).
- Availability through a retained `online`/`offline` topic, with `offline` as the last will.
- Abbreviated keys (`stat_t`, `cmd_t`, …) keep the payload under 512 bytes. A native test pins
  the longest payload, with the longest firmware version and address, and the buffer is sized
  from it (PubSubClient's default of 256 bytes is too small).

**Re-announcing (FR-004)**: after every connect, and when HA publishes `online` on
`homeassistant/status` (its start-up message), the lamp sends config, availability and state
again, all retained. A new firmware version reaches HA through the config sent after the
restart (SC-009).

**Switching the link off (FR-020d, Q5)**: before a deliberate disconnect (address cleared or
changed), the lamp publishes `offline`, retained, because a clean DISCONNECT suppresses the
last will. It doesn't remove its config, so the HA device stays.

## R6: Lamp identity (FR-002, FR-003)

**Decision**: derived from the station MAC address:

- ID `fairylights_<12 lowercase hex digits>`, used as the MQTT client ID, in topics, and as
  the HA unique ID and device identifier.
- Suffix: the last 6 hex digits, upper case (`7AD611` on the owner's lamp `ESP-7AD611`). It's
  the same value as the chip ID and as the default host name the router shows.

**Rationale**: the MAC is burnt in, so it survives restarts, updates and new settings; the
full 48 bits are unique. The suffix is unique among lamps unless two chips from different
Espressif MAC blocks share their last 3 bytes; with a handful of lamps that is negligible,
and HA still keeps them apart by the full ID.

A pure function builds both from the 6 MAC bytes (natively tested); `main.cpp` reads the MAC
and passes it in. No contract is needed for a value read once at start.

## R7: Where the broker settings are stored (FR-019, FR-022, edge case "corrupt")

**Decision**: one versioned record in the ESP8266 core's `EEPROM` emulation, behind a new
contract `ISettingsStorage` (raw bytes). A pure codec encodes and decodes the record: magic,
format version, the four fields with fixed maximum lengths (data model), and a CRC-32.

**Findings** (source):

- The EEPROM sector is at `_EEPROM_start` = flash 0x3FB000, outside the sketch and OTA area
  (`eagle.flash.4m1m.ld`). An OTA update rewrites only the sketch area, so the settings
  survive updates.
- `EEPROM.commit()` erases the 4 KB sector, then writes it. A power cut in between leaves an
  erased or partly written sector; the CRC catches both, and the lamp reports "settings
  invalid" (spec edge case).
- The RAM buffer exists only between `EEPROM.begin()` and `end()`; the adapter frees it after
  each read or write.
- Erase plus write takes tens of milliseconds, inside the bound of FR-020e.
- The record (data model "SettingsRecord") is 267 bytes, with the password field sized for
  127 characters (owner decision 2026-12-21).

**Alternatives considered**:

- *LittleFS file* (the 4m1m layout has a 1 MB file system area, unused today): safe against a
  power cut, but adds an estimated 20–30 KB flash, a format on first mount, and a second
  storage technology for one record.
- *WiFiManager custom parameters* (planning note): rejected by the spec (FR-019, the setup
  page stays unchanged).

**Outcome (2026-12-23):** the settings survived RTS resets, USB re-flashes and two OTA updates
(to `v0.6.0`, then `v0.7.0`), and the lamp reconnected with them each time (T023, T071, T072).

## R8: The settings page (FR-019, FR-020)

**Decision**: `GET /ha/settings` returns an HTML form; `POST /ha/settings` (form-encoded)
saves. The route accepts only these methods (FR-020a). Details:
[contracts/ha-http.md](contracts/ha-http.md).

- Values put back into the form (address, user) are HTML-escaped by a pure formatter, so a
  value saved by someone else on the network can't inject script into the owner's browser.
- The password field is always empty; empty on save keeps the stored password, unless the
  user was changed: then the save is refused and asks for the new user's password (FR-020b,
  owner decision 2026-12-21).
- Validation is pure and native-tested (data model "Validation"). An invalid form returns
  400 with the message and the form again; nothing is stored, and the link is unchanged
  (FR-020c).
- Host names ending in `.local` are rejected with a message: the core's DNS resolver doesn't
  do mDNS (`hostByName` uses lwIP DNS), so `homeassistant.local` would never resolve. The
  owner enters the broker's IP address or a name the router resolves.

## R9: How the link learns about switches from the web (FR-006)

**Decision**: the link compares the commanded state (`ILightState::lightsOn()`) with the
state it last reported, on every `tick()`, and publishes on a change.

**Rationale**: a comparison on each `loop()` pass reports within milliseconds, far inside
2 s. It needs no observer or callback framework in `RelayController` (Principle IX; spec 004
also avoided one). It also covers every future source of a switch. A failed publish leaves
the state unreported, and the next tick tries again.

**Alternative considered**: a change callback in `RelayController` (planning note). It works,
but it needs a registration API, and a callback during a web handler would publish from inside
`handleClient()`.

## R10: Switching the relay from the core

**Decision**: a new contract `ILightControl` (`turnOn()`, `turnOff()`) in `lib/Hal/`, which
`RelayController` implements with its existing methods. The link gets `ILightControl&` to
switch and `const ILightState&` to read.

**Rationale**: interface segregation. `OtaUpdater` and `WifiSupervisor` keep their read-only
`ILightState`; only the link can switch.

## R11: Place in `loop()`, update checks and installs (FR-013a, FR-016)

**Decision**: `haLink.tick(…)` runs inside the existing "after the first join" block, after
`webServer.handleClient()` and **before** `otaUpdater.tick()`, so a pending report goes out
before an update check can block.

**Findings**:

- An update check or install runs synchronously inside `otaUpdater.tick()`. No link code runs
  during it, so FR-016 ("no connection attempt during an install") holds by construction, and
  the link delays an install by at most one bounded tick (R2).
- Commands that arrive during a block wait in the TCP receive buffer. PubSubClient reads one
  packet per `loop()` call, so they are applied in order of arrival afterwards, and the last
  one wins (FR-013a).
- **During an install** (25–31 s, then a restart) the link would survive (R3), so without a
  notice HA would keep showing the lamp available with the lights off for up to about 45 s.

**Decision (owner, 2026-12-21; FR-016a)**: a new contract `IInstallListener` (its own header, `lib/Hal/IInstallListener.h`, with the other shared contracts), passed to
`OtaUpdater` in its constructor. `OtaUpdater` calls `installStarting()` once, right before the
download and install begin. `HaLink` implements it: it publishes `offline` (retained) and
disconnects inside the call, so the message goes out before the install blocks the lamp; then
it marks an attempt due now. On success the lamp restarts and reconnects as usual. On a
failed install (the previous firmware keeps running, Principle III) the next `tick()`
reconnects at once. Commands sent during the install are still lost, but HA shows the lamp
unavailable at once, which makes that visible. The dependency points from the update code to
a small contract, never to the HA link; `main.cpp` connects them.

*Alternative rejected*: rewording the spec and leaving `OtaUpdater` untouched (simpler, but HA
would show a stale "available"). *Setter instead of a constructor argument*: rejected by the
owner; every dependency of `OtaUpdater` is a constructor reference, so the listener can't be
forgotten.

## R12: Wi-Fi loss and rejoin

**Decision**: `main.cpp` passes whether the lamp is joined, and its current address, into
`tick()`. While not joined, the link makes no attempts and treats the connection as lost.
After a rejoin it attempts at once, without waiting for the backoff, and re-announces with the
possibly new address (the config's `configuration_url`). The relay is never touched on a loss
(FR-012, spec 004 FR-011).

## R13: Flash and RAM (FR-018)

**Baseline** (firmware build of `develop` at `831fe7c`, `nodemcuv2-release`, 2026-12-21):
flash 503,473 of 1,044,464 bytes (48.2 %), RAM 36,328 of 81,920 bytes (44.3 %).

**Estimate**: +15–25 KB flash (PubSubClient, EEPROM, new code), about +2 KB RAM (MQTT buffer
512–768 bytes on the heap, settings copy about 330 bytes, client state). Each PR reports the
measured numbers; the OTA budget (image ≤ 1,044,464 bytes) isn't at risk.

**Measured with the link wired (PR 5, 2026-12-22)**: flash 519,225 bytes (+15.8 KB), RAM
40,636 bytes (+4.3 KB static: the settings page and service of PR 2, the broker client, the
link, and the config format, which core code can't keep in flash; the new log texts are in
flash). On the lamp, with the link off: 35.7 KB free heap and a largest free block of 29.4 KB
at idle, at least 20.1 KB right after an HTTPS version check, which succeeded. The TLS client
needs about 17 KB in one block.

## R14: Flash wear from the unauthenticated settings page (FR-020f)

**Finding**: each `EEPROM.commit()` erases and writes one 4 KB flash sector (R7). SPI flash
sectors are typically rated for tens of thousands of erase cycles. `POST /ha/settings` is
unauthenticated (spec, owner decision 2026-12-13), and any web page open in a browser on the
home network can submit a form to it in the background. One save per second would wear the
sector out in about a day; no update can repair worn flash.

**Decision (owner, 2026-12-21)**:

- No write when the merged settings equal the stored ones. Such a save requests an immediate
  reconnect instead (a free "retry now").
- At most one save (write or retry request) every 10 s.
- At most 20 writes per power-on; then the page asks for a restart.

Rules and order: data model "Save limits". 20 writes per boot makes wearing the sector out
need thousands of restarts by hand; normal use stays far below both limits.

**Alternatives considered**: only skipping unchanged saves (an attacker varies the values);
only the 10 s limit (wear takes weeks instead of a day, but remains possible); authentication
(the signed-request backlog idea; a separate feature).
