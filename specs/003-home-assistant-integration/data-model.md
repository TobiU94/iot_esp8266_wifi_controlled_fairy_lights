# Data Model: Control the Lamps from Home Assistant

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Research**: [research.md](research.md)

Everything here is core logic (plain C++, natively tested) unless marked as adapter. Names
are indicative; the PR that adds a type fixes them.

## LampIdentity (research R6)

Built once at start from the 6 station MAC bytes; never changes.

| Field | Example | Rule |
|---|---|---|
| `id` | `fairylights_aabbcc7ad611` (first 6 digits illustrative) | `fairylights_` + 12 lowercase hex digits. MQTT client ID, topic segment, HA unique ID and device identifier (FR-002). |
| `suffix` | `7AD611` | Last 6 hex digits, upper case. Shown on the help page (`/`) and in the HA device name (FR-003). |
| `deviceName` | `Fairy Lights 7AD611` | `Fairy Lights ` + suffix (FR-003). |

## BrokerSettings (FR-019)

| Field | Type | Limits | Meaning |
|---|---|---|---|
| `address` | text | 0–63 chars | IPv4 address or DNS host name. Empty means "HA link off" (FR-017). |
| `port` | integer | 1–65535, default 1883 | |
| `user` | text | 0–63 chars | Empty means no login. |
| `password` | text | 0–127 chars | Secret (FR-022). Never leaves the lamp except in the MQTT CONNECT packet. |

**Settings state** (what the lamp has at a given moment): `Empty` (no record, or address
empty), `Valid`, or `Invalid` (record unreadable, wrong version or CRC, or its values fail
validation). Only loading can produce `Invalid`; a form that fails validation is rejected
and changes nothing (FR-020c).

### Validation (FR-020c, Story 5 scenario 5)

Applied to a submitted form, and to a loaded record:

| Rule | Message on the page |
|---|---|
| Address: empty, or only letters, digits, `.` and `-`, not starting or ending with `.` or `-` | "Broker address: use an IP address or a host name" |
| Address doesn't end in `.local` (research R8) | "Broker address: .local names don't work, use the IP address" |
| Address and user: ≤ 63 chars; password: ≤ 127 chars | "<Field>: at most 63 characters" or "Password: at most 127 characters" |
| Port: whole number 1–65535 | "Port: 1 to 65535" |
| User and password: no control characters | "User/Password: no control characters" |
| Password entered with an empty user | "Password needs a user" |
| User changed, a password is stored, and the password field is empty (form only) | "You changed the user: enter the password for the new user" |

**Merging a form with the stored settings** (FR-020b):

- Empty password field and same user: the stored password is kept.
- Empty password field and an empty user: no login; the stored password is dropped.
- Empty password field and a different, non-empty user, with a password stored: refused (the
  last validation rule); nothing is stored.
- Empty password field and a non-empty user, with no password stored (for example the first
  save): saved without a password. If the broker requires one, the link reports
  `loginRefused`.
- An empty address saves "HA link off" and keeps port, user and password, so switching the
  link on again only needs the address.

### Save limits (FR-020f, research R14)

Each submit that passes validation is checked in this order:

1. **Unchanged** (the merged settings equal the current ones): nothing is written; if the
   last save or retry request was at least 10 s ago, the retry request counter goes up, and
   the link attempts a connection at once. Result `Unchanged`, or `TooSoon` within 10 s.
2. **Too soon**: less than 10 s since the last write or retry request → `TooSoon`, nothing
   written.
3. **Limit reached**: 20 writes since power-on → `LimitReached`, nothing written.
4. Otherwise written → `Saved` (or `StorageFailed` if the write doesn't complete; that still
   counts toward the 20, since it erased flash).

The first submit after power-on is never "too soon". Invalid forms write nothing and count
toward neither limit. The counters live in RAM and start at 0 with every boot.

### SettingsRecord (flash layout; research R7)

