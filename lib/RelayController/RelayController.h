#pragma once
#include <stdint.h>
#include "IHal.h" // using IHal.h interface to make RelayController platfrom independent
#include "ILightControl.h"
#include "ILightState.h"

class RelayController : public ILightControl, public ILightState
{
public:
    RelayController(IHal &hal, uint8_t pin); // no 'explicit' needed: 2 args, compiler will not do any dynamic type casting

    void begin();
    // ILightControl
    void turnOn() override;
    void turnOff() override;

    bool isOn() const;

    // ILightState: the commanded state, the same as isOn() (no feedback from the relay).
    bool lightsOn() const override;

private:
    IHal &_hal; // reference: can't be null, doesn't own it
    uint8_t _pin;
    bool _isOn;
};