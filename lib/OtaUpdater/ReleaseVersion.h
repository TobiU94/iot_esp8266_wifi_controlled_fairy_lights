#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// A released firmware version: exactly MAJOR.MINOR.PATCH, the only form CI
// publishes in version.txt. Each part is a SemVer 2.0.0 numeric identifier
// (digits only, no leading zeros) that fits a uint32_t. Anything else, such as
// a "v" prefix, a pre-release ("-dev.7") or build suffix ("+abc"), whitespace,
// or an empty string, is not a release version (constitution Principle III:
// unparseable versions are invalid, never newer).
struct ReleaseVersion
{
    // Longest text that can be a release version: three 10-digit uint32_t
    // parts and two dots. Longer input is rejected without being parsed.
    static constexpr std::size_t MAX_LENGTH = 32;

    uint32_t major = 0;
    uint32_t minor = 0;
    uint32_t patch = 0;

    // Returns true and fills `version` if `text` is a release version;
    // returns false and leaves `version` untouched otherwise.
    static bool parse(const std::string &text, ReleaseVersion &version);

    bool isNewerThan(const ReleaseVersion &other) const;
};
