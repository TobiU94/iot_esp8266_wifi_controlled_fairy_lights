#include "Esp8266SetupPortal.h"

#include <cstring>

#include <ESP8266WiFi.h>

namespace
{
    constexpr const char *SETUP_NETWORK_NAME = "FairyLight-Setup";
    constexpr int SAVE_CONNECT_TIMEOUT_S = 20; // research R5: blocks <= 22 s

    // Set by WiFiManager's save callback, which takes no context.
    bool g_saveAttempted = false;
}

Esp8266SetupPortal::Esp8266SetupPortal(const IWifiStation &station)
    : _station(station)
{
}

Esp8266SetupPortal::~Esp8266SetupPortal()
{
    forgetBuffers();
}

void Esp8266SetupPortal::open()
{
    if (_open)
    {
        return;
    }
    if (!_configured)
    {
        // Not in the constructor: WiFiManager touches the SDK, which isn't
        // ready while global objects are constructed.
        _manager.setDebugOutput(false); // the supervisor's events are the log
        _manager.setConfigPortalBlocking(false);
        _manager.setConfigPortalTimeout(0); // the supervisor closes it
        _manager.setSaveConnectTimeout(SAVE_CONNECT_TIMEOUT_S);
        // Report failed saves too, and keep the portal open after one:
        // WiFiManager's default would shut it down (research R6).
        _manager.setBreakAfterConfig(true);
        _manager.setDisableConfigPortal(false);
        _manager.setSaveConfigCallback([] { g_saveAttempted = true; });
        rememberSavedNetwork();
        _configured = true;
    }

    _manager.startConfigPortal(SETUP_NETWORK_NAME);
    _open = true;

    // WiFiManager switched the station off (research R1). Switch it back on
    // only if there is a network to find: a lamp never set up keeps its radio
    // on the setup network's channel (research R3, owner decision N4).
    if (_station.hasSavedNetwork())
    {
        WiFi.enableSTA(true);
        WiFi.begin();
    }
}

void Esp8266SetupPortal::close()
{
    if (!_open)
    {
        return;
    }
    _manager.stopConfigPortal();
    _open = false;
}

bool Esp8266SetupPortal::isOpen() const
{
    return _open;
}

bool Esp8266SetupPortal::hasClient() const
{
    return WiFi.softAPgetStationNum() > 0;
}

PortalResult Esp8266SetupPortal::process()
{
    if (!_open)
    {
        return PortalResult::Idle;
    }
    g_saveAttempted = false;
    const bool joined = _manager.process(); // may block <= 22 s after a save
    if (joined)
    {
        return PortalResult::NewNetworkJoined;
    }
    if (g_saveAttempted)
    {
        // WiFiManager wrote the new details to flash before trying them;
        // undo that (research R6).
        restoreSavedNetwork();
        return PortalResult::NewNetworkFailed;
    }
    return PortalResult::Idle;
}

void Esp8266SetupPortal::rememberSavedNetwork()
{
    struct station_config saved;
    if (wifi_station_get_config_default(&saved) && saved.ssid[0] != 0)
    {
        _hadSavedNetwork = true;
        std::memcpy(_savedSsid, saved.ssid, sizeof(saved.ssid));
        _savedSsid[sizeof(saved.ssid)] = '\0';
        std::memcpy(_savedPassword, saved.password, sizeof(saved.password));
        _savedPassword[sizeof(saved.password)] = '\0';
    }
    std::memset(&saved, 0, sizeof(saved));
}

void Esp8266SetupPortal::restoreSavedNetwork()
{
    WiFi.persistent(true);
    if (_hadSavedNetwork)
    {
        // Back to the old network, in flash and as the one being joined.
        WiFi.begin(_savedSsid, _savedPassword);
    }
    else
    {
        // A lamp never set up stays "not set up", so the next power-on again
        // opens the setup network without limit (FR-005, FR-009).
        WiFi.disconnect(true);
    }
    WiFi.persistent(false);
}

void Esp8266SetupPortal::forgetBuffers()
{
    // volatile: keep the compiler from dropping the wipe.
    volatile char *p = _savedPassword;
    for (size_t i = 0; i < sizeof(_savedPassword); ++i)
    {
        p[i] = 0;
    }
    std::memset(_savedSsid, 0, sizeof(_savedSsid));
}
