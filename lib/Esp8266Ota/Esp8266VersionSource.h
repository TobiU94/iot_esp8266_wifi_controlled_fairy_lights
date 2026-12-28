#pragma once
#include <cstdint>
#include <string>

#include "OtaDependencies.h"

class Esp8266VersionSource : public IVersionSource
{
public:
    // timeoutMs bounds the HTTP client's waits for the response; connect and
    // TLS handshake keep the TLS client's fixed 15 s. See
    // specs/002-ota-check-observability/research.md R11 for the resulting
    // limit of one lookup.
    Esp8266VersionSource(const char *versionUrl, uint16_t timeoutMs);
    VersionFetch fetchAvailableVersion() override;

private:
    VersionFetch fetchOnce();
    // Separate frames, called one after the other (stack depth; see
    // fetchOnce in the .cpp).
    __attribute__((noinline)) bool findFinalUrl(std::string &finalUrl, std::string &error);
    __attribute__((noinline)) VersionFetch download(std::string finalUrl);

    const char *_versionUrl;
    uint16_t _timeoutMs;
};
