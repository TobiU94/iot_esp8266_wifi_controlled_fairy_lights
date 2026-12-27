# Bug Fix: OTA download fails with "Wrong HTTP Code"

- **Slug**: ota-update-failure
- **Fixed**: 2026-12-27
- **Assessment**: ./assessment.md
- **Status**: applied (a second, separate cause of failed checks remains; see Deviations and
  Follow-ups)

## Summary

The lamp now follows GitHub's release redirects itself, with a parser that reads each response
head byte by byte and keeps only the status code and the `Location`. GitHub's 4,203-byte
`Content-Security-Policy` header is skipped as it streams by, so it no longer exhausts the heap.
The version check and the install both resolve the final `release-assets.githubusercontent.com`
URL first and hand only that to the existing code (`HTTPClient`, `ESPhttpUpdate`). On the lamp, a
full OTA install from the published release `v0.7.0` succeeded on the first attempt after boot.

## Changes

| File | Change | Notes |
|------|--------|-------|
| `lib/HttpRedirect/HttpRedirectDependencies.h` | added | Contract `IResponseHeadSource` (one GET, head only) and `ResponseHead`. |
| `lib/HttpRedirect/ResponseHeadParser.h/.cpp` | added | Streaming head parser; allocates nothing, writes the `Location` into the caller's buffer; fixed error texts. |
| `lib/HttpRedirect/HttpsUrl.h/.cpp` | added | `parseHttpsUrl` (request target as position in the URL, not a copy), `resolveLocation` (https, `//host`, `/path` only), `hostOf` for logs, `requestTarget`. |
| `lib/HttpRedirect/RedirectFollower.h/.cpp` | added | `resolveFinalUrl`: at most 5 redirects; errors name the status, never the URL. |
| `lib/Esp8266Ota/Esp8266ResponseHeadSource.h/.cpp` | added | Adapter: TLS GET, feeds the parser, stops at a redirect's `Location` or the end of the head; no heap use while the TLS session is open; debug-only heap and connect lines. |
| `lib/Esp8266Ota/Esp8266VersionSource.h/.cpp` | modified | Resolves the final URL first, then downloads `version.txt` from it; the two steps run in separate frames. |
| `lib/Esp8266Ota/Esp8266FirmwareInstaller.h/.cpp` | modified | Same for the install; constructor takes the head timeout; a final status other than 200 fails as `HTTP <code>`. |
| `src/main.cpp` | modified | Passes `OtaConfig::HTTP_TIMEOUT_MS` to the installer. |
| `test/mocks/MockHttpRedirectDependencies.h` | added | `MockResponseHeadSource`, `HeadReturns`, `HeadFails`. |
| `test/test_response_head_parser/` | added test suite | 19 tests. |
| `test/test_https_url/` | added test suite | 13 tests. |
| `test/test_redirect_follower/` | added test suite | 24 tests (10 cases + 14 status codes). |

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
firmware.bin: 2 redirect(s) to release-assets.githubusercontent.com, HTTP 200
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
- `test_redirect_follower` (others): failed requests, missing or unsupported `Location`, the
  redirect limit, `ErrorsNeverContainAUrl`, which codes redirect (301/302/303/307/308).

The first commit (7927704) added the tests against stubs; they failed by assertion before the
implementation (d2028ac). The test for the allocation-free parser failed against the
`std::string` version before it was changed.

## Local Verification

- **Native tests:** `pio test -e native` → 506 of 506 test cases passed in 18 suites (450 before the fix), no `GMOCK WARNING`.
- **Native tests with `-Wall -Wextra`:** `PLATFORMIO_BUILD_FLAGS="-Wall -Wextra" pio test -e native` → 506 of 506, 0 warnings.
- **Firmware build:** `FIRMWARE_VERSION=0.7.0 pio run -e nodemcuv2-release` → passed; flash 542,169 B (51.9 %), static RAM 42,288 B (51.6 %); the only warning is the known one in PubSubClient.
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
  The failures are not this bug's; see Deviations.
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
- **Second cause of failed checks, not this bug:** the TLS handshake with
  `release-assets.githubusercontent.com` sometimes stalls until the TLS client's fixed 15 s
  timeout. Name lookup and TCP were fine, there was no BearSSL error code, and memory was ample
  (largest block up to 29.6 KB). This happened in 2 to 4 of 10 checks, both from the loop and
  from the handler. The handshake with `github.com` never stalled (about 970 ms each). From the
  container, all four addresses of the host answer within 0.14 s. The timeout can't be
  shortened: `WiFiClientSecure::setTimeout()` doesn't reach the context's `_timeout`. The
  updater's existing retry (after 1, 2, 4 … minutes) still lets checks and installs succeed.
- **Flash and RAM:** more than the assessment's estimate:
  - flash +12,412 B against `develop` d3f695f (529,757 B);
  - static RAM +692 B (41,596 B), almost all `.rodata`, the new constant strings, which the
    ESP8266 keeps in RAM; `.bss` grew by 8 B.
- **Error texts:** a failed check or install now reports, for example, `HTTP 404`,
  `connection failed`, `TLS error -1000`, `redirect without Location (HTTP 302)` or
  `too many redirects (5)`, instead of the core's `Wrong HTTP Code`.

## Follow-ups

- **Handshake stall at the final host:** decide whether to investigate it, for example with a
  FRITZ!Box packet capture of a stalled handshake, or to add one immediate retry of a failed
  connection.
- **Stack margin:** measure the lowest free loop stack on the other OTA paths
  (`/ota/check-now`, the automatic check, the install) and trim it if it stays this thin.
- **Fourth connection:** the version download through `HTTPClient` started with as little as
  20 KB in one piece (once 19,992 B, which failed at 20:30 UTC). Reading the small
  `version.txt` body in `Esp8266ResponseHeadSource` would save that connection.
- **RAM for constant strings:** the log formats could move to flash (`PSTR`/`printf_P`).
- **Docs:** `OtaConfig::HTTP_TIMEOUT_MS`'s comment and spec 002 research R11 describe the old
  blocking times. A check now makes three or four TLS connections, normally 3.5–4.5 s, and up
  to about 17 s per stalled handshake.
- **Verification:** `/speckit-bug-test slug=ota-update-failure`, together with the release gate
  of spec 005 (T042 step 7).
