# Research: Reliable, Observable Update Checks

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Date**: 2026-12-13

Each entry records a decision, why it was chosen, and what else was considered. Facts
about the ESP8266 core refer to framework-arduinoespressif8266 3.30102.0 (core 3.1.2), the
version in the dev container and CI today (`platform = espressif8266` is not pinned; see
R12).

## R1. Where the schedule lives, and when "network up" is

- **Decision**: The whole schedule (first check, regular interval, retries, waiting
  update) lives in the core class `OtaUpdater`, driven by one call per `loop()` pass
  (today `checkForUpdateIfDue()`, renamed to `tick()`), using `IClock` only. The first
  automatic check runs at the first `tick()` after start.
- **Rationale**: `setup()` blocks in `WiFiManager::autoConnect()` until Wi-Fi is connected
  (or restarts the lamp), so the first `loop()` pass, a few milliseconds after `setup()`
  returns, is "network connection up" (spec FR-011, ≤ 10 s). Keeping all timing in the core
  makes every rule natively testable with `FakeClock` (Principle I, VI).
- **Alternatives considered**: A new `INetworkStatus` contract to start the first check on
  "Wi-Fi connected": rejected for now (YAGNI). After `setup()` the lamp is connected by
  construction; a later Wi-Fi drop makes the fetch fail, which the retry rule already
  handles. Revisit if Wi-Fi provisioning ever stops blocking.

## R2. Retry arithmetic

- **Decision**: After an automatic check that couldn't reach the update server, wait
  `min(RETRY_BASE << (n - 1), CHECK_INTERVAL)` where `n` is the consecutive failure count
  (`n ≥ 1`), `RETRY_BASE` = 60 s in release builds. The shift is capped before it can
  overflow (`n - 1` limited to the first exponent at which the wait reaches the interval).
  Due-ness uses the existing overflow-safe form `now - lastAutoCheckMs >= waitMs`. After any
  other outcome the wait is `CHECK_INTERVAL` (24 h).
- **Rationale**: Matches the clarified spec (1, 2, 4, 8 … minutes, capped at 24 h). With a
  1-minute base, the 11th consecutive failure waits 2^10 min ≈ 17 h, and from the 12th on
  the wait is the 24 h cap (2^11 min > 24 h). Retries fall at 1, 3, 7, 15, 31, 63 … minutes
  after the first failure, so an outage shorter than 1 hour ends at most 32 minutes before
  the next retry (spec SC-004: ≤ 35 minutes).
- **Alternatives considered**: Fixed short retry (every 5 min): more requests during long
  outages. Jitter on retries: not needed for a few lamps (spec Assumptions).

## R3. Reporting why the update server couldn't be reached

