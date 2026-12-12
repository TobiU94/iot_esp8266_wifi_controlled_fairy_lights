#pragma once
#include "OtaDependencies.h"

class Esp8266FirmwareInstaller : public IFirmwareInstaller
{
public:
    FirmwareInstallOutcome install(const char *firmwareUrl) override;
};