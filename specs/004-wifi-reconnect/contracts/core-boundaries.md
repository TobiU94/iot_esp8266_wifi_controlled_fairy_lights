# Contract: Core Boundaries for Wi-Fi

**Feature**: [../spec.md](../spec.md) | **Plan**: [../plan.md](../plan.md)

Plain C++ interfaces, no Arduino headers (constitution Principle I). Mocks in `test/mocks/`
are used as `StrictMock` and must honor these semantics (Principle IX, Liskov). Method
names are indicative; the PR that adds a contract fixes them.

## IClock (moved, `lib/Hal/IClock.h`)

Unchanged contract, moved out of `OtaDependencies.h` (research R11).

## ILightState (existing, `lib/Hal/ILightState.h`)

Unchanged. `WifiSupervisor` uses it read-only for the self-restart rule (FR-012).

## IWifiStation (new)

The lamp's connection to its saved home network.

| Operation | Semantics |
|---|---|
| `bool hasSavedNetwork() const` | A home network is saved on the lamp. Never exposes its name or password. |
| `void tryJoin()` | Start (or restart) joining the saved network. **Returns at once**; the result shows in `isJoined()` later. Writes nothing to flash. Calling it while joined has no effect. |
| `bool isJoined() const` | Connected and has an address. |

Not in the contract until needed: switching the station off. It is only added if the
research R3 fallback becomes necessary (task T035), as an adapter-internal change first.

Failure semantics: a router that is off, out of range, or a wrong password all show as
`isJoined() == false`; the contract offers no reason (spec Failure states).

## ISetupPortal (new)

The lamp's own setup network.

| Operation | Semantics |
|---|---|
| `void open()` | Opens the setup network `FairyLight-Setup`. Returns at once. Keeps the station on if a network is saved; leaves it off otherwise (research R1, R3). |
| `void close()` | Closes it. Idempotent. |
| `bool isOpen() const` | |
| `bool hasClient() const` | At least one device is connected to the setup network. Used only to pause retry kicks (research R3); never extends the window (FR-008). |
| `PortalResult process()` | Serves the setup pages; call every tick while open. Returns `Idle`, `NewNetworkJoined` (details saved, station joined) or `NewNetworkFailed` (previously saved details restored, or, on a lamp never set up, the failed details erased; research R6; the setup network **stays open**, research R6 `setDisableConfigPortal(false)`). **May block up to 22 s** while a submitted network is tried (research R5); never blocks otherwise. |

## IRestartControl (new)

| Operation | Semantics |
|---|---|
| `bool startedBySelfRestart() const` | This boot follows `restartForWifi()`; false after power-on, OTA restart or any other reset (research R7). |
| `void restartForWifi()` | Marks the reason and restarts. Does not return. |

## WifiSupervisor (core, `lib/WifiSupervisor/`)

| Operation | Semantics |
|---|---|
| constructor | Takes `IWifiStation&`, `ISetupPortal&`, `const IClock&` and a `WifiTimes` struct (the four times) from PR 2; `IRestartControl&` and `const ILightState&` join in PR 4, when the self-restart rule needs them. Owns nothing. |
| `void begin()` | Chooses the start phase (data model transitions). |
| `WifiEvent tick()` | Advances the state machine; never blocks apart from `ISetupPortal::process()` (bounded above). Returns `None` or the event to log; a close caused by a join returns `SetupClosed` first and `Joined` on the next tick (data model). |
| `bool joinedOnce() const` | The first join of this boot happened (main starts the web server and mDNS then). |
| `ConnectionRecord record() const` | Snapshot for `/wifi/status`; pure read. |
