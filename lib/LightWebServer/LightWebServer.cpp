#include <limits>
#include <ESP8266HTTPClient.h>
#include "LightWebServer.h"
#include "RelayController.h"
#include "OtaUpdater.h"
#include "OtaStatusJson.h"
#include "WifiStatusJson.h"
#include "ota_config.h"
#include "BuildInfo.h"

namespace
{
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
        "GET    /wifi/status    - show Wi-Fi connection history since start";

    // The format minus "%s" plus the suffix and its '\0' (sizeof counts it).
    char helpText[sizeof(HELP_FORMAT) - 2 + LampIdentity::SUFFIX_DIGITS];
}

LightWebServer::LightWebServer(RelayController &relay, OtaUpdater &otaUpdater, const BuildInfo &buildInfo,
                               const WifiSupervisor &wifiSupervisor, const LampIdentity &identity)
    : _relay(relay), _otaUpdater(otaUpdater), _buildInfo(buildInfo), _wifiSupervisor(wifiSupervisor),
      _identity(identity), _server(80) {}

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
        _relay.turnOn(); });
    _server.on("/off", [this]()
               {
                   _server.send(HTTP_CODE_OK, "text/plain", "LIGHTS OFF");
                   _relay.turnOff(); });

    _server.on("/ota/version", [this]()
               { _server.send(HTTP_CODE_OK, "text/plain", _otaUpdater.getCurrentFirmwareVersion()); });

    _server.on("/ota/status", [this]()
               {
            const OtaStatus status = _otaUpdater.getUpdateStatus();

            // 1. The body is built by the pure OtaStatusJson formatter, which
            //    is pinned by native tests. Its buffer is sized at compile time
            //    for every reply the format can produce; a running version
            //    too long for it gives the 500 below instead of a cut-off reply.
            //    static: about 600 bytes would be a large share of the 4 KB
            //    stack, and the server handles one request at a time.
            static char jsonBuffer[OtaStatusJson::BUFFER_SIZE];

            if (!formatOtaStatusJson(status, jsonBuffer, sizeof(jsonBuffer)))
            {
                _server.send(HTTP_CODE_INTERNAL_SERVER_ERROR, "text/plain", "Firmware status does not fit the response buffer");
                return;
            }

            // 2. The status code still tells "version.txt unreachable" (503)
            //    apart from "invalid" and "valid" (200, see availableValid).
            _server.send(status.querySucceeded ? HTTP_CODE_OK : HTTP_CODE_SERVICE_UNAVAILABLE,
                         "application/json", jsonBuffer); });

    // Read-only: record() changes nothing (specs/004-wifi-reconnect FR-017).
    // No network name, address or password in the reply (contracts/wifi-status.md).
    _server.on("/wifi/status", HTTP_GET, [this]()
               {
            static char jsonBuffer[WifiStatusJson::BUFFER_SIZE];
            if (!formatWifiStatusJson(_wifiSupervisor.record(), jsonBuffer, sizeof(jsonBuffer)))
            {
                _server.send(HTTP_CODE_INTERNAL_SERVER_ERROR, "text/plain", "Wi-Fi status does not fit the response buffer");
                return;
            }
            _server.send(HTTP_CODE_OK, "application/json", jsonBuffer); });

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