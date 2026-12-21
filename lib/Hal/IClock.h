#pragma once

#include <cstdint>

// Milliseconds since start, as the platform counts them. Wraps around after
// about 49.7 days like the ESP8266's millis(); callers use wrap-safe
// subtraction. Shared by the OTA updater and the Wi-Fi supervisor
// (specs/004-wifi-reconnect, research R11).
class IClock
{
public:
    virtual ~IClock() = default;

    virtual uint32_t millis() const = 0; // uint32_t to match ESP8266's millis() return type
};
