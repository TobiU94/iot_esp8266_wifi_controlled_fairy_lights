#pragma once

// True if `text` has no character below 0x20 (a control character). The running
// version reaches JSON in /ota/status and in the Home Assistant discovery config.
// ArduinoJson escapes only some control characters and writes the others raw, so
// the version must have none (specs/005-arduinojson-formatters research R6).
constexpr bool hasNoControlCharacters(const char *text)
{
    for (; *text != '\0'; ++text)
    {
        if (static_cast<unsigned char>(*text) < 0x20)
        {
            return false;
        }
    }
    return true;
}

// Fallback macros if not injected by the build system / IDE
#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "0.0.0-dev"
#endif

static_assert(hasNoControlCharacters(FIRMWARE_VERSION),
              "FIRMWARE_VERSION must not contain control characters: it is written into "
              "JSON (specs/005-arduinojson-formatters research R6)");

#ifndef GIT_COMMIT_HASH
#define GIT_COMMIT_HASH "SoMe__RaNdOm__HaSh"
#endif

#ifndef BUILD_TIMESTAMP
#define BUILD_TIMESTAMP __DATE__ " " __TIME__
#endif

struct BuildInfo
{
    const char *firmwareVersion = FIRMWARE_VERSION;
    const char *gitCommitHash = GIT_COMMIT_HASH;
    const char *buildTimestamp = BUILD_TIMESTAMP;

    constexpr BuildInfo() = default;
    constexpr BuildInfo(const char *firmwareVersion, const char *gitCommitHash, const char *buildTimestamp)
        : firmwareVersion(firmwareVersion), gitCommitHash(gitCommitHash), buildTimestamp(buildTimestamp) {};
};