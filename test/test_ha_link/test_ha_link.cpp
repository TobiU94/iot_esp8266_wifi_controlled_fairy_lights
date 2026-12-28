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

        // Saves `address` (and the dummy user) through the settings page's
        // service, 10 s after the last save so no limit applies.
        void saveAddress(const char *address)
        {
            advance(10000);
            EXPECT_CALL(storage, write(_, RECORD_SIZE)).WillOnce(Return(true));
            SettingsForm form;
            form.address = address;
            form.port = "1883";
            form.user = "lamps";
            ASSERT_EQ(settings.submit(form).outcome, SubmitOutcome::Saved);
        }

        // An unchanged save: a retry request (FR-020f).
        void requestRetry()
        {
            advance(10000);
            SettingsForm form;
            form.address = "192.168.178.20";
            form.port = "1883";
            form.user = "lamps";
            ASSERT_EQ(settings.submit(form).outcome, SubmitOutcome::Unchanged);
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

// --- User Story 2: reports (FR-006, FR-007, research R9) ---

TEST_F(HaLinkTest, ReportsASwitchFromTheWebOnTheNextTick)
{
    startConnected();
    lights.on = true; // as /on would
    EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(client, poll(_));
    EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("ON"), true)).WillOnce(Return(true));

    const LinkEvent event = link.tick(joined());

    EXPECT_EQ(event.type, LinkEventType::StateReported);
    EXPECT_TRUE(event.on);
    EXPECT_EQ(quietTick().type, LinkEventType::None); // reported once
}

TEST_F(HaLinkTest, ReportsEverySwitch)
{
    startConnected();
    for (bool on : {true, false, true})
    {
        lights.on = on;
        EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
        EXPECT_CALL(client, poll(_));
        EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq(on ? "ON" : "OFF"), true)).WillOnce(Return(true));
        EXPECT_EQ(link.tick(joined()).type, LinkEventType::StateReported);
    }
}

TEST_F(HaLinkTest, NoChangeMeansNoReport)
{
    startConnected(true);

    for (int i = 0; i < 10; ++i)
    {
        advance(1000);
        EXPECT_EQ(quietTick().type, LinkEventType::None);
    }
}

TEST_F(HaLinkTest, FailedReportIsRetriedOnTheNextTick)
{
    startConnected();
    lights.on = true;
    EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(client, poll(_));
    EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("ON"), true)).WillOnce(Return(false));
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::None);

    EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(client, poll(_));
    EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("ON"), true)).WillOnce(Return(true));
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::StateReported);
}

TEST_F(HaLinkTest, FailedReportInTheAnnounceIsRetriedOnTheNextTick)
{
    loadSettings(dummySettings());
    link.begin();
    {
        InSequence sequence;
        EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Connected));
        EXPECT_CALL(client, publish(StrEq(COMMAND_TOPIC), StrEq(""), true)).WillOnce(Return(true));
        EXPECT_CALL(client, subscribe(_)).Times(2).WillRepeatedly(Return(true));
        EXPECT_CALL(client, publish(StrEq(CONFIG_TOPIC), _, true)).WillOnce(Return(true));
        EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("online"), true)).WillOnce(Return(true));
        EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("OFF"), true)).WillOnce(Return(false));
    }
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connected);

    EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(client, poll(_));
    EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("OFF"), true)).WillOnce(Return(true));
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::StateReported);
}

TEST_F(HaLinkTest, RepeatedOnWhileOnSendsNoNewReport)
{
    startConnected(true);
    EXPECT_CALL(lightControl, turnOn()); // idempotent on the relay

    EXPECT_EQ(tickWithMessage(COMMAND_TOPIC, "ON").type, LinkEventType::Command);
    EXPECT_EQ(quietTick().type, LinkEventType::None); // the state didn't change
}

