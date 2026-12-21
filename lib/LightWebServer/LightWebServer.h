#pragma once
#include <ESP8266WebServer.h>
#include "RelayController.h"
#include "OtaUpdater.h"
#include "BuildInfo.h"
#include "WifiSupervisor.h"

class LightWebServer
{
public:
    LightWebServer(RelayController &relay, OtaUpdater &otaUpdater, const BuildInfo &buildInfo,
                   const WifiSupervisor &wifiSupervisor);

    void begin();
    void handleClient();

private:
    void handleRoot();
    void handleNotFound();

    RelayController &_relay;
    OtaUpdater &_otaUpdater;
    const BuildInfo &_buildInfo;
    const WifiSupervisor &_wifiSupervisor;
    ESP8266WebServer _server;

    static constexpr const char *HEADER_MESSAGE =
        "Hello from ESP8266 WiFi Fairy Lights! \n"
        "GET    /               - show this help\n"
        "GET    /on             - turn lights on\n"
        "GET    /off            - turn lights off\n"
        "GET    /ota/version    - show installed firmware version\n"
        "GET    /ota/status     - compare installed and available versions\n"
        "GET    /ota/config     - show configuration of OtaUpdater for remote firmware upgrades\n"
        "POST   /ota/check-now  - manually trigger a check for new firmware version\n"
        "GET    /build/info     - show firmware version, git commit hash and build timestamp\n"
        "GET    /wifi/status    - show Wi-Fi connection history since start";
};