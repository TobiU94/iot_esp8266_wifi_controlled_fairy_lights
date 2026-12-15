# Data Model: Reliable, Observable Update Checks

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md) | **Research**: [research.md](research.md)

All state lives in RAM in the core class `OtaUpdater` and is lost at every restart (spec
FR-019, owner decision Q3). Times are stored as internal clock values (`IClock::millis()`,
milliseconds since start, wrapping at 2^32) and converted when the status is built
(research R4).

## Entities

### CheckRecord (new)

The last update check since start, automatic or manual (spec FR-001 to FR-004).

| Field | Type | Rules |
|---|---|---|
| `result` | enum `CheckResult`: `None`, `FetchFailed`, `InvalidVersion`, `UpToDate`, `UpdateFound` | `None` until the first check completes. Mapping from a check: fetch failed → `FetchFailed`; `version.txt` not a plain release → `InvalidVersion`; valid but not an update (`isUpdate()` false) → `UpToDate`; update → `UpdateFound` (also when the install is then postponed or fails). |
| `error` | string, ≤ 64 chars | Only for `FetchFailed`, from the version source; sanitized like install errors (printable ASCII, `"` and `\` → `?`). Empty otherwise. |
| `consecutiveFailures` | `uint32_t` | +1 for every `FetchFailed` (manual or automatic); reset to 0 by any other result. |
| `atMs` | `uint32_t` | Internal clock when the check completed. Meaningless while `result == None`. |

### InstallRecord (exists since `v0.4.0`, extended)

| Field | Type | Rules |
|---|---|---|
| `result` | enum `LastInstallResult`: `None`, `Failed`, `NoUpdate`, `Succeeded` | Unchanged. |
| `error` | string, ≤ 64 chars | Unchanged. |
| `atMs` | `uint32_t` | **New.** Internal clock when the install attempt returned. Meaningless while `result == None`. |

### Schedule (extended from `_lastCheckMs`)

| Field | Type | Rules |
|---|---|---|
| `firstCheckDone` | bool | False after start; the first `tick()` runs a check immediately (research R1). |
| `lastAutoCheckMs` | `uint32_t` | Internal clock when the last *automatic* check started. Manual checks don't change it (FR-015). |
| `waitMs` | `uint32_t` | Wait after `lastAutoCheckMs`. Set when an automatic check completes: `FetchFailed` → `min(RETRY_BASE << (n−1), CHECK_INTERVAL)` with `n = consecutiveFailures`; anything else → `CHECK_INTERVAL` (research R2). |
| *derived* `nextCheckInMs` | | `waitMs − (now − lastAutoCheckMs)` (wrap-safe), 0 if due, 0 before the first check. |

Due rule: `!firstCheckDone || (now − lastAutoCheckMs) >= waitMs`. Gap between automatic
checks ≤ `CHECK_INTERVAL` by construction (FR-017).

### WaitingUpdate (new)

An update found by an automatic check while the lights were on (spec FR-021 to FR-026).

| Field | Type | Rules |
|---|---|---|
| `waiting` | bool | Set by an automatic `UpdateFound` while `lightsOn()` and no update is waiting yet. Cleared when an install starts (any trigger), or when a later check finds no update (`UpToDate`, `InvalidVersion`). Kept on `FetchFailed`. |
| `version` | string, ≤ 32 chars | The release version found (`ReleaseVersion::MAX_LENGTH`). |

An update only waits after one automatic check postponed it, so "waiting" alone decides the
fallback: the next automatic `UpdateFound` installs even with the lights on (FR-023).

### TimeReference (derived, not stored)

| Input | Source | Rules |
|---|---|---|
| `nowMs` | `IClock::millis()` | Always available. |
| `utcNow` | `IWallClock::utcNow()` | Known only if the platform has a time and it is ≥ the plausibility floor (research R5). |
| *derived* `agoSeconds(eventMs)` | `(uptimeMs − eventMs) / 1000` | See "Event times" below. |
| *derived* `atUtc(eventMs)` | `utcNow − agoSeconds` | Only if `utcNow` is known; formatted as `YYYY-MM-DDTHH:MM:SSZ`. |

**Event times:** `IClock::millis()` wraps after 2^32 ms (≈ 49.7 days), and an install record
can be older than that (no further install). The core therefore keeps a 64-bit uptime,
extended in every `tick()` and status call by the wrap-safe delta
`uint32_t(now − lastSeenMs)`, and stores the `atMs` fields of `CheckRecord` and
`InstallRecord` as 64-bit uptime values. `tick()` runs on every `loop()` pass, so no delta
can exceed 2^32 ms. The schedule keeps 32-bit wrap-safe arithmetic, because its waits are
≤ 24 h.

## State transitions

### Check outcome and schedule (automatic check)

```text
tick(): due? ──no──> (if waiting && !lightsOn → install)          [FR-022]
          │
         yes
          ▼
   fetch version.txt
     ├─ failed ───────> CheckRecord=FetchFailed(error), failures+1,
     │                   waitMs = min(base<<(n-1), interval)          [FR-013]
     ├─ invalid ──────> CheckRecord=InvalidVersion, failures=0,
     │                   waiting cleared, waitMs = interval            [FR-014]
     ├─ not newer ────> CheckRecord=UpToDate, failures=0,
     │                   waiting cleared, waitMs = interval            [FR-012]
     └─ newer ────────> CheckRecord=UpdateFound, failures=0, waitMs = interval
                          ├─ lights off ──────────────> install        [FR-025]
                          ├─ lights on, nothing waiting ─> waiting=version          [FR-021]
                          └─ lights on, update waiting ──> install (fallback)       [FR-023]
```

### Manual check

Same fetch and `CheckRecord` update; a newer release is installed at once regardless of the
lights (FR-025); `lastAutoCheckMs` and `waitMs` unchanged (FR-015).

### Install (any trigger)

`InstallRecord` = result, error, `atMs`; `waiting` cleared. A successful install restarts the
lamp, which resets everything (FR-019).