- **Decision**: Change `IVersionSource::fetchAvailableVersion()` to return a small result,
  `VersionFetch { bool ok; std::string version; std::string error; }`, like the installer
  contract change in `v0.4.0`. The ESP8266 adapter fills `error` from
  `HTTPClient::errorToString(code)` for transport errors (negative codes) and `"HTTP <code>"`
  for unexpected status codes. The core sanitizes it with the same function as install
  errors (64 printable ASCII characters, `"` and `\` replaced).
- **Rationale**: Spec FR-002 asks for a reason; only the adapter knows it. Reusing the
  sanitizer keeps one rule for all texts that reach JSON.
- **Alternatives considered**: An error code integer: not readable without the core's
  source (same argument as decision D1 of bug `ota-install-result-discarded`).

## R4. Real time: source, contract, derivation

- **Decision**:
  - New contract `IWallClock { virtual bool utcNow(int64_t &epochSeconds) const = 0; }`:
    returns the current UTC time if the platform has one.
  - ESP8266 adapter `Esp8266WallClock`: `configTime(0, 0, "pool.ntp.org", "time.google.com")`
    once in `setup()` after Wi-Fi is up; `utcNow()` reads `time(nullptr)`.
  - The core stores events as internal clock values (milliseconds since start) and derives
    real times when the status is built: `eventUtc = utcNow − (nowMs − eventMs) / 1000`.
    So events before the first sync get their real time as soon as the time is known
    (spec FR-008), and nothing needs updating at sync time.
  - ISO 8601 formatting (`YYYY-MM-DDTHH:MM:SSZ`) is a small pure function in the core
    (days-from-civil arithmetic), natively tested; no `gmtime()` dependency.
- **Rationale**: lwIP's SNTP client runs in the background (non-blocking, spec FR-009) and
  retries on its own (re-sync every hour by default, `SNTP_UPDATE_DELAY`). The core also
  takes NTP servers announced by the router via DHCP (`LWIP_DHCP_GET_NTP_SRV` is on), so a
  FRITZ!Box can serve time without any setting. Deriving real times from the internal clock
  avoids storing two times per event.
- **Alternatives considered**: Extending `IClock` with real time: mixes a monotonic,
  always-available counter with an optional, network-dependent one; separate contracts keep
  the failure semantics apart (Principle I). Router-only time server (`fritz.box`): ties
  the firmware to one router brand; the DHCP route already uses the router when it offers
  NTP. Real time from HTTP `Date` headers of the update server: only available when
  checks succeed, exactly not when they fail.

## R5. Plausibility of a received time

- **Decision**: A time is plausible if it is not earlier than a floor: the firmware's build
  time when `BUILD_TIMESTAMP` is ISO 8601 (CI release and dev builds, e.g.
  `2026-12-13T01:29:21`); otherwise (local builds use `__DATE__ " " __TIME__`, debug builds
  `19700101-101010`) a fixed floor of `2026-12-13T00:00:00Z`, the date of this spec. Parsing
  is a pure core function.
- **Rationale**: Before the first sync `time(nullptr)` returns a value near 1970, so a floor
  is needed anyway (spec FR-010). Using the build time when available is the spec's rule;
  the fixed floor only covers builds that have no machine-readable build time.
- **Alternatives considered**: A new numeric `BUILD_EPOCH` macro from CI: needs a CI change
  for little gain. Accepting any time after 2000: would accept a badly wrong clock.

## R6. Knowing whether the lights are on

- **Decision**: New contract `ILightState { virtual bool lightsOn() const = 0; }` in its own
  header `lib/Hal/ILightState.h`, next to `IHal.h`, implemented by `RelayController` (its
  existing `isOn()`, the commanded state). Owner decision in the consistency analysis: in
  the OTA library's contract file, the relay code would depend on the OTA library; in
  `lib/Hal/` it adds no dependency to the relay code, which already uses `IHal.h`.
  `OtaUpdater` gets it by reference and polls it in `tick()`: while an update is waiting
  and `lightsOn()` is false, it starts the install.
- **Rationale**: Polling once per `loop()` pass reacts within milliseconds (spec FR-022,
  ≤ 10 s) without coupling the web server to the updater. Both classes stay core logic,
  natively testable with a fake. The commanded state is all the lamp knows (no feedback,
  Principle II).
- **Alternatives considered**: The `/off` handler calls the updater: couples an adapter to
  update policy and misses other ways the lights may be switched later (MQTT, a button).
  An observer on `RelayController`: more machinery for the same effect. A wrapper class in
  `src/main.cpp` forwarding `relay.isOn()`: clean too, but not natively testable.

## R7. What a waiting install installs

- **Decision**: The firmware URL stays `releases/latest/download/firmware.bin`. A waiting
  install is only started after an automatic check confirmed a newer valid release
  (spec FR-024, worded this way by owner decision in the consistency analysis). When it starts, it downloads the then-latest release, which is the
  confirmed one or a later one.
- **Rationale**: Releases only move forward (CI calculates increasing versions), so "latest
  at install time" is never older than the confirmed version. Installing by tag would need a
  per-version URL, which the release layout doesn't use today, and would tie lamps in the
  field to the tag naming `v<version>`. A withdrawn release costs at most one restart
  without a change (spec Edge Cases).
- **Alternatives considered**: Re-check `version.txt` right before a waiting install: one
  more request and blocking time for a case that can only get newer. Recorded as a possible
  refinement, not needed for the spec.

## R8. Status reply layout and size

- **Decision**: Keep all `v0.4.0` fields; add `agoSeconds` and `at` to `lastInstall`; add
  `lastCheck`, `nextCheckInSeconds` and `waitingUpdate`. Exact format in
  [contracts/ota-status.md](contracts/ota-status.md). The reply is built in a buffer sized
  at compile time from the format and each field's maximum (as in `v0.4.0`), now declared
  `static` because it grows to about 640 bytes, a sizable share of the 4 KB stack.
- **Rationale**: Nested objects, as decided for `lastInstall` (bug decision D5); existing
  readers are unaffected (spec FR-006). A static buffer is safe: the web server handles one
  request at a time.
- **Alternatives considered**: A separate endpoint for check details: a new endpoint is a
  spec-level decision and splits related information.

## R9. Manual checks and the schedule

- **Decision**: `checkForUpdateNow()` records its outcome and updates the failure count like
  an automatic check, installs at once if it finds a newer release (spec FR-025), but
  doesn't touch `lastAutoCheckMs` or the wait (spec FR-015). The next automatic wait is
  computed when an automatic check completes, from the failure count at that moment.
- **Rationale**: Keeps today's rule (test O13: a manual check doesn't move the periodic
  timer) and the clarified spec.

## R10. Timings for on-device testing

- **Decision**: Keep `OTA_CHECK_INTERVAL_MS` (required in debug builds) and add an optional
  `OTA_RETRY_BASE_MS` (default 60000). The on-device check uses, for example, a 5-minute
  interval and a 10-second retry base.
- **Rationale**: The full behavior (first check, retries, regular check, waiting install,
  fallback) can then be observed in under 30 minutes (spec Assumptions) without changing
  release timings.

## R11. Blocking, memory and flash

- **Decision**: No new kind of blocking: SNTP runs in lwIP; status building is in-memory.
  Checks and installs keep blocking `loop()` as today (finding C5, spec FR-020), but checks
  now happen more often (at every start, and retries during outages). So the limit of one
  version lookup is made explicit and written down (Principle VIII, owner decision in the
  consistency analysis):
  - `Esp8266VersionSource` sets `http.setTimeout(5000)` explicitly (today's library
    default, now independent of it); `OtaConfig::HTTP_TIMEOUT_MS` holds the value. It
    bounds the HTTP client's own waits for the response header and body.
  - It does **not** bound the connection itself. `HTTPClient` passes the timeout to the
    `WiFiClientSecure` wrapper (`Stream::setTimeout`, not virtual), but the BearSSL
    context that connects and runs the handshake keeps its own fixed 15 s
    (`WiFiClientSecureCtx::_timeout = 15000`), and ESP8266 core 3.1.2 offers no way to
    change it. Found by measurement in the PR 1 on-device check (2026-12-13): a server
    that never answers blocked for 15.0 s, not 5 s.
  - Upper limit of one lookup, derived from ESP8266 core 3.1.2: per host, DNS ≤ 10 s
    (fixed `DNSDefaultTimeoutMs`), TCP connect ≤ 15 s, a TLS handshake stall ≤ 15 s, the
    response ≤ 5 s, the body ≤ 5 s; GitHub redirects once, so two hosts: **≤ about
    100 s in the worst case** (a half-answering server).
  - Measured on the lamp (PR 1, debug build, 2026-12-13): normal lookup 3.1–3.8 s;
    name that doesn't resolve (stand-in for a router without internet) under 0.1 s;
    server that never answers (`192.0.2.1`) 15.0 s. Not measured: a DNS server that
    doesn't answer (≤ 10 s by the library).
  - Owner decision (2026-12-13): accept the library's fixed 15 s and document the
    corrected limit, rather than adding a plain-TCP pre-check (would only shorten the
    silent-server case, adds a connection per check) or changing the TLS library
    (too risky on the OTA path).
  - An install is unchanged from today: it blocks until the restart or the failure; each
    stall ≤ 8 s (`ESPhttpUpdate` default). Measured: an install of `v0.4.0` blocked about
    27 s from the end of the lookup to the restart.
  - Making checks free of blocking stays finding C5, a separate feature.

  The waiting install starts in `tick()`, after the `/off` reply has been sent.
- **Facts**: Release image today 493,975 bytes of a 1,044,464-byte maximum (47.3 %); the
  NodeMCU uses `eagle.flash.4m1m.ld`, so OTA has about 2.5 MB of free sketch space
  (`ESP.getFreeSketchSpace()` = filesystem start − sketch end). SNTP and the new core logic
  are expected to add a few KB; the plan reports measured growth (Principle III).

## R12. Risks carried into tasks

- **Unpinned platform**: `platform = espressif8266` is not pinned; a platform update could
  change SNTP or HTTP behavior between test and release. Pinning stays a separate TODO item;
  the on-device check is done with the exact build that is released.
- **SNTP servers from DHCP may override configured ones**: harmless (either gives time); the
  on-device check records which time arrived, not which server.
- **Lights switched on during an install**: accepted in the spec (known limitation).
