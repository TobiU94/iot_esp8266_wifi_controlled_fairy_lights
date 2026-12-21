#include "WifiSupervisor.h"

WifiSupervisor::WifiSupervisor(IWifiStation &station,
                               ISetupPortal &portal,
                               IRestartControl &restart,
                               const ILightState &lights,
                               const IClock &clock,
                               WifiTimes times)
    : _station(station),
      _portal(portal),
      _restart(restart),
      _lights(lights),
      _clock(clock),
      _times(times)
{
}

void WifiSupervisor::begin()
{
    _lastSeenMs = _clock.millis();
    _uptimeMs = 0;

    _startedBySelfRestart = _restart.startedBySelfRestart();

    if (_station.hasSavedNetwork() && _startedBySelfRestart)
    {
        // The setup network had its window at power-on; a self-restart only
        // retries the saved network (FR-012, research R7).
        _phase = WifiPhase::Searching;
        kickNow();
    }
    else if (_station.hasSavedNetwork())
    {
        _phase = WifiPhase::FirstAttempt;
        kickNow();
    }
    else
    {
        // Nothing to join: the setup network stays open until details are
        // submitted (FR-005).
        _phase = WifiPhase::SetupOnly;
        _portal.open();
        _pending.type = WifiEventType::SetupOpened;
    }
}

WifiEvent WifiSupervisor::tick()
{
    refreshUptime();

    if (_restartRequested)
    {
        // SelfRestart was logged on the previous tick.
        _restart.restartForWifi(); // doesn't return on the lamp
        return WifiEvent{};
    }

    if (_pending.type != WifiEventType::None)
    {
        const WifiEvent event = _pending;
        _pending = WifiEvent{};
        return event;
    }

    switch (_phase)
    {
    case WifiPhase::FirstAttempt:
        return tickFirstAttempt();
    case WifiPhase::SetupWindow:
        return tickSetupWindow();
    case WifiPhase::SetupOnly:
        return tickSetupOnly();
    case WifiPhase::Searching:
        return tickSearching();
    case WifiPhase::Joined:
        return tickJoined();
    case WifiPhase::Lost:
        return tickLost();
    }
    return WifiEvent{};
}

bool WifiSupervisor::joinedOnce() const
{
    return _joinedOnce;
}

ConnectionRecord WifiSupervisor::record() const
{
    const uint64_t now = uptimeNow();

    ConnectionRecord r;
    r.phase = _phase;
    if (_joinedOnce)
    {
        r.hasFirstJoin = true;
        r.firstJoinAfterSeconds = static_cast<uint32_t>(_firstJoinAt / 1000);
    }
    if (_phase == WifiPhase::Joined)
    {
        r.hasJoinedFor = true;
        r.joinedForSeconds = (now - _joinedAt) / 1000;
    }
    if (_phase == WifiPhase::Lost)
    {
        r.hasOfflineFor = true;
        r.offlineForSeconds = (now - _lostAt) / 1000;
    }
    r.losses = _losses;
    r.hasLastLoss = _hasLastLoss;
    r.lastLossSeconds = _lastLossSeconds;
    r.startedBySelfRestart = _startedBySelfRestart;
    return r;
}

void WifiSupervisor::refreshUptime()
{
    const uint32_t now = _clock.millis();
    _uptimeMs += static_cast<uint32_t>(now - _lastSeenMs); // wrap-safe delta
    _lastSeenMs = now;
}

uint64_t WifiSupervisor::uptimeNow() const
{
    return _uptimeMs + static_cast<uint32_t>(_clock.millis() - _lastSeenMs);
}

void WifiSupervisor::kickIfDue()
{
    if (_uptimeMs - _lastKickAt >= _times.retryIntervalMs)
    {
        kickNow();
    }
}

void WifiSupervisor::kickNow()
{
    _station.tryJoin();
    _lastKickAt = _uptimeMs;
}

WifiEvent WifiSupervisor::tickFirstAttempt()
{
    WifiEvent event;
    if (_station.isJoined())
    {
        enterJoined();
        event.type = WifiEventType::Joined;
    }
    else if (_uptimeMs >= _times.firstAttemptMs)
    {
        _portal.open();
        _phase = WifiPhase::SetupWindow;
        _windowStartAt = _uptimeMs;
        _lastKickAt = _uptimeMs;
        event.type = WifiEventType::SetupOpened;
    }
    return event;
}

