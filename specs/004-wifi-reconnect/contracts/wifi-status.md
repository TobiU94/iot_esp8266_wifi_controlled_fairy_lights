# Contract: `GET /wifi/status`

**Feature**: [../spec.md](../spec.md) | **Plan**: [../plan.md](../plan.md)

Read-only, unauthenticated, reachable from the home network only once the lamp has joined
it, like every other endpoint (spec "Network exposure"). Changes no state (FR-017). Built
by the pure formatter `lib/WifiStatusJson/` and pinned by native tests, including the
longest possible reply. The lamp can only answer while joined, so phase and time offline
(in the data model) are not part of the reply.

## Response `200 OK`, `application/json`

> **Since feature 005:** the body is built with ArduinoJson. It has `\r\n` line endings; the
> content (keys, order, values, `null`) is unchanged. Layout and failure rules:
> `specs/005-arduinojson-formatters/contracts/json-outputs.md`.

```json
{
  "firstJoinAfterSeconds": 42,
  "joinedForSeconds": 3600,
  "losses": 2,
  "lastLossSeconds": 300,
  "startedBySelfRestart": false
}
```

| Field | Values |
|---|---|
| `firstJoinAfterSeconds` | integer; seconds from boot to the first join of this boot |
| `joinedForSeconds` | integer; seconds since the latest join |
| `losses` | integer ≥ 0; connection losses since boot |
| `lastLossSeconds` | integer, or `null` if there was no loss since boot |
| `startedBySelfRestart` | `true` if this boot followed a Wi-Fi self-restart (FR-012) |

Never contains the network name, address, or password (Principle IV). The network name is
already visible in the serial log only.

## Help text

`GET /` lists the new route: `GET    /wifi/status    - show Wi-Fi connection history since start`.
