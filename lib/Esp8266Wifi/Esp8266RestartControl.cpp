#include "Esp8266RestartControl.h"

#include <Arduino.h>
#include <user_interface.h>

namespace
{
    // RTC user memory block (4 bytes each, 0..127); nothing else in the
    // firmware uses this area.
    constexpr uint32_t MARKER_BLOCK = 0;
    constexpr uint32_t MARKER_WIFI_RESTART = 0x57694669; // "WiFi"
}

void Esp8266RestartControl::begin()
{
    uint32_t marker = 0;
    const bool read = ESP.rtcUserMemoryRead(MARKER_BLOCK, &marker, sizeof(marker));

    const rst_info *reset = ESP.getResetInfoPtr();
    const bool softRestart = reset != nullptr && reset->reason == REASON_SOFT_RESTART;

    // A missing or garbled marker counts as a power-on (spec failure table).
    _startedBySelfRestart = read && softRestart && marker == MARKER_WIFI_RESTART;

    uint32_t cleared = 0;
    ESP.rtcUserMemoryWrite(MARKER_BLOCK, &cleared, sizeof(cleared));
}

bool Esp8266RestartControl::startedBySelfRestart() const
{
    return _startedBySelfRestart;
}

void Esp8266RestartControl::restartForWifi()
{
    uint32_t marker = MARKER_WIFI_RESTART;
    ESP.rtcUserMemoryWrite(MARKER_BLOCK, &marker, sizeof(marker));
    ESP.restart();
}
