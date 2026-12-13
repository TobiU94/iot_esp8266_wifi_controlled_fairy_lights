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

Every check reads `version.txt` from the latest GitHub release:

* `version.txt` must be a plain release version `MAJOR.MINOR.PATCH` (e.g. `0.2.3`). Anything else is **invalid** and never installed: an empty file, a `v` prefix, a pre-release (`-dev.42`, `-rc.1`), build metadata (`+abc`), leading zeros, or more than 32 characters.
* A lamp running a release installs only a **strictly newer** release, compared numerically (`1.10.0` is newer than `1.9.0`). It never downgrades.
* A lamp running something that is not a release (a debug build, a local build without a version, or a `-dev.<run_number>` build flashed by hand) installs the current release, even if its number is lower.

`GET /ota/status` shows the result of that rule without installing anything. It always answers with the same JSON fields; the status code tells whether `version.txt` could be read just now:

| Situation | Response |
| :--- | :--- |
| `version.txt` unreachable | HTTP 503, `{"current": "0.2.2", "available": null, "availableValid": false, "updateAvailable": false, "lastCheck": {...}, "lastInstall": {...}, "nextCheckInSeconds": 60}` |
| `version.txt` invalid | HTTP 200, `{"current": "0.2.2", "available": null, "availableValid": false, "updateAvailable": false, "lastCheck": {...}, "lastInstall": {...}, "nextCheckInSeconds": 86395}` |
| `version.txt` valid | HTTP 200, e.g. `{"current": "0.2.2", "available": "0.2.3", "availableValid": true, "updateAvailable": true, "lastCheck": {...}, "lastInstall": {...}, "nextCheckInSeconds": 86395}` |

`lastCheck` and `lastInstall` are kept in RAM since the lamp started and are not read live, so they show up in the 503 response too. Looking at the status is not a check: it never changes them.

`lastCheck` reports how the last check ended, automatic or `POST /ota/check-now`, e.g. `{"result": "fetchFailed", "error": "connection refused", "consecutiveFailures": 3, "agoSeconds": 95, "at": null}`:

| `lastCheck.result` | Meaning |
| :--- | :--- |
| `none` | No check since the lamp started. |
| `fetchFailed` | `version.txt` couldn't be read (no internet, server unreachable, HTTP error). `error` holds the reason from the HTTP client, e.g. `connection refused` or `HTTP 404` (at most 64 characters, cleaned like the install error below). |
| `invalidVersion` | `version.txt` was read but isn't a plain release version. |
| `upToDate` | `version.txt` is valid but not an update for the running firmware. |
| `updateFound` | An update was found; what the install did is in `lastInstall`. |

`error` is `null` unless `result` is `fetchFailed`. `consecutiveFailures` counts the `fetchFailed` checks in a row and goes back to 0 with any other result. `agoSeconds` is the time since the check in whole seconds, `null` before the first check. `at` is always `null` for now; it will hold the real time of the check once the lamp knows it.

`lastInstall` reports the last install attempt, e.g. `{"result": "failed", "error": "File Not Found (404)", "agoSeconds": 42, "at": null}`:

| `lastInstall.result` | Meaning |
| :--- | :--- |
| `none` | No install attempted since the lamp started. |
| `failed` | The last attempt failed; the lamp keeps running its firmware and tries again at the next check. `error` holds the reason from the ESP8266 update library (at most 64 characters; characters that aren't printable ASCII, `"` and `\` are shown as `?`). |
| `noUpdate` | The server answered "not modified" (HTTP 304). |
| `succeeded` | The install finished. Normally never seen: the lamp restarts right after a successful install, which resets `lastInstall` to `none`. |

`error` is `null` unless `result` is `failed`; `agoSeconds` and `at` work as in `lastCheck`. A check that installs nothing (no newer version, invalid or unreachable `version.txt`) leaves `lastInstall` unchanged; only the next install attempt replaces it.

`nextCheckInSeconds` is the time until the next automatic check, in whole seconds: up to 86400 after a check that reached the server, the retry wait (60, 120, 240 …) after one that didn't, and `0` when the check is due now or the lamp has just started.

The endpoint is unauthenticated, like all endpoints of the lamp: anyone on the network can see the running and the published version, the check and install results with their reasons and ages, and the failure count. None of it is secret.