TEST_F(HaLinkTest, CommandIsReportedOnceTheRelayFollows)
{
    startConnected();
    EXPECT_CALL(lightControl, turnOn()).WillOnce(Invoke([this]()
                                                        { lights.on = true; }));
    ASSERT_EQ(tickWithMessage(COMMAND_TOPIC, "ON").type, LinkEventType::Command);

    EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(client, poll(_));
    EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("ON"), true)).WillOnce(Return(true));
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::StateReported);
}

// --- User Story 2: HA restarts (FR-004, SC-008) ---

TEST_F(HaLinkTest, HaOnlineAnnouncesAgain)
{
    startConnected(true);
    EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(client, poll(_)).WillOnce(Invoke(DeliverMessage(HA_STATUS_TOPIC, "online")));
    expectAnnounce(true);

    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Reannounced);
}

// --- spec 005: a discovery config that can't be built is reported (research R10) ---

TEST_F(HaLinkTest, NormalAnnouncesReportTheConfigAsSent)
{
    loadSettings(dummySettings());
    lights.on = true;
    link.begin();
    expectConnectSequence(true);
    const LinkEvent connected = link.tick(joined());
    ASSERT_EQ(connected.type, LinkEventType::Connected);
    EXPECT_TRUE(connected.configSent);

    EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(client, poll(_)).WillOnce(Invoke(DeliverMessage(HA_STATUS_TOPIC, "online")));
    expectAnnounce(true);
    const LinkEvent reannounced = link.tick(joined());
    ASSERT_EQ(reannounced.type, LinkEventType::Reannounced);
    EXPECT_TRUE(reannounced.configSent);
}

namespace
{
    // 65 characters: one more than HaMessages::VERSION_MAX, so the discovery
    // config can't be built.
    const std::string TOO_LONG_VERSION(HaMessages::VERSION_MAX + 1, '9');

    // A connect, then the announce without the config: "online" and the state.
    void expectConnectWithoutConfig(StrictMock<MockBrokerClient> &client)
    {
        InSequence sequence;
        EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Connected));
        EXPECT_CALL(client, publish(StrEq(COMMAND_TOPIC), StrEq(""), true)).WillOnce(Return(true));
        EXPECT_CALL(client, subscribe(StrEq(COMMAND_TOPIC))).WillOnce(Return(true));
        EXPECT_CALL(client, subscribe(StrEq(HA_STATUS_TOPIC))).WillOnce(Return(true));
        EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("online"), true)).WillOnce(Return(true));
        EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("OFF"), true)).WillOnce(Return(true));
    }
}

TEST_F(HaLinkTest, ConfigThatCannotBeBuiltIsReported)
{
    HaLink longVersion{client, settings, lightControl, lights, clock, identity, TOO_LONG_VERSION.c_str(), TIMES};
    loadSettings(dummySettings());
    longVersion.begin();
    expectConnectWithoutConfig(client); // StrictMock: no publish on the config topic

    const LinkEvent event = longVersion.tick(joined());

    EXPECT_EQ(event.type, LinkEventType::Connected);
    EXPECT_FALSE(event.configSent);
    EXPECT_EQ(longVersion.status().state, LinkPhase::Connected);
}

TEST_F(HaLinkTest, ConfigThatCannotBeBuiltIsReportedOnReannounce)
{
    HaLink longVersion{client, settings, lightControl, lights, clock, identity, TOO_LONG_VERSION.c_str(), TIMES};
    loadSettings(dummySettings());
    longVersion.begin();
    expectConnectWithoutConfig(client);
    ASSERT_EQ(longVersion.tick(joined()).type, LinkEventType::Connected);

    {
        InSequence sequence;
        EXPECT_CALL(client, isConnected()).WillOnce(Return(true));
        EXPECT_CALL(client, poll(_)).WillOnce(Invoke(DeliverMessage(HA_STATUS_TOPIC, "online")));
        EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("online"), true)).WillOnce(Return(true));
        EXPECT_CALL(client, publish(StrEq(STATE_TOPIC), StrEq("OFF"), true)).WillOnce(Return(true));
    }
    const LinkEvent event = longVersion.tick(joined());

    EXPECT_EQ(event.type, LinkEventType::Reannounced);
    EXPECT_FALSE(event.configSent);
}

