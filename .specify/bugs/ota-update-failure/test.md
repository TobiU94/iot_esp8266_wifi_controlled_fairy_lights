# Bug Verification: OTA download fails with "Wrong HTTP Code"

- **Slug**: ota-update-failure
- **Tested**: 2026-12-28
- **Assessment**: ./assessment.md
- **Fix**: ./fix.md
- **Result**: partial

## Summary

The bug as reported no longer reproduces. Since the fix, no check or install failed on
GitHub's 4,203-byte header, and no failure has been `Wrong HTTP Code` or a lost redirect
(`HTTP 302`). The lamp installed the published `v0.7.0` and then the real release `v0.8.0` by
OTA. The result is **partial** rather than verified because OTA on the ESP8266 is still
unreliable: each TLS session leaves under about 1.6 KB of heap, so installs needed 3 to 7
attempts (stalled handshakes and crashes). That is a separate cause, found while fixing this
bug, which the owner accepted for the release. The native tests and the firmware build show no
regression.

## Checks Performed

| Check | Command / Action | Result | Notes |
|-------|------------------|--------|-------|
| Reproduction (post-fix), fresh boot | Build of the fix flashed as `0.6.0` by USB, internet unblocked, first check after boot (2026-12-27, 20:25 UTC) | pass | Resolved `version.txt` and `firmware.bin` (2 redirects, HTTP 200), installed `v0.7.0` at the first attempt. Answers the assessment's open question about a fresh boot. |
| Reproduction (post-fix), the assessment's exact steps | Spec 005 release gate T042: `develop` f23dc21 flashed as `0.6.0`, internet blocked, 200 requests per status endpoint, 11 broker reconnects, then unblocked and `POST /ota/check-now` (2026-12-28, 00:03–00:45 UTC) | pass, after retries | Installed `v0.7.0` at the 7th attempt. The 6 failed attempts were 3 stalled TLS handshakes and 3 crashes, none on the header. |
| Field update | Lamp on `develop` as `0.7.0`, `POST /ota/check-now` after the release (2026-12-28, 01:12–01:18 UTC) | pass, after retries | Installed `v0.8.0` (`dd03821`) at the 3rd attempt; attempts 1 and 2 failed with `connection failed`. Home Assistant still showed and switched the light (owner). |
| Repeated version checks | Measurement builds, `GET /ota/status` after `/ota/check-now` (2026-12-27, 22:42–22:55 UTC) | pass, with a residual problem | 21 of 21 checks succeeded, but 2 restarts (OOM, `Exception (29)`). |
| New tests | `pio test -e native -f test_response_head_parser -f test_https_url -f test_redirect_follower` | pass | 61 of 61 test cases, on `develop` 9c9dfbc. |
| Regression suite | `pio test -e native` | pass | 511 of 511 test cases, exit 0, no `GMOCK WARNING`, on `develop` 9c9dfbc. |
| Firmware build | `FIRMWARE_VERSION=0.8.0 pio run -e nodemcuv2-release` | pass | Flash 542,409 B (51.9 %), RAM 42,288 B (51.6 %), unchanged since the fix. |
| Lint | `actionlint` | pass | The workflows are unchanged by the fix; run for completeness. |
| Published release | `version.txt` of `releases/latest` | pass | `0.8.0`. |
| A/B run without feature 005 | Assessment's second open question | not-run | Not needed: the diagnosis showed the failure while GitHub's headers are read, before any JSON is built. |

The on-device rows come from runs on 2026-12-27/28 recorded in `fix.md` and in
`specs/005-arduinojson-formatters/tasks.md` (T042, T045). No new lamp run was made for this
report.

## Output Excerpts

```text
================= 61 test cases: 61 succeeded in 00:01:24.384 =================
================ 511 test cases: 511 succeeded in 00:10:48.598 ================
RAM:   [=====     ]  51.6% (used 42288 bytes from 81920 bytes)
Flash: [=====     ]  51.9% (used 542409 bytes from 1044464 bytes)
```

Lamp, after the field update: `/build/info` reports `0.8.0`, commit `dd03821`.
The serial logs hold GitHub's signed download URLs and stay in the session's scratch area;
only codes, hop counts and host names are quoted here.

## Residual Risks

- **Heap margin during TLS sessions:** under about 1.6 KB free at the lowest point. Checks and
  installs can stall (15 s timeout) or crash the lamp; an install may take several attempts.
- **Slow retries after a stall:** a failed install after a successful check waits for the next
  regular check, normally 24 hours later. A crash restarts the lamp, which checks again at once.
- **Relay off after a crash:** automatic installs only run with the lights off, but a crash
  during a version check while the lights are on switches them off.
- **Stack margin:** 256 B free at its lowest, measured for the `/ota/status` path only.
- **Future header growth:** the parser skips header lines of any length, so a larger
  `Content-Security-Policy` is covered. A change of the redirect hosts would need
  `OtaConfig::REDIRECT_HOST` updated.
- **TLS certificates are not checked** (`setInsecure()`, unchanged by this fix).

## Recommendation

Close the bug as reported: the oversized header no longer breaks updates, verified on the lamp
with three real OTA installs. Track the remaining unreliability as its own topic, the heap
margin during TLS sessions on the ESP8266. The preferred fix there is the move to an ESP32,
to be assessed with `/speckit-assess-intake`; `fix.md` lists the heap-freeing options for
staying on the ESP8266.
