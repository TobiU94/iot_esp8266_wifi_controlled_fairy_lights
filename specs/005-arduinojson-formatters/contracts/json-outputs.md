# Contract: Layout and Validity of the Four JSON Outputs

**Feature**: [../spec.md](../spec.md) | **Data model**: [../data-model.md](../data-model.md)

The *content* of each output (fields, key order, meanings, `null` rules) stays defined by its
existing contract, and this feature doesn't change it:

- `GET /ota/status`: `specs/002-ota-check-observability/contracts/ota-status.md`
- `GET /wifi/status`: `specs/004-wifi-reconnect/contracts/wifi-status.md`
- `GET /ha/status`: `specs/003-home-assistant-integration/contracts/ha-http.md`
- HA discovery config: `specs/003-home-assistant-integration/contracts/mqtt-topics.md`

This contract adds the rules that hold for all four once they are built with the library.
Each of the four contracts gets a short note pointing here (FR-014).

## Same content

For every input, the output parses to the same JSON value as before this feature: same keys,
same key order, same values and types, and `null` where it was `null`. The HTTP status codes
(200, 503 for `/ota/status` when the live lookup failed, 500 when the body can't be built),
the content types and the MQTT topics don't change.

## Layout

**Status bodies** (`/ota/status`, `/wifi/status`, `/ha/status`) are readable:
- two-space indentation, `": "` after each key, and `\r\n` line endings;
- every nested object opens on the line of its key and has its members on their own lines.

Example, `/wifi/status` (`↵` marks `\r\n`; there is none after the closing brace):

```text
{↵
  "firstJoinAfterSeconds": 7,↵
  "joinedForSeconds": 18446744073709551615,↵
  "losses": 2,↵
  "lastLossSeconds": null,↵
  "startedBySelfRestart": false↵
}
```

`/ota/status`'s `waitingUpdate`, written `{"version": "0.5.0"}` on one line before, becomes:

```text
  "waitingUpdate": {↵
    "version": "0.5.0"↵
  }↵
```

**HA discovery config**: compact, with no whitespace, and byte for byte the same as before
(research R5).

## Validity

- Every output is valid JSON (RFC 8259) for every value its fields can hold.
- `"` and `\` in texts are escaped.
- No output contains a raw control character. Every text is either cleaned at its source or
  guaranteed at build time (data model, "Text sources").

## Failure

An output that can't be built completely is never sent in part (FR-005):
- a value is longer than its limit;
- or the document ran out of memory;
- or the text doesn't fit the reply buffer.

| Output | Reaction |
|---|---|
| `/ota/status` | `500 text/plain` "Firmware status does not fit the response buffer" (unchanged) |
| `/wifi/status` | `500 text/plain` "Wi-Fi status does not fit the response buffer" (unchanged) |
| `/ha/status` | `500 text/plain` "HA status does not fit the response buffer" (unchanged) |
| HA discovery config | not published; availability and state are still published (unchanged). New: the announce event reports `configSent == false`, and the serial log says the config wasn't sent (research R10) |

## Memory

Building one output borrows memory from the heap and returns all of it before the reply is
sent: about 1.1–1.3 KB per reply (estimate, research R4; the measured value replaces it there).
Nothing is kept between replies.

## Readers

Readers must parse the JSON. Comparing bytes or lines of the status bodies isn't supported,
since their whitespace changed with this feature. No such reader is known.
