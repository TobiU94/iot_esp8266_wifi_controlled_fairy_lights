#pragma once
#include <cstdint>
#include <string>

#include "OtaDependencies.h"

class Esp8266FirmwareInstaller : public IFirmwareInstaller
{
public:
    // headTimeoutMs bounds the wait for each redirect's response head
    // (Esp8266ResponseHeadSource); the download keeps ESPhttpUpdate's own.
    explicit Esp8266FirmwareInstaller(uint32_t headTimeoutMs);
    FirmwareInstallOutcome install(const char *firmwareUrl) override;

private:
    // Separate frames, called one after the other (stack depth).
    __attribute__((noinline)) bool findFinalUrl(const char *firmwareUrl, std::string &finalUrl, std::string &error);
    __attribute__((noinline)) FirmwareInstallOutcome installFrom(std::string finalUrl);

    uint32_t _headTimeoutMs;
};
