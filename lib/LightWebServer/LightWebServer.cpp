#include <limits>
#include <memory>
#include <new>
#include <ESP8266HTTPClient.h>
#include "LightWebServer.h"
#include "RelayController.h"
#include "OtaUpdater.h"
#include "OtaStatusJson.h"
#include "WifiStatusJson.h"
#include "HaStatusJson.h"
#include "ota_config.h"
#include "BuildInfo.h"
#include "HaSettingsPage.h"

namespace
{
#ifdef SERIAL_DEBUG
    // Debug builds only: the heap after a JSON reply, for the on-device memory
    // check (specs/005-arduinojson-formatters research R8, quickstart §5).
    void logHeap(const char *route)
    {
        Serial.printf_P(PSTR("[heap %lu ms] %s: free %u, largest block %u\n"), static_cast<unsigned long>(millis()),
                        route, static_cast<unsigned>(ESP.getFreeHeap()),
                        static_cast<unsigned>(ESP.getMaxFreeBlockSize()));
    }
#endif

    // The help text of GET /, filled once in begin() (FR-003 of
    // specs/003-home-assistant-integration). The format lives in flash, so
    // only the filled text takes RAM. %s is the lamp's suffix, as in the
    // router name ESP-<suffix>.
    const char HELP_FORMAT[] PROGMEM =
        "Hello from ESP8266 WiFi Fairy Lights %s!\n"
        "GET    /               - show this help\n"
        "GET    /on             - turn lights on\n"
        "GET    /off            - turn lights off\n"
        "GET    /ota/version    - show installed firmware version\n"
        "GET    /ota/status     - compare installed and available versions\n"
        "GET    /ota/config     - show configuration of OtaUpdater for remote firmware upgrades\n"
        "POST   /ota/check-now  - manually trigger a check for new firmware version\n"
        "GET    /build/info     - show firmware version, git commit hash and build timestamp\n"
        "GET    /wifi/status    - show Wi-Fi connection history since start\n"
        "GET    /ha/settings    - show the Home Assistant broker settings (form)\n"
        "POST   /ha/settings    - save the broker settings (form submission)\n"
        "GET    /ha/status      - show the Home Assistant link state";

    // The format minus "%s" plus the suffix and its '\0' (sizeof counts it).
    char helpText[sizeof(HELP_FORMAT) - 2 + LampIdentity::SUFFIX_DIGITS];

    // The link state in one line for the settings page (contracts/ha-http.md).
    // The longest, "connected to" with a 63-character address and port 65535,
    // takes 91 characters, under HaSettingsPage::LINK_LINE_MAX.
    void writeLinkLine(const LinkStatus &status, char (&line)[HaSettingsPage::LINK_LINE_MAX + 1])
    {
        switch (status.state)
        {
        case LinkPhase::Connected:
            snprintf_P(line, sizeof(line), PSTR("HA link: connected to %s:%u"), status.brokerAddress,
                     static_cast<unsigned>(status.brokerPort));
            return;
        case LinkPhase::Connecting:
            snprintf_P(line, sizeof(line), PSTR("HA link: connecting"));
            return;
        case LinkPhase::Failing:
            snprintf_P(line, sizeof(line), PSTR("HA link: failing (%s)"),
                     status.reason == LinkReason::LoginRefused      ? "login refused"
                     : status.reason == LinkReason::SettingsInvalid ? "stored settings invalid"
                                                                    : "broker unreachable");
            return;
        case LinkPhase::Off:
            break;
        }
        snprintf_P(line, sizeof(line), PSTR("HA link: off (no broker address)"));
    }

    const char *orNone(const char *text)
    {
        return text[0] == '\0' ? "(none)" : text;
    }
}

LightWebServer::LightWebServer(RelayController &relay, OtaUpdater &otaUpdater, const BuildInfo &buildInfo,
                               const WifiSupervisor &wifiSupervisor, const LampIdentity &identity,
                               BrokerSettingsService &brokerSettings, const HaLink &haLink)
    : _relay(relay), _otaUpdater(otaUpdater), _buildInfo(buildInfo), _wifiSupervisor(wifiSupervisor),
      _identity(identity), _brokerSettings(brokerSettings), _haLink(haLink), _server(80) {}

