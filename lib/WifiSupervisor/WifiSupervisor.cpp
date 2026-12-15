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
}

WifiEvent WifiSupervisor::tick()
{
    return WifiEvent{};
}

bool WifiSupervisor::joinedOnce() const
{
    return false;
}

ConnectionRecord WifiSupervisor::record() const
{
    return ConnectionRecord{};
}
