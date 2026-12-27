# Contract: Web Addresses for the HA Link

**Feature**: [../spec.md](../spec.md) | **Data model**: [../data-model.md](../data-model.md)

All are unauthenticated, like every lamp address (spec "Network exposure", a known limitation).
Existing addresses keep their behavior (FR-010).

## `GET /` (changed)

The help text gains two lines and the suffix (FR-003, FR-010):

```text
Hello from ESP8266 WiFi Fairy Lights 7AD611!
...
GET    /ha/settings    - show the Home Assistant broker settings (form)
POST   /ha/settings    - save the broker settings (form submission)
GET    /ha/status      - show the Home Assistant link state
```

## `GET /ha/settings`

- **Changes state**: no (FR-020a).
- **Response**: `200 text/html`. A form that POSTs to `/ha/settings` with the fields
  `address`, `port`, `user`, `password`:
  - address, port and user are filled from the stored settings, HTML-escaped (research R8);
    port 1883 when nothing is stored;
  - the password field is always empty, with the note "stored; leave empty to keep" if a
    password is stored, or "none stored" (FR-020b);
  - the current link state in one line (from the link status), and a note that the page is
    unauthenticated and the broker connection unencrypted.

## `POST /ha/settings`

- **Changes state**: yes: replaces the broker settings; an empty address switches the HA
  link off (FR-020d).
- **Body**: `application/x-www-form-urlencoded` with the four fields; a missing field counts
  as empty (port: as invalid).
- **Responses**:

| Case | Status | Body |
|---|---|---|
| Saved | `200 text/html` | the form with the new values and "Saved. The lamp connects within a minute." or "Saved. The HA link is off." |
| Unchanged | `200 text/html` | the form and "No changes; reconnecting now", "No changes; the HA link is connected" while it is connected (a connected link ignores the retry request), or "No changes; the HA link is off" when no address is stored (nothing written; FR-020f) |
| Too soon, or the per-boot limit reached | `429 text/html` | the form with the previous values and "Please wait a few seconds before saving again" or "Saved too often since the last restart; restart the lamp to save again" (FR-020f) |
| Invalid input, including a changed user without its password | `400 text/html` | the form with the submitted values (never the password) and the message from the data model; nothing changed (FR-020b, FR-020c) |
| Storage write failed | `500 text/html` | the form with the previous values and "Could not save; previous settings kept" |

- Blocks for the flash write (tens of ms, FR-020e); the link's reconnect happens on later
  ticks, not in the handler.
- Logged: `[ha <ms>] settings saved: address <a>, port <p>, user <u>`. Never the password
  (FR-021a, FR-022).

Any other method on `/ha/settings` gets `405`.

## `GET /ha/status`

- **Changes state**: no (FR-021).
- **Response**: `200 application/json`, fields per the data model "LinkStatus":

> **Since feature 005:** the body is built with ArduinoJson. It has `\r\n` line endings,
> and `broker` spreads over several lines when set. The content (keys, order, values, `null`)
> is unchanged. Layout and failure rules:
> `specs/005-arduinojson-formatters/contracts/json-outputs.md`.

```json
{
  "state": "failing",
  "reason": "loginRefused",
  "failuresInARow": 3,
  "connectedForSeconds": null,
  "lastUpSecondsAgo": 912,
  "broker": { "address": "192.168.178.20", "port": 1883 }
}
```

- `broker` is `null` when the link is off or the stored settings are invalid. No user, no password (FR-022, spec "Network
  exposure").
- `500 text/plain` if the body doesn't fit its buffer (as for `/wifi/status`; the native test
  pins the longest reply so this can't happen with valid data).