void LightWebServer::begin()
{
    snprintf_P(helpText, sizeof(helpText), HELP_FORMAT, _identity.suffix);

    _server.onNotFound([this]()
                       { handleNotFound(); });
    _server.on("/", [this]()
               { handleRoot(); });
    _server.on("/on", [this]()
               { 
        _server.send(HTTP_CODE_OK, "text/plain", "LIGHTS ON");
        _relay.turnOn();
        // Arrival time for the switching limits (FR-013b); the link reports it.
        Serial.printf_P(PSTR("[light %lu ms] /on -> on\n"), static_cast<unsigned long>(millis())); });
    _server.on("/off", [this]()
               {
                   _server.send(HTTP_CODE_OK, "text/plain", "LIGHTS OFF");
                   _relay.turnOff();
                   Serial.printf_P(PSTR("[light %lu ms] /off -> off\n"), static_cast<unsigned long>(millis())); });

    _server.on("/ota/version", [this]()
               { _server.send(HTTP_CODE_OK, "text/plain", _otaUpdater.getCurrentFirmwareVersion()); });

    _server.on("/ota/status", [this]()
               {
            const OtaStatus status = _otaUpdater.getUpdateStatus();

            // 1. The body is built by the OtaStatusJson formatter with
            //    ArduinoJson, pinned by native tests. The buffer has a plain
            //    size, checked by a test against the longest reply. A reply
            //    that can't be built (no memory, or a running version too long
            //    for the buffer) gives the 500 below instead of a cut-off reply.
            //    static: 1 KB would be a large share of the 4 KB stack, and the
            //    server handles one request at a time.
            static char jsonBuffer[OtaStatusJson::BUFFER_SIZE];

            if (!formatOtaStatusJson(status, jsonBuffer, sizeof(jsonBuffer)))
            {
                _server.send(HTTP_CODE_INTERNAL_SERVER_ERROR, "text/plain", "Firmware status does not fit the response buffer");
                return;
            }

            // 2. The status code still tells "version.txt unreachable" (503)
            //    apart from "invalid" and "valid" (200, see availableValid).
            _server.send(status.querySucceeded ? HTTP_CODE_OK : HTTP_CODE_SERVICE_UNAVAILABLE,
                         "application/json", jsonBuffer);
#ifdef SERIAL_DEBUG
            logHeap("/ota/status");
#endif
        });

    // Read-only: status() changes nothing (FR-021). No user or password in
    // the reply (contracts/ha-http.md, FR-022). Built with ArduinoJson; the
    // plain buffer size is checked by a test against the longest reply, and a
    // reply that can't be built gives the 500 below, never a cut-off reply.
    _server.on("/ha/status", HTTP_GET, [this]()
               {
            static char jsonBuffer[HaStatusJson::BUFFER_SIZE];
            if (!formatHaStatusJson(_haLink.status(), jsonBuffer, sizeof(jsonBuffer)))
            {
                _server.send(HTTP_CODE_INTERNAL_SERVER_ERROR, "text/plain", "HA status does not fit the response buffer");
                return;
            }
            _server.send(HTTP_CODE_OK, "application/json", jsonBuffer);
#ifdef SERIAL_DEBUG
            logHeap("/ha/status");
#endif
        });

    // Read-only: record() changes nothing (specs/004-wifi-reconnect FR-017).
    // No network name, address or password in the reply (contracts/wifi-status.md).
    // Built with ArduinoJson; buffer and 500 as for /ha/status above.
    _server.on("/wifi/status", HTTP_GET, [this]()
               {
            static char jsonBuffer[WifiStatusJson::BUFFER_SIZE];
            if (!formatWifiStatusJson(_wifiSupervisor.record(), jsonBuffer, sizeof(jsonBuffer)))
            {
                _server.send(HTTP_CODE_INTERNAL_SERVER_ERROR, "text/plain", "Wi-Fi status does not fit the response buffer");
                return;
            }
            _server.send(HTTP_CODE_OK, "application/json", jsonBuffer);
#ifdef SERIAL_DEBUG
            logHeap("/wifi/status");
#endif
        });

    _server.on("/ota/config", [this]()
               { 
                // Auto-calculate exact stack space required at compile time
                // 1. Single source of truth for the JSON format template
                static constexpr char jsonFormat[] =
                    "{\n"
                    "  \"url\": {\n"
                    "    \"version_txt\": \"%s\",\n"
                    "    \"firmware_bin\": \"%s\"\n"
                    "  },\n"
                    "  \"check_interval_ms\": %lu\n"
                    "}";

                // 2. Generic max character length of the integer type (e.g. 10 digits for uint32_t, 20 for uint64_t)
                using IntervalType = decltype(OtaConfig::CHECK_INTERVAL_MS);
                constexpr size_t maxIntDigits = std::numeric_limits<IntervalType>::digits10 + 1;

                // 3. Calculate buffer size: template length minus 5 specifier chars ("%s", "%s", "%lu")
                //    plus the dynamic lengths of the values + 1 null terminator
                const size_t bufferSize = sizeof(jsonFormat) - 5 + strlen(OtaConfig::VERSION_URL) + strlen(OtaConfig::FIRMWARE_URL) + maxIntDigits + 1;
                char jsonBuffer[bufferSize];

                snprintf(jsonBuffer, sizeof(jsonBuffer), jsonFormat,
                         OtaConfig::VERSION_URL,
                         OtaConfig::FIRMWARE_URL,
                         OtaConfig::CHECK_INTERVAL_MS);

                _server.send(HTTP_CODE_OK, "application/json", jsonBuffer); });

    _server.on("/build/info", [this]()
               {
                   static constexpr char jsonFormat[] =
                       "{\n"
                       "  \"firmwareVersion\": \"%s\",\n"
                       "  \"gitCommitHash\": \"%s\",\n"
                       "  \"buildTimestamp\": \"%s\"\n"
                       "}";

                   const size_t bufferSize = sizeof(jsonFormat) - 6 + strlen(_buildInfo.firmwareVersion) + strlen(_buildInfo.gitCommitHash) + strlen(_buildInfo.buildTimestamp) + 1;

                   char jsonBuffer[bufferSize];

                   snprintf(jsonBuffer, sizeof(jsonBuffer), jsonFormat,
                            _buildInfo.firmwareVersion,
                            _buildInfo.gitCommitHash,
                            _buildInfo.buildTimestamp);
                    _server.send(HTTP_CODE_OK, "application/json", jsonBuffer); });

    // The Home Assistant broker settings (contracts/ha-http.md). GET only
    // reads (FR-020a); POST is the one route that changes them. The routes
    // are matched in order, so the last one answers every other method.
    _server.on("/ha/settings", HTTP_GET, [this]()
               { sendSettingsPage(HTTP_CODE_OK, _brokerSettings.view(), ""); });
    _server.on("/ha/settings", HTTP_POST, [this]()
               { handleSettingsPost(); });
    _server.on("/ha/settings", HTTP_ANY, [this]()
               { _server.send(HTTP_CODE_METHOD_NOT_ALLOWED, "text/plain", "Method not allowed: use GET or POST"); });

    _server.on("/ota/check-now", [this]()
               {
        _server.send(
            HTTP_CODE_ACCEPTED,
            "text/plain",
            "Manual OTA update check started");
        _otaUpdater.checkForUpdateNow(); });
    _server.begin();
}

