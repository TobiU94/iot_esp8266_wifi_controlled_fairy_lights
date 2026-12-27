#include "OtaStatusJson.h"

#include <cstdint>
#include <cstdio> // for snprintf
#include <string>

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

    // Names of CheckResult in the JSON.
    const char *checkResultName(CheckResult result)
    {
        switch (result)
        {
        case CheckResult::None:
            return "none";
        case CheckResult::FetchFailed:
            return "fetchFailed";
        case CheckResult::InvalidVersion:
            return "invalidVersion";
        case CheckResult::UpToDate:
            return "upToDate";
        case CheckResult::UpdateFound:
            return "updateFound";
        }
        return "none";
    }

    // Writes `value` in decimal; out holds MAX_UINT64_DIGITS + 1 chars. Done
    // by hand: the ESP8266's printf is not guaranteed to support %llu.
    void writeUnsigned(uint64_t value, char (&out)[OtaStatusJson::MAX_UINT64_DIGITS + 1])
    {
        char digits[OtaStatusJson::MAX_UINT64_DIGITS];
        std::size_t count = 0;
        do
        {
            digits[count++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0);

        for (std::size_t i = 0; i < count; ++i)
        {
            out[i] = digits[count - 1 - i];
        }
        out[count] = '\0';
    }

    // An age in whole seconds, or null if there was no such event.
    void writeAge(const EventAge &age, char (&out)[OtaStatusJson::MAX_UINT64_DIGITS + 1])
    {
        if (age.happened)
        {
            writeUnsigned(age.agoSeconds, out);
        }
        else
        {
            snprintf(out, sizeof(out), "null");
        }
    }

    // The event's UTC time as a quoted ISO 8601 string, or null.
    void writeAt(const EventAge &age, char (&out)[OtaStatusJson::MAX_QUOTED_AT_LENGTH + 1])
    {
        if (age.atKnown)
        {
            char iso[UtcTime::ISO_BUFFER_SIZE];
            UtcTime::formatIso(age.atEpochSeconds, iso);
            snprintf(out, sizeof(out), "\"%s\"", iso);
        }
        else
        {
            snprintf(out, sizeof(out), "null");
        }
    }

    // A quoted error text, or null. OtaUpdater limits error texts to
    // MAX_REPORTED_ERROR_LENGTH printable ASCII characters without '"' and
    // '\', so they need no JSON escaping.
    void writeError(bool present, const std::string &error,
                    char (&out)[OtaStatusJson::MAX_QUOTED_ERROR_LENGTH + 1])
    {
        if (present)
        {
            snprintf(out, sizeof(out), "\"%s\"", error.c_str());
        }
        else
        {
            snprintf(out, sizeof(out), "null");
        }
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

    char checkErrorJson[MAX_QUOTED_ERROR_LENGTH + 1];
    writeError(status.lastCheck.result == CheckResult::FetchFailed, status.lastCheck.error, checkErrorJson);
    char checkFailuresJson[MAX_UINT64_DIGITS + 1];
    writeUnsigned(status.lastCheck.consecutiveFailures, checkFailuresJson);
    char checkAgeJson[MAX_UINT64_DIGITS + 1];
    writeAge(status.lastCheck.age, checkAgeJson);
    char checkAtJson[MAX_QUOTED_AT_LENGTH + 1];
    writeAt(status.lastCheck.age, checkAtJson);

    char installErrorJson[MAX_QUOTED_ERROR_LENGTH + 1];
    writeError(status.lastInstall.result == LastInstallResult::Failed, status.lastInstall.error, installErrorJson);
    char installAgeJson[MAX_UINT64_DIGITS + 1];
    writeAge(status.lastInstall.age, installAgeJson);
    char installAtJson[MAX_QUOTED_AT_LENGTH + 1];
    writeAt(status.lastInstall.age, installAtJson);

    char nextCheckJson[MAX_UINT64_DIGITS + 1];
    writeUnsigned(status.nextCheckInSeconds, nextCheckJson);

    // The waiting version is a valid release version (digits and dots, at
    // most ReleaseVersion::MAX_LENGTH), so it needs no JSON escaping.
    char waitingJson[MAX_WAITING_UPDATE_LENGTH + 1] = "null";
    if (status.waitingUpdate.waiting)
    {
        snprintf(waitingJson, sizeof(waitingJson), "{\"version\": \"%s\"}", status.waitingUpdate.version.c_str());
    }

    const int length = snprintf(buffer, size, FORMAT,
                                status.currentVersion.c_str(),
                                availableJson,
                                status.availableValid ? "true" : "false",
                                status.updateAvailable ? "true" : "false",
                                checkResultName(status.lastCheck.result),
                                checkErrorJson,
                                checkFailuresJson,
                                checkAgeJson,
                                checkAtJson,
                                lastInstallResultName(status.lastInstall.result),
                                installErrorJson,
                                installAgeJson,
                                installAtJson,
                                nextCheckJson,
                                waitingJson);

    return length >= 0 && static_cast<std::size_t>(length) < size;
}

bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size,
                         ArduinoJson::Allocator &)
{
    return formatOtaStatusJson(status, buffer, size);
}