TEST_F(HaLinkTest, OtherPayloadsOnHaStatusAreIgnored)
{
    startConnected();

    for (const char *payload : {"offline", "Online", "", "online "})
    {
        EXPECT_EQ(tickWithMessage(HA_STATUS_TOPIC, payload).type, LinkEventType::None) << payload;
    }
}

// --- User Story 2: only a command switches the relay (FR-012) ---

TEST_F(HaLinkTest, RelayIsSwitchedOnlyByCommands)
{
    // StrictMock<MockLightControl>, in this fixture for every test: any
    // turnOn()/turnOff() a test doesn't expect fails it. Here: connect, lose
    // the link and reconnect with the lights on; only the command switches.
    startConnected(true);
    EXPECT_CALL(client, isConnected()).WillOnce(Return(false));
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connecting);
    expectConnectSequence(true);
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connected);

    EXPECT_CALL(lightControl, turnOff());
    EXPECT_EQ(tickWithMessage(COMMAND_TOPIC, "OFF").type, LinkEventType::Command);
}

// --- User Story 3: losses (data-model.md "Transitions", research R12) ---

TEST_F(HaLinkTest, LostConnectionIsNoticedAndRetriedAtOnce)
{
    startConnected();
    EXPECT_CALL(client, isConnected()).WillOnce(Return(false));

    const LinkEvent event = link.tick(joined()); // no "offline": the broker's will says it

    EXPECT_EQ(event.type, LinkEventType::Connecting);
    EXPECT_EQ(event.cause, ConnectingCause::Lost);
    EXPECT_EQ(link.status().state, LinkPhase::Connecting);
    expectConnectSequence();
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Connected);
}

TEST_F(HaLinkTest, WifiLossWhileConnectedMakesNoAttemptsUntilJoined)
{
    startConnected();

    const LinkEvent event = link.tick(notJoined());

    EXPECT_EQ(event.type, LinkEventType::Connecting);
    EXPECT_EQ(event.cause, ConnectingCause::WifiLost);
    for (int i = 0; i < 60; ++i)
    {
        advance(1000);
        EXPECT_EQ(link.tick(notJoined()).type, LinkEventType::None);
    }
}

TEST_F(HaLinkTest, RejoinAttemptsAtOnceAndAnnouncesTheNewAddress)
{
    startConnected();
    ASSERT_EQ(link.tick(notJoined()).type, LinkEventType::Connecting);
    advance(1000);
    expectConnectSequence(false, "192.168.178.99");

    EXPECT_EQ(link.tick(joined("192.168.178.99")).type, LinkEventType::Connected);
}

TEST_F(HaLinkTest, RejoinAttemptsAtOnceAlsoWhileFailing)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Failing); // next attempt in 5 s
    advance(1000);
    link.tick(notJoined());
    advance(1000);
    expectConnectSequence();

    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Connected); // 2 s, not 5 s
}

// --- User Story 3: backoff (FR-015, FR-021a) ---

TEST_F(HaLinkTest, UnreachableBrokerIsRetriedAfter5_10_20_30_30Seconds)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    const LinkEvent first = link.tick(joined());
    EXPECT_EQ(first.type, LinkEventType::Failing);
    EXPECT_EQ(first.reason, LinkReason::Unreachable);
    EXPECT_EQ(link.status().failuresInARow, 1u);

    std::uint32_t failures = 1;
    for (std::uint32_t wait : {5000u, 10000u, 20000u, 30000u, 30000u})
    {
        SCOPED_TRACE(wait);
        advance(wait - 1);
        EXPECT_EQ(link.tick(joined()).type, LinkEventType::None); // not due yet
        advance(1);
        EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
        EXPECT_EQ(link.tick(joined()).type, LinkEventType::None); // same reason: no new event
        EXPECT_EQ(link.status().failuresInARow, ++failures);
        EXPECT_EQ(link.status().state, LinkPhase::Failing);
        EXPECT_EQ(link.status().reason, LinkReason::Unreachable);
    }
}