void LightWebServer::handleClient()
{
    _server.handleClient();
}

void LightWebServer::handleRoot()
{
    _server.send(200, "text/plain", helpText);
}

void LightWebServer::sendSettingsPage(int status, const SettingsView &view, const char *message,
                                      const char *linkLineOverride)
{
    // About 1.8 KB: too much for the 4 KB stack, and too much to keep in RAM
    // for a page that is rarely opened, so it lives on the heap for this
    // request only. send() streams it without a copy.
    std::unique_ptr<char[]> page(new (std::nothrow) char[HaSettingsPage::BUFFER_SIZE]);
    if (!page)
    {
        _server.send(HTTP_CODE_SERVICE_UNAVAILABLE, "text/plain", "Not enough memory for the settings page");
        return;
    }
    char linkLine[HaSettingsPage::LINK_LINE_MAX + 1];
    writeLinkLine(_haLink.status(), linkLine);
    if (!formatSettingsPage(view, message, linkLineOverride != nullptr ? linkLineOverride : linkLine, page.get(),
                            HaSettingsPage::BUFFER_SIZE))
    {
        _server.send(HTTP_CODE_INTERNAL_SERVER_ERROR, "text/plain", "Settings page does not fit the response buffer");
        return;
    }
    _server.send(status, "text/html", page.get());
}

