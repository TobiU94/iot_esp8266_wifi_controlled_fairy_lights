#pragma once
#include <ESP8266WebServer.h>
#include "RelayController.h"
#include "OtaUpdater.h"
#include "BuildInfo.h"
#include "WifiSupervisor.h"
#include "LampIdentity.h"

class LightWebServer
{
public:
    // The identity is read in begin(), so it may be filled after construction
    // (src/main.cpp builds it from the MAC in setup()).
    LightWebServer(RelayController &relay, OtaUpdater &otaUpdater, const BuildInfo &buildInfo,
                   const WifiSupervisor &wifiSupervisor, const LampIdentity &identity);

    void begin();
    void handleClient();

private:
    void handleRoot();
    void handleNotFound();

    RelayController &_relay;
    OtaUpdater &_otaUpdater;
    const BuildInfo &_buildInfo;
    const WifiSupervisor &_wifiSupervisor;
    const LampIdentity &_identity;
    ESP8266WebServer _server;
};