#include "HaMessages.h"

#include <cstdio>
#include <cstring>

namespace HaMessages
{
    Topics makeTopics(const LampIdentity &identity)
    {
        Topics topics;
        std::snprintf(topics.config, sizeof(topics.config), "homeassistant/light/%s/config", identity.id);
        std::snprintf(topics.availability, sizeof(topics.availability), "fairylights/%s/availability", identity.id);
        std::snprintf(topics.state, sizeof(topics.state), "fairylights/%s/state", identity.id);
        std::snprintf(topics.command, sizeof(topics.command), "fairylights/%s/set", identity.id);
        return topics;
    }

    namespace
    {
        bool build(const LampIdentity &identity, const char *version, const char *address, JsonDocument &doc,
                   char *buffer, std::size_t size)
        {
            if (std::strlen(version) > VERSION_MAX || std::strlen(address) > ADDRESS_MAX)
            {
                return false;
            }
            char topicBase[sizeof("fairylights/") - 1 + ID_LENGTH + 1];
            std::snprintf(topicBase, sizeof(topicBase), "fairylights/%s", identity.id);
            char url[sizeof("http:///") - 1 + ADDRESS_MAX + 1];
            std::snprintf(url, sizeof(url), "http://%s/", address);

            // Keys in the order of contracts/mqtt-topics.md (spec 003). The char
            // arrays are passed as const char *, so the library copies them up
            // to their '\0' instead of taking them for string literals.
            doc["~"] = static_cast<const char *>(topicBase);
            doc["name"] = nullptr;
            doc["uniq_id"] = static_cast<const char *>(identity.id);
            doc["cmd_t"] = "~/set";
            doc["stat_t"] = "~/state";
            doc["avty_t"] = "~/availability";
            doc["ic"] = "mdi:string-lights";
            JsonObject dev = doc["dev"].to<JsonObject>();
            dev["ids"].to<JsonArray>().add(static_cast<const char *>(identity.id));
            dev["name"] = static_cast<const char *>(identity.deviceName);
            dev["mf"] = "DIY";
            dev["mdl"] = "Fairy light bottle lamp (state = last command, no feedback)";
            dev["sw"] = version;
            dev["cu"] = static_cast<const char *>(url);

            // Never a partial config (spec 005 research R3).
            if (doc.overflowed() || measureJson(doc) + 1 > size)
            {
                return false;
            }
            serializeJson(doc, buffer, size);
            return true;
        }
    }

    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size)
    {
        JsonDocument doc;
        return build(identity, version, address, doc, buffer, size);
    }

    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size, ArduinoJson::Allocator &allocator)
    {
        JsonDocument doc(&allocator);
        return build(identity, version, address, doc, buffer, size);
    }
}
