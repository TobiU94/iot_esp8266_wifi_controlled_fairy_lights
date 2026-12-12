#include <gmock/gmock.h>

#include "RelayController.h"
#include "../mocks/MockHal.h"

using ::testing::InSequence;
using ::testing::StrictMock;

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
