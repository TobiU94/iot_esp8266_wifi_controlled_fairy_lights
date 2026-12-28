# Bug Assessment: OTA download fails with "Wrong HTTP Code"

- **Slug**: ota-update-failure (owner gave `OTA-update-failure`; normalized to lowercase)
- **Created**: 2026-12-27
- **Source**: pasted text (owner request: on "OTA download fails with Wrong HTTP Code"), from
  the on-device check of spec 005 (`specs/005-arduinojson-formatters/tasks.md`, T042, partial
  result). No URL was supplied.
- **Verdict**: valid. Reproduced with a diagnosis build on 2026-12-27 (see "Diagnosis
  result"): the HTTP client runs out of memory on a 4,203-byte response header from
  `github.com`, drops the redirect and returns the `302`.
- **Severity**: high (lowered from critical on 2026-12-27: only one lamp exists, on USB next to the owner). See "Severity rationale".

## Report (verbatim or summarized)

Owner request:

> /speckit-bug-assess on "OTA download fails with Wrong HTTP Code" slug=OTA-update-failure

Observed during spec 005 T042 step 7 (times UTC, German time +1 h), lamp ESP-7AD611 on USB
(`/dev/ttyUSB1`), running the measurement build of `develop` at `d3f695f`
(`FIRMWARE_VERSION=0.6.0`, `-D SERIAL_DEBUG`, release environment), after a 600-request HTTP
load and 11 broker reconnects, internet access unblocked in the FRITZ!Box without a restart:

```text
18:54:13  POST /ota/check-now
18:54:14 Fetching version.txt
18:54:17 version.txt: ok after 3687 ms
18:54:20 Update failed: Wrong HTTP Code
18:54:20 [ha 1255899 ms] Connecting (firmware install)
18:54:20 [ha 1255911 ms] Connected to 192.168.178.44:1883
18:54:20 [heap 1255911 ms] announce: free 31440, largest block 25656

18:57:21  POST /ota/check-now (owner-approved single retry)
18:57:24 version.txt: ok after 3395 ms
18:57:27 Update failed: Wrong HTTP Code
18:57:27 [heap 1442554 ms] announce: free 31768, largest block 31168
```

`/ota/status` afterwards: `current` `0.6.0`, `available` `0.7.0`, `lastCheck.result`
`updateFound`, `lastInstall` `{"result": "failed", "error": "Wrong HTTP Code"}`. The lamp kept
running `0.6.0` and stayed usable (Principle II holds: the failure is visible).

A related earlier symptom, same day, on the release candidate of `d3f695f`
(`FIRMWARE_VERSION=0.7.0`, no debug lines), during spec 005 T041:

```text
18:23:08 Fetching version.txt          (from GET /ota/status)
18:23:10 Version request failed: HTTP 302
18:23:10 version.txt: failed (HTTP 302) after 2318 ms
```

The automatic check at 18:22:07 (`upToDate`) and a later fetch at 18:27:26 (`ok`) succeeded.

## Symptom

`POST /ota/check-now` finds the newer release, but the firmware download ends with
`Wrong HTTP Code` about 3 s later, so nothing is installed. Expected: the lamp downloads
`firmware.bin` (524,752 B), installs it and restarts on `0.7.0`, as the same lamp did on
2026-12-23 at 21:02 UTC with `v0.6.0` (spec 003 tasks.md, §9 step 2).

## Reproduction

1. Flash a lamp by USB with a build whose version is older than the published release, for
   example `FIRMWARE_VERSION=0.6.0 PLATFORMIO_BUILD_FLAGS="-D SERIAL_DEBUG" pio run -e
   nodemcuv2-release -t upload` from `develop` at `d3f695f` (internet blocked in the FRITZ!Box
   before it boots, so it doesn't update at its first check).
2. Unblock its internet access; `curl -X POST http://<lamp>/ota/check-now`.
3. Watch the serial log at 115200 baud: `version.txt: ok`, then `Update failed: Wrong HTTP
   Code`.

Seen 2 of 2 times on 2026-12-27. Not yet tried:
- [NEEDS CLARIFICATION: does it also happen right after a fresh boot, without the 600-request
  load and the reconnects before it?]
- [NEEDS CLARIFICATION: does a build **without** feature 005 (`develop` at `4e64300`, the
  state that installed `v0.7.0` on 2026-12-23) fail the same way today?] This A/B run decides
  whether it is a regression of spec 005 or a change at GitHub.

## Diagnosis result (2026-12-27, 19:16–19:19 UTC)

Diagnosis build: the measurement build of `develop` at `d3f695f` (`FIRMWARE_VERSION=0.6.0`,
`-D SERIAL_DEBUG`) plus `-D DEBUG_ESP_PORT=Serial -D DEBUG_ESP_HTTP_UPDATE
-D DEBUG_ESP_HTTP_CLIENT`; flash 537,809 B, RAM 41,880 B; flashed by USB to `/dev/ttyUSB1`,
internet unblocked, so the lamp checked at once after boot. The raw log holds GitHub's signed
redirect URLs and stays in the session's scratch area; the lines below are filtered.

- **First attempt, right after boot (19:16:39):** `GET .../releases/latest/download/version.txt`
  on `github.com`. While the response headers are read, the core logs
  `[String] 'Content-Se ...': OOM: 1583 -> 1600 bytes`, then the same for every 16-byte step up
  to more than 1,800 bytes (737 `OOM` lines). At 19:16:51 the lamp restarts:
  `reset reason: Exception`.
- **Second attempt (19:16:52–19:17:49):** the first `302` is followed to
  `.../releases/download/v0.7.0/version.txt` (still `github.com`). Its headers run out of memory
  the same way; the `Location` of this hop (to `release-assets.githubusercontent.com`, about
  913 characters) is lost, and the client returns `code: 302`:
  `Version request failed: HTTP 302`, `version.txt: failed (HTTP 302) after 57555 ms`.
- **Third attempt (19:17:51–):** the same, with `OOM: 1215 -> 1232 bytes` on the second hop. In
  total 6,868 `OOM` lines by 19:19. (The fetches take about 57 s in this build because the
  debug output goes through the serial port; that is an effect of the diagnosis build only.)
- **GitHub's headers today** (curl from the container, 2026-12-27): both `github.com` hops send
  a `Content-Security-Policy` header of **4,203 bytes**; the whole header block is 5,588 B
  (`latest/download/version.txt`) and 5,716 B (`download/v0.7.0/firmware.bin`, including the
  915-byte `Location`).

## Suspected Code Paths

- `lib/Esp8266Ota/Esp8266FirmwareInstaller.cpp:6-30` — calls `ESPhttpUpdate.update(client,
  firmwareUrl)` with `HTTPC_STRICT_FOLLOW_REDIRECTS` and logs only
  `getLastErrorString()`. The status code the server sent is not logged, so the report can't
  tell 302 from 400 or 5xx. Unchanged by spec 005 (last change in `61e1865`).
- `~/.platformio/packages/framework-arduinoespressif8266/libraries/ESP8266httpUpdate/src/ESP8266httpUpdate.cpp:243-375`
  (core 3.1.2, package 3.30102.0) — "Wrong HTTP Code" (`HTTP_UE_SERVER_WRONG_HTTP_CODE`) is
  the `default` branch: any code other than 200, 304, 404, 403 or 401. The code itself is
  printed only with `DEBUG_ESP_HTTP_UPDATE` (line 371).
- `.../ESP8266HTTPClient/src/ESP8266HTTPClient.cpp:441-540` — the redirect loop. A 302 is
  followed only if `_location.length() > 0` and `setURL(_location)` succeeds; otherwise the
  loop ends and the **302 itself is returned** (line 539). `_location` is set from the
  `Location` header line (line 1032-1033), read into an Arduino `String`.
- `include/ota_config.h:18-19` — both URLs go to
  `github.com/.../releases/latest/download/…`. GitHub's chain today (curl from the container,
  2026-12-27): `302` to `/releases/download/v0.7.0/firmware.bin`, then `302` to
  `release-assets.githubusercontent.com/...` with a signed URL of about 913 characters (17
  query parameters including `jwt` and `sig`), then `200`.
- `lib/Esp8266Ota/Esp8266VersionSource.cpp:110-114` — the `version.txt` fetch takes the same
  chain (limit 3 redirects); its one `HTTP 302` failure at 18:23 is the same pattern.

## Root Cause Hypothesis

**Updated after the diagnosis run, confidence: high.** The ESP8266 HTTP client
(`ESP8266HTTPClient.cpp`, `handleHeaderResponse()`) reads **every** response header line into
an Arduino `String`, also headers it doesn't keep. GitHub's `github.com` replies now carry a
4,203-byte `Content-Security-Policy` header. While the TLS session is open (BearSSL's buffers
take most of the about 32 KB free heap), no block of about 4.2 KB is left, so the `String` can't
grow (`OOM`). The header parsing then loses lines, including the `Location`, and the client
returns the `302` instead of following it: `HTTP 302` in the version fetch, "Wrong HTTP Code" in
`ESPhttpUpdate`. Sometimes the out-of-memory state ends in an exception and a restart. Whether
a fetch succeeds depends on the heap at that moment (the automatic check at 18:22 on the
release candidate succeeded); the install, which allocates more, failed every time.

**Relation to spec 005:** the failure happens inside the HTTP client while it reads GitHub's
headers, before any JSON is built, and spec 005 adds 80 B of static RAM in total. So spec 005
isn't the cause; the A/B run below would confirm it. The install worked on 2026-12-23, so most
likely GitHub's header grew since then (not verified: GitHub's header size on 2026-12-23 isn't
known).

