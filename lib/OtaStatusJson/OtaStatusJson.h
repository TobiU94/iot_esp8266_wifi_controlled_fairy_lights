#pragma once

#include <cstddef> // for std::size_t

#include <ArduinoJson.h>

#include "OtaUpdater.h"
#include "ReleaseVersion.h"
#include "UtcTime.h"

// Builds the body of GET /ota/status from an OtaStatus. Plain C++ without
// Arduino headers, so the exact reply is pinned by native tests
// (specs/002-ota-check-observability/contracts/ota-status.md).
namespace OtaStatusJson
{
    // Single source of truth for the reply format
    // (specs/002-ota-check-observability/contracts/ota-status.md).
    // "available" is a quoted release version, or null if version.txt was
    // invalid or unreachable (raw remote text is never echoed into the JSON).
    // "lastCheck" and "lastInstall" are stored, not live, so they are
    // reported even if version.txt is unreachable right now. "at" is the
    // event's UTC time, or null until the lamp knows a plausible real time. "nextCheckInSeconds" is 0 when the
    // next automatic check is due now, or before the first one.
    // "waitingUpdate" is {"version": "..."} while an update waits for the
    // lights to be switched off, else null.
    constexpr char FORMAT[] =
        "{\n"
        "  \"current\": \"%s\",\n"
        "  \"available\": %s,\n"
        "  \"availableValid\": %s,\n"
        "  \"updateAvailable\": %s,\n"
        "  \"lastCheck\": {\n"
        "    \"result\": \"%s\",\n"
        "    \"error\": %s,\n"
        "    \"consecutiveFailures\": %s,\n"
        "    \"agoSeconds\": %s,\n"
        "    \"at\": %s\n"
        "  },\n"
        "  \"lastInstall\": {\n"
        "    \"result\": \"%s\",\n"
        "    \"error\": %s,\n"
        "    \"agoSeconds\": %s,\n"
        "    \"at\": %s\n"
        "  },\n"
        "  \"nextCheckInSeconds\": %s,\n"
        "  \"waitingUpdate\": %s\n"
        "}";

    // The running version comes from the build and has no enforced limit: a
    // version longer than this may not fit, which gives an error instead of a
    // cut-off reply.
    constexpr std::size_t MAX_CURRENT_LENGTH = 64;

    // Longest value of each field, as written into the JSON.
    constexpr std::size_t MAX_QUOTED_VERSION_LENGTH = ReleaseVersion::MAX_LENGTH + 2; // + quotes
    constexpr std::size_t MAX_QUOTED_ERROR_LENGTH = MAX_REPORTED_ERROR_LENGTH + 2;    // + quotes
    constexpr std::size_t MAX_BOOL_LENGTH = sizeof("false") - 1;
    constexpr std::size_t MAX_CHECK_RESULT_LENGTH = sizeof("invalidVersion") - 1;
    constexpr std::size_t MAX_INSTALL_RESULT_LENGTH = sizeof("succeeded") - 1;
    constexpr std::size_t MAX_UINT32_DIGITS = 10; // 4294967295
    constexpr std::size_t MAX_UINT64_DIGITS = 20; // 18446744073709551615, longer than "null"
    constexpr std::size_t MAX_QUOTED_AT_LENGTH = UtcTime::ISO_BUFFER_SIZE - 1 + 2; // + quotes, longer than "null"
    constexpr std::size_t MAX_WAITING_UPDATE_LENGTH = sizeof("{\"version\": \"\"}") - 1 + ReleaseVersion::MAX_LENGTH;

    // Size of a buffer that holds every reply the format can produce: the
    // format (sizeof counts its '\0'; its "%s" specifiers leave some slack)
    // plus the longest value of each field (each counted with a '\0').
    constexpr std::size_t BUFFER_SIZE = sizeof(FORMAT) + MAX_CURRENT_LENGTH + (MAX_QUOTED_VERSION_LENGTH + 1)
                                        + 2 * MAX_BOOL_LENGTH
                                        + MAX_CHECK_RESULT_LENGTH + (MAX_QUOTED_ERROR_LENGTH + 1)
                                        + (MAX_UINT32_DIGITS + 1) + (MAX_UINT64_DIGITS + 1)
                                        + MAX_INSTALL_RESULT_LENGTH + (MAX_QUOTED_ERROR_LENGTH + 1)
                                        + (MAX_UINT64_DIGITS + 1)
                                        + (MAX_UINT32_DIGITS + 1)
                                        + (MAX_WAITING_UPDATE_LENGTH + 1)
                                        + 2 * (MAX_QUOTED_AT_LENGTH + 1);
}

// Writes the JSON body into `buffer` and returns true. Returns false if it
// does not fit into `size` bytes; the buffer content is then unspecified.
bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size);

// The same, with the document's memory taken from `allocator`. For tests,
// which use it to make memory run out (specs/005-arduinojson-formatters
// research R3).
bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size,
                         ArduinoJson::Allocator &allocator);
