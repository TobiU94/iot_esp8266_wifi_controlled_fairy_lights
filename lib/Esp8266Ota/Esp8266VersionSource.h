#pragma once
#include <cstdint>

#include "OtaDependencies.h"

class Esp8266VersionSource : public IVersionSource
{
public:
    // timeoutMs bounds each network wait of a lookup (connect, TLS handshake,
    // response); see specs/002-ota-check-observability/research.md R11 for
    // the resulting limit of one lookup.
    Esp8266VersionSource(const char *versionUrl, uint16_t timeoutMs);
    VersionFetch fetchAvailableVersion() override;

private:
    VersionFetch fetchOnce();

    const char *_versionUrl;
    uint16_t _timeoutMs;
};
