#pragma once

#include <cstdint>

#include "IClock.h"
#include "ILightState.h"

// Fakes for the shared lib/Hal contracts, used by the OTA updater and the
// Wi-Fi supervisor suites. Fakes, not mocks: tests set their state directly
// and expect no calls.

// Covers the full uint32_t range, so it wraps like the ESP8266's millis().
class FakeClock : public IClock
{
public:
    uint32_t currentMs = 0;

    uint32_t millis() const override
    {
        return currentMs;
    }
};

// The lights as the core sees them (the commanded relay state); a test sets
// `on` directly.
class FakeLightState : public ILightState
{
public:
    bool on = false;

    bool lightsOn() const override
    {
        return on;
    }
};