**Earlier hypothesis (superseded):** the long signed `Location` of the second hop. It is 913
characters, but the memory already runs out on the 4,203-byte header before it.

The original low-confidence hypothesis follows for the record.

**Original, confidence: low.** The HTTP client returns GitHub's second `302` unchanged when it can't
follow it, and `ESPhttpUpdate` reports a 302 as "Wrong HTTP Code". The one failure that
shows its code (`version.txt`, 18:23) is exactly that: `HTTP 302`. A likely way to get there:
the `Location` line of the second hop is about 913 characters and is read into a `String`
while the first TLS session still holds most of the heap (BearSSL buffers, roughly 17–22 KB of
the about 32 KB free). If the `String` can't grow, Arduino's `String` fails silently, leaving
`_location` empty or cut off, and the redirect isn't followed. That would depend on the heap
state at that moment, which fits a failure that is intermittent for the small `version.txt`
and consistent for the install (which also allocates its own buffers).

What speaks against or is unknown:
- curl follows the same chain with HTTP/1.0 and the update library's `x-ESP8266-*` headers and
  gets `200` (checked 2026-12-27), so GitHub's reply itself is fine for a standard client.
- The same lamp installed `v0.7.0` this way on 2026-12-23. Either GitHub's signed URL got
  longer since then, or the heap is tighter during the install with spec 005's firmware
  (ArduinoJson adds about 9 KB of flash; its heap use per reply is freed before the reply is
  sent, and the install doesn't build JSON), or something else changed. The A/B run under
  "Reproduction" separates these.
- Other non-listed codes (400, 5xx) aren't ruled out until the code is logged.

## Proposed Remediation

**Preferred (updated after the diagnosis run):** don't let GitHub's large headers reach the
core's `String`-based header parser while a TLS session is open.

- **Resolve the redirect chain ourselves:** a small adapter function opens the TLS connection,
  sends the `GET`, and reads the response headers **as a stream**, line by line into a fixed
  buffer, keeping only the status code and `Location` and skipping the rest of each long
  line. It follows `github.com`'s two `302`s this way, closes the connection, and hands the
  final `release-assets.githubusercontent.com` URL to `ESPhttpUpdate.update()` (and to the
  version fetch). Whether the final host's headers are small enough must be checked with curl
  and on the lamp. The redirect logic (which codes, limit, absolute or relative `Location`) can
  be core logic behind a contract and tested natively.
- **Log the status code** in the installer and in `lastInstall.error` either way.

The steps below were the plan before the diagnosis run; 1 is done.

**Plan before the diagnosis run: measure first, then fix the cause.**

1. **Diagnosis build (no source change):** the measurement build plus
   `-D DEBUG_ESP_PORT=Serial -D DEBUG_ESP_HTTP_UPDATE -D DEBUG_ESP_HTTP_CLIENT`. The core then
   logs the status code, each redirect target, `setURL` failures and the reply payload. Run
   the reproduction once with it. The redirect URLs carry short-lived signatures: keep that
   log in the scratch area, never in the repository or a PR; record only the code, hop count,
   host names and URL lengths.
2. **A/B run:** the same steps with `develop` at `4e64300` (before spec 005), flashed as
   `0.6.0`. If it installs, spec 005 tightened something and the fix belongs in its scope; if
   it fails too, it's independent of spec 005 and also hits every lamp in the field.
3. **Fix, by what 1 and 2 show** (test-first where it is core logic, Principle VI):
   - **If a redirect is dropped (302 returned):** follow GitHub's chain in two steps. The
     installer first resolves the final URL with a `HEAD`/`GET` that only reads the
     `Location`, closes that connection, then calls `ESPhttpUpdate.update()` on the final
     `release-assets` URL. Only one TLS session is open when the long header is read.
   - **If memory is short:** reduce the TLS buffers for the download (BearSSL
     `setBufferSizes(…)` with MFLN, if GitHub's hosts support it; `probeMaxFragmentLength()`
     checks that), and log the largest free block at the start of the install.
   - **Always:** log the HTTP status code in `Esp8266FirmwareInstaller` (and in
     `/ota/status`'s `lastInstall.error`, for example `"Wrong HTTP Code (302)"`), so the next
     failure is diagnosable without a debug build.

**Alternatives:**
- Serve `firmware.bin` from a URL without the long signed redirect (another host, or GitHub
  Pages). It avoids the long header, but it changes the release flow and the trust in where
  updates come from (constitution, OTA rules); a larger change.
- Raise nothing and retry later: the install retries at each check. If the cause is
  persistent, no lamp ever installs a release, so this isn't a remedy.

**Files likely to change:**
- `lib/Esp8266Ota/Esp8266FirmwareInstaller.cpp` (and `.h`): status code in the error, and
  the redirect or buffer change.
- Possibly `lib/Esp8266Ota/Esp8266VersionSource.cpp`, if the same fix applies to the
  `version.txt` fetch.
- `lib/OtaUpdater/` and `test/test_ota_updater/`, if the error text or a new installer
  contract field (the status code) reaches `/ota/status`.
- `README.md` (OTA section), if the behavior or the error texts change.

**Tests to add or update:**
- Native, if the installer contract changes: `OtaUpdater` passes an installer's status code
  into `lastInstall.error` (`test_ota_updater`, `test_ota_status_json`).
- On-device, required (adapter change, Principle III/VI): the full update cycle. A lamp on an
  older version installs the published release by OTA after `/ota/check-now`, and also by its
  automatic check; then repeat it after the HTTP load of spec 005 quickstart §5. Record the
  code and hop count from the diagnosis log.

## Severity rationale

- **Lowered to high (2026-12-27):** there is only one lamp, and it is on USB next to the owner,
  so no lamp is stranded. It stays high because every future release depends on the OTA path.

- **Critical until shown otherwise:** if the cause is GitHub's delivery or the current core's
  redirect handling, no lamp in the field can install any further release, including the fix
  for this bug, without a USB cable. That is the failure the constitution guards against
  ("a broken OTA path can leave a lamp unrecoverable without a USB cable").
- **Mitigating:** lamps keep running their current firmware and report the failure in
  `/ota/status`; nothing is bricked. The released `v0.7.0` on field lamps is the same update
  code as the failing build.
- **Release impact:** spec 005's release waits for this (T042 step 7 fails). Merging a fix
  into `main` must itself be installable by the lamps already in the field, which run the
  current update code.

## Risks & Considerations

- **Signed URLs in logs:** the diagnosis build prints GitHub's signed redirect URLs. They expire
  within minutes, but they are credentials for that download: never commit or paste them.
- **Field lamps run the old installer:** a fix to the installer helps only after a lamp has
  installed it. If field lamps can't install anything today, the fix itself can't reach them
  by OTA; they'd need a USB flash, or the release must be served in a way the old installer can
  follow (for example, a URL without the second redirect). Check this before deciding the fix.
- **Two-step download:** resolving the final URL first doubles the TLS handshakes per install
  (about 2–3 s more) and depends on GitHub keeping the signed URL valid long enough between the
  two requests.
- **Smaller TLS buffers:** they only work if both GitHub hosts honor MFLN; otherwise the
  handshake fails outright.
- **Heap logging in the installer:** harmless, but it should stay debug-only or one line, so
  release logs stay short.
- **Not this feature's code, but its release gate:** spec 005 T042 stays open until the install
  succeeds or the owner decides the release question.

## Open Questions

- Answered by the diagnosis run: the lamp gets the `302` of a `github.com` hop and can't follow
  it, because its header parser runs out of memory on a 4,203-byte header.
- [NEEDS CLARIFICATION: does `develop` at `4e64300` (without spec 005) install `v0.7.0` today?
  (A/B run, step 2)]
- [NEEDS CLARIFICATION: does it fail right after a fresh boot too, without the preceding HTTP
  load and reconnects?]
- Answered by the owner (2026-12-27): there is only one lamp, on USB next to the owner. The
  fix reaches it by USB; no lamp in the field depends on an OTA install of the fix.
- Partly answered: `release-assets.githubusercontent.com` sends 832 B of headers in total
  (curl, 2026-12-27), against 5,588–5,716 B at each `github.com` hop; still to confirm on the
  lamp.
- Decided by the owner (2026-12-27): **spec 005 waits** and is released together with this
  fix, in one release with one full OTA check on the lamp (including an install after the HTTP
  load of spec 005 quickstart §5).
- Decided by the owner (2026-12-27): **fix approach A**, the lamp follows the redirects itself
  (Proposed Remediation, "Preferred"), for both the version fetch and the install. Releases
  and update URLs stay unchanged. First check whether `ArduinoHttpClient` (Arduino) can read
  the headers line by line and skip long ones without storing them (owner prefers established
  libraries); if not, a small header reader of our own. Rejected: hosting the firmware
  elsewhere (changes the release flow and update source), patching the core's HTTP client
  (a modified core copy to maintain).