WifiEvent WifiSupervisor::tickSetupWindow()
{
    WifiEvent event;
    const PortalResult result = _portal.process();
    // process() may have blocked for seconds trying submitted details: what
    // follows (a restarted window, a join) happens now, not before it.
    refreshUptime();
    if (result == PortalResult::NewNetworkJoined)
    {
        event = closeSetupJoined(SetupCloseReason::NewNetworkJoined);
    }
    else if (result == PortalResult::NewNetworkFailed)
    {
        // The old network is back in place and the setup network still
        // open; give the owner a full window for another try (FR-009).
        _windowStartAt = _uptimeMs;
        event.type = WifiEventType::NewNetworkFailed;
    }
    else if (_station.isJoined())
    {
        event = closeSetupJoined(SetupCloseReason::SavedNetworkBack);
    }
    else if (_uptimeMs - _windowStartAt >= _times.portalWindowMs)
    {
        // A device on the setup network doesn't delay this (FR-008).
        _portal.close();
        _phase = WifiPhase::Searching;
        // Closing the setup network can change the radio's mode; start a
        // join at once rather than one interval later (FR-003).
        kickNow();
        event.type = WifiEventType::SetupClosed;
        event.closeReason = SetupCloseReason::TimedOut;
    }
    else if (!_portal.hasClient())
    {
        // No kick while a device is on the setup network: the station's
        // search can move the radio's channel and drop it (research R3).
        kickIfDue();
    }
    return event;
}

WifiEvent WifiSupervisor::tickSetupOnly()
{
    WifiEvent event;
    const PortalResult result = _portal.process();
    refreshUptime(); // as in tickSetupWindow()
    if (result == PortalResult::NewNetworkJoined)
    {
        event = closeSetupJoined(SetupCloseReason::NewNetworkJoined);
    }
    else if (result == PortalResult::NewNetworkFailed)
    {
        event.type = WifiEventType::NewNetworkFailed;
    }
    return event;
}

WifiEvent WifiSupervisor::tickSearching()
{
    WifiEvent event;
    if (_station.isJoined())
    {
        enterJoined();
        event.type = WifiEventType::Joined;
    }
    else if (selfRestartDue())
    {
        _restartRequested = true;
        event.type = WifiEventType::SelfRestart;
    }
    else
    {
        kickIfDue();
    }
    return event;
}

WifiEvent WifiSupervisor::tickJoined()
{
    WifiEvent event;
    if (!_station.isJoined())
    {
        // Lights and setup network stay as they are (FR-011). The SDK's own
        // reconnect works first; the kicks start one interval later.
        _phase = WifiPhase::Lost;
        ++_losses;
        _lostAt = _uptimeMs;
        _lastKickAt = _uptimeMs;
        event.type = WifiEventType::Lost;
    }
    return event;
}

WifiEvent WifiSupervisor::tickLost()
{
    WifiEvent event;
    if (_station.isJoined())
    {
        const uint32_t outageSeconds = static_cast<uint32_t>((_uptimeMs - _lostAt) / 1000);
        _hasLastLoss = true;
        _lastLossSeconds = outageSeconds;
        enterJoined();
        event.type = WifiEventType::Rejoined;
        event.outageSeconds = outageSeconds;
    }
    else if (selfRestartDue())
    {
        _restartRequested = true;
        event.type = WifiEventType::SelfRestart;
    }
    else
    {
        kickIfDue();
    }
    return event;
}

bool WifiSupervisor::selfRestartDue() const
{
    // Offline since begin() until the first join of a boot, since the loss
    // after it. Only called in Searching and Lost: never while the setup
    // network is open (data-model.md invariants).
    const uint64_t offlineSince = _joinedOnce ? _lostAt : 0;
    return _uptimeMs - offlineSince >= _times.selfRestartMs && !_lights.lightsOn();
}

void WifiSupervisor::enterJoined()
{
    _phase = WifiPhase::Joined;
    _joinedAt = _uptimeMs;
    if (!_joinedOnce)
    {
        _joinedOnce = true;
        _firstJoinAt = _uptimeMs;
    }
}

WifiEvent WifiSupervisor::closeSetupJoined(SetupCloseReason reason)
{
    _portal.close();
    enterJoined();
    _pending.type = WifiEventType::Joined;

    WifiEvent event;
    event.type = WifiEventType::SetupClosed;
    event.closeReason = reason;
    return event;
}
