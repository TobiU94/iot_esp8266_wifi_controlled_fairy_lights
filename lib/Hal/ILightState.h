#pragma once

// Whether the lights are on, as the core sees it: the commanded relay state,
// not a measurement (there is no feedback from the relay; constitution
// Principle II). Lets the OTA updater postpone an automatic install while the
// lights are on (specs/002-ota-check-observability, research R6).
class ILightState
{
public:
    virtual ~ILightState() = default;

    virtual bool lightsOn() const = 0;
};