TEST_F(HaLinkTest, WaitStays30SecondsAfterManyFailures)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).WillRepeatedly(Return(ConnectResult::Unreachable));
    link.tick(joined());
    for (int i = 0; i < 40; ++i)
    {
        advance(30000);
        link.tick(joined());
    }
    ASSERT_EQ(link.status().failuresInARow, 41u);

    advance(29999);
    EXPECT_CALL(client, connect(_, _)).Times(0);
    link.tick(joined());
    ::testing::Mock::VerifyAndClearExpectations(&client);
    advance(1);
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    link.tick(joined());
    EXPECT_EQ(link.status().failuresInARow, 42u);
}

TEST_F(HaLinkTest, ConnectResetsTheFailures)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).Times(2).WillRepeatedly(Return(ConnectResult::Unreachable));
    link.tick(joined());
    advance(5000);
    link.tick(joined());
    ASSERT_EQ(link.status().failuresInARow, 2u);
    advance(10000);
    expectConnectSequence();

    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connected);
    EXPECT_EQ(link.status().failuresInARow, 0u);
    EXPECT_EQ(link.status().reason, LinkReason::None);

    // A later failure starts the backoff from 5 s again.
    EXPECT_CALL(client, isConnected()).WillOnce(Return(false));
    link.tick(joined());
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Failing);
    advance(4999);
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::None);
    advance(1);
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    link.tick(joined());
}

TEST_F(HaLinkTest, BackoffSurvivesTheClockWrappingAround)
{
    clock.currentMs = 0xFFFFFFFFu - 2000; // 2 s before the wrap
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    link.tick(joined());

    advance(4999); // wraps
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::None);
    advance(1);
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    link.tick(joined());
    EXPECT_EQ(link.status().failuresInARow, 2u);
}

// --- User Story 3: status times (FR-021) ---

TEST_F(HaLinkTest, StatusTimesAreNullBeforeTheFirstConnect)
{
    loadSettings(dummySettings());
    link.begin();
    advance(10000);

    const LinkStatus status = link.status();

    EXPECT_FALSE(status.hasConnectedFor);
    EXPECT_FALSE(status.hasLastUp);
}

TEST_F(HaLinkTest, StatusCountsTheTimeConnected)
{
    startConnected();
    advance(42999);

    const LinkStatus status = link.status();

    EXPECT_TRUE(status.hasConnectedFor);
    EXPECT_EQ(status.connectedForSeconds, 42u);
    EXPECT_FALSE(status.hasLastUp);
}

TEST_F(HaLinkTest, StatusCountsTheTimeSinceTheLinkWasLastUp)
{
    startConnected();
    advance(5000);
    EXPECT_CALL(client, isConnected()).WillOnce(Return(false));
    link.tick(joined()); // lost at 5 s
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    link.tick(joined());
    advance(90000);

    const LinkStatus status = link.status();

    EXPECT_FALSE(status.hasConnectedFor);
    EXPECT_TRUE(status.hasLastUp);
    EXPECT_EQ(status.lastUpSecondsAgo, 90u);
}

TEST_F(HaLinkTest, StatusTimesUseThe64BitUptime)
{
    startConnected();
    for (int i = 0; i < 3; ++i) // 3 x 40 days: more than 49.7 days of a 32-bit millis()
    {
        for (int day = 0; day < 40; ++day)
        {
            advance(86400000u);
            quietTick();
        }
    }

    EXPECT_EQ(link.status().connectedForSeconds, 120u * 86400u);
}

