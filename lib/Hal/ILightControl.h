#pragma once

// Switches the lights: the commanded relay state (there is no feedback from
// the relay; constitution Principle II). Only the Home Assistant link gets it
// (specs/003-home-assistant-integration, research R10); OtaUpdater and
// WifiSupervisor keep the read-only ILightState.
class ILightControl
{
public:
    virtual ~ILightControl() = default;

    // Commands the relay on. Idempotent.
    virtual void turnOn() = 0;
    // Commands the relay off. Idempotent.
    virtual void turnOff() = 0;
};
