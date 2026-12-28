#include <Arduino.h>
#include <cstring>
#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include "RelayController.h"
#include "LightWebServer.h"
#include "Esp8266Hal.h"
#include "OtaUpdater.h"
#include "ota_config.h"
#include "wifi_config.h"
#include "BuildInfo.h"
#include "WifiSupervisor.h"
#include "LampIdentity.h"
#include "BrokerSettingsService.h"
#include "HaLink.h"
#include "ha_config.h"

#include "Esp8266VersionSource.h"
#include "Esp8266FirmwareInstaller.h"
#include "Esp8266Clock.h"
#include "Esp8266WallClock.h"
#include "Esp8266WifiStation.h"
#include "Esp8266SetupPortal.h"
#include "Esp8266RestartControl.h"
#include "Esp8266SettingsStorage.h"
#include "Esp8266BrokerClient.h"

MDNSResponder mdns;

BuildInfo buildInfo;
Esp8266VersionSource versionSource(OtaConfig::VERSION_URL, OtaConfig::HTTP_TIMEOUT_MS);
Esp8266FirmwareInstaller firmwareInstaller(OtaConfig::HTTP_TIMEOUT_MS);
Esp8266Clock systemClock; //  cannot use "clock"; Arduino.h has it's implementation, otherwise we encounter some name conflict
Esp8266WallClock wallClock; // real time from NTP, for the times in /ota/status

Esp8266Hal hal;
RelayController relay(hal, D1);

// Who the lamp is to Home Assistant; built from the MAC in setup()
// (specs/003-home-assistant-integration research R6).
LampIdentity lampIdentity{};

// The Home Assistant broker settings, stored in flash and entered on
// /ha/settings (specs/003-home-assistant-integration FR-019, research R7).
Esp8266SettingsStorage settingsStorage;
BrokerSettingsService brokerSettings(settingsStorage, systemClock);

// The Home Assistant link (specs/003-home-assistant-integration): HaLink
// decides, the broker client carries it out. It switches the relay only on a
// command from HA (FR-012), and is told before each firmware install so HA
// shows the lamp unavailable at once (FR-016a).
Esp8266BrokerClient brokerClient(HaConfig::CONNECT_TIMEOUT_MS, HaConfig::REPLY_TIMEOUT_S);
HaLink haLink(brokerClient,
              brokerSettings,
              relay,
              relay,
              systemClock,
              lampIdentity,
              buildInfo.firmwareVersion,
              LinkTimes{HaConfig::RETRY_FIRST_MS,
                        HaConfig::RETRY_MAX_MS,
                        HaConfig::SLOW_RETRY_MS,
                        HaConfig::KEEPALIVE_S});

// instantiate the over-the-air (OTA) firmware update service; it asks the
// relay whether the lights are on before an automatic install
OtaUpdater otaUpdater(buildInfo,
                      OtaConfig::FIRMWARE_URL,
                      versionSource,
                      firmwareInstaller,
                      systemClock,
                      wallClock,
                      relay,
                      haLink,
                      OtaConfig::CHECK_INTERVAL_MS,
                      OtaConfig::RETRY_BASE_MS);


// Wi-Fi: the supervisor decides when to join and when the setup network
// FairyLight-Setup is open (specs/004-wifi-reconnect); the adapters do it.
Esp8266WifiStation wifiStation;
Esp8266SetupPortal setupPortal(wifiStation);
Esp8266RestartControl restartControl;
// It reads the relay (lights on?) for the self-restart rule, never switches it.
WifiSupervisor wifiSupervisor(wifiStation,
                              setupPortal,
                              restartControl,
                              relay,
                              systemClock,
                              WifiTimes{WifiConfig::FIRST_ATTEMPT_MS,
                                        WifiConfig::RETRY_INTERVAL_MS,
                                        WifiConfig::PORTAL_WINDOW_MS,
                                        WifiConfig::SELF_RESTART_MS});

LightWebServer webServer(relay, otaUpdater, buildInfo, wifiSupervisor, lampIdentity, brokerSettings, haLink);

bool networkServicesStarted = false;