TEST_F(HaLinkTest, StatusShowsTheBrokerButNeverTheLogin)
{
    startConnected();

    const LinkStatus status = link.status();

    EXPECT_TRUE(status.hasBroker);
    EXPECT_STREQ(status.brokerAddress, "192.168.178.20");
    EXPECT_EQ(status.brokerPort, 1883);
    const std::string bytes(reinterpret_cast<const char *>(&status), sizeof(status));
    EXPECT_EQ(bytes.find(DUMMY_PASSWORD), std::string::npos);
    EXPECT_EQ(bytes.find("lamps"), std::string::npos);
}

// --- User Story 4: off and invalid settings (FR-015, FR-017) ---

TEST_F(HaLinkTest, NoSettingsMeansNoCallForAnHour)
{
    loadErased();
    link.begin();

    for (int i = 0; i < 3600; ++i)
    {
        advance(1000);
        EXPECT_EQ(link.tick(joined()).type, LinkEventType::None);
    }
    const LinkStatus status = link.status();
    EXPECT_EQ(status.state, LinkPhase::Off);
    EXPECT_FALSE(status.hasBroker);
}

TEST_F(HaLinkTest, InvalidSettingsFailAndAreReadAgainEvery300Seconds)
{
    loadCorrupt();
    link.begin();

    const LinkEvent first = link.tick(joined());
    EXPECT_EQ(first.type, LinkEventType::Failing);
    EXPECT_EQ(first.reason, LinkReason::SettingsInvalid);
    LinkStatus status = link.status();
    EXPECT_EQ(status.state, LinkPhase::Failing);
    EXPECT_EQ(status.reason, LinkReason::SettingsInvalid);
    EXPECT_EQ(status.failuresInARow, 1u);
    EXPECT_FALSE(status.hasBroker);

    advance(299999);
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::None); // no read yet (StrictMock storage)
    advance(1);
    BrokerSettingsCodec::Record corrupt;
    BrokerSettingsCodec::encode(dummySettings(), corrupt);
    corrupt[BrokerSettingsCodec::CRC_OFFSET] ^= 0x01;
    storeRecord(corrupt);
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::None); // the same invalid record: no event
    EXPECT_EQ(link.status().failuresInARow, 2u);
    EXPECT_EQ(link.status().state, LinkPhase::Failing);
}

TEST_F(HaLinkTest, InvalidSettingsAreReadAgainAlsoWithoutWifi)
{
    loadCorrupt();
    link.begin();
    link.tick(notJoined());
    advance(300000);
    BrokerSettingsCodec::Record corrupt;
    BrokerSettingsCodec::encode(dummySettings(), corrupt);
    corrupt[BrokerSettingsCodec::CRC_OFFSET] ^= 0x01;
    storeRecord(corrupt);

    link.tick(notJoined());

    EXPECT_EQ(link.status().failuresInARow, 2u);
}

TEST_F(HaLinkTest, SettingsThatBecomeReadableStartConnecting)
{
    loadCorrupt();
    link.begin();
    link.tick(joined());
    advance(300000);
    BrokerSettingsCodec::Record valid;
    BrokerSettingsCodec::encode(dummySettings(), valid);
    storeRecord(valid);

    const LinkEvent event = link.tick(joined());

    EXPECT_EQ(event.type, LinkEventType::Connecting);
    EXPECT_EQ(event.cause, ConnectingCause::SettingsChanged);
    EXPECT_EQ(link.status().failuresInARow, 0u);
    expectConnectSequence();
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Connected);
}

