#pragma once

#include <cstddef> // for std::size_t
#include <cstdint>

// Who the lamp is to Home Assistant, built once at start from the station MAC
// address and never changed (specs/003-home-assistant-integration, data-model.md
// "LampIdentity", research R6). Plain C++, no Arduino headers.
struct LampIdentity
{
    static constexpr std::size_t MAC_LENGTH = 6;
    static constexpr std::size_t SUFFIX_DIGITS = 6;

    // "fairylights_" + 12 lowercase hex digits of the MAC. MQTT client ID,
    // topic segment, HA unique ID and device identifier (FR-002).
    char id[sizeof("fairylights_") - 1 + 2 * MAC_LENGTH + 1];
    // The last 6 hex digits, upper case, e.g. "7AD611": the router's default
    // name is ESP-<suffix>. Shown on the help page (/) (FR-003).
    char suffix[SUFFIX_DIGITS + 1];
    // "Fairy Lights " + suffix: the HA device name (FR-003).
    char deviceName[sizeof("Fairy Lights ") - 1 + SUFFIX_DIGITS + 1];
};

// Builds the identity from the 6 bytes of the station MAC address.
LampIdentity makeLampIdentity(const std::uint8_t (&mac)[LampIdentity::MAC_LENGTH]);
