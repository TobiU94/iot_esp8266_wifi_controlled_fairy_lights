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

        // The config the link publishes for `address` (contracts/mqtt-topics.md).
        static std::string configFor(const char *address)
        {
            char buffer[HaMessages::CONFIG_BUFFER_SIZE];
            HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), VERSION, address, buffer, sizeof(buffer));
            return buffer;
        }

        // A successful connect() with the dummy settings and the lamp's
        // options, then the sequence after each connect (mqtt-topics.md):
        // delete a retained command, subscribe, announce, all in order.
        void expectConnectSequence(bool lightsOn = false, const char *address = LAMP_ADDRESS)
        {
            InSequence sequence;
            EXPECT_CALL(client, connect(_, _))
                .WillOnce(Invoke([](const BrokerSettings &used, const ConnectOptions &options)
                                 {
                                     EXPECT_TRUE(sameSettings(used, dummySettings()));
                                     EXPECT_STREQ(options.clientId, "fairylights_aabbcc7ad611");
                                     EXPECT_STREQ(options.willTopic, AVAILABILITY_TOPIC);
                                     EXPECT_EQ(options.keepAliveSeconds, TIMES.keepAliveSeconds);
                                     return ConnectResult::Connected; }));
            EXPECT_CALL(client, publish(StrEq(COMMAND_TOPIC), StrEq(""), true)).WillOnce(Return(true));
            EXPECT_CALL(client, subscribe(StrEq(COMMAND_TOPIC))).WillOnce(Return(true));
            EXPECT_CALL(client, subscribe(StrEq(HA_STATUS_TOPIC))).WillOnce(Return(true));
            expectAnnounce(lightsOn, address);
        }

        // Config, "online" and the state, all retained, in this order.
        void expectAnnounce(bool lightsOn = false, const char *address = LAMP_ADDRESS)
        {
            InSequence sequence;
            EXPECT_CALL(client, publish(StrEq(CONFIG_TOPIC), StrEq(configFor(address)), true)).WillOnce(Return(true));
            EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("online"), true)).WillOnce(Return(true));
            EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq(lightsOn ? "ON" : "OFF"), true))
                .WillOnce(Return(true));
        }

        // Valid settings, begin(), and a first tick that connects.
        void startConnected(bool lightsOn = false)
        {
            loadSettings(dummySettings());
            lights.on = lightsOn;
            link.begin();
            expectConnectSequence(lightsOn);
            ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connected);
        }

        // One tick while connected in which poll() delivers `payload` on `topic`.
        LinkEvent tickWithMessage(const char *topic, const char *payload)
        {
            EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
            EXPECT_CALL(client, poll(_)).WillOnce(Invoke(DeliverMessage(topic, payload)));
            return link.tick(joined());
        }

        // One tick while connected in which nothing arrives.
        LinkEvent quietTick()
        {
            EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
            EXPECT_CALL(client, poll(_));
            return link.tick(joined());
        }
    };
}

TEST_F(HaLinkTest, ConstructsWithoutTouchingTheBrokerOrTheRelay)
{
    loadErased();

    link.begin();

    EXPECT_EQ(link.status().state, LinkPhase::Off);
}

// --- User Story 1: first connect (FR-001, FR-004) ---

TEST_F(HaLinkTest, ValidSettingsConnectAndAnnounceOnTheFirstTick)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_EQ(link.status().state, LinkPhase::Connecting);
    expectConnectSequence();

    const LinkEvent event = link.tick(joined());

    EXPECT_EQ(event.type, LinkEventType::Connected);
    EXPECT_EQ(link.status().state, LinkPhase::Connected);
}

TEST_F(HaLinkTest, AnnouncesTheLightsAsTheyAre)
{
    startConnected(true); // expects the state "ON"
}

TEST_F(HaLinkTest, NoCallAtAllWhileNotJoined)
{
    loadSettings(dummySettings());
    link.begin();

    for (int i = 0; i < 100; ++i)
    {
        advance(1000);
        EXPECT_EQ(link.tick(notJoined()).type, LinkEventType::None);
    }
    EXPECT_EQ(link.status().state, LinkPhase::Connecting);
}

TEST_F(HaLinkTest, ConnectsOnceJoined)
{
    loadSettings(dummySettings());
    link.begin();
    link.tick(notJoined());
    advance(1000);
    expectConnectSequence();

    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Connected);
}

// --- User Story 1: commands (FR-005, FR-008, FR-023) ---

TEST_F(HaLinkTest, OnCommandSwitchesTheLightsOn)
{
    startConnected();
    EXPECT_CALL(lightControl, turnOn());

    const LinkEvent event = tickWithMessage(COMMAND_TOPIC, "ON");

    EXPECT_EQ(event.type, LinkEventType::Command);
    EXPECT_TRUE(event.on);
}

TEST_F(HaLinkTest, OffCommandSwitchesTheLightsOff)
{
    startConnected(true);
    EXPECT_CALL(lightControl, turnOff());

    const LinkEvent event = tickWithMessage(COMMAND_TOPIC, "OFF");

    EXPECT_EQ(event.type, LinkEventType::Command);
    EXPECT_FALSE(event.on);
}

TEST_F(HaLinkTest, MessageOnAnotherTopicIsIgnored)
{
    startConnected();

    EXPECT_EQ(tickWithMessage("fairylights/fairylights_000000000000/set", "ON").type, LinkEventType::None);
}

TEST_F(HaLinkTest, OtherPayloadsSwitchNothingAndForceAStateReport)
{
    for (const char *payload : {"on", "ON ", "", "TOGGLE", "{\"state\":\"ON\"}"})
    {
        SCOPED_TRACE(payload);
        StrictMock<MockBrokerClient> otherClient;
        HaLink otherLink{otherClient, settings, lightControl, lights, clock, identity, VERSION, TIMES};
        loadSettings(dummySettings());
        otherLink.begin();
        EXPECT_CALL(otherClient, connect(_, _)).WillOnce(Return(ConnectResult::Connected));
        EXPECT_CALL(otherClient, publish(_, _, true)).Times(4).WillRepeatedly(Return(true));
        EXPECT_CALL(otherClient, subscribe(_)).Times(2).WillRepeatedly(Return(true));
        ASSERT_EQ(otherLink.tick(joined()).type, LinkEventType::Connected);

        EXPECT_CALL(otherClient, isConnected()).WillOnce(Return(true));
        EXPECT_CALL(otherClient, poll(_)).WillOnce(Invoke(DeliverMessage(COMMAND_TOPIC, payload)));
        const LinkEvent event = otherLink.tick(joined());
        EXPECT_EQ(event.type, LinkEventType::CommandIgnored);
        EXPECT_EQ(event.payloadLength, std::strlen(payload));

        // The next tick tells HA the real state again (FR-008).
        EXPECT_CALL(otherClient, isConnected()).WillOnce(Return(true));
        EXPECT_CALL(otherClient, poll(_));
        EXPECT_CALL(otherClient, publish(StrEq(STATE_TOPIC), StrEq("OFF"), true)).WillOnce(Return(true));
        const LinkEvent report = otherLink.tick(joined());
        EXPECT_EQ(report.type, LinkEventType::StateReported);
        EXPECT_FALSE(report.on);
    }
}

TEST_F(HaLinkTest, PollsOncePerTick)
{
    startConnected();

    for (int i = 0; i < 5; ++i)
    {
        EXPECT_EQ(quietTick().type, LinkEventType::None);
    }
}