TEST_F(HaLinkTest, RefusedLoginIsRetriedAfter300Seconds)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::LoginRefused));

    const LinkEvent first = link.tick(joined());

    EXPECT_EQ(first.type, LinkEventType::Failing);
    EXPECT_EQ(first.reason, LinkReason::LoginRefused);
    advance(299999);
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::None);
    advance(1);
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    const LinkEvent changed = link.tick(joined()); // a new reason is an event again
    EXPECT_EQ(changed.type, LinkEventType::Failing);
    EXPECT_EQ(changed.reason, LinkReason::Unreachable);
    EXPECT_EQ(link.status().failuresInARow, 2u);
}

// --- User Story 4: settings changes (FR-020d, Q5, research R5) ---

TEST_F(HaLinkTest, NewSettingsWhileConnectedSayOfflineThenReconnect)
{
    startConnected();
    saveAddress("192.168.178.21");
    {
        InSequence sequence;
        EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("offline"), true)).WillOnce(Return(true));
        EXPECT_CALL(client, disconnect());
    }

    const LinkEvent event = link.tick(joined());

    EXPECT_EQ(event.type, LinkEventType::Connecting);
    EXPECT_EQ(event.cause, ConnectingCause::SettingsChanged);
    EXPECT_CALL(client, connect(_, _))
        .WillOnce(Invoke([](const BrokerSettings &used, const ConnectOptions &)
                         {
                             EXPECT_STREQ(used.address, "192.168.178.21");
                             return ConnectResult::Unreachable; }));
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Failing);
    EXPECT_EQ(link.status().failuresInARow, 1u);
}

TEST_F(HaLinkTest, ClearedAddressSaysOfflineAndSwitchesOffButKeepsTheDevice)
{
    startConnected();
    saveAddress("");
    {
        InSequence sequence;
        EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("offline"), true)).WillOnce(Return(true));
        EXPECT_CALL(client, disconnect());
    } // no publish on the config topic: the HA device stays (Q5)

    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Off);

    const LinkStatus status = link.status();
    EXPECT_EQ(status.state, LinkPhase::Off);
    EXPECT_EQ(status.failuresInARow, 0u);
    EXPECT_FALSE(status.hasBroker);
    for (int i = 0; i < 100; ++i)
    {
        advance(60000);
        EXPECT_EQ(link.tick(joined()).type, LinkEventType::None);
    }
}

TEST_F(HaLinkTest, AddressEnteredAgainConnectsTheSameDevice)
{
    startConnected();
    saveAddress("");
    EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("offline"), true)).WillOnce(Return(true));
    EXPECT_CALL(client, disconnect());
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Off);
    saveAddress("192.168.178.20");

    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connecting);
    expectConnectSequence(); // the same ID, topics and config

    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Connected);
}

TEST_F(HaLinkTest, NewSettingsWhileFailingAttemptAtOnce)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::LoginRefused));
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Failing); // next attempt in 300 s
    saveAddress("192.168.178.21");

    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connecting);
    EXPECT_EQ(link.status().failuresInARow, 0u);
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Failing); // 10 s after the save, not 300 s
}

TEST_F(HaLinkTest, RetryRequestWhileFailingAttemptsAtOnce)
{
    loadSettings(dummySettings());
    link.begin();
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::LoginRefused));
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Failing);
    requestRetry();

    const LinkEvent event = link.tick(joined());

    EXPECT_EQ(event.type, LinkEventType::Connecting);
    EXPECT_EQ(event.cause, ConnectingCause::RetryRequested);
    expectConnectSequence();
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Connected);
}

TEST_F(HaLinkTest, RetryRequestWhileConnectedChangesNothing)
{
    startConnected();
    requestRetry();

    EXPECT_EQ(quietTick().type, LinkEventType::None);
    EXPECT_EQ(link.status().state, LinkPhase::Connected);
}

