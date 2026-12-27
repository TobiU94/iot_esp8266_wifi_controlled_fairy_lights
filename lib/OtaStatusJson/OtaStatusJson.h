#pragma once

#include <cstddef> // for std::size_t

#include <ArduinoJson.h>

#include "OtaUpdater.h"

// Builds the body of GET /ota/status from an OtaStatus with ArduinoJson, a pure
// library (constitution Principle I). Plain C++ without Arduino headers, so the
// reply is pinned by native tests.
namespace OtaStatusJson
{
    // The running version comes from the build and has no enforced limit. The
    // buffer guarantees room for one this long (LargestReplyFits); a far longer
    // one gives an error instead of a cut-off reply.
    constexpr std::size_t MAX_CURRENT_LENGTH = 64;

    // Size of the buffer the web server provides. A plain value: the longest
    // reply is pinned against it by the native test LargestReplyFits
    // (specs/005-arduinojson-formatters research R2).
    constexpr std::size_t BUFFER_SIZE = 1024;
}

// Writes the JSON body into `buffer` and returns true. Returns false if the
// reply can't be built completely: memory ran out, or it doesn't fit into
// `size` bytes. The buffer content is then unspecified, and nothing may be
// sent from it.
//
// Content: specs/002-ota-check-observability/contracts/ota-status.md. Layout:
// specs/005-arduinojson-formatters/contracts/json-outputs.md (readable, \r\n
// line endings, nested objects on their own lines).
// - "available" is the release version, or null if version.txt was invalid or
//   unreachable (raw remote text is never echoed into the JSON).
// - "lastCheck" and "lastInstall" are stored, not live, so they are reported
//   even if version.txt is unreachable right now. "error" is null unless the
//   check or install failed. "at" is the event's UTC time, or null until the
//   lamp knows a plausible real time.
// - "nextCheckInSeconds" is 0 when the next automatic check is due now, or
//   before the first one.
// - "waitingUpdate" is {"version": "..."} while an update waits for the lights
//   to be switched off, else null.
//
// The library escapes '"' and '\', but not every control character. The
// running version must therefore contain none; the built-in one
// (FIRMWARE_VERSION) is checked at build time (include/BuildInfo.h,
// specs/005-arduinojson-formatters research R6). The other texts are clean at
// their source: error texts from OtaUpdater, release versions from
// ReleaseVersion, times from UtcTime.
bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size);

// The same, with the document's memory taken from `allocator`. For tests,
// which use it to make memory run out (specs/005-arduinojson-formatters
// research R3).
bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size,
                         ArduinoJson::Allocator &allocator);
