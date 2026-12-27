#pragma once

#include <cstddef>

#include <ArduinoJson.h>

#include "LampIdentity.h"

// The MQTT topics and the Home Assistant discovery config of one lamp
// (specs/003-home-assistant-integration/contracts/mqtt-topics.md, research
// R5). Plain C++, no Arduino headers.
namespace HaMessages
{
    // HA's start-up message ("online") arrives here (FR-004).
    constexpr char HA_STATUS_TOPIC[] = "homeassistant/status";

    constexpr char ONLINE[] = "online";
    constexpr char OFFLINE[] = "offline";
    constexpr char ON[] = "ON";
    constexpr char OFF[] = "OFF";

    constexpr std::size_t ID_LENGTH = sizeof(LampIdentity::id) - 1;

    // Longest values the config takes.
    constexpr std::size_t VERSION_MAX = 64;
    constexpr std::size_t ADDRESS_MAX = 15; // dotted IPv4

    // Single source of truth for the config: no whitespace, abbreviated keys,
    // no brightness or color keys (an on/off light, FR-001), "name": null so
    // the entity takes the device name (FR-003). The specifiers are, in
    // order: the ID (topic base), the ID (unique ID), the ID (device
    // identifier), the device name, the firmware version (JSON-escaped) and
    // the lamp's address.
    constexpr char CONFIG_FORMAT[] =
        "{\"~\":\"fairylights/%s\",\"name\":null,\"uniq_id\":\"%s\","
        "\"cmd_t\":\"~/set\",\"stat_t\":\"~/state\",\"avty_t\":\"~/availability\","
        "\"ic\":\"mdi:string-lights\","
        "\"dev\":{\"ids\":[\"%s\"],\"name\":\"%s\",\"mf\":\"DIY\","
        "\"mdl\":\"Fairy light bottle lamp (state = last command, no feedback)\","
        "\"sw\":\"%s\",\"cu\":\"http://%s/\"}}";

    // Every config the format can produce: three IDs, the device name, the
    // version with every character escaped to two, and the address.
    constexpr std::size_t CONFIG_BUFFER_SIZE = sizeof(CONFIG_FORMAT) + 3 * ID_LENGTH
                                               + (sizeof(LampIdentity::deviceName) - 1) + 2 * VERSION_MAX
                                               + ADDRESS_MAX;

    // The four topics of one lamp.
    struct Topics
    {
        char config[sizeof("homeassistant/light/") - 1 + ID_LENGTH + sizeof("/config")];
        char availability[sizeof("fairylights/") - 1 + ID_LENGTH + sizeof("/availability")];
        char state[sizeof("fairylights/") - 1 + ID_LENGTH + sizeof("/state")];
        char command[sizeof("fairylights/") - 1 + ID_LENGTH + sizeof("/set")];
    };

    Topics makeTopics(const LampIdentity &identity);

    // Writes the config into `buffer` and returns true. Returns false if the
    // version or address is longer than its _MAX, or the config doesn't fit
    // into `size` bytes. `"` and `\` in the version are escaped; control
    // characters become '?'.
    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size);

    // The same, taking the document's memory from `allocator`, so tests can
    // make it run out (spec 005 research R3).
    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size, ArduinoJson::Allocator &allocator);
}
