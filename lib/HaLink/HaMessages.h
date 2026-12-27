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

    // Room for every config the build allows: the longest version (each
    // character escaped to two) and the longest address need fewer than 500
    // bytes (spec 005 data-model.md "Formatter.Reply buffers"; checked by
    // LongestConfigFitsTheBuffer).
    constexpr std::size_t CONFIG_BUFFER_SIZE = 512;

    // The four topics of one lamp.
    struct Topics
    {
        char config[sizeof("homeassistant/light/") - 1 + ID_LENGTH + sizeof("/config")];
        char availability[sizeof("fairylights/") - 1 + ID_LENGTH + sizeof("/availability")];
        char state[sizeof("fairylights/") - 1 + ID_LENGTH + sizeof("/state")];
        char command[sizeof("fairylights/") - 1 + ID_LENGTH + sizeof("/set")];
    };

    Topics makeTopics(const LampIdentity &identity);

    // Writes the discovery config into `buffer` and returns true. It is built
    // with ArduinoJson (spec 005): no whitespace, abbreviated keys, no
    // brightness or color keys (an on/off light, FR-001), and "name": null so
    // the entity takes the device name (FR-003). The library escapes `"` and
    // `\` in the version. The version must contain no control characters:
    // the library would write most of them raw. The build checks that for
    // the built-in one (include/BuildInfo.h; spec 005 research R6).
    //
    // Returns false, and writes nothing usable, if the version or address is
    // longer than its _MAX, the document runs out of memory, or the config
    // doesn't fit into `size` bytes.
    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size);

    // The same, taking the document's memory from `allocator`, so tests can
    // make it run out (spec 005 research R3).
    bool formatDiscoveryConfig(const LampIdentity &identity, const char *version, const char *address,
                               char *buffer, std::size_t size, ArduinoJson::Allocator &allocator);
}