const char *closeReasonText(SetupCloseReason reason)
{
    switch (reason)
    {
    case SetupCloseReason::TimedOut:
        return "TimedOut";
    case SetupCloseReason::SavedNetworkBack:
        return "SavedNetworkBack";
    case SetupCloseReason::NewNetworkJoined:
        return "NewNetworkJoined";
    case SetupCloseReason::None:
        break;
    }
    return "?";
}

// Logs a Wi-Fi state change (FR-015), with the uptime in ms so times can be
// read off the log. Network name and address, never the password.
void logWifiEvent(const WifiEvent &event)
{
    if (event.type == WifiEventType::None)
    {
        return;
    }
    Serial.printf("[wifi %lu ms] ", static_cast<unsigned long>(millis()));
    switch (event.type)
    {
    case WifiEventType::Joined:
        Serial.printf("Joined \"%s\", IP ", WiFi.SSID().c_str());
        Serial.println(WiFi.localIP());
        break;
    case WifiEventType::Lost:
        Serial.println("Lost; lights unchanged, retrying");
        break;
    case WifiEventType::Rejoined:
        Serial.printf("Rejoined \"%s\" after %lu s, IP ", WiFi.SSID().c_str(),
                      static_cast<unsigned long>(event.outageSeconds));
        Serial.println(WiFi.localIP());
        break;
    case WifiEventType::SetupOpened:
        Serial.println("SetupOpened: FairyLight-Setup");
        break;
    case WifiEventType::SetupClosed:
        Serial.printf("SetupClosed (%s)\n", closeReasonText(event.closeReason));
        break;
    case WifiEventType::NewNetworkFailed:
        Serial.println("NewNetworkFailed: previous details kept (none on a lamp never set up); setup network stays open");
        break;
    case WifiEventType::SelfRestart:
        // The restart follows on the next loop() pass (FR-012).
        Serial.println("SelfRestart: offline for the self-restart time with the lights off; restarting");
        Serial.flush();
        break;
    case WifiEventType::None:
        break;
    }
}

const char *causeText(ConnectingCause cause)
{
    switch (cause)
    {
    case ConnectingCause::Lost:
        return "link lost";
    case ConnectingCause::WifiLost:
        return "Wi-Fi lost";
    case ConnectingCause::SettingsChanged:
        return "settings changed";
    case ConnectingCause::RetryRequested:
        return "retry requested";
    case ConnectingCause::Install:
        return "firmware install";
    case ConnectingCause::None:
        break;
    }
    return "start";
}

const char *reasonText(LinkReason reason)
{
    switch (reason)
    {
    case LinkReason::Unreachable:
        return "unreachable";
    case LinkReason::LoginRefused:
        return "login refused";
    case LinkReason::SettingsInvalid:
        return "settings invalid";
    case LinkReason::None:
        break;
    }
    return "?";
}

