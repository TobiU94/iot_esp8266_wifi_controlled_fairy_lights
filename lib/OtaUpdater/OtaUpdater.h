#pragma once

#include <cstdint> // for uint32_t
#include <string>

#include "BuildInfo.h"
#include "OtaDependencies.h"

struct OtaStatus
{
    std::string currentVersion;
    std::string availableVersion;
    bool updateAvailable;
    bool querySucceeded;
    // True if availableVersion is a release version (plain MAJOR.MINOR.PATCH).
    // False if the query failed, or if version.txt was invalid (constitution
    // Principle II): then updateAvailable is false too.
    bool availableValid;
};

class OtaUpdater
{
public:
    OtaUpdater(
        const BuildInfo &buildInfo,
        const char *firmwareUrl,
        IVersionSource &versionSource,
        IFirmwareInstaller &firmwareInstaller,
        IClock &clock,
        uint32_t checkIntervalMs);

    void checkForUpdate(); // called periodically from the loop
    void checkForUpdateIfDue();
    void checkForUpdateNow();

    const char *getCurrentFirmwareVersion() const;
    OtaStatus getUpdateStatus();

private:
    bool fetchAvailableVersion(std::string &availableVersion);

    // True if `availableVersion` (from version.txt) is a release version that
    // should replace the running firmware: strictly newer than a running
    // release, or any release if the running firmware is not a release.
    bool isUpdate(const std::string &availableVersion) const;

    // dependency-injected; not owned
    const BuildInfo &_buildInfo;
    const char *_firmwareUrl;
    IVersionSource &_versionSource;
    IFirmwareInstaller &_firmwareInstaller;
    IClock &_clock;

    uint32_t _checkIntervalMs;
    uint32_t _lastCheckMs = 0;
};