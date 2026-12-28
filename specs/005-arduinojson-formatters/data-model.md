# Data Model: Retire the Hand-Written JSON Formatting

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md)

This feature adds no data and changes no field. Each output keeps its content from its
existing contract. What changes is how each formatter turns its input into text, and the
layout of that text.

## Outputs

| Output | Input (unchanged) | Content defined by | Layout after this feature | Reply buffer |
|---|---|---|---|---|
| `/ota/status` | `OtaStatus` (`lib/OtaUpdater/OtaUpdater.h`) | `specs/002-ota-check-observability/contracts/ota-status.md` | readable: 2-space indent, `": "`, `\r\n`, nested objects on their own lines | `static`, `LightWebServer` |
| `/wifi/status` | `ConnectionRecord` (`lib/WifiSupervisor/WifiSupervisor.h`) | `specs/004-wifi-reconnect/contracts/wifi-status.md` | readable, as above | `static`, `LightWebServer` |
| `/ha/status` | `LinkStatus` (`lib/HaLink/`) | `specs/003-home-assistant-integration/contracts/ha-http.md` | readable, as above; `broker` expands over several lines | `static`, `LightWebServer` |
| HA discovery config | `LampIdentity`, version, address | `specs/003-home-assistant-integration/contracts/mqtt-topics.md` | compact, **byte for byte as today** (research R5) | stack, `HaLink::announce` |

## Formatter (one per output)

- **Signature**: unchanged, `bool format…(const Input &, char *buffer, std::size_t size)`
  (research R2). Plus one overload with a last parameter `ArduinoJson::Allocator &allocator`,
  for the tests only. Both call one internal function; the 3-argument form uses the library's
  normal memory (`JsonDocument doc;`), never a null allocator (research R3).
- **Steps**:
  1. Build a local `JsonDocument` (with the given allocator in the test overload), field by
     field, in the contract's key order. The `null`
     decisions and the result names stay as they are (FR-006).
  2. Return `false` if the document overflowed, or if the measured length + 1 exceeds `size`
     (research R3).
  3. Otherwise serialize into `buffer` and return `true`.
- **Removed**:
  - JSON text templates (`FORMAT`, `CONFIG_FORMAT`, `BROKER_FORMAT`);
  - the `MAX_…` length constants that only fed buffer sums;
  - `writeUnsigned` and the other number writers;
  - `escapeAddress` and the version escape loop;
  - quoting helpers such as `writeError`, `writeAt` and `writeAge` in their text-building form.

  The age-or-`null` and time-or-`null` *decisions* stay, now as small helpers that set a
  document value.
- **Kept**: one plain reply-buffer size per output, for example `BUFFER_SIZE = 1024`, and a test
  that pins the longest output against it. Also kept: the validation limits, which are not
  JSON (version ≤ 64 and address ≤ 15 in the discovery config, `MAX_CURRENT_LENGTH` if still
  needed).
- **Lifetime**: the document's memory, about 1.1–1.3 KB per reply (estimate, research R4), is
  freed when the function returns (FR-012).
- **Reply buffers** (research R2):

  | Output | Constant | Today | New |
  |---|---|---|---|
  | `/ota/status` | `OtaStatusJson::BUFFER_SIZE` | 786 | 1024 |
  | `/wifi/status` | `WifiStatusJson::BUFFER_SIZE` | 186 | 256 |
  | `/ha/status` | `HaStatusJson::BUFFER_SIZE` | 371 | 512 |
  | HA config | `HaMessages::CONFIG_BUFFER_SIZE` | 510 | 512 |

  The three `static` buffers add about 450 B of static RAM; the feature's cap is 1 KB (SC-004).

## Announce event (research R10)

- **`LinkEvent.configSent`** (`lib/HaLink/HaLink.h`): `bool`, default `true`. Set on the
  `Connected` and `Reannounced` events from whether `announce()` published the discovery
  config; `false` only when `formatDiscoveryConfig` returned `false`. Meaningless, and left
  `true`, on every other event type.
- **Reader**: `src/main.cpp` `logHaEvent` writes one line when it is `false`.

## MQTT buffer (research R11)

- **`Esp8266BrokerClient::BUFFER_SIZE`** (`lib/Esp8266Ha/Esp8266BrokerClient.h`): a plain
  value, `576`, instead of the sum of the config buffer, `MQTT_MAX_HEADER_SIZE`, 2 and the
  config topic's size. A `static_assert` requires it to be at least that sum.

## Text sources and their guarantee (FR-004, research R6)

| Text | Appears in | Source | Guarantee |
|---|---|---|---|
| Error texts | `/ota/status` (`lastCheck.error`, `lastInstall.error`) | HTTP client and installer | `sanitizeText()`: at most 64 characters, printable ASCII, no `"` or `\` (unchanged) |
| Release versions | `/ota/status` (`available`, `waitingUpdate.version`) | `version.txt`, validated | digits and dots only (`ReleaseVersion`) |
| Running version | `/ota/status` (`current`), discovery config (`sw`) | compiled in (`FIRMWARE_VERSION`) | new compile-time check: no character below 0x20; the library escapes `"` and `\`. The formatters themselves accept any text, so their comments state this requirement (analysis L5) |
| Broker address | `/ha/status` (`broker`), discovery config (`cu`) | owner input, validated | letters, digits, `.`, `-` (`BrokerSettings`) |
| Times | `/ota/status` (`at`) | `UtcTime::formatIso` | fixed ISO 8601 form |
| ID, device name | discovery config | `LampIdentity` from the MAC | hex digits and fixed text |
| Result and state names | all status bodies | fixed strings in the formatters | fixed text |

## Pinned library

- `bblanchon/ArduinoJson@7.4.3` in `env:nodemcuv2-base` and `env:native`, with the default
  configuration (research R1). It is updated only with the on-device check of
  [quickstart.md](quickstart.md) §5.
