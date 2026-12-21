#include "LampIdentity.h"

#include <cstdio>

LampIdentity makeLampIdentity(const std::uint8_t (&mac)[LampIdentity::MAC_LENGTH])
{
    LampIdentity identity{};
    std::snprintf(identity.id, sizeof(identity.id), "fairylights_%02x%02x%02x%02x%02x%02x",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    std::snprintf(identity.suffix, sizeof(identity.suffix), "%02X%02X%02X", mac[3], mac[4], mac[5]);
    std::snprintf(identity.deviceName, sizeof(identity.deviceName), "Fairy Lights %s", identity.suffix);
    return identity;
}