// Saves the submitted broker settings. Blocks only for the flash write
// (tens of ms, FR-020e). Never logs or shows the password (FR-022).
void LightWebServer::handleSettingsPost()
{
    // A missing field counts as empty; the strings live until the reply.
    const String address = _server.arg("address");
    const String port = _server.arg("port");
    const String user = _server.arg("user");
    const String password = _server.arg("password");
    SettingsForm form;
    form.address = address.c_str();
    form.port = port.c_str();
    form.user = user.c_str();
    form.password = password.c_str();

    const SubmitResult result = _brokerSettings.submit(form);
    switch (result.outcome)
    {
    case SubmitOutcome::Saved:
    {
        const BrokerSettings &saved = _brokerSettings.settings();
        Serial.printf("[ha %lu ms] settings saved: address %s, port %u, user %s\n",
                      static_cast<unsigned long>(millis()), orNone(saved.address),
                      static_cast<unsigned>(saved.port), orNone(saved.user));
        // The link applies the new settings on its next tick, so the page
        // shows where it is going rather than the old state.
        const bool valid = _brokerSettings.state() == SettingsState::Valid;
        sendSettingsPage(HTTP_CODE_OK, _brokerSettings.view(),
                         valid ? "Saved. The lamp connects within a minute." : "Saved. The HA link is off.",
                         valid ? "HA link: connecting (new settings)" : "HA link: off (no broker address)");
        return;
    }
    case SubmitOutcome::Unchanged:
        // The link reconnects at once (FR-020f); with no address it stays off.
        if (_brokerSettings.state() == SettingsState::Valid && _haLink.status().state == LinkPhase::Connected)
        {
            // A connected link ignores the retry request; nothing to do.
            sendSettingsPage(HTTP_CODE_OK, _brokerSettings.view(), "No changes; the HA link is connected");
        }
        else if (_brokerSettings.state() == SettingsState::Valid)
        {
            sendSettingsPage(HTTP_CODE_OK, _brokerSettings.view(), "No changes; reconnecting now",
                             "HA link: connecting (retry requested)");
        }
        else
        {
            sendSettingsPage(HTTP_CODE_OK, _brokerSettings.view(), "No changes; the HA link is off");
        }
        return;
    case SubmitOutcome::Invalid:
        // The submitted values (never the password), so they can be fixed.
        sendSettingsPage(HTTP_CODE_BAD_REQUEST, viewOfForm(form, _brokerSettings.view().passwordStored),
                         result.message);
        return;
    case SubmitOutcome::TooSoon:
        sendSettingsPage(HTTP_CODE_TOO_MANY_REQUESTS, _brokerSettings.view(),
                         "Please wait a few seconds before saving again");
        return;
    case SubmitOutcome::LimitReached:
        sendSettingsPage(HTTP_CODE_TOO_MANY_REQUESTS, _brokerSettings.view(),
                         "Saved too often since the last restart; restart the lamp to save again");
        return;
    case SubmitOutcome::StorageFailed:
        sendSettingsPage(HTTP_CODE_INTERNAL_SERVER_ERROR, _brokerSettings.view(),
                         "Could not save; previous settings kept");
        return;
    }
}

void LightWebServer::handleNotFound()
{
    char buffer[256];
    int offset = snprintf(buffer, sizeof(buffer),
                          "File not found\n\nURI: %s\nMethod: %s\nArguments: %d\n",
                          _server.uri().c_str(),
                          _server.method() == HTTP_GET ? "GET" : "POST",
                          _server.args());

    for (uint8_t i = 0; (i < _server.args()) && (offset < (int)sizeof(buffer)); ++i)
    {
        offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                           " %s: %s\n",
                           _server.argName(i).c_str(),
                           _server.arg(i).c_str());
    }

    _server.send(404, "text/plain", buffer);
}