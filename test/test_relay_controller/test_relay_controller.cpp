#include <gmock/gmock.h>

#include "RelayController.h"
#include "../mocks/MockHal.h"

#include <string>

using ::testing::InSequence;
using ::testing::StrictMock;
using ::testing::TestParamInfo;
using ::testing::TestWithParam;
using ::testing::Values;

namespace
{
    constexpr uint8_t RELAY_PIN = 5; // 5 corresponds to D1 on ESP8266

    // Every test gets a fresh hal and relay. The hal is only injected into
    // the relay; the relay does not own it.
    class RelayControllerTest : public ::testing::Test
    {
    protected:
        StrictMock<MockHal> hal;
        RelayController relay{hal, RELAY_PIN};
    };

    // Same as RelayControllerTest, but the relay is wired to the pin given
    // as the test parameter.
    class RelayPinTest : public TestWithParam<uint8_t>
    {
    protected:
        StrictMock<MockHal> hal;
        RelayController relay{hal, GetParam()};
    };

    std::string PinName(const TestParamInfo<uint8_t> &info)
    {
        return "pin_" + std::to_string(info.param);
    }
}

// R1
TEST_F(RelayControllerTest, BeginConfiguresPinAsOutputAndTurnsOff)
{
    {
        InSequence seq;
        EXPECT_CALL(hal, pinMode(RELAY_PIN, IHal::PIN_OUTPUT));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_LOW)); // begin() -> turnOff()
    }

    relay.begin();

    EXPECT_FALSE(relay.isOn());
}

// R2
TEST_F(RelayControllerTest, TurnOnWritesHigh)
{
    {
        InSequence seq;
        EXPECT_CALL(hal, pinMode(RELAY_PIN, IHal::PIN_OUTPUT));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_LOW));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_HIGH));
    }

    relay.begin();
    relay.turnOn();

    EXPECT_TRUE(relay.isOn());
}

// R3
TEST_F(RelayControllerTest, TurnOffWritesLow)
{
    {
        InSequence seq;
        EXPECT_CALL(hal, pinMode(RELAY_PIN, IHal::PIN_OUTPUT));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_LOW));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_HIGH));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_LOW));
    }

    relay.begin();
    relay.turnOn();
    relay.turnOff();

    EXPECT_FALSE(relay.isOn());
}

// New in PR 2 (boundary of R1-R3): every write goes to the pin the relay was
// constructed with, not to a fixed pin.
TEST_P(RelayPinTest, WritesToGivenPin)
{
    const uint8_t pin = GetParam();
    {
        InSequence seq;
        EXPECT_CALL(hal, pinMode(pin, IHal::PIN_OUTPUT));
        EXPECT_CALL(hal, digitalWrite(pin, IHal::PIN_LOW)); // begin() -> turnOff()
        EXPECT_CALL(hal, digitalWrite(pin, IHal::PIN_HIGH));
        EXPECT_CALL(hal, digitalWrite(pin, IHal::PIN_LOW));
    }

    relay.begin();
    relay.turnOn();
    relay.turnOff();
}

INSTANTIATE_TEST_SUITE_P(
    Pins,
    RelayPinTest,
    Values<uint8_t>(0, 5, 16), // 0 = D3, 5 = D1 (the lamp's relay), 16 = D0 on a NodeMCU
    PinName);

// R4 (feature 002, US4): used as the OTA updater's ILightState, the relay
// reports the commanded state: off after begin(), on after turnOn(), off
// after turnOff().
TEST_F(RelayControllerTest, ReportsCommandedStateAsLightState)
{
    EXPECT_CALL(hal, pinMode(RELAY_PIN, IHal::PIN_OUTPUT));
    EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_LOW)).Times(2);
    EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_HIGH));
    const ILightState &lights = relay;

    relay.begin();
    EXPECT_FALSE(lights.lightsOn());
    relay.turnOn();
    EXPECT_TRUE(lights.lightsOn());
    relay.turnOff();
    EXPECT_FALSE(lights.lightsOn());
}

// Feature 003 (research R10): used as the Home Assistant link's ILightControl,
// the relay switches the pin and reports the commanded state, like its own
// turnOn() and turnOff().
TEST_F(RelayControllerTest, SwitchesThroughLightControl)
{
    {
        InSequence seq;
        EXPECT_CALL(hal, pinMode(RELAY_PIN, IHal::PIN_OUTPUT));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_LOW)); // begin()
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_HIGH));
        EXPECT_CALL(hal, digitalWrite(RELAY_PIN, IHal::PIN_LOW));
    }
    ILightControl &control = relay;
    const ILightState &lights = relay;

    relay.begin();
    control.turnOn();
    EXPECT_TRUE(lights.lightsOn());
    control.turnOff();
    EXPECT_FALSE(lights.lightsOn());
}
