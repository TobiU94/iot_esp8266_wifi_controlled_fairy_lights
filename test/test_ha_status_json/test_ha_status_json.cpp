#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include <gmock/gmock.h>

#include "HaStatusJson.h"

using ::testing::HasSubstr;
using ::testing::Not;

namespace
{
    // The example of specs/003-home-assistant-integration/contracts/ha-http.md.
    LinkStatus contractExample()
    {
        LinkStatus s;
        s.state = LinkPhase::Failing;
        s.reason = LinkReason::LoginRefused;
        s.failuresInARow = 3;
        s.hasConnectedFor = false;
        s.hasLastUp = true;
        s.lastUpSecondsAgo = 912;
        s.hasBroker = true;
        std::strcpy(s.brokerAddress, "192.168.178.20");
        s.brokerPort = 1883;
        return s;
    }

    std::string format(const LinkStatus &status)
    {
        std::vector<char> buffer(HaStatusJson::BUFFER_SIZE);
        EXPECT_TRUE(formatHaStatusJson(status, buffer.data(), buffer.size()));
        return std::string(buffer.data());
    }

    TEST(HaStatusJsonTest, MatchesTheContractExampleExactly)
    {
        EXPECT_EQ(format(contractExample()),
                  "{\n"
                  "  \"state\": \"failing\",\n"
                  "  \"reason\": \"loginRefused\",\n"
                  "  \"failuresInARow\": 3,\n"
                  "  \"connectedForSeconds\": null,\n"
                  "  \"lastUpSecondsAgo\": 912,\n"
                  "  \"broker\": { \"address\": \"192.168.178.20\", \"port\": 1883 }\n"
                  "}");
    }

    TEST(HaStatusJsonTest, OffHasNoReasonTimesOrBroker)
    {
        LinkStatus s; // the defaults are Off
        EXPECT_EQ(format(s),
                  "{\n"
                  "  \"state\": \"off\",\n"
                  "  \"reason\": null,\n"
                  "  \"failuresInARow\": 0,\n"
                  "  \"connectedForSeconds\": null,\n"
                  "  \"lastUpSecondsAgo\": null,\n"
                  "  \"broker\": null\n"
                  "}");
    }

    TEST(HaStatusJsonTest, ConnectedShowsHowLongAndNoLastUp)
    {
        LinkStatus s = contractExample();
        s.state = LinkPhase::Connected;
        s.reason = LinkReason::None;
        s.failuresInARow = 0;
        s.hasConnectedFor = true;
        s.connectedForSeconds = 3600;
        s.hasLastUp = false;
        s.lastUpSecondsAgo = 0;
        EXPECT_EQ(format(s),
                  "{\n"
                  "  \"state\": \"connected\",\n"
                  "  \"reason\": null,\n"
                  "  \"failuresInARow\": 0,\n"
                  "  \"connectedForSeconds\": 3600,\n"
                  "  \"lastUpSecondsAgo\": null,\n"
                  "  \"broker\": { \"address\": \"192.168.178.20\", \"port\": 1883 }\n"
                  "}");
    }

    TEST(HaStatusJsonTest, ConnectingBeforeTheFirstConnect)
    {
        LinkStatus s = contractExample();
        s.state = LinkPhase::Connecting;
        s.reason = LinkReason::None;
        s.failuresInARow = 0;
        s.hasLastUp = false;
        EXPECT_EQ(format(s),
                  "{\n"
                  "  \"state\": \"connecting\",\n"
                  "  \"reason\": null,\n"
                  "  \"failuresInARow\": 0,\n"
                  "  \"connectedForSeconds\": null,\n"
                  "  \"lastUpSecondsAgo\": null,\n"
                  "  \"broker\": { \"address\": \"192.168.178.20\", \"port\": 1883 }\n"
                  "}");
    }

    TEST(HaStatusJsonTest, EachReasonHasItsName)
    {
        LinkStatus s = contractExample();
        s.reason = LinkReason::Unreachable;
        EXPECT_THAT(format(s), HasSubstr("  \"reason\": \"unreachable\",\n"));
        s.reason = LinkReason::LoginRefused;
        EXPECT_THAT(format(s), HasSubstr("  \"reason\": \"loginRefused\",\n"));
    }

    TEST(HaStatusJsonTest, InvalidSettingsHaveNoBroker)
    {
        LinkStatus s;
        s.state = LinkPhase::Failing;
        s.reason = LinkReason::SettingsInvalid;
        s.failuresInARow = 1;
        s.hasBroker = false;
        EXPECT_EQ(format(s),
                  "{\n"
                  "  \"state\": \"failing\",\n"
                  "  \"reason\": \"settingsInvalid\",\n"
                  "  \"failuresInARow\": 1,\n"
                  "  \"connectedForSeconds\": null,\n"
                  "  \"lastUpSecondsAgo\": null,\n"
                  "  \"broker\": null\n"
                  "}");
    }

    TEST(HaStatusJsonTest, EscapesQuotesAndBackslashesInTheAddress)
    {
        // Validation never lets these through; the reply stays valid JSON anyway.
        LinkStatus s = contractExample();
        std::strcpy(s.brokerAddress, "a\"b\\c\nd");
        EXPECT_THAT(format(s), HasSubstr("\"address\": \"a\\\"b\\\\c?d\""));
    }

    LinkStatus longest()
    {
        LinkStatus s;
        s.state = LinkPhase::Connecting; // the longest state name
        s.reason = LinkReason::SettingsInvalid; // the longest reason
        s.failuresInARow = std::numeric_limits<std::uint32_t>::max();
        s.hasConnectedFor = true;
        s.connectedForSeconds = std::numeric_limits<std::uint64_t>::max();
        s.hasLastUp = true;
        s.lastUpSecondsAgo = std::numeric_limits<std::uint64_t>::max();
        s.hasBroker = true;
        std::memset(s.brokerAddress, '"', BrokerSettings::ADDRESS_MAX); // each escapes to two bytes
        s.brokerAddress[BrokerSettings::ADDRESS_MAX] = '\0';
        s.brokerPort = 65535;
        return s;
    }

    TEST(HaStatusJsonTest, TheLongestReplyFitsTheBuffer)
    {
        const std::string body = format(longest());
        EXPECT_THAT(body, HasSubstr("  \"failuresInARow\": 4294967295,\n"));
        EXPECT_THAT(body, HasSubstr("  \"connectedForSeconds\": 18446744073709551615,\n"));
        EXPECT_THAT(body, HasSubstr("  \"lastUpSecondsAgo\": 18446744073709551615,\n"));
        EXPECT_THAT(body, HasSubstr("\"port\": 65535 }"));
        EXPECT_LT(body.size(), HaStatusJson::BUFFER_SIZE);
    }

    TEST(HaStatusJsonTest, ATooSmallBufferReturnsFalse)
    {
        const std::string body = format(contractExample());
        std::vector<char> buffer(body.size()); // one byte short: no room for '\0'
        EXPECT_FALSE(formatHaStatusJson(contractExample(), buffer.data(), buffer.size()));
        std::vector<char> exact(body.size() + 1);
        EXPECT_TRUE(formatHaStatusJson(contractExample(), exact.data(), exact.size()));
    }

    TEST(HaStatusJsonTest, HasNoUserOrPasswordField)
    {
        const std::string body = format(contractExample());
        EXPECT_THAT(body, Not(HasSubstr("user")));
        EXPECT_THAT(body, Not(HasSubstr("password")));
    }
}
