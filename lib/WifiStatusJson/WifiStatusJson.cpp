#include "WifiStatusJson.h"

#include <cstdint>

namespace
{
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

    bool build(const ConnectionRecord &record, JsonDocument &doc, char *buffer, std::size_t size)
    {
        setOptional(doc["firstJoinAfterSeconds"], record.hasFirstJoin, record.firstJoinAfterSeconds);
        setOptional(doc["joinedForSeconds"], record.hasJoinedFor, record.joinedForSeconds);
        doc["losses"] = record.losses;
        setOptional(doc["lastLossSeconds"], record.hasLastLoss, record.lastLossSeconds);
        doc["startedBySelfRestart"] = record.startedBySelfRestart;

        // Never a partial reply (specs/005-arduinojson-formatters research R3).
        if (doc.overflowed() || measureJsonPretty(doc) + 1 > size)
        {
            return false;
        }
        serializeJsonPretty(doc, buffer, size);
        return true;
    }
}

bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size)
{
    JsonDocument doc;
    return build(record, doc, buffer, size);
}

bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size,
                          ArduinoJson::Allocator &allocator)
{
    JsonDocument doc(&allocator);
    return build(record, doc, buffer, size);
}
