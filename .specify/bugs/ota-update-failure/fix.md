# Bug Fix: OTA download fails with "Wrong HTTP Code"

- **Slug**: ota-update-failure
- **Fixed**: 2026-12-27
- **Assessment**: ./assessment.md
- **Status**: applied (the heap stays very tight during TLS sessions, so checks and installs
  may still fail and need the retry; see Deviations and Follow-ups)

## Summary

The lamp now follows GitHub's release redirects itself, with a parser that reads each response
head byte by byte and keeps only the status code and the `Location`. GitHub's 4,203-byte
`Content-Security-Policy` header is skipped as it streams by, so it no longer exhausts the heap.
The version check and the install both follow `github.com`'s redirects first and hand the first URL
on another host (today `release-assets.githubusercontent.com`) to the existing code (`HTTPClient`,
`ESPhttpUpdate`), which requests it and follows any further redirects. On the lamp, full OTA
installs from the published release `v0.7.0` succeeded. The heap left during each TLS session is
only a few hundred bytes to about 1.5 KB, so a check or install can still fail; the updater's retry
then repeats it. The owner accepted this for the release (2026-12-27); a move to the ESP32 is
being considered as the lasting fix.

## Changes

| File | Change | Notes |
|------|--------|-------|
| `lib/HttpRedirect/HttpRedirectDependencies.h` | added | Contract `IResponseHeadSource` (one GET, head only) and `ResponseHead`. |
| `lib/HttpRedirect/ResponseHeadParser.h/.cpp` | added | Streaming head parser; allocates nothing, writes the `Location` into the caller's buffer; fixed error texts. |
| `lib/HttpRedirect/HttpsUrl.h/.cpp` | added | `parseHttpsUrl` (request target as position in the URL, not a copy), `resolveLocation` (https, `//host`, `/path` only), `hostOf` for logs, `requestTarget`. |
| `lib/HttpRedirect/RedirectFollower.h/.cpp` | added | `resolveFinalUrl`: at most 5 redirects; errors name the status, never the URL; with `followedHost`, reads only that host's responses and returns the first URL on another host unrequested (status 0). |
| `include/ota_config.h` | modified | `OtaConfig::REDIRECT_HOST` (`github.com`), the host whose redirects the lamp reads itself. |
| `lib/Esp8266Ota/Esp8266ResponseHeadSource.h/.cpp` | added | Adapter: TLS GET, feeds the parser, stops at a redirect's `Location` or the end of the head; no heap use while the TLS session is open; debug-only heap and connect lines. |
| `lib/Esp8266Ota/Esp8266VersionSource.h/.cpp` | modified | Follows `github.com`'s redirects first, then downloads `version.txt` from the URL found (`HTTPClient` follows any further redirects); the two steps run in separate frames. |
| `lib/Esp8266Ota/Esp8266FirmwareInstaller.h/.cpp` | modified | Same for the install; constructor takes the head timeout; a status other than 200 from a followed host fails as `HTTP <code>`. |
| `src/main.cpp` | modified | Passes `OtaConfig::HTTP_TIMEOUT_MS` to the installer. |
| `test/mocks/MockHttpRedirectDependencies.h` | added | `MockResponseHeadSource`, `HeadReturns`, `HeadFails`. |
| `test/test_response_head_parser/` | added test suite | 19 tests. |
| `test/test_https_url/` | added test suite | 13 tests. |
| `test/test_redirect_follower/` | added test suite | 29 tests (15 cases + 14 status codes). |

## Diff Highlights

How the adapter keeps the heap free while the TLS session is open (the session needs a 6,200-byte
stack and a 16,709-byte receive buffer in one piece each):

```cpp
// Location buffer taken before connecting; the parser itself allocates nothing.
std::unique_ptr<char[]> location(new (std::nothrow) char[LOCATION_CAPACITY]); // 1,024 B
ResponseHeadParser parser(location.get(), LOCATION_CAPACITY);
...
// The request is sent in pieces, its target straight from the URL (no copy).
send(client, "GET ") && (!target.targetNeedsSlash || send(client, "/")) &&
    send(client, url.data() + target.targetBegin, target.targetLength) && ...
```

Log lines name only the host; GitHub's final URL carries a signature:

```text
version.txt: 2 redirect(s) to release-assets.githubusercontent.com
firmware.bin: 2 redirect(s) to release-assets.githubusercontent.com
```

## Tests Added or Updated

- `test_response_head_parser::SkipsGithubsLongHeaderAndStillReadsTheLocation`: the bug. A
  4,203-byte header before the `Location` is skipped and the `Location` read.
