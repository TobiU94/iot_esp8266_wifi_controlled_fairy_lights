#include <gmock/gmock.h>

#include "BrokerSettingsCodec.h"
#include "HaLink.h"
#include "../mocks/HalFakes.h"
#include "../mocks/MockBrokerSettingsDependencies.h"
#include "../mocks/MockHaDependencies.h"
#include "../mocks/MockHal.h"

#include <cstring>
#include <string>

// specs/003-home-assistant-integration data-model.md "Link phases",
// "Transitions", "LinkEvent", "LinkStatus"; contracts/mqtt-topics.md.
using ::testing::_;
using ::testing::AnyNumber;
using ::testing::Field;
using ::testing::InSequence;
using ::testing::Invoke;
using ::testing::Return;
using ::testing::StrEq;
using ::testing::StrictMock;

namespace
{
    using BrokerSettingsCodec::RECORD_SIZE;

    const char *const DUMMY_PASSWORD = "dummy-password";
    const char *const LAMP_ADDRESS = "192.168.178.43";
    const char *const VERSION = "0.7.0";

    constexpr std::uint8_t MAC[LampIdentity::MAC_LENGTH] = {0xAA, 0xBB, 0xCC, 0x7A, 0xD6, 0x11};

    // The topics of the test lamp (contracts/mqtt-topics.md).
    const char *const CONFIG_TOPIC = "homeassistant/light/fairylights_aabbcc7ad611/config";
    const char *const AVAILABILITY_TOPIC = "fairylights/fairylights_aabbcc7ad611/availability";
    const char *const STATE_TOPIC = "fairylights/fairylights_aabbcc7ad611/state";
    const char *const COMMAND_TOPIC = "fairylights/fairylights_aabbcc7ad611/set";
    const char *const HA_STATUS_TOPIC = "homeassistant/status";

    // Short times, so the backoff and the slow retry are easy to step through.
    constexpr LinkTimes TIMES{5000, 30000, 300000, 30};

    BrokerSettings dummySettings()
    {
        BrokerSettings settings;
        std::strcpy(settings.address, "192.168.178.20");
        settings.port = 1883;
        std::strcpy(settings.user, "lamps");
        std::strcpy(settings.password, DUMMY_PASSWORD);
        return settings;
    }

    NetworkInfo joined(const char *address = LAMP_ADDRESS)
    {
        NetworkInfo network;
        network.joined = true;
        network.address = address;
        return network;
    }

    NetworkInfo notJoined()
    {
        return NetworkInfo{};
    }

    class HaLinkTest : public ::testing::Test
    {
    protected:
        StrictMock<MockBrokerClient> client;
        StrictMock<MockSettingsStorage> storage;
        FakeClock clock;
        BrokerSettingsService settings{storage, clock};
        StrictMock<MockLightControl> lightControl;
        FakeLightState lights;
        LampIdentity identity = makeLampIdentity(MAC);
        HaLink link{client, settings, lightControl, lights, clock, identity, VERSION, TIMES};

        // The settings service reads `record` on its next load().
        void storeRecord(const BrokerSettingsCodec::Record &record)
        {
            EXPECT_CALL(storage, read(_, RECORD_SIZE))
                .WillOnce(Invoke([record](std::uint8_t *buffer, std::size_t length)
                                 {
                                     std::memcpy(buffer, record, length);
                                     return true; }))
                .RetiresOnSaturation();
        }

        void loadSettings(const BrokerSettings &stored)
        {
            BrokerSettingsCodec::Record record;
            BrokerSettingsCodec::encode(stored, record);
            storeRecord(record);
            settings.load();
        }

        void loadErased()
        {
            BrokerSettingsCodec::Record record;
            std::memset(record, 0xFF, sizeof(record));
            storeRecord(record);
            settings.load();
        }

        void loadCorrupt()
        {
            BrokerSettingsCodec::Record record;
            BrokerSettingsCodec::encode(dummySettings(), record);
            record[BrokerSettingsCodec::CRC_OFFSET] ^= 0x01;
            storeRecord(record);
            settings.load();
        }

        void advance(std::uint32_t ms)
        {
            clock.currentMs += ms;
        }
    };
}

TEST_F(HaLinkTest, ConstructsWithoutTouchingTheBrokerOrTheRelay)
{
    loadErased();

    link.begin();

    EXPECT_EQ(link.status().state, LinkPhase::Off);
}
