#include "OtaStatusJson.h"

#include <cstdio> // for snprintf

namespace
{
    // Names of LastInstallResult in the JSON.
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

bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size)
{
    using namespace OtaStatusJson;

    // A valid release version is digits and dots only, so it needs no JSON
    // escaping, and it is at most ReleaseVersion::MAX_LENGTH long.
    char availableJson[MAX_QUOTED_VERSION_LENGTH + 1] = "null"; // + '\0'
    if (status.availableValid)
    {
        snprintf(availableJson, sizeof(availableJson), "\"%s\"", status.availableVersion.c_str());
    }

    // OtaUpdater limits the error text to LastInstall::MAX_ERROR_LENGTH
    // printable ASCII characters without '"' and '\', so it needs no JSON
    // escaping either. null unless the last install failed.
    char errorJson[MAX_QUOTED_ERROR_LENGTH + 1] = "null"; // + '\0'
    if (status.lastInstall.result == LastInstallResult::Failed)
    {
        snprintf(errorJson, sizeof(errorJson), "\"%s\"", status.lastInstall.error.c_str());
    }

    const int length = snprintf(buffer, size, FORMAT,
                                status.currentVersion.c_str(),
                                availableJson,
                                status.availableValid ? "true" : "false",
                                status.updateAvailable ? "true" : "false",
                                lastInstallResultName(status.lastInstall.result),
                                errorJson);

    return length >= 0 && static_cast<std::size_t>(length) < size;
}