| Offset | Size | Content |
|---|---|---|
| 0 | 4 | magic `"FLHA"` |
| 4 | 1 | format version, `1` |
| 5 | 64 | address, NUL-terminated |
| 69 | 2 | port, little-endian |
| 71 | 64 | user, NUL-terminated |
| 135 | 128 | password, NUL-terminated |
| 263 | 4 | CRC-32 over bytes 0–262 |

267 bytes in total. A record with the wrong magic counts as "never saved" (`Empty`). A record
with the right magic but a wrong version, a bad CRC or values that fail validation counts as
`Invalid`. The codec is pure; the adapter (`Esp8266SettingsStorage`) only reads and writes
the bytes.

**Revision**: `BrokerSettingsService` keeps a revision number that changes only when the
settings state or contents actually change: a `Saved` submit, or a `load()` whose result
differs from what was held before. Re-reading an unchanged invalid record doesn't change it.
A separate **retry request** counter changes on an `Unchanged` submit (above).

## Link phases (FR-015, FR-021, spec "Failure states")

```text
                    settings Valid                     connect() = Connected
 [Off] ───────────────────────────────> [Connecting] ───────────────────────────> [Connected]
   ^  <── address cleared ────────────     │    ^                                    │
   │                                       │    └── link lost / Wi-Fi lost ──────────┘
   │                          connect() =  │    ^
   │                     Unreachable or    v    │ retry due and connect() = Connected
   └── address cleared ───────────────── [Failing] (reason, failuresInARow)
```

| Phase | Status `state` | Meaning |
|---|---|---|
| `Off` | `off` | No broker address. No attempts (FR-017). |
| `Connecting` | `connecting` | Valid settings, no attempt has failed since the last start, settings change, retry request, install notice, Wi-Fi rejoin or loss of the link. Includes waiting for Wi-Fi. |
| `Connected` | `connected` | Link up; config, availability and state were announced. |
| `Failing` | `failing` | The last attempt failed, or the stored settings are invalid; waiting to retry. |

**Failure reason** (`Failing` only): `unreachable` (DNS, TCP or reply timeout, broker
refuses as unavailable), `loginRefused` (CONNACK "bad user name or password" or "not
authorized"; also "unacceptable protocol" and "client ID rejected", which waiting won't fix
either), `settingsInvalid` (from loading).

### Transitions

Inputs on each `tick()`: the clock, `network` (joined, address) from `main.cpp`, the client's
`isConnected()`, the settings revision and retry request counter, a pending install notice,
and at most one received message. **One action per
tick** (one attempt, one message, or one report), so each tick returns at most one event.

| From | Condition | Action | To | Event |
|---|---|---|---|---|
| (start) | settings Empty | none | Off | none |
| (start) | settings Valid | attempt due now | Connecting | none |
| (start) | settings Invalid | retry due in `SLOW_RETRY_MS` | Failing (`settingsInvalid`) | `Failing` |
| Connecting | not joined | none (no attempt) | Connecting | none |
| Connecting | joined, attempt due | `connect()` → Connected: clear the retained command, subscribe, announce (config, `online`, state) | Connected | `Connected` |
| Connecting | joined, attempt due | `connect()` → Unreachable / LoginRefused | Failing (reason), failures = 1, wait per backoff | `Failing` |
| Failing | joined, retry due | `connect()` → Connected (as above), failures = 0 | Connected | `Connected` |
| Failing | joined, retry due | same failure reason | Failing, failures + 1, next wait | none (FR-021a) |
| Failing | joined, retry due | other failure reason | Failing (new reason), failures + 1 | `Failing` |
| Failing (`settingsInvalid`) | retry due | `load()` again | if the revision changed: the "settings revision changed" rows below; else Failing, failures + 1, next wait 300 s | as below, or none |
| Connected | message on the command topic, `ON` or `OFF` | `turnOn()` / `turnOff()` | Connected | `Command` (on/off) |
| Connected | other payload on the command topic | none; force a state report (FR-008) | Connected | `CommandIgnored` (payload length only, not the payload) |
| Connected | `online` on `homeassistant/status` | announce again (FR-004) | Connected | `Reannounced` |
| Connected | commanded state ≠ last reported, or a forced report | publish state (retained); on success remember it | Connected | `StateReported` (on/off) |
| Connected | client not connected | none; attempt due now | Connecting | `Connecting` (lost) |
| Connected | not joined | treat the link as lost | Connecting | `Connecting` (Wi-Fi lost) |
| Connecting or Failing | joined again after not joined | attempt due now | (unchanged) | none |
| any | settings revision changed, new settings Empty | if connected: publish `offline` (retained), disconnect | Off | `Off` |
| any | settings revision changed, new settings Valid | if connected: publish `offline` (retained), disconnect; failures = 0; attempt due now | Connecting | `Connecting` (settings changed) |
| any | settings revision changed, new settings Invalid (only from `load()`) | if connected: disconnect | Failing (`settingsInvalid`) | `Failing` |
| Connecting or Failing | retry request counter changed | attempt due now | Connecting | `Connecting` (retry requested) |
| Connected | retry request counter changed | none | Connected | none |
| Connected | `installStarting()` called (from `OtaUpdater`, FR-016a) | at once, inside the call: publish `offline` (retained), disconnect; attempt due now | Connecting | held back; the next tick returns `Connecting` (install) |
| Off, Connecting or Failing | `installStarting()` called | none | (unchanged) | none |

