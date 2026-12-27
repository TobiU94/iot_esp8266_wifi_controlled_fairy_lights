#pragma once

#include <cstddef> // for std::size_t

#include <ArduinoJson.h>

#include "WifiSupervisor.h"

// Builds the body of GET /wifi/status from a ConnectionRecord. Plain C++
// without Arduino headers, so the exact reply is pinned by native tests
// (specs/004-wifi-reconnect/contracts/wifi-status.md).
namespace WifiStatusJson
{
    // Single source of truth for the reply format. "lastLossSeconds" is null
    // if there was no loss since boot. "firstJoinAfterSeconds" and
    // "joinedForSeconds" are always set while the lamp can answer (it is
    // joined); null otherwise. Never contains the network name, address or
    // password.
    constexpr char FORMAT[] =
        "{\n"
        "  \"firstJoinAfterSeconds\": %s,\n"
        "  \"joinedForSeconds\": %s,\n"
        "  \"losses\": %s,\n"
        "  \"lastLossSeconds\": %s,\n"
        "  \"startedBySelfRestart\": %s\n"
        "}";

    constexpr std::size_t MAX_UINT32_DIGITS = 10; // 4294967295, longer than "null"
    constexpr std::size_t MAX_UINT64_DIGITS = 20; // 18446744073709551615
    constexpr std::size_t MAX_BOOL_LENGTH = sizeof("false") - 1;

    // Size of a buffer that holds every reply the format can produce: the
    // format (sizeof counts its '\0'; its "%s" specifiers leave some slack)
    // plus the longest value of each field.
    constexpr std::size_t BUFFER_SIZE = sizeof(FORMAT) + 3 * MAX_UINT32_DIGITS + MAX_UINT64_DIGITS
                                        + MAX_BOOL_LENGTH;
}

// Writes the JSON body into `buffer` and returns true. Returns false if it
// does not fit into `size` bytes; the buffer content is then unspecified.
bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size);

// The same, taking the document's memory from `allocator`, so tests can make
// it run out (specs/005-arduinojson-formatters research R3).
bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size,
                          ArduinoJson::Allocator &allocator);
