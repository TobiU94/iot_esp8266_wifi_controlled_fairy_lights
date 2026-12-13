#pragma once

#include <cstddef> // for std::size_t
#include <cstdint> // for uint32_t
#include <string>

#include "BuildInfo.h"
#include "OtaDependencies.h"

// Longest error text the updater reports (install and check errors alike).
constexpr std::size_t MAX_REPORTED_ERROR_LENGTH = 64;

enum class LastInstallResult
{
    None, // no install attempted since boot
    Failed,
    NoUpdate,
    Succeeded
};

// Outcome of the last install attempt since boot, kept in RAM only. A check
// that installs nothing leaves it unchanged; only the next attempt replaces it.
struct LastInstall
{
    static constexpr std::size_t MAX_ERROR_LENGTH = MAX_REPORTED_ERROR_LENGTH;

    LastInstallResult result = LastInstallResult::None;
    // The installer's reason if result is Failed, else empty. At most
    // MAX_ERROR_LENGTH characters of printable ASCII other than '"' and '\';
    // every other character is replaced by '?', so it can be written into
    // JSON as it is.
    std::string error;
};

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
    // Stored, not live: reported even if the query failed.
    LastInstall lastInstall;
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

    LastInstall _lastInstall;
};