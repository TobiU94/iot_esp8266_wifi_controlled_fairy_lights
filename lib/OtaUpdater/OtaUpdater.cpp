#include "OtaUpdater.h"

#include "ReleaseVersion.h"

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

    // Case 2: version.txt names a release that should replace the running firmware -> install it,
    // and keep the outcome for getUpdateStatus() (a successful install normally reboots first)
    const FirmwareInstallOutcome outcome = _firmwareInstaller.install(_firmwareUrl);
    _lastInstall.result = toLastInstallResult(outcome.result);
    _lastInstall.error = sanitizeText(outcome.error);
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
        false,
        _lastInstall}; // stored, so reported whether or not the query below succeeds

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
