#include "Esp8266WifiStation.h"

#include <ESP8266WiFi.h>

void Esp8266WifiStation::begin()
{
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
}

bool Esp8266WifiStation::hasSavedNetwork() const
{
    // The saved (flash) config, not the current one. Its name is checked for
    // being empty, never logged.
    struct station_config saved;
    if (!wifi_station_get_config_default(&saved))
    {
        return false;
    }
    return saved.ssid[0] != 0;
}

void Esp8266WifiStation::tryJoin()
{
    if (WiFi.isConnected())
    {
        return;
    }
    // Without arguments: joins the saved network, writes nothing to flash,
    // switches the station on if the setup network left it off, and returns
    // at once.
    WiFi.begin();
}

bool Esp8266WifiStation::isJoined() const
{
    return WiFi.isConnected();
}
