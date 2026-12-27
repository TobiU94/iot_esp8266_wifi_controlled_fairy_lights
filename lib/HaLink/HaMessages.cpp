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

    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size)
    {
        if (std::strlen(version) > VERSION_MAX || std::strlen(address) > ADDRESS_MAX)
        {
            return false;
        }
        // JSON string escaping for the one value that isn't the firmware's
        // own fixed text. The version comes from the build; control
        // characters never belong in it and become '?'.
        char escaped[2 * VERSION_MAX + 1];
        std::size_t length = 0;
        for (const char *c = version; *c != '\0'; ++c)
        {
            if (*c == '"' || *c == '\\')
            {
                escaped[length++] = '\\';
                escaped[length++] = *c;
            }
            else if (static_cast<unsigned char>(*c) < 0x20)
            {
                escaped[length++] = '?';
            }
            else
            {
                escaped[length++] = *c;
            }
        }
        escaped[length] = '\0';

        const int written = std::snprintf(buffer, size, CONFIG_FORMAT, identity.id, identity.id, identity.id,
                                          identity.deviceName, escaped, address);
        return written >= 0 && static_cast<std::size_t>(written) < size;
    }

    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size, ArduinoJson::Allocator &allocator)
    {
        (void)allocator; // not used yet
        return formatDiscoveryConfig(identity, version, address, buffer, size);
    }
}
