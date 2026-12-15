#include "WifiSupervisor.h"

WifiSupervisor::WifiSupervisor(IWifiStation &station, ISetupPortal &portal, const IClock &clock, WifiTimes times)
    : _station(station),
      _portal(portal),
      _clock(clock),
      _times(times)
{
}

void WifiSupervisor::begin()
{
    _lastSeenMs = _clock.millis();
    _uptimeMs = 0;

    if (_station.hasSavedNetwork())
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
    default:
        return WifiEvent{};
    }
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
    else
    {
        kickIfDue();
    }
    return event;
}

WifiEvent WifiSupervisor::tickJoined()
{
    return WifiEvent{};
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
