# Contract: Core Boundaries for the HA Link

**Feature**: [../spec.md](../spec.md) | **Plan**: [../plan.md](../plan.md) | **Data model**: [../data-model.md](../data-model.md)

Plain C++ interfaces, no Arduino headers (constitution Principle I). Mocks in `test/mocks/`
are used as `StrictMock` and must honor these semantics (Principle IX, Liskov). Method names
are indicative; the PR that adds a contract fixes them. Strings are `const char*` (NUL-terminated)
or `std::string` in core code, never Arduino `String`.

## IClock, ILightState (existing, `lib/Hal/`)

Unchanged. The link reads the commanded state through `ILightState` (research R9).

## ILightControl (new, `lib/Hal/ILightControl.h`)

| Operation | Semantics |
|---|---|
| `void turnOn()` | Commands the relay on. Idempotent. |
| `void turnOff()` | Commands the relay off. Idempotent. |

`RelayController` implements it with its existing methods (research R10). Only the link gets
it; `OtaUpdater` and `WifiSupervisor` keep read-only `ILightState`.

## IInstallListener (new, `lib/OtaUpdater/IInstallListener.h`; FR-016a)

| Operation | Semantics |
|---|---|
| `void installStarting()` | Called by `OtaUpdater` exactly once per install attempt, right before the firmware download and install begin, on the automatic and the requested path. Must return quickly (≤ the time to publish one message and close a connection). Not called when there's no update, the version lookup fails, or an update waits for the lights to go off. |

Its own header, included by `OtaDependencies.h`, so `HaLink` doesn't depend on the other
update contracts. `OtaUpdater` takes `IInstallListener&` as a new constructor argument, like its other
dependencies (owner decision 2026-12-21). `HaLink` implements it; tests use
`MockInstallListener`. Until the link is wired (PR 5), `main.cpp` passes a listener that does
nothing.

## IBrokerClient (new, `lib/HaLink/HaLinkDependencies.h`)

The connection to the MQTT broker. Adapter: `Esp8266BrokerClient` (PubSubClient 2.8 on
`WiFiClient`).

| Operation | Semantics |
|---|---|
| `ConnectResult connect(const BrokerSettings &settings, const ConnectOptions &options)` | Opens TCP and sends CONNECT with a clean session, the client ID, the login (none if the user is empty), the last will (`options.willTopic`, payload `offline`, retained) and `options.keepAliveSeconds`. Returns `Connected`, `Unreachable` (DNS, TCP, timeout, CONNACK "server unavailable") or `LoginRefused` (CONNACK codes 1, 2, 4, 5). **Blocks at most the bound of research R2** (≤ 1.6 s; a few ms normally). Never logs or returns the password. |
| `bool publish(const char *topic, const char *payload, bool retained)` | QoS 0. False if not connected or the write failed; the caller retries on a later tick. |
| `bool subscribe(const char *topic)` | QoS 0. False on failure. |
| `void poll(IBrokerMessageHandler &handler)` | Keeps the connection alive (keepalive pings) and reads **at most one** packet; a PUBLISH is passed to `handler`. Never blocks beyond reading a packet that has arrived. |
| `bool isConnected() const` | |
| `void disconnect()` | Sends DISCONNECT and closes. The broker then does **not** publish the last will (the link publishes `offline` itself first, research R5). Idempotent. |

`ConnectOptions`: client ID (`LampIdentity::id`), will topic, keepalive (30 s).

Failure semantics: the contract gives no finer reason than the three results. Whether HA is
running is not visible (spec "Not detectable").

## IBrokerMessageHandler (new, same header)

| Operation | Semantics |
|---|---|
| `void onMessage(const char *topic, const uint8_t *payload, size_t length)` | Called from `poll()` only, in `loop()` context. Payload isn't NUL-terminated; valid only during the call. |

`HaLink` implements it.

## ISettingsStorage (new, `lib/BrokerSettings/BrokerSettingsDependencies.h`)

Raw bytes of the one settings record. Adapter: `Esp8266SettingsStorage` (core `EEPROM`,
research R7).

| Operation | Semantics |
|---|---|
| `bool read(uint8_t *buffer, size_t length)` | Fills `buffer` with the stored bytes (an erased sector reads `0xFF`). False only if the storage can't be read at all. |
| `bool write(const uint8_t *buffer, size_t length)` | Erases and writes the record; true once it's committed. Blocks for tens of ms (flash erase and write). A power cut during it leaves a record the codec rejects. |

`length` is the record size (data model "SettingsRecord"), fixed at compile time.

## BrokerSettingsService (core, `lib/BrokerSettings/`)

Owns the settings in RAM; the only code that reads or writes the storage.

| Operation | Semantics |
|---|---|
| constructor | Takes `ISettingsStorage&` and `const IClock&` (for the save limits). Owns nothing. |
| `void load()` | Reads, decodes and validates the record: state `Empty`, `Valid` or `Invalid` (data model). |
| `SubmitResult submit(const SettingsForm &form)` | Validates and merges the form (data model "Validation", "Merging"), then applies the save limits (data model "Save limits"). Returns `Saved` (written, revision changed), `Unchanged` (nothing written, retry request counter changed), `Invalid` (with the message), `TooSoon`, `LimitReached` or `StorageFailed`; in the last four the settings and the revision don't change. |
| `SettingsState state() const` | |
| `const BrokerSettings &settings() const` | Valid only when the state is `Valid`. |
| `uint32_t revision() const` | Changes only when the settings state or contents change: a `Saved` submit, or a `load()` with a different result. `HaLink` reacts to a change. |
| `uint32_t retryRequests() const` | Changes on each `Unchanged` submit; `HaLink` then attempts at once. |
| `SettingsView view() const` | What the form may show: address, port, user, whether a password is stored. Never the password. |

## HaLink (core, `lib/HaLink/`)

The link state machine (data model "Link phases").

| Operation | Semantics |
|---|---|
| constructor | `IBrokerClient&`, `BrokerSettingsService&`, `ILightControl&`, `const ILightState&`, `const IClock&`, `const LampIdentity&`, the firmware version, `LinkTimes`. Owns nothing. |
| `void begin()` | Chooses the start phase from the settings state. |
| `LinkEvent tick(const NetworkInfo &network)` | One action at most (data model "Transitions"). `network`: whether the lamp is joined, and its IPv4 address as text. Blocks only inside `IBrokerClient::connect()` (bounded). |
| `LinkStatus status() const` | Snapshot for `/ha/status`; a pure read. |
| `void installStarting()` | `IInstallListener`: if connected, publishes `offline` (retained) and disconnects at once; the next `tick()` returns the held-back event and reconnects if the lamp is still running (data model "Transitions"). |

## Pure formatters

| Module | Produces | Tests pin |
|---|---|---|
| `LampIdentity` (`lib/HaLink/`) | ID, suffix, device name from 6 MAC bytes | hex case and length |
| `HaMessages` (`lib/HaLink/`) | topics and the discovery config JSON ([mqtt-topics.md](mqtt-topics.md)) | the exact payload, JSON escaping, the longest payload against the buffer size |
| `BrokerSettingsCodec` (`lib/BrokerSettings/`) | record bytes ↔ `BrokerSettings` | layout, CRC, erased sector, wrong version, truncated strings |
| `HaStatusJson` (`lib/HaStatusJson/`) | the `/ha/status` body ([ha-http.md](ha-http.md)) | each state, nulls, JSON escaping of the address, the longest reply |
| `HaSettingsPage` (`lib/HaSettingsPage/`) | the settings form HTML with a message | HTML escaping of address and user, empty password field, the longest page |
