#pragma once

#include <string> // use std::string to avoid Arduino.h's String dtype; must compile natively
#include <cstdint>

// Result of one lookup of the published version (version.txt).
struct VersionFetch
{
    bool ok = false;
    // The body of version.txt, whitespace-trimmed, if ok. Not yet validated:
    // the core checks whether it is a release version.
    std::string version;
    // Why the lookup failed, as plain text (for example "connection refused"
    // or "HTTP 404"), if !ok; else empty. Raw: the core shortens and
    // sanitizes it before reporting it.
    std::string error;
};

class IVersionSource
{
public:
    virtual ~IVersionSource() = default;
    virtual VersionFetch fetchAvailableVersion() = 0;
};

enum class FirmwareUpdateResult
{
    Failed,
    NoUpdate,
    Succeeded
};

// Outcome of one install attempt.
struct FirmwareInstallOutcome
{
    FirmwareUpdateResult result = FirmwareUpdateResult::Failed;
    // The installer's reason for a failure, as plain text (for example
    // "File Not Found (404)"). Empty unless result is Failed.
    std::string error;
};

class IFirmwareInstaller
{
public:
    virtual ~IFirmwareInstaller() = default;

    virtual FirmwareInstallOutcome install(const char *firmwareUrl) = 0;
};

class IClock
{
public:
    virtual ~IClock() = default;

    virtual uint32_t millis() const = 0; // uint_32_t to later match ESP8266's millis() return type
};