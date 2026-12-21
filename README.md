## 🏷️ Versioning & Release Conventions

This project follows **[Semantic Versioning (SemVer 2.0.0)](https://semver.org/)** for all firmware releases. Version numbers are automatically calculated and tagged during the CI/CD pipeline based on commit messages merged into `main`.

---

### Why Use Semantic Versioning?

1. **Predictable Updates:** Clearly communicates the impact of new firmware builds (whether a release is safe for background OTA updates or contains breaking API/hardware changes).
2. **Automated Releases:** Eliminates manual tagging and release creation. Merging code into `main` automatically triggers a version bump, generates release notes, and attaches compiled binaries.
3. **Reliable OTA Alignment:** Ensures the ESP8266 board can cleanly compare its running firmware version (`0.1.0`) against the update server (`version.txt`) without string mismatches or prefix issues.

---

### Understanding SemVer Structure (`MAJOR.MINOR.PATCH`)

Given a version number **`X.Y.Z`** (e.g., `v1.2.4`):

* **MAJOR (`X`)**: Incremented for **breaking changes** or incompatible architecture/API shifts (e.g., changes to internal flash structures, network protocols, or pinouts that break backwards compatibility).
* **MINOR (`Y`)**: Incremented for **new features** added in a backwards-compatible manner (e.g., adding a new LED animation mode or a new HTTP endpoint).
* **PATCH (`Z`)**: Incremented for **backwards-compatible bug fixes** and performance tweaks (e.g., fixing a WiFi reconnection loop or memory leak).

---

### How to Control Version Bumps via Commit Messages

Our automated pipeline uses `mathieudutour/github-tag-action` to parse pull requests and commit messages when merging to `main`. 

By default, any PR merged to `main` without special tags will trigger a **`PATCH`** bump. To trigger a **`MINOR`** or **`MAJOR`** bump, include the corresponding hashtag anywhere in your commit message or PR title:

| Version Bump | Commit Keyword / Tag | Example Commit Message | Next Version (from `0.1.0`) |
| :--- | :--- | :--- | :--- |
| **PATCH** *(Default)* | *(None or `#patch`)* | `fix: resolve softAP timeout issue` | `0.1.1` |
| **MINOR** | `#minor` | `feat: add support for MQTT telemetry #minor` | `0.2.0` |
| **MAJOR** | `#major` | `refactor!: rewrite REST API structure #major` | `1.0.0` |

> 💡 **Tip:** When creating a Pull Request from `develop` into `main`, add the hashtag (`#minor` or `#major`) directly to the **PR Title** or the final **Squash & Merge commit description**.

---

### Branch & Versioning Flow

* **Feature Branches (`feature/*`):** Once a pull request is open (a draft is enough), continuous integration tests the branch and builds binaries whose version carries the short commit hash and a `-dev.<run_number>` suffix (e.g., `0.1.1-1a1c5e7-dev.42`) for testing. Pushes to `develop` get the same form. No official release is created.
* **Development Branch (`develop`):** Consolidates features and tests integration before tagging.
* **Main Branch (`main`):** Official releases only. Merges to `main` auto-generate the official Git Tag (e.g., `v0.1.1`), `version.txt`, and GitHub Release assets. The version is calculated once and used for the firmware, the tag and `version.txt`; CI checks that all three match before it publishes (`scripts/check-release-version.sh`). Releases run one after another.

---

### How a Lamp Decides to Install an Update

A lamp checks for an update right after every start, then every 24 hours. If a check can't reach the server, the lamp retries after 1 minute, then 2, 4, 8 … minutes, never waiting longer than 24 hours; the first check that reaches the server returns it to every 24 hours. So a lamp that is only on for an evening still checks, and a short internet outage costs minutes, not a day. `POST /ota/check-now` checks at once; it doesn't move the next automatic check.

An install restarts the lamp, and the lights are off after every start. So an automatic check doesn't install while the lights are on: the update **waits**, and the lamp installs it as soon as the lights are switched off (`/off`). If the lights are still on at the next automatic check and that check finds an update again, the lamp installs anyway, so an update is never held back for more than one check interval. A check that finds no update, or invalid information, drops the waiting update; a check that can't reach the server keeps it. `POST /ota/check-now` installs at once, lights on or off.

Every check reads `version.txt` from the latest GitHub release:

* `version.txt` must be a plain release version `MAJOR.MINOR.PATCH` (e.g. `0.2.3`). Anything else is **invalid** and never installed: an empty file, a `v` prefix, a pre-release (`-dev.42`, `-rc.1`), build metadata (`+abc`), leading zeros, or more than 32 characters.
* A lamp running a release installs only a **strictly newer** release, compared numerically (`1.10.0` is newer than `1.9.0`). It never downgrades.
* A lamp running something that is not a release (a debug build, a local build without a version, or a `-dev.<run_number>` build flashed by hand) installs the current release, even if its number is lower.

`GET /ota/status` shows the result of that rule without installing anything. It always answers with the same JSON fields; the status code tells whether `version.txt` could be read just now:

| Situation | Response |
| :--- | :--- |
| `version.txt` unreachable | HTTP 503, `{"current": "0.2.2", "available": null, "availableValid": false, "updateAvailable": false, "lastCheck": {...}, "lastInstall": {...}, "nextCheckInSeconds": 60, "waitingUpdate": null}` |
| `version.txt` invalid | HTTP 200, `{"current": "0.2.2", "available": null, "availableValid": false, "updateAvailable": false, "lastCheck": {...}, "lastInstall": {...}, "nextCheckInSeconds": 86395, "waitingUpdate": null}` |
| `version.txt` valid | HTTP 200, e.g. `{"current": "0.2.2", "available": "0.2.3", "availableValid": true, "updateAvailable": true, "lastCheck": {...}, "lastInstall": {...}, "nextCheckInSeconds": 86395, "waitingUpdate": {"version": "0.2.3"}}` |

`lastCheck` and `lastInstall` are kept in RAM since the lamp started and are not read live, so they show up in the 503 response too. Looking at the status is not a check: it never changes them.

`lastCheck` reports how the last check ended, automatic or `POST /ota/check-now`, e.g. `{"result": "fetchFailed", "error": "connection refused", "consecutiveFailures": 3, "agoSeconds": 95, "at": "2026-12-14T07:41:03Z"}`:

| `lastCheck.result` | Meaning |
| :--- | :--- |
| `none` | No check since the lamp started. |
| `fetchFailed` | `version.txt` couldn't be read (no internet, server unreachable, HTTP error). `error` holds the reason from the HTTP client, e.g. `connection refused` or `HTTP 404` (at most 64 characters, cleaned like the install error below). |
| `invalidVersion` | `version.txt` was read but isn't a plain release version. |
| `upToDate` | `version.txt` is valid but not an update for the running firmware. |
| `updateFound` | An update was found; what the install did is in `lastInstall`. |

`error` is `null` unless `result` is `fetchFailed`. `consecutiveFailures` counts the `fetchFailed` checks in a row and goes back to 0 with any other result. `agoSeconds` is the time since the check in whole seconds, `null` before the first check. `at` is the UTC time of the check (`YYYY-MM-DDTHH:MM:SSZ`) once the lamp knows the real time, and `null` before that or before the first check. Checks from before the time arrived get their `at` too, counted back from their age. The lamp accepts a real time only if it isn't earlier than its build time (2026-12-13 for builds without a machine-readable build time).

`lastInstall` reports the last install attempt, e.g. `{"result": "failed", "error": "File Not Found (404)", "agoSeconds": 42, "at": "2026-12-14T07:41:56Z"}`:

| `lastInstall.result` | Meaning |
| :--- | :--- |
| `none` | No install attempted since the lamp started. |
| `failed` | The last attempt failed; the lamp keeps running its firmware and tries again at the next check. `error` holds the reason from the ESP8266 update library (at most 64 characters; characters that aren't printable ASCII, `"` and `\` are shown as `?`). |
| `noUpdate` | The server answered "not modified" (HTTP 304). |
| `succeeded` | The install finished. Normally never seen: the lamp restarts right after a successful install, which resets `lastInstall` to `none`. |

`error` is `null` unless `result` is `failed`; `agoSeconds` and `at` work as in `lastCheck`. A check that installs nothing (no newer version, invalid or unreachable `version.txt`) leaves `lastInstall` unchanged; only the next install attempt replaces it.

`nextCheckInSeconds` is the time until the next automatic check, in whole seconds: up to 86400 after a check that reached the server, the retry wait (60, 120, 240 …) after one that didn't, and `0` when the check is due now or the lamp has just started.

`waitingUpdate` is `{"version": "0.2.3"}` while an update found by an automatic check waits for the lights to be switched off, otherwise `null`. The version is the one the check found; the install downloads the newest published release at that moment, which can be later.

Known limitations of installs and the lights:

* **`/off` can start an install.** With an update waiting, switching the lights off starts the download, and the lamp restarts within about half a minute; it doesn't answer during that time.
* **The lights stay off after an update restart.** This happens at the fallback install at the next automatic check, when `POST /ota/check-now` finds an update while the lights are on, and when the lights are switched on during an install that has already started. They stay off until switched on again.

The lamp gets the real time over NTP: after connecting to Wi-Fi it sends UDP requests (port 123) to `pool.ntp.org` and `time.google.com`, and it may also use an NTP server the router announces (a FRITZ!Box does). The time is only used for `at`; checks and retries run on the lamp's own clock, so a lamp without NTP works the same, just with `at: null`.

The endpoint is unauthenticated, like all endpoints of the lamp: anyone on the network can see the running and the published version, the check and install results with their reasons and ages, the failure count, the time until the next check, and a waiting update. None of it is secret.

---

### Wi-Fi and the Lights at Power-On

The lamp joins its home Wi-Fi with details entered once through its own setup network, `FairyLight-Setup` (WiFiManager). The lights are off from power-on until a command switches them on, also while the lamp waits for Wi-Fi.

How the lamp finds its way back onto Wi-Fi (spec 004):

* **At power-on** it tries its saved network for 30 s. If that fails, the setup network `FairyLight-Setup` opens for **5 minutes**, once per power-on, while the lamp keeps trying the saved network. It closes as soon as the saved network is back, when new details have joined, or after the 5 minutes, also with a phone connected. Submitting details that don't work keeps the old network and gives another 5 minutes.
* **With no saved network** (a new lamp) the setup network stays open until details are entered.
* **Afterwards** the lamp retries its saved network every 30 s, without limit, however late the router comes back.
* **When the connection drops** while the lamp runs, the lights stay as they are and the setup network does not open. The lamp retries every 30 s and is back within about 2 minutes of the router.
* **As a last resort**, after 1 hour offline without a break (counted from power-on until the first connection, then from each loss) the lamp restarts itself, but only with the lights off, so the lights never go off by surprise. After such a restart the setup network stays closed; the lamp only retries its saved network and restarts again after each further hour offline. The serial log shows `started by self-restart: yes/no` at every start. A lamp that lost Wi-Fi with the lights on never restarts itself; if its connection gets stuck, unplug it.
* **To enter a different network**, unplug the lamp and plug it in again while the saved network is out of reach (or turned off): the setup network then opens for 5 minutes.
* The serial log (115200 baud) shows the chip's reset reason at every start (`reset reason: Power On`, `External System`, `Software/System restart`…) and every change: `Joined`, `Lost`, `Rejoined` with the outage length, `SetupOpened`, `SetupClosed` with its reason, `NewNetworkFailed` (submitted details didn't join), and `SelfRestart`. It never shows the password.

`GET /wifi/status` shows the connection history since start, for example after a night with router trouble:

```json
{
  "firstJoinAfterSeconds": 42,
  "joinedForSeconds": 3600,
  "losses": 2,
  "lastLossSeconds": 300,
  "startedBySelfRestart": false
}
```

`lastLossSeconds` is the length of the last loss, or `null` if there was none since start. Like every endpoint it is unauthenticated and reachable only from the home network once the lamp is on it. It is read-only and contains no network name, address or password.

Verified on a lamp (2026-12-16 and 2026-12-21, one lamp, firmware flashed over USB): the power-on paths, the setup network (no saved network, failed details, a connected phone), losses while running with the lights on, an update check while offline, `/wifi/status`, and the self-restart after 1 hour offline (with the lights off, twice in a row; never in 2 hours with the lights on). See `specs/004-wifi-reconnect/tasks.md` (T033–T036, T045, T052).

Known limitations (current behavior):

* **The setup network is open.** `FairyLight-Setup` has no password. Anyone in radio range who joins it while it is open can enter a different network for the lamp and so take control of its lights. It is open only for 5 minutes after a power-on in which the saved network can't be reached, or for as long as no network is saved.
* **Submitting details pauses the setup pages** for up to about 22 s while the lamp tries them.
* **The relay pin before the firmware starts.** Between power-on and the start of the firmware (roughly 100–300 ms) the level of the relay pin (D1) is set by the hardware, not the firmware. Whether the relay clicks in that moment depends on the relay module.

---

### Home Assistant Broker Settings

The lamp will be controllable from Home Assistant over MQTT (spec 003, `specs/003-home-assistant-integration/`). This firmware has the first part: the page where the broker details are entered. **It doesn't connect to a broker yet**; the link itself comes in a later release, and the page says so.

`GET /ha/settings` shows a form, `POST /ha/settings` saves it:

* **Broker address**: the IP address of the broker (for example the Home Assistant machine running the Mosquitto add-on) or a host name the router resolves. Names ending in `.local` are refused, because the lamp can't resolve them; use the IP address and give the broker a fixed address in the router. An **empty address switches the HA link off**; port, user and password are kept, so switching it on again only needs the address.
* **Port**: 1–65535, 1883 by default.
* **User and password** for the broker; both may be empty (no login). The password is never shown: the field is always empty, and leaving it empty keeps the stored password. If you change the user, enter the new user's password too, or the save is refused.
* Address and user take up to 63 characters, the password up to 127. A form that breaks a rule is refused with the reason, and nothing changes.

The settings are stored in a flash sector of their own (with a checksum) and survive restarts and firmware updates. If that record is damaged, the lamp treats the settings as invalid; saving the form again replaces it.

Known limitations:

* **The page has no login**, like every endpoint of the lamp: anyone on the home network can read the address and user, and change the settings. It never shows the password.
* **The broker connection will be unencrypted** (plain MQTT on the home network), so the broker password travels in the clear on the home network.
* **Wear limits:** a save that changes nothing writes nothing, at most one save every 10 s is accepted, and at most 20 writes per power-on; after that the page asks for a restart. They stop a web page or script on the network from wearing out the flash sector by saving in a loop.
* A save blocks the lamp for the flash write, tens of milliseconds.
