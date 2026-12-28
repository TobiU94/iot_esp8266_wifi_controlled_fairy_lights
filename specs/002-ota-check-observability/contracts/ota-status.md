# Contract: `GET /ota/status`

**Feature**: [../spec.md](../spec.md) | **Data model**: [../data-model.md](../data-model.md)

The endpoint keeps its `v0.4.0` behavior: it looks up `version.txt` live and answers
HTTP 200, or HTTP 503 if the lookup failed. The body has the same fields in both cases
(FR-006). This feature only **adds** fields. The live lookup is not a check: it changes
neither `lastCheck`, nor the failure count, nor the schedule (FR-005).

## Body

> **Since feature 005:** the body is built with ArduinoJson. It has `\r\n` line endings,
> and `waitingUpdate` spreads over three lines when set. The content (keys, order, values,
> `null`) is unchanged. Layout and failure rules:
> `specs/005-arduinojson-formatters/contracts/json-outputs.md`.

```json
{
  "current": "0.4.0",
  "available": "0.5.0",
  "availableValid": true,
  "updateAvailable": true,
  "lastCheck": {
    "result": "fetchFailed",
    "error": "connection refused",
    "consecutiveFailures": 3,
    "agoSeconds": 95,
    "at": "2026-12-14T07:41:03Z"
  },
  "lastInstall": {
    "result": "none",
    "error": null,
    "agoSeconds": null,
    "at": null
  },
  "nextCheckInSeconds": 145,
  "waitingUpdate": null
}
```

## Fields

Unchanged from `v0.4.0`: `current`, `available`, `availableValid`, `updateAvailable`,
`lastInstall.result`, `lastInstall.error`.

| Field | Type | Meaning |
|---|---|---|
| `lastCheck.result` | string | `none` (no check since start), `fetchFailed` (update server not reachable), `invalidVersion` (`version.txt` not a plain release), `upToDate`, `updateFound`. Automatic and manual checks both count (FR-001). |
| `lastCheck.error` | string or `null` | Reason for `fetchFailed`, ≤ 64 characters, printable ASCII; other characters, `"` and `\` are shown as `?`. `null` otherwise. |
| `lastCheck.consecutiveFailures` | integer ≥ 0 | `fetchFailed` checks in a row; 0 after any other outcome (FR-003). |
| `lastCheck.agoSeconds` | integer or `null` | Whole seconds since the check completed; `null` if `result` is `none` (FR-007). |
| `lastCheck.at` | string or `null` | UTC time of the check, `YYYY-MM-DDTHH:MM:SSZ`, once the lamp has a plausible real time; `null` if unknown or no check (FR-008, FR-010). |
| `lastInstall.agoSeconds` | integer or `null` | As above, for the last install attempt. |
| `lastInstall.at` | string or `null` | As above, for the last install attempt. |
| `nextCheckInSeconds` | integer ≥ 0 | Seconds until the next automatic check is due; `0` if due now or before the first check (FR-016). |
| `waitingUpdate` | object or `null` | `{"version": "0.5.0"}` while an update waits for the lights to be switched off (FR-026); otherwise `null`. |

## Size

The reply is built in a buffer of 1,024 bytes (since feature 005; before, a size computed
from this format, about 640 bytes). The largest possible reply (versions ≤ 32, errors ≤ 64
characters, the largest integers) is 768 bytes, and a test pins it against the buffer.

## Compatibility

A reader of the `v0.4.0` reply finds every field it knew, with the same meaning and the
same status codes. New fields are added; no field is renamed or removed.
