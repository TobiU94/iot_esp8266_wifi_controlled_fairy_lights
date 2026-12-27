#include "OtaStatusJson.h"

#include <string>

#include "UtcTime.h"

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

    // The setters below take the member as the library hands it out
    // (doc["key"]), so setting it creates the key; a JsonVariant made from a
    // missing key would be null and create nothing.

    // An age in whole seconds, or null if there was no such event.
    template <typename Field>
    void setAge(Field field, const EventAge &age)
    {
        if (age.happened)
        {
            field.set(age.agoSeconds);
        }
        else
        {
            field.set(nullptr);
        }
    }

    // The event's UTC time in ISO 8601, or null.
    template <typename Field>
    void setAt(Field field, const EventAge &age)
    {
        if (age.atKnown)
        {
            char iso[UtcTime::ISO_BUFFER_SIZE];
            UtcTime::formatIso(age.atEpochSeconds, iso);
            field.set(static_cast<const char *>(iso)); // copied into the document
        }
        else
        {
            field.set(nullptr);
        }
    }

    // An error text, or null.
    template <typename Field>
    void setError(Field field, bool present, const std::string &error)
    {
        if (present)
        {
            field.set(error);
        }
        else
        {
            field.set(nullptr);
        }
    }

    // Fills `doc` in the contract's key order and writes it into `buffer`.
    bool build(const OtaStatus &status, JsonDocument &doc, char *buffer, std::size_t size)
    {
        doc["current"] = status.currentVersion;
        if (status.availableValid)
        {
            doc["available"] = status.availableVersion;
        }
        else
        {
            doc["available"] = nullptr;
        }
        doc["availableValid"] = status.availableValid;
        doc["updateAvailable"] = status.updateAvailable;

        JsonObject check = doc["lastCheck"].to<JsonObject>();
        check["result"] = checkResultName(status.lastCheck.result);
        setError(check["error"], status.lastCheck.result == CheckResult::FetchFailed, status.lastCheck.error);
        check["consecutiveFailures"] = status.lastCheck.consecutiveFailures;
        setAge(check["agoSeconds"], status.lastCheck.age);
        setAt(check["at"], status.lastCheck.age);

        JsonObject install = doc["lastInstall"].to<JsonObject>();
        install["result"] = lastInstallResultName(status.lastInstall.result);
        setError(install["error"], status.lastInstall.result == LastInstallResult::Failed, status.lastInstall.error);
        setAge(install["agoSeconds"], status.lastInstall.age);
        setAt(install["at"], status.lastInstall.age);

        doc["nextCheckInSeconds"] = status.nextCheckInSeconds;
        if (status.waitingUpdate.waiting)
        {
            doc["waitingUpdate"]["version"] = status.waitingUpdate.version;
        }
        else
        {
            doc["waitingUpdate"] = nullptr;
        }

        // Never a partial reply (specs/005-arduinojson-formatters research R3).
        if (doc.overflowed() || measureJsonPretty(doc) + 1 > size)
        {
            return false;
        }
        serializeJsonPretty(doc, buffer, size);
        return true;
    }
}

bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size)
{
    JsonDocument doc;
    return build(status, doc, buffer, size);
}

bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size,
                         ArduinoJson::Allocator &allocator)
{
    JsonDocument doc(&allocator);
    return build(status, doc, buffer, size);
}