The relay is never switched by a link transition, only by a command (FR-012).

`installStarting()` is the only operation that acts outside `tick()`: the install blocks the
lamp right after it returns, so the `offline` message must go out first. If the install
succeeds the lamp restarts and the held-back event is never logged; if it fails, the next tick
logs it and the attempt due now reconnects (FR-016a).

**Backoff** (FR-015): `unreachable`: 5 s, 10 s, 20 s, then 30 s for each further failure.
`loginRefused` and `settingsInvalid`: 300 s. Waits use the 64-bit uptime with wrap-safe
updates, as in `OtaUpdater` and `WifiSupervisor`.

## LinkEvent (FR-021a, FR-013b)

Returned by `tick()`; `main.cpp` logs it with the uptime in ms. Never contains the password or
a message payload.

| Type | Data |
|---|---|
| `None` | |
| `Connecting` | cause: lost, Wi-Fi lost, settings changed, retry requested, install |
| `Connected` | |
| `Failing` | reason |
| `Off` | |
| `Command` | on or off |
| `CommandIgnored` | payload length |
| `Reannounced` | |
| `StateReported` | on or off |

Settings changes are logged by the web adapter when a form is saved: address, port and user,
never the password. Web requests that switch the relay are logged by the web adapter
(FR-013b).

## LinkStatus (FR-021; `GET /ha/status`)

A pure snapshot; reading it changes nothing.

| Field | Type | Rule |
|---|---|---|
| `state` | `off` / `connecting` / `connected` / `failing` | the phase |
| `reason` | `unreachable` / `loginRefused` / `settingsInvalid` / null | `failing` only |
| `failuresInARow` | integer | reset by a connect, a settings change, or Off |
| `connectedForSeconds` | integer / null | `connected` only |
| `lastUpSecondsAgo` | integer / null | not `connected`, and the link was up in this boot; null otherwise |
| `broker` | object / null | `address` and `port`; null when Off or when the settings are invalid. Never user or password. |

Times cover the time since the last restart, like `/ota/status` and `/wifi/status`.

## LinkTimes (`include/ha_config.h`)

Each one can be overridden with `-D HA_<NAME>`, as in `wifi_config.h`.

| Name | Value | Source |
|---|---|---|
| `RETRY_FIRST_MS` | 5,000 | FR-015 |
| `RETRY_MAX_MS` | 30,000 | FR-015 |
| `SLOW_RETRY_MS` | 300,000 | FR-015 |
| `KEEPALIVE_S` | 30 | research R3 |
| `CONNECT_TIMEOUT_MS` | 300 | research R2 (adapter) |
| `REPLY_TIMEOUT_S` | 1 | research R2 (adapter) |
