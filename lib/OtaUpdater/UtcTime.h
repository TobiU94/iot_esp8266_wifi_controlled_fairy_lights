#pragma once

#include <cstdint>

// Pure UTC time helpers for the status report (specs/002-ota-check-observability,
// research R4, R5). Plain C++ with days-from-civil arithmetic, no gmtime(), so
// they run in native tests.
namespace UtcTime
{
    // Floor for builds without a machine-readable build time: 2026-12-13T00:00:00Z.
    constexpr int64_t FIXED_PLAUSIBILITY_FLOOR = 1797120000;

    // Length of "YYYY-MM-DDTHH:MM:SSZ" plus '\0'.
    constexpr int ISO_BUFFER_SIZE = 21;

    // Writes `epochSeconds` (UTC seconds since 1970, >= 0, year <= 9999) as
    // "YYYY-MM-DDTHH:MM:SSZ".
    void formatIso(int64_t epochSeconds, char (&out)[ISO_BUFFER_SIZE]);

    // Parses a build timestamp "YYYY-MM-DDTHH:MM:SS" (UTC, as CI writes it).
    // Returns false for any other form or an out-of-range field.
    bool parseBuildTimestamp(const char *text, int64_t &epochSeconds);

    // Earliest real time the lamp accepts as plausible: the build time if
    // `buildTimestamp` parses, else FIXED_PLAUSIBILITY_FLOOR.
    int64_t plausibilityFloor(const char *buildTimestamp);
}
