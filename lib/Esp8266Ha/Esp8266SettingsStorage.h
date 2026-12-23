#pragma once

#include "BrokerSettingsDependencies.h"

// ISettingsStorage on the ESP8266's EEPROM emulation: the 4 KB flash sector
// at 0x3FB000, outside the sketch and OTA area, so the settings survive
// firmware updates (specs/003-home-assistant-integration research R7).
//
// The RAM copy that EEPROM keeps exists only inside read() and write():
// both call EEPROM.begin() and end(). write() erases and writes the sector
// only if a byte changed (the core's EEPROM tracks that), which takes tens
// of ms. EEPROM.begin() can't report a failed flash read, so read() returns
// true; the codec's CRC catches unreadable content.
//
// Verification: on-device, quickstart §3 steps 4-5: passed 2026-12-21
// (specs/003-home-assistant-integration/tasks.md T023): the settings
// survived an RTS reset and a USB re-flash. §9 passed 2026-12-23 (T071,
// T072): the settings survived OTA updates to v0.6.0 and v0.7.0.
class Esp8266SettingsStorage : public ISettingsStorage
{
public:
    bool read(std::uint8_t *buffer, std::size_t length) override;
    bool write(const std::uint8_t *buffer, std::size_t length) override;
};
