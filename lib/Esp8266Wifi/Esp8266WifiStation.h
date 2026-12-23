#pragma once

#include "WifiDependencies.h"

// IWifiStation on the ESP8266 SDK: the lamp's saved home network
// (specs/004-wifi-reconnect/contracts/core-boundaries.md).
//
// Verification: on-device, quickstart §2 and §5: passed 2026-12-16 and
// 2026-12-21 (specs/004-wifi-reconnect/tasks.md T033, T036, T045).
class Esp8266WifiStation : public IWifiStation
{
public:
    // Call once in setup(), before the supervisor's begin(). Stops the SDK
    // from writing Wi-Fi settings to flash on every change (research R6b)
    // and keeps its own reconnect on (research R3).
    void begin();

    bool hasSavedNetwork() const override;
    void tryJoin() override;
    bool isJoined() const override;
};
