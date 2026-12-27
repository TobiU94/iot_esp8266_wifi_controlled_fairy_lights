# Quickstart: Validating "Retire the Hand-Written JSON Formatting"

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md)

This is a validation guide, not an implementation guide. Each result is recorded with its
evidence type: native test, firmware build, board upload, on-device check or OTA update
(constitution Principle VII). Expected layouts and failure reactions are in
[contracts/json-outputs.md](contracts/json-outputs.md); content stays as in each output's
existing contract.

## Prerequisites

- The lamp on USB, with a serial monitor (`pio device monitor --baud 115200`), reachable
  over HTTP from the development machine.
- Home Assistant with the lamp already discovered (spec 003), for §4 and §5.
- **Version for local builds:** every local build for the lamp sets `FIRMWARE_VERSION` to
  the latest release, `0.7.0` as of 2026-12-27. Otherwise the updater replaces it with the
  release at the next check (research R8). The one exception is the measurement build of §5,
  which is `0.6.0` on purpose.
- For §5: access to the FRITZ!Box to block and unblock the lamp's internet access (per-device
  access profile), and to the Mosquitto add-on in Home Assistant to restart it.

## §1 Host checks (every PR)

```bash
pio test -e native            # all suites; exit status 0 and no warnings
PLATFORMIO_BUILD_FLAGS="-Wall -Wextra" pio test -e native   # once per PR, warnings check
FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release   # note flash and RAM in the PR
actionlint
```

Expected:
- **Exit status:** 0 for all four.
- **Warnings:** none in the normal runs. In the `-Wall -Wextra` run, none from `lib/`, `test/`
  or ArduinoJson. Warnings from GoogleTest itself, if any, are recorded but don't count
  (SC-007, research R1).
- **Flash:** against the baseline of 520,569 B and the previous PR. Total growth is at most
  20 KB, and the image fits 1,044,464 B (SC-004).
- **Static RAM:** against the baseline of 41,516 B and the previous PR. Total growth is at most
  1 KB; about +450 B is expected from the plain buffer sizes (SC-004, research R2).

## §2 Content unchanged and failures handled (every PR, native)

Covered by the converted suites (research R7):

| PR | Suite | Proof |
|---|---|---|
| PR 1 | `test_ota_status_json` | every former case equals the old body after parsing; one reference case pins the new bytes |
| PR 2 | `test_ha_messages` | the existing byte-exact tests pass **unchanged**, except the deleted `ReplacesControlCharactersInTheVersion` |
| PR 2 | `test_ha_link` | a config that can't be built gives `configSent == false` (research R10) |
| PR 3 | `test_wifi_status_json`, `test_ha_status_json` | as in PR 1 |

Also checked per output, natively (research R3):
- the longest output fits its reply buffer;
- a buffer one byte too small gives `false`;
- memory running out (`test/support/LimitedAllocator.h`) gives `false`;
- a call without an allocator, as the callers make it, works;
- a value over its limit gives `false`.

## §3 Endpoints answer (board upload, each PR from PR 1)

```bash
FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release -t upload
curl -s http://<lamp>/ota/status | jq .     # 200 or 503; same fields as before
curl -s http://<lamp>/wifi/status | jq .
curl -s http://<lamp>/ha/status | jq .
curl -s http://<lamp>/ota/status | od -c | head -3   # shows \r \n (PR 1 onwards)
```

Expected:
- `jq` parses every body.
- The fields and values match the contracts.
- `/on` and `/off` still switch the lights.

## §4 Home Assistant (release candidate, SC-006)

This runs **before** §5, because §5 ends by installing `0.7.0` over the candidate.

1. Flash the release candidate without the debug lines:
   `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release -t upload`.
2. Restart Home Assistant, or let the lamp reconnect.

   Expected: the same light, with the same name, manufacturer, model, firmware and link. No
   duplicate entity appears, and the serial log has no "discovery config not sent" line.
3. Switch the light on and off from Home Assistant.

   Expected: the lamp follows, and the state in Home Assistant matches.

## §5 Memory stays healthy, and an update still installs (release gate, User Story 4, SC-005)

1. **Block the internet:** in the FRITZ!Box, set the lamp's access profile to "gesperrt". It
   stays on the home network, so HTTP and the broker work, but update checks fail (research
   R8).
2. **Flash the measurement build:** the release environment with the debug heap lines, as
   version `0.6.0`.
   ```bash
   FIRMWARE_VERSION=0.6.0 PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG" \
     pio run -e nodemcuv2-release -t upload
   ```
3. **Before:** wait until the lamp has joined, connected to the broker and logged its first
   (failing) update check. Note the free heap and the largest free block from the announce's
   heap line and from the first JSON reply's heap line.
4. **HTTP load:** send 200 requests to each status endpoint, one after another:
   ```bash
   for e in ota/status wifi/status ha/status; do
     for i in $(seq 200); do curl -s -o /dev/null http://<lamp>/$e; done
   done
   ```
   Note the last JSON reply's heap line.
5. **Broker reconnects:** restart the Mosquitto add-on 10 times, waiting each time until the
   lamp has reconnected and logged its announce heap line. Note each value.
6. **After:** one more `curl http://<lamp>/ota/status`, and note its heap line.

   Expected:
   - the largest free block is within 1 KB of **before**, and at least 20 KB, after the load
     and after the reconnects, with no downward drift across the 10 announces;
   - the lamp still answers `/` and switches with `/on` and `/off`;
   - no "discovery config not sent" line in the log.
7. **Real install:** set the access profile back to unrestricted, **without restarting the
   lamp**. Then `curl -s -X POST http://<lamp>/ota/check-now`.

   Expected: the lamp downloads and installs `0.7.0` and restarts. Afterwards `/build/info`
   shows `0.7.0`, and `/ota/status` reports the install.
8. If 6 or 7 fail, the release waits. A fixed memory area for the library becomes the next
   step (spec, User Story 4, scenario 3).

## §6 Release PR

- **Required records:**
  - §1–§5 with evidence types and dates (times in UTC and German time).
  - The flash and RAM of each PR.
- **What the install proves, and what it doesn't:** it started from a USB-flashed `0.6.0`
  measurement build that carried this feature's code, and installed the published `0.7.0`.
  It isn't a lamp taking this release by OTA; that is watched after the release (research R8,
  Principle III).
