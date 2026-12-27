#pragma once

#include <cstddef> // for std::size_t

#include <ArduinoJson.h>

#include "WifiSupervisor.h"

// Builds the body of GET /wifi/status from a ConnectionRecord, with ArduinoJson
// (specs/004-wifi-reconnect/contracts/wifi-status.md,
// specs/005-arduinojson-formatters contracts/json-outputs.md). Plain C++
// without Arduino headers, so native tests pin the reply.
namespace WifiStatusJson
{
    // Room for every reply: the longest one, with every number at its
    // maximum, needs 181 bytes (checked by LongestReplyFitsTheBuffer).
    constexpr std::size_t BUFFER_SIZE = 256;
}

// Writes the JSON body into `buffer` and returns true. Keys in this order:
// "firstJoinAfterSeconds", "joinedForSeconds", "losses", "lastLossSeconds",
// "startedBySelfRestart". "lastLossSeconds" is null if there was no loss since
// boot. "firstJoinAfterSeconds" and "joinedForSeconds" are always set while
// the lamp can answer (it is joined); null otherwise. Never contains the
// network name, address or password. Two-space indentation and \r\n line
// endings.
//
// Returns false if the document runs out of memory or the reply doesn't fit
// into `size` bytes; the buffer content is then unspecified.
bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size);

// The same, taking the document's memory from `allocator`, so tests can make
// it run out (specs/005-arduinojson-formatters research R3).
bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size,
                          ArduinoJson::Allocator &allocator);
