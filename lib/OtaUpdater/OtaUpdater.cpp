#include "OtaUpdater.h"

#include "ReleaseVersion.h"
#include "UtcTime.h"

namespace
{
    LastInstallResult toLastInstallResult(FirmwareUpdateResult result)
    {
        switch (result)
        {
        case FirmwareUpdateResult::Failed:
            return LastInstallResult::Failed;
        case FirmwareUpdateResult::NoUpdate:
            return LastInstallResult::NoUpdate;
        case FirmwareUpdateResult::Succeeded:
            return LastInstallResult::Succeeded;
        }
        return LastInstallResult::Failed;
    }

    // Cuts an error text (from the installer or the version source) to
    // MAX_REPORTED_ERROR_LENGTH and replaces every character outside
    // printable ASCII, and '"' and '\', by '?', so it can be written into
    // JSON without escaping.
    std::string sanitizeText(const std::string &text)
    {
        std::string sanitized = text.substr(0, MAX_REPORTED_ERROR_LENGTH);
        for (char &c : sanitized)
        {
            const unsigned char byte = static_cast<unsigned char>(c);
            if (byte < 0x20 || byte > 0x7E || c == '"' || c == '\\')
            {
                c = '?';
            }
        }
        return sanitized;
    }
}

OtaUpdater::OtaUpdater(
    const BuildInfo &buildInfo,
    const char *firmwareUrl,
    IVersionSource &versionSource,
    IFirmwareInstaller &firmwareInstaller,
    IClock &clock,
    const IWallClock &wallClock,
    const ILightState &lights,
    IInstallListener &installListener,
    uint32_t checkIntervalMs,
    uint32_t retryBaseMs)
    : _buildInfo(buildInfo),
      _firmwareUrl(firmwareUrl),
      _versionSource(versionSource),
      _firmwareInstaller(firmwareInstaller),
      _clock(clock),
      _wallClock(wallClock),
      _lights(lights),
      _installListener(installListener),
      _checkIntervalMs(checkIntervalMs),
      _retryBaseMs(retryBaseMs),
      _plausibilityFloor(UtcTime::plausibilityFloor(buildInfo.buildTimestamp)),
      _lastSeenMs(clock.millis()) {};

void OtaUpdater::refreshUptime()
{
    const uint32_t now = _clock.millis();
    _uptimeMs += static_cast<uint32_t>(now - _lastSeenMs); // wrap-safe delta
    _lastSeenMs = now;
}

void OtaUpdater::recordCheck(CheckResult result, const std::string &error)
{
    const bool failed = result == CheckResult::FetchFailed;

    _lastCheck.result = result;
    _lastCheck.error = failed ? sanitizeText(error) : "";
    _lastCheck.consecutiveFailures = failed ? _lastCheck.consecutiveFailures + 1 : 0;
    _lastCheckAtMs = _uptimeMs;
}

EventAge OtaUpdater::ageOf(bool happened, uint64_t atMs, bool timeKnown, int64_t utcNow) const
{
    EventAge age;
    if (happened)
    {
        age.happened = true;
        age.agoSeconds = (_uptimeMs - atMs) / 1000;
        if (timeKnown)
        {
            // Events from before the time was known get a time too (FR-008).
            age.atKnown = true;
            age.atEpochSeconds = utcNow - static_cast<int64_t>(age.agoSeconds);
        }
    }
    return age;
}

void OtaUpdater::tick()
{
    refreshUptime();

    const uint32_t now = _clock.millis();
    if (_firstCheckDone && static_cast<uint32_t>(now - _lastAutoCheckMs) < _waitMs)
    {
        // Not due. No allocation on this path, also while an update waits
        // with the lights on (Principle VIII).
        if (_waitingUpdate.waiting && !_lights.lightsOn())
        {
            install(); // FR-022; the schedule stays as it is
        }
        return;
    }

    _firstCheckDone = true;
    _lastAutoCheckMs = now;
    checkForUpdate(true);
    _waitMs = waitAfterAutomaticCheck();
}

uint32_t OtaUpdater::waitAfterAutomaticCheck() const
{
    if (_lastCheck.result != CheckResult::FetchFailed)
    {
        return _checkIntervalMs;
    }

    // retryBase * 2^(n-1), capped at the interval. Doubled step by step in
    // 64 bits and stopped at the cap, so no shift can overflow (FR-013, FR-017).
    uint64_t wait = _retryBaseMs;
    for (uint32_t i = 1; i < _lastCheck.consecutiveFailures && wait < _checkIntervalMs; ++i)
    {
        wait *= 2;
    }
    return wait < _checkIntervalMs ? static_cast<uint32_t>(wait) : _checkIntervalMs;
}

