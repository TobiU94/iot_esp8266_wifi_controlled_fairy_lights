#pragma once

#include <cstddef> // for std::size_t

#include <ArduinoJson.h>

#include "HaLink.h"

// Builds the body of GET /ha/status from a LinkStatus. Plain C++ without
// Arduino headers, so the exact reply is pinned by native tests
// (specs/003-home-assistant-integration/contracts/ha-http.md, FR-021).
namespace HaStatusJson
{
    // Single source of truth for the reply format. "reason" is a quoted
    // string or null; "broker" is an object or null. Never contains the
    // broker user or password (FR-022).
    constexpr char FORMAT[] =
        "{\n"
        "  \"state\": \"%s\",\n"
        "  \"reason\": %s,\n"
        "  \"failuresInARow\": %s,\n"
        "  \"connectedForSeconds\": %s,\n"
        "  \"lastUpSecondsAgo\": %s,\n"
        "  \"broker\": %s\n"
        "}";

    constexpr std::size_t MAX_STATE_LENGTH = sizeof("connecting") - 1;
    constexpr std::size_t MAX_REASON_LENGTH = sizeof("\"settingsInvalid\"") - 1;
    constexpr std::size_t MAX_UINT32_DIGITS = 10; // 4294967295, longer than "null"
    constexpr std::size_t MAX_UINT64_DIGITS = 20; // 18446744073709551615

    // The broker object; each address character takes at most two bytes
    // escaped.
    constexpr char BROKER_FORMAT[] = "{ \"address\": \"%s\", \"port\": %s }";
    constexpr std::size_t MAX_ESCAPED_ADDRESS = 2 * BrokerSettings::ADDRESS_MAX;
    constexpr std::size_t MAX_PORT_DIGITS = 5;
    constexpr std::size_t BROKER_BUFFER_SIZE = sizeof(BROKER_FORMAT) + MAX_ESCAPED_ADDRESS + MAX_PORT_DIGITS;

    // Size of a buffer that holds every reply the format can produce: the
    // format (sizeof counts its '\0'; its "%s" specifiers leave some slack)
    // plus the longest value of each field.
    constexpr std::size_t BUFFER_SIZE = sizeof(FORMAT) + MAX_STATE_LENGTH + MAX_REASON_LENGTH
                                        + MAX_UINT32_DIGITS + 2 * MAX_UINT64_DIGITS + BROKER_BUFFER_SIZE;
}

// Writes the JSON body into `buffer` and returns true. Returns false if it
// does not fit into `size` bytes; the buffer content is then unspecified.
bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size);

// The same, taking the document's memory from `allocator`, so tests can make
// it run out (specs/005-arduinojson-formatters research R3).
bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size,
                        ArduinoJson::Allocator &allocator);
