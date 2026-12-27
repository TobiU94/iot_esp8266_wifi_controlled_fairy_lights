#pragma once

#include <cstddef> // for std::size_t

#include <ArduinoJson.h>

#include "HaLink.h"

// Builds the body of GET /ha/status from a LinkStatus, with ArduinoJson
// (specs/003-home-assistant-integration/contracts/ha-http.md, FR-021;
// specs/005-arduinojson-formatters contracts/json-outputs.md). Plain C++
// without Arduino headers, so native tests pin the reply.
namespace HaStatusJson
{
    // Room for every reply: the longest one, with every number at its maximum
    // and an address of 15 escaped quotes, needs 373 bytes (checked by
    // TheLongestReplyFitsTheBuffer).
    constexpr std::size_t BUFFER_SIZE = 512;
}

// Writes the JSON body into `buffer` and returns true. Keys in this order:
// "state", "reason" (a name or null), "failuresInARow",
// "connectedForSeconds", "lastUpSecondsAgo", "broker" (an object with
// "address" and "port", or null). Never contains the broker user or password
// (FR-022). The library escapes `"` and `\` in the address; validated
// addresses contain neither. Two-space indentation and \r\n line endings.
//
// Returns false if the document runs out of memory or the reply doesn't fit
// into `size` bytes; the buffer content is then unspecified.
bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size);

// The same, taking the document's memory from `allocator`, so tests can make
// it run out (specs/005-arduinojson-formatters research R3).
bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size,
                        ArduinoJson::Allocator &allocator);
