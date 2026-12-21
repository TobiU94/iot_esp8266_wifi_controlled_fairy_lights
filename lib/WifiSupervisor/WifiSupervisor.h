#pragma once

#include <cstdint>

#include "IClock.h"
#include "ILightState.h"
#include "WifiDependencies.h"

// Where the lamp stands with its Wi-Fi (specs/004-wifi-reconnect/data-model.md
// "WifiPhase"). The setup network is open only in SetupWindow and SetupOnly,
// which are reachable only before the first join of a boot.
enum class WifiPhase
{
    FirstAttempt, // saved network, trying it at power-on
    SetupWindow,  // first attempt failed; setup network open for a while
    SetupOnly,    // no saved network; setup network open without limit
    Searching,    // not joined yet, setup network closed for this boot
    Joined,       // connected to the home network
    Lost          // was joined in this boot, connection lost
};

enum class WifiEventType
{
    None,
    Joined,
    Lost,
    Rejoined, // outageSeconds says how long the loss lasted
    SetupOpened,
    SetupClosed, // closeReason says why
    NewNetworkFailed,
    SelfRestart // the next tick restarts the lamp (FR-012)
};

enum class SetupCloseReason
{
    None,
    TimedOut,
    SavedNetworkBack,
    NewNetworkJoined
};

// One thing to log, returned by tick() (data-model.md "WifiEvent"). When the
// setup network closes because the lamp joined, tick() returns SetupClosed
// and the next tick returns Joined.
struct WifiEvent
{
    WifiEventType type = WifiEventType::None;
    uint32_t outageSeconds = 0;
    SetupCloseReason closeReason = SetupCloseReason::None;
};

// The connection history of this boot (data-model.md "ConnectionRecord").
// Each "or none" field is a has… flag plus the value.
struct ConnectionRecord
{
    WifiPhase phase = WifiPhase::FirstAttempt;
    bool hasFirstJoin = false;
    uint32_t firstJoinAfterSeconds = 0;
    bool hasJoinedFor = false;
    uint64_t joinedForSeconds = 0;
    bool hasOfflineFor = false;
    uint64_t offlineForSeconds = 0;
    uint32_t losses = 0;
    bool hasLastLoss = false;
    uint32_t lastLossSeconds = 0;
    bool startedBySelfRestart = false;
};

// The four times of data-model.md "Times", from include/wifi_config.h.
struct WifiTimes
{
    uint32_t firstAttemptMs;
    uint32_t retryIntervalMs;
    uint32_t portalWindowMs;
    uint32_t selfRestartMs;
};

// Decides when to join, when the setup network opens and closes, when to
// restart as a last resort, and keeps the connection record (spec 004). Holds
// references it does not own. Only reads the lights: it can't switch them
// (FR-011).
class WifiSupervisor
{
public:
    WifiSupervisor(IWifiStation &station,
                   ISetupPortal &portal,
                   IRestartControl &restart,
                   const ILightState &lights,
                   const IClock &clock,
                   WifiTimes times);

    // Chooses the start phase. Call once, at boot.
    void begin();

    // Advances the state machine; call on every loop() pass. Returns the event
    // to log, or None. Never blocks, apart from ISetupPortal::process().
    WifiEvent tick();

    // The first join of this boot happened.
    bool joinedOnce() const;

    // Snapshot of the connection history; a pure read (FR-017).
    ConnectionRecord record() const;

private:
    // Adds the time since the last call to the 64-bit uptime (wrap-safe).
    void refreshUptime();
    // The uptime as of now, without changing anything (for record()).
    uint64_t uptimeNow() const;
    // Calls tryJoin() if RETRY_INTERVAL_MS passed since the last call.
    void kickIfDue();
    void kickNow();

    WifiEvent tickFirstAttempt();
    WifiEvent tickSetupWindow();
    WifiEvent tickSetupOnly();
    WifiEvent tickSearching();
    WifiEvent tickJoined();
    WifiEvent tickLost();

    // Offline without a break for SELF_RESTART_MS, lights off (FR-012).
    bool selfRestartDue() const;

    // Enters Joined; the first join of a boot also sets firstJoinAt.
    void enterJoined();
    // Closes the setup network because the lamp joined: SetupClosed now,
    // Joined on the next tick (data-model.md "WifiEvent").
    WifiEvent closeSetupJoined(SetupCloseReason reason);

    IWifiStation &_station;
    ISetupPortal &_portal;
    IRestartControl &_restart;
    const ILightState &_lights;
    const IClock &_clock;
    const WifiTimes _times;

    WifiPhase _phase = WifiPhase::FirstAttempt;
    bool _startedBySelfRestart = false;
    // SelfRestart was returned; the next tick restarts.
    bool _restartRequested = false;

    // An event held back for the next tick, which then does nothing else:
    // one event per tick.
    WifiEvent _pending;

    // Uptime since begin(), in ms, as in OtaUpdater; all "…At" values below
    // are points on it.
    uint64_t _uptimeMs = 0;
    uint32_t _lastSeenMs = 0;

    uint64_t _lastKickAt = 0;
    uint64_t _windowStartAt = 0;

    bool _joinedOnce = false;
    uint64_t _firstJoinAt = 0;
    uint64_t _joinedAt = 0;

    uint32_t _losses = 0;
    uint64_t _lostAt = 0;
    bool _hasLastLoss = false;
    uint32_t _lastLossSeconds = 0;
};
