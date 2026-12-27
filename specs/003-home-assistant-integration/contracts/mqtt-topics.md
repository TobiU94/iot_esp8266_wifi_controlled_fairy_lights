# Contract: MQTT Topics and Messages

**Feature**: [../spec.md](../spec.md) | **Research**: [../research.md](../research.md) R3–R5

`<id>` is the lamp ID (`fairylights_<12 hex>`, data model "LampIdentity"). All messages QoS 0.
Plain text payloads are ASCII without a line break.

## Topics

| Purpose | Topic | Direction | Payload | Retained | Exposure (Principle IV) |
|---|---|---|---|---|---|
| Discovery config | `homeassistant/light/<id>/config` | lamp → HA | JSON, below | yes | ID, firmware version, lamp address; no secret |
| Availability | `fairylights/<id>/availability` | lamp → HA | `online` / `offline` | yes; `offline` is also the last will | — |
| State | `fairylights/<id>/state` | lamp → HA | `ON` / `OFF`: the **commanded** state | yes | — |
| Command | `fairylights/<id>/set` | HA → lamp | `ON` / `OFF`; anything else is ignored and logged (FR-008) | no; the lamp deletes a retained one on connect (R4) | **changes the relay**; anyone with broker write access |
| HA start-up | `homeassistant/status` | HA → lamp | `online` → the lamp announces again (FR-004); other payloads are ignored | as HA sends it | — |

The lamp publishes only on the first three topics, plus the empty retained message that
deletes a stale command (R4). It accepts nothing but on/off (FR-023).

## Sequence after each connect

1. CONNECT: clean session, client ID `<id>`, login, keepalive 30 s, will `offline` (retained)
   on the availability topic.
2. Publish an empty retained message on the command topic (deletes a stale command).
3. Subscribe to the command topic and to `homeassistant/status`.
4. Publish the config, `online`, and the state, all retained.

A config sent again after HA's `online`, or after a new connect, has the same content
apart from `sw` and `cu`, which follow the running firmware and the current address.

Before a deliberate disconnect (address cleared or changed, FR-020d; right before a firmware
install, FR-016a): publish `offline` (retained), then DISCONNECT. The config stays, so the
device stays in HA (Q5).

## Discovery config payload

> **Since feature 005:** the config is built with ArduinoJson, byte for byte as before.
> Control characters in the firmware version are ruled out at build time
> (`include/BuildInfo.h`) instead of being replaced with `?`. A config that can't be built is
> still not published, and the serial log now says so (research R10 of spec 005). Layout and
> failure rules: `specs/005-arduinojson-formatters/contracts/json-outputs.md`.

Abbreviated keys as HA documents them. Example for illustration (the test in PR 3 pins the exact
text):

```json
{
  "~": "fairylights/fairylights_aabbcc7ad611",
  "name": null,
  "uniq_id": "fairylights_aabbcc7ad611",
  "cmd_t": "~/set",
  "stat_t": "~/state",
  "avty_t": "~/availability",
  "ic": "mdi:string-lights",
  "dev": {
    "ids": ["fairylights_aabbcc7ad611"],
    "name": "Fairy Lights 7AD611",
    "mf": "DIY",
    "mdl": "Fairy light bottle lamp (state = last command, no feedback)",
    "sw": "0.7.0",
    "cu": "http://192.168.178.43/"
  }
}
```

- No brightness or color keys: HA shows an on/off light (Q3, FR-001).
- `name: null`: the entity takes the device name, which the owner can rename in HA (FR-003).
  No `obj_id`: HA derives the entity ID from the device name, and newer HA versions may
  deprecate that key.
- Payload defaults `ON`/`OFF` and `online`/`offline` match HA's defaults, so they aren't sent.
- `mdl` states that the state is the commanded one (FR-007).
- Sent without whitespace; the longest payload (64-char firmware version, 15-char address)
  must fit the client buffer (research R5).
