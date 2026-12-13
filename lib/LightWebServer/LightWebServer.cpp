#include <limits>
#include <ESP8266HTTPClient.h>
#include "LightWebServer.h"
#include "RelayController.h"
#include "OtaUpdater.h"
#include "ReleaseVersion.h"
#include "ota_config.h"
#include "BuildInfo.h"

namespace
{
    // Names of LastInstallResult in the /ota/status JSON.
    const char *lastInstallResultName(LastInstallResult result)
    {
        switch (result)
        {
        case LastInstallResult::None:
            return "none";
        case LastInstallResult::Failed:
            return "failed";
        case LastInstallResult::NoUpdate:
            return "noUpdate";
        case LastInstallResult::Succeeded:
            return "succeeded";
        }
        return "none";
    }
}

LightWebServer::LightWebServer(RelayController &relay, OtaUpdater &otaUpdater, const BuildInfo &buildInfo)
    : _relay(relay), _otaUpdater(otaUpdater), _buildInfo(buildInfo), _server(80) {}

void LightWebServer::begin()
{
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

            // 1. Single source of truth for the response format, for both 200
            //    and 503. "available" is a quoted release version, or null if
            //    version.txt was invalid or unreachable (raw remote text is never
            //    echoed into the JSON). "lastInstall" is stored, not live, so it
            //    is reported even if version.txt is unreachable right now.
            static constexpr char jsonFormat[] =
                "{\n"
                "  \"current\": \"%s\",\n"
                "  \"available\": %s,\n"
                "  \"availableValid\": %s,\n"
                "  \"updateAvailable\": %s,\n"
                "  \"lastInstall\": {\n"
                "    \"result\": \"%s\",\n"
                "    \"error\": %s\n"
                "  }\n"
                "}";

            // A valid release version is digits and dots only, so it needs no
            // JSON escaping, and it is at most ReleaseVersion::MAX_LENGTH long.
            char availableJson[ReleaseVersion::MAX_LENGTH + 3] = "null"; // + 2 quotes + '\0'
            if (status.availableValid)
            {
                snprintf(availableJson, sizeof(availableJson), "\"%s\"", status.availableVersion.c_str());
            }

            // OtaUpdater limits the error text to LastInstall::MAX_ERROR_LENGTH
            // printable ASCII characters without '"' and '\', so it needs no
            // JSON escaping either. null unless the last install failed.
            char errorJson[LastInstall::MAX_ERROR_LENGTH + 3] = "null"; // + 2 quotes + '\0'
            if (status.lastInstall.result == LastInstallResult::Failed)
            {
                snprintf(errorJson, sizeof(errorJson), "\"%s\"", status.lastInstall.error.c_str());
            }

            // 2. Fixed-size stack buffer, sized at compile time from the format
            //    and the longest value of each field. The running version comes
            //    from the build and has no enforced limit: a version longer than
            //    MAX_CURRENT_LENGTH gives the 500 below instead of a cut-off reply.
            static constexpr size_t MAX_CURRENT_LENGTH = 64;
            static constexpr size_t MAX_BOOL_LENGTH = sizeof("false") - 1;
            static constexpr size_t MAX_RESULT_LENGTH = sizeof("succeeded") - 1;
            char jsonBuffer[sizeof(jsonFormat) + MAX_CURRENT_LENGTH + sizeof(availableJson)
                            + 2 * MAX_BOOL_LENGTH + MAX_RESULT_LENGTH + sizeof(errorJson)];

            const int length = snprintf(jsonBuffer, sizeof(jsonBuffer), jsonFormat,
                                        status.currentVersion.c_str(),
                                        availableJson,
                                        status.availableValid ? "true" : "false",
                                        status.updateAvailable ? "true" : "false",
                                        lastInstallResultName(status.lastInstall.result),
                                        errorJson);

            if (length < 0 || static_cast<size_t>(length) >= sizeof(jsonBuffer))
            {
                _server.send(HTTP_CODE_INTERNAL_SERVER_ERROR, "text/plain", "Firmware status does not fit the response buffer");
                return;
            }

            // 3. The status code still tells "version.txt unreachable" (503)
            //    apart from "invalid" and "valid" (200, see availableValid).
            _server.send(status.querySucceeded ? HTTP_CODE_OK : HTTP_CODE_SERVICE_UNAVAILABLE,
                         "application/json", jsonBuffer); });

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
    _server.send(200, "text/plain", HEADER_MESSAGE);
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