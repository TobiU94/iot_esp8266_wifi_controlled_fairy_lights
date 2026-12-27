#include <gmock/gmock.h>

#include "HaMessages.h"
#include "../support/LimitedAllocator.h"

#include <cstring>
#include <string>
#include <vector>

// specs/003-home-assistant-integration contracts/mqtt-topics.md, research R5.
using ::testing::HasSubstr;
using ::testing::Not;

namespace
{
    constexpr std::uint8_t MAC[LampIdentity::MAC_LENGTH] = {0xAA, 0xBB, 0xCC, 0x7A, 0xD6, 0x11};

    std::string config(const char *version, const char *address)
    {
        std::vector<char> buffer(HaMessages::CONFIG_BUFFER_SIZE);
        EXPECT_TRUE(HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), version, address, buffer.data(),
                                                      buffer.size()));
        return buffer.data();
    }
}

TEST(HaMessagesTest, TopicsOfALamp)
{
    const HaMessages::Topics topics = HaMessages::makeTopics(makeLampIdentity(MAC));

    EXPECT_STREQ(topics.config, "homeassistant/light/fairylights_aabbcc7ad611/config");
    EXPECT_STREQ(topics.availability, "fairylights/fairylights_aabbcc7ad611/availability");
    EXPECT_STREQ(topics.state, "fairylights/fairylights_aabbcc7ad611/state");
    EXPECT_STREQ(topics.command, "fairylights/fairylights_aabbcc7ad611/set");
    EXPECT_STREQ(HaMessages::HA_STATUS_TOPIC, "homeassistant/status");
}

TEST(HaMessagesTest, ExactDiscoveryConfig)
{
    EXPECT_EQ(config("0.7.0", "192.168.178.43"),
              "{\"~\":\"fairylights/fairylights_aabbcc7ad611\",\"name\":null,"
              "\"uniq_id\":\"fairylights_aabbcc7ad611\","
              "\"cmd_t\":\"~/set\",\"stat_t\":\"~/state\",\"avty_t\":\"~/availability\","
              "\"ic\":\"mdi:string-lights\","
              "\"dev\":{\"ids\":[\"fairylights_aabbcc7ad611\"],\"name\":\"Fairy Lights 7AD611\",\"mf\":\"DIY\","
              "\"mdl\":\"Fairy light bottle lamp (state = last command, no feedback)\","
              "\"sw\":\"0.7.0\",\"cu\":\"http://192.168.178.43/\"}}");
}

TEST(HaMessagesTest, ConfigIsAnOnOffLightWithoutObjectId)
{
    const std::string json = config("0.7.0", "192.168.178.43");

    EXPECT_THAT(json, Not(HasSubstr("\n"))); // no formatting whitespace
    EXPECT_THAT(json, Not(HasSubstr("\": ")));
    EXPECT_THAT(json, Not(HasSubstr("\", \"")));
    EXPECT_THAT(json, Not(HasSubstr("obj_id")));
    EXPECT_THAT(json, Not(HasSubstr("bri")));
    EXPECT_THAT(json, Not(HasSubstr("rgb")));
    EXPECT_THAT(json, Not(HasSubstr("color")));
}

TEST(HaMessagesTest, EscapesQuotesAndBackslashesInTheVersion)
{
    EXPECT_THAT(config("1.0\"x\\y", "10.0.0.1"), HasSubstr("\"sw\":\"1.0\\\"x\\\\y\""));
}

// Control characters in the version are ruled out at build time now
// (include/BuildInfo.h, spec 005 research R6, SC-007's exception).

TEST(HaMessagesTest, EmptyVersionIsAllowed)
{
    EXPECT_THAT(config("", "10.0.0.1"), HasSubstr("\"sw\":\"\""));
}

TEST(HaMessagesTest, LongestConfigFitsTheBuffer)
{
    const std::string version(HaMessages::VERSION_MAX, '"'); // each escaped to two
    std::vector<char> buffer(HaMessages::CONFIG_BUFFER_SIZE);

    EXPECT_TRUE(HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), version.c_str(), "255.255.255.255",
                                                  buffer.data(), buffer.size()));
    EXPECT_THAT(std::string(buffer.data()), HasSubstr("\"cu\":\"http://255.255.255.255/\"}}"));
}

TEST(HaMessagesTest, TooSmallBufferReturnsFalse)
{
    const std::string json = config("0.7.0", "192.168.178.43");
    std::vector<char> buffer(json.size()); // no room for the '\0'

    EXPECT_FALSE(HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), "0.7.0", "192.168.178.43", buffer.data(),
                                                   buffer.size()));
}

TEST(HaMessagesTest, TooLongVersionOrAddressReturnsFalse)
{
    const std::string version(HaMessages::VERSION_MAX + 1, '1');
    std::vector<char> buffer(HaMessages::CONFIG_BUFFER_SIZE);

    EXPECT_FALSE(HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), version.c_str(), "10.0.0.1", buffer.data(),
                                                   buffer.size()));
    EXPECT_FALSE(HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), "0.7.0", "1234567890123456", buffer.data(),
                                                   buffer.size()));
}

TEST(HaMessagesTest, BufferStaysBelowTheResearchEstimate)
{
    EXPECT_LT(HaMessages::CONFIG_BUFFER_SIZE, 600u); // research R5: under 512 bytes for normal versions
}

// --- spec 005: built with ArduinoJson (research R3) ---

TEST(HaMessagesTest, RunningOutOfMemoryFails)
{
    LimitedAllocator stingy(64);
    std::vector<char> buffer(HaMessages::CONFIG_BUFFER_SIZE);

    EXPECT_FALSE(HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), "0.7.0", "192.168.178.43",
                                                   buffer.data(), buffer.size(), stingy));
    EXPECT_GT(stingy.refusedRequests(), 0u);
}

TEST(HaMessagesTest, EnoughMemorySucceeds)
{
    LimitedAllocator generous(64 * 1024);
    std::vector<char> buffer(HaMessages::CONFIG_BUFFER_SIZE);

    ASSERT_TRUE(HaMessages::formatDiscoveryConfig(makeLampIdentity(MAC), "0.7.0", "192.168.178.43",
                                                  buffer.data(), buffer.size(), generous));
    EXPECT_EQ(std::string(buffer.data()), config("0.7.0", "192.168.178.43"));
    EXPECT_EQ(generous.refusedRequests(), 0u);
}

TEST(HaMessagesTest, WorksWithoutAnAllocator)
{
    // The form HaLink calls, with today's exact bytes.
    EXPECT_EQ(config("0.7.0", "192.168.178.43"),
              "{\"~\":\"fairylights/fairylights_aabbcc7ad611\",\"name\":null,"
              "\"uniq_id\":\"fairylights_aabbcc7ad611\",\"cmd_t\":\"~/set\",\"stat_t\":\"~/state\","
              "\"avty_t\":\"~/availability\",\"ic\":\"mdi:string-lights\","
              "\"dev\":{\"ids\":[\"fairylights_aabbcc7ad611\"],\"name\":\"Fairy Lights 7AD611\","
              "\"mf\":\"DIY\",\"mdl\":\"Fairy light bottle lamp (state = last command, no feedback)\","
              "\"sw\":\"0.7.0\",\"cu\":\"http://192.168.178.43/\"}}");
}
