#pragma once
#include <ESP8266WebServer.h>
#include "RelayController.h"
#include "OtaUpdater.h"
#include "BuildInfo.h"
#include "WifiSupervisor.h"
#include "LampIdentity.h"
#include "BrokerSettingsService.h"
#include "HaLink.h"

class LightWebServer
{
public:
    // The identity is read in begin(), so it may be filled after construction
    // (src/main.cpp builds it from the MAC in setup()).
    LightWebServer(RelayController &relay, OtaUpdater &otaUpdater, const BuildInfo &buildInfo,
                   const WifiSupervisor &wifiSupervisor, const LampIdentity &identity,
                   BrokerSettingsService &brokerSettings, const HaLink &haLink);

    void begin();
    void handleClient();

private:
    void handleRoot();
    void handleNotFound();
    void handleSettingsPost();
    // `linkLine` overrides the link's current state, for a save the link
    // applies only on its next tick.
    void sendSettingsPage(int status, const SettingsView &view, const char *message,
                          const char *linkLine = nullptr);

    RelayController &_relay;
    OtaUpdater &_otaUpdater;
    const BuildInfo &_buildInfo;
    const WifiSupervisor &_wifiSupervisor;
    const LampIdentity &_identity;
    BrokerSettingsService &_brokerSettings;
    const HaLink &_haLink;
    ESP8266WebServer _server;
};