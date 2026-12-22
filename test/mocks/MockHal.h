#pragma once

#include <gmock/gmock.h>

#include "IHal.h"
#include "ILightControl.h"

// GoogleMock double for IHal (specs/001-googletest-migration/contracts/test-doubles.md).
// Tests use it as ::testing::StrictMock<MockHal>, so any call a test did not
// expect fails the test instead of printing a warning.
//
// digitalRead() is not used by core logic today. A test that needs it must
// return IHal::PIN_LOW or IHal::PIN_HIGH, and must not present the result as
// a measured relay state: the relay has no feedback.
class MockHal : public IHal
{
public:
    MOCK_METHOD(void, pinMode, (uint8_t pin, uint8_t mode), (override));
    MOCK_METHOD(void, digitalWrite, (uint8_t pin, uint8_t value), (override));
    MOCK_METHOD(int, digitalRead, (uint8_t pin), (override));
};

// GoogleMock double for ILightControl (specs/003-home-assistant-integration,
// contracts/core-boundaries.md). Used as StrictMock, so a switch the link
// was not told to make fails the test (FR-012).
class MockLightControl : public ILightControl
{
public:
    MOCK_METHOD(void, turnOn, (), (override));  // idempotent; commands the relay on
    MOCK_METHOD(void, turnOff, (), (override)); // idempotent; commands the relay off
};
