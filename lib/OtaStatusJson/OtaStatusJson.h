#pragma once

#include <cstddef> // for std::size_t

#include "OtaUpdater.h"
#include "ReleaseVersion.h"

// Builds the body of GET /ota/status from an OtaStatus. Plain C++ without
// Arduino headers, so the exact reply is pinned by native tests
// (specs/002-ota-check-observability/contracts/ota-status.md).
namespace OtaStatusJson
{
    // Single source of truth for the reply format. "available" is a quoted
    // release version, or null if version.txt was invalid or unreachable (raw
    // remote text is never echoed into the JSON). "lastInstall" is stored, not
    // live, so it is reported even if version.txt is unreachable right now.
    constexpr char FORMAT[] =
        "{\n"
        "  \"current\": \"%s\",\n"
        "  \"available\": %s,\n"
        "  \"availableValid\": %s,\n"
        "  \"updateAvailable\": %s,\n"
        "  \"lastInstall\": {\n"
        "    \"result\": \"%s\",\n"
        "    \"error\": %s\n"
        "  }\n"
        "}";

    // The running version comes from the build and has no enforced limit: a
    // version longer than this may not fit, which gives an error instead of a
    // cut-off reply.
    constexpr std::size_t MAX_CURRENT_LENGTH = 64;

    // Longest value of each field, as written into the JSON.
    constexpr std::size_t MAX_QUOTED_VERSION_LENGTH = ReleaseVersion::MAX_LENGTH + 2; // + quotes
    constexpr std::size_t MAX_QUOTED_ERROR_LENGTH = LastInstall::MAX_ERROR_LENGTH + 2;  // + quotes
    constexpr std::size_t MAX_BOOL_LENGTH = sizeof("false") - 1;
    constexpr std::size_t MAX_RESULT_LENGTH = sizeof("succeeded") - 1;

    // Size of a buffer that holds every reply the format can produce: the
    // format (sizeof counts its '\0'; its "%s" specifiers leave some slack)
    // plus the longest value of each field (counted with a '\0' each, as in
    // v0.4.0).
    constexpr std::size_t BUFFER_SIZE = sizeof(FORMAT) + MAX_CURRENT_LENGTH + (MAX_QUOTED_VERSION_LENGTH + 1)
                                        + 2 * MAX_BOOL_LENGTH + MAX_RESULT_LENGTH + (MAX_QUOTED_ERROR_LENGTH + 1);
}

// Writes the JSON body into `buffer` and returns true. Returns false if it
// does not fit into `size` bytes; the buffer content is then unspecified.
bool formatOtaStatusJson(const OtaStatus &status, char *buffer, std::size_t size);
