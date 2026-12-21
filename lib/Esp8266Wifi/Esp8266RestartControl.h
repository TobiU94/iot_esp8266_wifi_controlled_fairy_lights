#pragma once

#include <cstdint>

#include "WifiDependencies.h"

// IRestartControl on the ESP8266 (specs/004-wifi-reconnect research R7).
// restartForWifi() leaves a marker in RTC user memory, which survives a
// software restart but not a power cut. At boot the marker counts only if
// the reset reason is a software restart, so a power-on always counts as a
// power-on, and an OTA restart (no marker) as a normal start.
//
// Verification: on-device, quickstart §2 step 5 and §5 step 4 (the start-up
// line "started by self-restart: yes/no"): passed 2026-12-21
// (specs/004-wifi-reconnect/tasks.md T045). A start after an OTA install read
// "no" (T054); after a power-on, /wifi/status read startedBySelfRestart false.
class Esp8266RestartControl : public IRestartControl
{
public:
    // Call once in setup(), before the supervisor's begin(): reads the
    // marker and clears it.
    void begin();

    bool startedBySelfRestart() const override;
    void restartForWifi() override;

private:
    bool _startedBySelfRestart = false;
};
