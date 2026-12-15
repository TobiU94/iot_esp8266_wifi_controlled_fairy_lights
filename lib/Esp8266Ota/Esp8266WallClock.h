#pragma once
#include "OtaDependencies.h"

// Real time from NTP through the ESP8266 core's SNTP client, which runs in the
// background and re-syncs on its own (research R4). Never blocks.
class Esp8266WallClock : public IWallClock
{
public:
    // Starts SNTP (UTC, no time zone); call once Wi-Fi is up. NTP servers the
    // router announces through DHCP may be used as well.
    void begin();

    // The platform's time, or false while it has none yet (time(nullptr) is 0).
    bool utcNow(int64_t &epochSeconds) const override;
};