TEST_F(HaLinkTest, PasswordIsInNoEventOrStatus)
{
    startConnected();
    const LinkStatus status = link.status();
    const std::string statusBytes(reinterpret_cast<const char *>(&status), sizeof(status));
    EXPECT_EQ(statusBytes.find(DUMMY_PASSWORD), std::string::npos);

    saveAddress("192.168.178.21");
    EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("offline"), true)).WillOnce(Return(true));
    EXPECT_CALL(client, disconnect());
    const LinkEvent event = link.tick(joined());
    const std::string eventBytes(reinterpret_cast<const char *>(&event), sizeof(event));
    EXPECT_EQ(eventBytes.find(DUMMY_PASSWORD), std::string::npos);
}

TEST_F(HaLinkTest, RelayIsNotSwitchedBySettingsChanges)
{
    startConnected(true);
    EXPECT_CALL(storage, write(_, RECORD_SIZE)).WillOnce(Return(true));
    SettingsForm form;
    form.address = "192.168.178.21";
    form.port = "1883";
    form.user = "lamps";
    ASSERT_EQ(settings.submit(form).outcome, SubmitOutcome::Saved);
    EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("offline"), true)).WillOnce(Return(true));
    EXPECT_CALL(client, disconnect());
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connecting);
    EXPECT_CALL(client, connect(_, _)).WillOnce(Return(ConnectResult::Connected));
    EXPECT_CALL(client, publish(_, _, true)).Times(4).WillRepeatedly(Return(true));
    EXPECT_CALL(client, subscribe(_)).Times(2).WillRepeatedly(Return(true));
    ASSERT_EQ(link.tick(joined()).type, LinkEventType::Connected);

    EXPECT_CALL(lightControl, turnOff());
    EXPECT_EQ(tickWithMessage(COMMAND_TOPIC, "OFF").type, LinkEventType::Command);
}

// --- User Story 3, part B: install notice (FR-016a, research R11) ---

TEST_F(HaLinkTest, InstallNoticeSaysOfflineAndDisconnectsAtOnce)
{
    startConnected();
    {
        InSequence sequence;
        EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("offline"), true)).WillOnce(Return(true));
        EXPECT_CALL(client, disconnect());
    }
    IInstallListener &listener = link;

    listener.installStarting(); // inside the call: the install blocks right after it

    ::testing::Mock::VerifyAndClearExpectations(&client);
    EXPECT_EQ(link.status().state, LinkPhase::Connecting);
}

TEST_F(HaLinkTest, AfterAFailedInstallTheLinkReconnects)
{
    startConnected();
    EXPECT_CALL(client, publish(StrEq(AVAILABILITY_TOPIC), StrEq("offline"), true)).WillOnce(Return(true));
    EXPECT_CALL(client, disconnect());
    link.installStarting();
    advance(30000); // the install ran and failed; the lamp is still running

    const LinkEvent held = link.tick(joined());

    EXPECT_EQ(held.type, LinkEventType::Connecting);
    EXPECT_EQ(held.cause, ConnectingCause::Install);
    expectConnectSequence();
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::Connected); // at once, no backoff
}

TEST_F(HaLinkTest, InstallNoticeWhileNotConnectedDoesNothing)
{
    // Off
    loadErased();
    link.begin();
    link.installStarting();
    EXPECT_EQ(link.tick(joined()).type, LinkEventType::None);

    // Connecting (no Wi-Fi yet) and Failing: no client call, no event.
    StrictMock<MockBrokerClient> otherClient;
    HaLink connecting{otherClient, settings, lightControl, lights, clock, identity, VERSION, TIMES};
    loadSettings(dummySettings());
    connecting.begin();
    connecting.tick(notJoined());
    connecting.installStarting();
    EXPECT_EQ(connecting.tick(notJoined()).type, LinkEventType::None);

    EXPECT_CALL(otherClient, connect(_, _)).WillOnce(Return(ConnectResult::Unreachable));
    ASSERT_EQ(connecting.tick(joined()).type, LinkEventType::Failing);
    connecting.installStarting();
    EXPECT_EQ(connecting.tick(joined()).type, LinkEventType::None);
    EXPECT_EQ(connecting.status().state, LinkPhase::Failing);
}