uint32_t OtaUpdater::nextCheckInMs() const
{
    if (!_firstCheckDone)
    {
        return 0;
    }
    const uint32_t elapsed = _clock.millis() - _lastAutoCheckMs; // wrap-safe
    return elapsed >= _waitMs ? 0 : _waitMs - elapsed;
}

void OtaUpdater::checkForUpdateNow()
{
    refreshUptime();
    checkForUpdate(false);
}

void OtaUpdater::checkForUpdate(bool automatic)
{
    const VersionFetch fetch = _versionSource.fetchAvailableVersion();
    refreshUptime(); // the lookup may have taken seconds; record when it completed

    // Case 0: fetch unsuccessful
    if (!fetch.ok)
    {
        recordCheck(CheckResult::FetchFailed, fetch.error);
        return; // a waiting update keeps waiting
    }

    // Case 1: version.txt is invalid, or not newer than the running firmware -> do nothing
    ReleaseVersion available;
    if (!ReleaseVersion::parse(fetch.version, available))
    {
        recordCheck(CheckResult::InvalidVersion);
        _waitingUpdate = WaitingUpdate{}; // FR-024
        return;
    }
    if (!isUpdate(fetch.version))
    {
        recordCheck(CheckResult::UpToDate);
        _waitingUpdate = WaitingUpdate{}; // FR-024
        return;
    }

    // Case 2: version.txt names a release that should replace the running firmware. An automatic
    // check postpones the install while the lights are on (FR-021), but only once: if an update
    // already waits, it installs anyway (FR-023). A manual check always installs (FR-025).
    recordCheck(CheckResult::UpdateFound);
    if (automatic && _lights.lightsOn() && !_waitingUpdate.waiting)
    {
        _waitingUpdate.waiting = true;
        _waitingUpdate.version = fetch.version;
        return;
    }
    install();
}

void OtaUpdater::install()
{
    // Keep the outcome for getUpdateStatus() (a successful install normally reboots first).
    _waitingUpdate = WaitingUpdate{};
    // Right before the install, which blocks the lamp and restarts it on
    // success: the Home Assistant link says "offline" now (spec 003 FR-016a).
    _installListener.installStarting();
    const FirmwareInstallOutcome outcome = _firmwareInstaller.install(_firmwareUrl);
    refreshUptime();
    _lastInstall.result = toLastInstallResult(outcome.result);
    _lastInstall.error = sanitizeText(outcome.error);
    _lastInstallAtMs = _uptimeMs;
}

const char *OtaUpdater::getCurrentFirmwareVersion() const
{
    return _buildInfo.firmwareVersion;
}

OtaStatus OtaUpdater::getUpdateStatus()
{
    // makes use of fetchAvailableVersion

    refreshUptime();

    OtaStatus status{};
    status.currentVersion = _buildInfo.firmwareVersion;

    // Stored, so reported whether or not the query below succeeds. The query
    // is not a check: it changes neither record.
    status.lastInstall = _lastInstall;
    int64_t utcNow = 0;
    const bool timeKnown = _wallClock.utcNow(utcNow) && utcNow >= _plausibilityFloor; // FR-010
    status.lastInstall.age = ageOf(_lastInstall.result != LastInstallResult::None, _lastInstallAtMs, timeKnown, utcNow);
    status.lastCheck = _lastCheck;
    status.lastCheck.age = ageOf(_lastCheck.result != CheckResult::None, _lastCheckAtMs, timeKnown, utcNow);
    status.nextCheckInSeconds = nextCheckInMs() / 1000;
    status.waitingUpdate = _waitingUpdate;

    // checks whether query is successful, and if so in-place modifies status.availableVersion
    status.querySucceeded = fetchAvailableVersion(status.availableVersion);

    if (status.querySucceeded)
    {
        ReleaseVersion available;
        status.availableValid = ReleaseVersion::parse(status.availableVersion, available);
        status.updateAvailable = isUpdate(status.availableVersion);
    }

    return status;
}

bool OtaUpdater::fetchAvailableVersion(std::string &availableVersion)
{
    const VersionFetch fetch = _versionSource.fetchAvailableVersion();
    if (fetch.ok)
    {
        availableVersion = fetch.version;
    }
    return fetch.ok;
}

bool OtaUpdater::isUpdate(const std::string &availableVersion) const
{
    ReleaseVersion available;
    if (!ReleaseVersion::parse(availableVersion, available))
    {
        return false; // invalid version.txt: never treated as newer
    }

    ReleaseVersion running;
    if (!ReleaseVersion::parse(_buildInfo.firmwareVersion, running))
    {
        // The running firmware is not a release (debug build, local build
        // without a version, or CI pre-release): any valid release replaces it.
        return true;
    }

    return available.isNewerThan(running);
}