- `test_response_head_parser::SkipsAHeaderOfAnyLength`: a 100,000-byte header line.
- `test_response_head_parser::WritesTheLocationIntoTheCallersBuffer`: no heap of its own.
- `test_response_head_parser` (others): status line, case-insensitive name, similar names,
  trimming, first `Location` only, bare LF, streaming, capacity limit, malformed status lines.
- `test_https_url`: splitting, query, fragment, port, refusals (http, user info, IPv6 literal,
  bad ports, spaces and line breaks that would break the request line), `resolveLocation`.
- `test_redirect_follower::FollowsGithubsReleaseChain`: the chain seen on 2026-12-27
  (`github.com` → `github.com` → `release-assets…`).
- `test_redirect_follower::StopsBeforeAnotherHostWithoutRequestingIt`: with `github.com` as the
  followed host, the chain stops at the `release-assets…` URL without requesting it (status 0).
  Also: a start URL on another host sends no request, the host is compared without case, and
  `notgithub.com` is not followed.
- `test_redirect_follower` (others): failed requests, missing or unsupported `Location`, the
  redirect limit, `ErrorsNeverContainAUrl`, which codes redirect (301/302/303/307/308).

The first commit (7927704) added the tests against stubs; they failed by assertion before the
implementation (d2028ac). The test for the allocation-free parser failed against the
`std::string` version before it was changed. The tests for stopping before another host
(c355d8f) failed against a stub of the new parameter (3 of 5; the other 2 guard behavior that
already held) before the implementation (de6bdf6).

## Local Verification

- **Native tests:** `pio test -e native` → 511 of 511 test cases passed in 18 suites (450 before the fix), no `GMOCK WARNING`.
- **Native tests with `-Wall -Wextra`:** `PLATFORMIO_BUILD_FLAGS="-Wall -Wextra" pio test -e native` → 511 of 511, 0 warnings.
- **Firmware build:** `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release` → passed; flash 542,409 B (51.9 %), static RAM 42,288 B (51.6 %); the only warning is the known one in PubSubClient.
- **Board upload (USB, `/dev/ttyUSB1`, MAC `bc:dd:c2:7a:d6:11`), several builds between 19:47 and
  20:46 UTC.**
- **On-device check, full OTA cycle (build of the fix flashed as `0.6.0`, debug heap lines on,
  20:25 UTC):** the first check after boot resolved `version.txt` in 4,106 ms, found `0.7.0`,
  resolved `firmware.bin` (2 redirects, HTTP 200), downloaded and installed it; the lamp
  restarted into the published `v0.7.0` (`/build/info`: `0.7.0`, `01c97c8`). The largest free
  block before the connection to the final host was 30.4–30.8 KB (25.8–28.2 KB with the
  first version of the fix).
- **On-device check, repeated version checks (fix flashed as `0.7.0`, 10 × `GET /ota/status`
  each):**
  - debug build, 20:40 UTC: 6 of 10 ok;
  - release build, 20:46 UTC: 8 of 10 ok.
  All failures were stalled TLS handshakes in the third connection; see Deviations.
- **On-device check, lowest free heap during each TLS connection** (throwaway builds with
  `UMM_STATS_FULL`, `umm_free_heap_size_min()` around each connect, 21:28–21:34 UTC): 240 to
  1,464 B, with about 31 KB free before each connection.
- **On-device check after the change to follow only `github.com` (measurement build, 22:42–22:55
  UTC):**
  - 21 of 21 version checks succeeded, with no stalled handshake (before: about 1 in 3);
  - the lowest free heap during the `version.txt` download was 776–1,560 B;
  - 2 restarts in those checks, both started from `/ota/check-now`: one `Unhandled C++
    exception: OOM` as the download began (25,416 B free, largest block 21,384 B), one
    `Exception (29)` in the Wi-Fi driver during a `github.com` handshake;
  - flashed as `0.6.0`, the lamp installed the published `v0.7.0` by OTA on the 5th attempt; the
    first 4 crashed (`Exception (29)`) a few seconds into the firmware download and restarted.
  The release build has about 1–2 KB more heap than these measurement builds; it was not measured
  after the change.
- **Board upload:** the lamp runs a clean release build of the fix as `0.7.0` (flashed 22:57 UTC);
  its first check succeeded in 3,461 ms.
- **Not run:** the release gate of spec 005 (quickstart §5: 200 requests per endpoint and 10
  broker restarts, then the install). That belongs to `/speckit-bug-test` and the release.

## Deviations from Assessment

