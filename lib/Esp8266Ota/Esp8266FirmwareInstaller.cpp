#include "Esp8266FirmwareInstaller.h"

#include <utility>

#include <ESP8266httpUpdate.h>
#include <WiFiClientSecure.h>

#include "Esp8266ResponseHeadSource.h"
#include "HttpsUrl.h"
#include "RedirectFollower.h"
#include "ota_config.h"

Esp8266FirmwareInstaller::Esp8266FirmwareInstaller(uint32_t headTimeoutMs) : _headTimeoutMs(headTimeoutMs) {}

FirmwareInstallOutcome Esp8266FirmwareInstaller::install(const char *firmwareUrl)
{
    // GitHub's redirects carry a 4 KB header that the core's HTTP client
    // can't store; it then returned the 302 as "Wrong HTTP Code". So the
    // redirects are followed first with a streaming parser, and the update
    // starts at the final host, whose head is small
    // (.specify/bugs/ota-update-failure). The two steps run one after the
    // other, in separate frames, to keep the 4 KB loop stack shallow.
    FirmwareInstallOutcome failure; // result Failed by default
    std::string finalUrl;
    if (!findFinalUrl(firmwareUrl, finalUrl, failure.error))
    {
        Serial.printf("Update failed: %s\n", failure.error.c_str());
        return failure;
    }
    return installFrom(std::move(finalUrl));
}

bool Esp8266FirmwareInstaller::findFinalUrl(const char *firmwareUrl, std::string &finalUrl, std::string &error)
{
    Esp8266ResponseHeadSource heads(_headTimeoutMs);
    UrlResolution target = resolveFinalUrl(heads, firmwareUrl, MAX_REDIRECTS, OtaConfig::REDIRECT_HOST);
    if (!target.ok)
    {
        error = target.error;
        return false;
    }
    // Only the host: the final URL carries a signature.
    Serial.printf("firmware.bin: %d redirect(s) to %s\n", target.redirects, hostOf(target.url).c_str());
    // Status 0: the final host wasn't requested yet; the update does that.
    if (target.status != 0 && target.status != 200)
    {
        error = "HTTP " + std::to_string(target.status);
        return false;
    }
    finalUrl = std::move(target.url);
    return true;
}

FirmwareInstallOutcome Esp8266FirmwareInstaller::installFrom(std::string finalUrl)
{
    // ESPhttpUpdate takes a String and its HTTPClient keeps another copy;
    // ours is released before the TLS session starts, to leave it the most
    // heap.
    const String url(finalUrl.c_str());
    std::string().swap(finalUrl);
#ifdef SERIAL_DEBUG
    Serial.printf("[heap %lu ms] firmware.bin download: free %u, largest block %u\n", millis(), ESP.getFreeHeap(),
                  ESP.getMaxFreeBlockSize());
#endif

    WiFiClientSecure client;
    // skip certificate validation for now; TODO: do clean certificate validation once  functionality proven
    client.setInsecure();

    ESPhttpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

    const t_httpUpdate_return result = ESPhttpUpdate.update(client, url);

    switch (result)
    {
    case HTTP_UPDATE_FAILED:
    {
        const String error = ESPhttpUpdate.getLastErrorString();
        Serial.printf("Update failed: %s\n", error.c_str());
        return {FirmwareUpdateResult::Failed, error.c_str()};
    }
    case HTTP_UPDATE_NO_UPDATES:
        Serial.println("Firmware up-to-date - No updated needed");
        return {FirmwareUpdateResult::NoUpdate, ""};
    case HTTP_UPDATE_OK:
        Serial.println("Update OK - rebooting...");
        return {FirmwareUpdateResult::Succeeded, ""};
    }

    return {FirmwareUpdateResult::Failed, "Unknown update result"};
}