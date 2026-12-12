#include "OtaUpdater.h"

#include "ReleaseVersion.h"

OtaUpdater::OtaUpdater(
    const BuildInfo &buildInfo,
    const char *firmwareUrl,
    IVersionSource &versionSource,
    IFirmwareInstaller &firmwareInstaller,
    IClock &clock,
    uint32_t checkIntervalMs)
    : _buildInfo(buildInfo),
      _firmwareUrl(firmwareUrl),
      _versionSource(versionSource),
      _firmwareInstaller(firmwareInstaller),
      _clock(clock),
      _checkIntervalMs(checkIntervalMs) {};

void OtaUpdater::checkForUpdateIfDue()
{
    uint32_t now = _clock.millis();
    if (now - _lastCheckMs > _checkIntervalMs)
    {
        _lastCheckMs = now;

        checkForUpdate();
    }
}

void OtaUpdater::checkForUpdateNow()
{
    checkForUpdate();
}

void OtaUpdater::checkForUpdate()
{

    std::string availableVersion;

    // Case 0: fetch unsuccessful
    if (!fetchAvailableVersion(availableVersion))
    {
        return;
    }

    // Case 1: version.txt is invalid, not newer, or the same -> do nothing
    if (!isUpdate(availableVersion))
    {
        return;
    }

    // Case 2: version.txt names a release that should replace the running firmware -> install it
    _firmwareInstaller.install(_firmwareUrl);
}

const char *OtaUpdater::getCurrentFirmwareVersion() const
{
    return _buildInfo.firmwareVersion;
}

OtaStatus OtaUpdater::getUpdateStatus()
{
    // makes use of fetchAvailableVersion

    OtaStatus status{
        _buildInfo.firmwareVersion,
        "",
        false,
        false,
        false};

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
    return _versionSource.fetchAvailableVersion(availableVersion);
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
