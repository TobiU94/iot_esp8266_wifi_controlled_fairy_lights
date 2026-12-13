#pragma once
#include "OtaDependencies.h"

class Esp8266VersionSource : public IVersionSource
{
public:
    explicit Esp8266VersionSource(const char *versionUrl);
    VersionFetch fetchAvailableVersion() override;

private:
    const char *_versionUrl;
};