// Logs a change of the Home Assistant link (FR-021a) and each command and
// report, with the uptime in ms so switching times can be read off the log
// (FR-013b). Never a payload or the password.
void logHaEvent(const LinkEvent &event)
{
    if (event.type == LinkEventType::None)
    {
        return;
    }
    Serial.printf_P(PSTR("[ha %lu ms] "), static_cast<unsigned long>(millis()));
    switch (event.type)
    {
    case LinkEventType::Connecting:
        Serial.printf_P(PSTR("Connecting (%s)\n"), causeText(event.cause));
        break;
    case LinkEventType::Connected:
    {
        const LinkStatus status = haLink.status();
        Serial.printf_P(PSTR("Connected to %s:%u\n"), status.brokerAddress, static_cast<unsigned>(status.brokerPort));
        break;
    }
    case LinkEventType::Failing:
        Serial.printf_P(PSTR("Failing (%s), retrying\n"), reasonText(event.reason));
        break;
    case LinkEventType::Off:
        Serial.println(F("Off: no broker address"));
        break;
    case LinkEventType::Command:
        Serial.printf_P(PSTR("command -> %s\n"), event.on ? "on" : "off");
        break;
    case LinkEventType::CommandIgnored:
        Serial.printf_P(PSTR("command ignored: %u bytes, not ON or OFF\n"), static_cast<unsigned>(event.payloadLength));
        break;
    case LinkEventType::Reannounced:
        Serial.println(F("HA restarted: announced again"));
        break;
    case LinkEventType::StateReported:
        Serial.printf_P(PSTR("state reported: %s\n"), event.on ? "ON" : "OFF");
        break;
    case LinkEventType::None:
        break;
    }
#ifdef SERIAL_DEBUG
    // Debug builds only: the heap after each announce, which builds the
    // discovery config (spec 005 research R8, analysis M4).
    if (event.type == LinkEventType::Connected || event.type == LinkEventType::Reannounced)
    {
        Serial.printf_P(PSTR("[heap %lu ms] announce: free %u, largest block %u\n"),
                        static_cast<unsigned long>(millis()), static_cast<unsigned>(ESP.getFreeHeap()),
                        static_cast<unsigned>(ESP.getMaxFreeBlockSize()));
    }
#endif
    // Availability and state were still published; the next announce tries
    // again (spec 005 research R10).
    if ((event.type == LinkEventType::Connected || event.type == LinkEventType::Reannounced) && !event.configSent)
    {
        Serial.printf_P(PSTR("[ha %lu ms] discovery config not sent (could not be built)\n"),
                        static_cast<unsigned long>(millis()));
    }
}

// Starts what needs the home network, once, at the first join of a boot.
// The setup network is closed by then and never reopens in this boot, so the
// web server can have port 80 (research R5).
void startNetworkServices()
{
    wallClock.begin(); // doesn't block, the time arrives in the background

    webServer.begin();
    Serial.println("HTTP server started");

    // mDNS exposes the board at http://esp8266.local; it re-announces by
    // itself after a rejoin (research R9)
    if (mdns.begin("esp8266", WiFi.localIP()))
    {
        Serial.println("MDNS responder started");
    }
    networkServicesStarted = true;
}

void setup()
{
    // First, before anything network related: the lights are off from
    // power-on until a command switches them on, also while the lamp waits
    // for Wi-Fi (specs/004-wifi-reconnect FR-010). Between power-on and this
    // line the pin level is set by the hardware, not the firmware (research R8).
    relay.begin();

    Serial.begin(115200);
    restartControl.begin();
    Serial.printf("\nstarted by self-restart: %s\n", restartControl.startedBySelfRestart() ? "yes" : "no");
    // The chip's own reset reason (power-on, watchdog, exception, software
    // restart...), so an unexplained restart can be told apart in the log.
    Serial.printf("reset reason: %s\n", ESP.getResetReason().c_str());
    wifiStation.begin();

    uint8_t mac[LampIdentity::MAC_LENGTH];
    WiFi.macAddress(mac);
    lampIdentity = makeLampIdentity(mac);
    Serial.printf("lamp: %s\n", lampIdentity.id);
    brokerSettings.load();
    if (!brokerClient.begin())
    {
        Serial.println("[ha] no memory for the MQTT buffer; the link can't connect");
    }
    haLink.begin();
    if (haLink.status().state == LinkPhase::Off)
    {
        LinkEvent off;
        off.type = LinkEventType::Off;
        logHaEvent(off); // begin() returns no event; the start state is logged once
    }

    wifiSupervisor.begin();
}

void loop()
{
    logWifiEvent(wifiSupervisor.tick());

    if (!wifiSupervisor.joinedOnce())
    {
        return; // nothing else runs before the first join of a boot
    }
    if (!networkServicesStarted)
    {
        startNetworkServices();
    }

    webServer.handleClient();
    mdns.update(); // required to keep mdns responsive

    // After the web server, before the update check (research R12).
    char address[16]; // dotted IPv4 and its '\0'
    std::strncpy(address, WiFi.localIP().toString().c_str(), sizeof(address) - 1);
    address[sizeof(address) - 1] = '\0';
    logHaEvent(haLink.tick(NetworkInfo{wifiStation.isJoined(), address}));

    // Check for OTA updated periodically
    otaUpdater.tick();
}