- **`ArduinoHttpClient` not used:** checked first, as the owner asked. Its `headerAvailable()`
  appends every header line to an Arduino `String` one character at a time
  (`HttpClient.cpp:687-715`, v0.6.2), which is the same failure; `readHeader()` returns single
  characters only, so the line reader would be ours anyway. The reader is our own, as decided
  for this case.
- **Memory beyond the header, found on the lamp:** the third TLS session (to the final host)
  failed for lack of memory with the first version of the fix (`OOM error`, and once an abort
  from a failed `std::string` allocation during the session). Fixed by allocating nothing while
  a session is open:
  - the parser writes into a buffer taken before connecting;
  - the URL is not copied for the request line;
  - the request is sent in pieces;
  - the final URL's copies are released before `HTTPClient`/`ESPhttpUpdate` connect.

  A first attempt to put the 1.5 KB `Location` buffer on the stack overflowed the 4 KB loop
  stack (watchdog resets, 20:21 UTC); it is on the heap, at 1,024 B.
- **Stack depth:** called from the `/ota/status` handler, the version check left 32 B of the
  loop stack free at its lowest point. The redirect step and the download now run in separate
  frames, one after the other; the lowest point is 256 B in the release build. Thin, and
  measured only for this path.
- **Heap exhaustion during TLS sessions (found after the first version of this report):** the
  TLS handshake with `release-assets.githubusercontent.com` sometimes stalled until the TLS
  client's fixed 15 s timeout, in 2 to 4 of 10 checks. An earlier version of this report said
  memory was ample; that was wrong. It looked at the heap before the connection, not during it.
  Measured during the connection, each TLS session leaves only 240 to 1,464 B free. Every stall
  came with the SDK's `pm_err,flash_tmp alloc fail`: the Wi-Fi stack could not allocate memory
  and dropped incoming packets. The host sends a larger RSA certificate chain (4,776 B of
  handshake, against 2,996 B from `github.com`), so more packets arrive at once. In builds with
  less heap, the same shortage crashes the Wi-Fi driver (`Exception (29)`) or aborts an
  allocation of our own (`Unhandled C++ exception: OOM`).
  - **Change:** the redirect follower now reads only `github.com`'s responses. The third TLS
    session, the one to the download host, is gone, and with it the about 2 KB our code held
    during it. 22 of the 23 failed checks before had failed in that session. No stall since.
  - **Not solved:** the heap margin. The download sessions also leave under 1.6 KB, and crashes
    still happen (see Local Verification). The owner accepted this for the release on
    2026-12-27: an interrupted download never replaces the installed firmware, and the updater
    retries.
  - **Side effect of a crash:** the lamp restarts with the relay off. Automatic installs only run
    while the lights are off; a crash during a version check while they're on switches them off.
- **Flash and RAM:** more than the assessment's estimate:
  - flash +12,412 B against `develop` d3f695f (529,757 B);
  - static RAM +692 B (41,596 B), almost all `.rodata`, the new constant strings, which the
    ESP8266 keeps in RAM; `.bss` grew by 8 B.
- **Error texts:** a failed check or install now reports, for example, `HTTP 404`,
  `connection failed`, `TLS error -1000`, `redirect without Location (HTTP 302)` or
  `too many redirects (5)`, instead of the core's `Wrong HTTP Code`.

## Follow-ups

- **Move to the ESP32 (preferred):** roughly ten times the free heap; it would also leave room
  for certificate validation (`setInsecure()` is still a TODO). To be assessed with
  `/speckit-assess-intake`.
- **Free heap on the ESP8266 (if the move is not made):** move log formats to flash
  (`PSTR`/`printf_P`; `.rodata` holds 9.8 KB in RAM); share one buffer for the three status
  replies (1.8 KB today); let `/ota/check-now` set a flag and run the check from `loop()`, outside
  the web handler. Target: at least 3–4 KB free at the lowest point of every TLS session.
- **Stack margin:** measure the lowest free loop stack on the other OTA paths
  (`/ota/check-now`, the automatic check, the install) and trim it if it stays this thin.
- **RAM for constant strings:** the log formats could move to flash (`PSTR`/`printf_P`).
- **Docs:** `OtaConfig::HTTP_TIMEOUT_MS`'s comment and spec 002 research R11 describe the old
  blocking times. A check now makes three TLS connections, normally 3–4 s, and up to about 17 s
  per stalled handshake.
- **Verification:** `/speckit-bug-test slug=ota-update-failure`, together with the release gate
  of spec 005 (T042 step 7).
