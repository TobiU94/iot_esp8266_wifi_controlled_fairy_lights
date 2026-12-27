#include "HaStatusJson.h"

#include <cstdint>

namespace
{
    const char *stateName(LinkPhase phase)
    {
        switch (phase)
        {
        case LinkPhase::Connecting:
            return "connecting";
        case LinkPhase::Connected:
            return "connected";
        case LinkPhase::Failing:
            return "failing";
        case LinkPhase::Off:
        default:
            return "off";
        }
    }

    // The reason's name, or nullptr for null.
    const char *reasonName(LinkReason reason)
    {
        switch (reason)
        {
        case LinkReason::Unreachable:
            return "unreachable";
        case LinkReason::LoginRefused:
            return "loginRefused";
        case LinkReason::SettingsInvalid:
            return "settingsInvalid";
        case LinkReason::None:
        default:
            return nullptr;
        }
    }

    // The value, or null if there is none. A template, so a member that
    // doesn't exist yet is created (a JsonVariant parameter would not).
    template <typename Field>
    void setOptional(Field field, bool has, std::uint64_t value)
    {
        if (has)
        {
            field.set(value);
        }
        else
        {
            field.set(nullptr);
        }
    }

    bool build(const LinkStatus &status, JsonDocument &doc, char *buffer, std::size_t size)
    {
        doc["state"] = stateName(status.state);
        doc["reason"] = reasonName(status.reason);
        doc["failuresInARow"] = status.failuresInARow;
        setOptional(doc["connectedForSeconds"], status.hasConnectedFor, status.connectedForSeconds);
        setOptional(doc["lastUpSecondsAgo"], status.hasLastUp, status.lastUpSecondsAgo);
        if (status.hasBroker)
        {
            JsonObject broker = doc["broker"].to<JsonObject>();
            // As const char *, so the library copies it up to its '\0'.
            broker["address"] = static_cast<const char *>(status.brokerAddress);
            broker["port"] = status.brokerPort;
        }
        else
        {
            doc["broker"] = nullptr;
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

bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size)
{
    JsonDocument doc;
    return build(status, doc, buffer, size);
}

bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size,
                        ArduinoJson::Allocator &allocator)
{
    JsonDocument doc(&allocator);
    return build(status, doc, buffer, size);
}
