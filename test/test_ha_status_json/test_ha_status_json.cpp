#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include <ArduinoJson.h>
#include <gmock/gmock.h>

#include "HaStatusJson.h"
#include "../support/JsonEquivalence.h"
#include "../support/LimitedAllocator.h"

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

    LinkStatus connected()
    {
        LinkStatus s = contractExample();
        s.state = LinkPhase::Connected;
        s.reason = LinkReason::None;
        s.failuresInARow = 0;
        s.hasConnectedFor = true;
        s.connectedForSeconds = 3600;
        s.hasLastUp = false;
        s.lastUpSecondsAgo = 0;
        return s;
    }

    std::string format(const LinkStatus &status)
    {
        std::vector<char> buffer(HaStatusJson::BUFFER_SIZE);
        EXPECT_TRUE(formatHaStatusJson(status, buffer.data(), buffer.size()));
        return std::string(buffer.data());
    }

    // The reply, parsed, for checks of one field.
    JsonDocument parsed(const LinkStatus &status)
    {
        JsonDocument doc;
        EXPECT_EQ(deserializeJson(doc, format(status)), DeserializationError::Ok);
        return doc;
    }

    // Content, not layout: each case parses to the same JSON as before
    // (specs/005-arduinojson-formatters research R7).
    TEST(HaStatusJsonTest, MatchesTheContractExample)
    {
        expectSameJson("{\n"
                       "  \"state\": \"failing\",\n"
                       "  \"reason\": \"loginRefused\",\n"
                       "  \"failuresInARow\": 3,\n"
                       "  \"connectedForSeconds\": null,\n"
                       "  \"lastUpSecondsAgo\": 912,\n"
                       "  \"broker\": { \"address\": \"192.168.178.20\", \"port\": 1883 }\n"
                       "}",
                       format(contractExample()));
    }

    TEST(HaStatusJsonTest, MatchesTheNewLayoutExactly)
    {
        // The library's layout: \r\n line endings, and the broker object over
        // several lines (specs/005-arduinojson-formatters contracts/json-outputs.md).
        EXPECT_EQ(format(connected()),
                  "{\r\n"
                  "  \"state\": \"connected\",\r\n"
                  "  \"reason\": null,\r\n"
                  "  \"failuresInARow\": 0,\r\n"
                  "  \"connectedForSeconds\": 3600,\r\n"
                  "  \"lastUpSecondsAgo\": null,\r\n"
                  "  \"broker\": {\r\n"
                  "    \"address\": \"192.168.178.20\",\r\n"
                  "    \"port\": 1883\r\n"
                  "  }\r\n"
                  "}");
    }

    TEST(HaStatusJsonTest, OffHasNoReasonTimesOrBroker)
    {
        LinkStatus s; // the defaults are Off
        expectSameJson("{\n"
                       "  \"state\": \"off\",\n"
                       "  \"reason\": null,\n"
                       "  \"failuresInARow\": 0,\n"
                       "  \"connectedForSeconds\": null,\n"
                       "  \"lastUpSecondsAgo\": null,\n"
                       "  \"broker\": null\n"
                       "}",
                       format(s));
    }

    TEST(HaStatusJsonTest, ConnectedShowsHowLongAndNoLastUp)
    {
        expectSameJson("{\n"
                       "  \"state\": \"connected\",\n"
                       "  \"reason\": null,\n"
                       "  \"failuresInARow\": 0,\n"
                       "  \"connectedForSeconds\": 3600,\n"
                       "  \"lastUpSecondsAgo\": null,\n"
                       "  \"broker\": { \"address\": \"192.168.178.20\", \"port\": 1883 }\n"
                       "}",
                       format(connected()));
    }

    TEST(HaStatusJsonTest, ConnectingBeforeTheFirstConnect)
    {
        LinkStatus s = contractExample();
        s.state = LinkPhase::Connecting;
        s.reason = LinkReason::None;
        s.failuresInARow = 0;
        s.hasLastUp = false;
        expectSameJson("{\n"
                       "  \"state\": \"connecting\",\n"
                       "  \"reason\": null,\n"
                       "  \"failuresInARow\": 0,\n"
                       "  \"connectedForSeconds\": null,\n"
                       "  \"lastUpSecondsAgo\": null,\n"
                       "  \"broker\": { \"address\": \"192.168.178.20\", \"port\": 1883 }\n"
                       "}",
                       format(s));
    }

    TEST(HaStatusJsonTest, EachReasonHasItsName)
    {
        LinkStatus s = contractExample();
        s.reason = LinkReason::Unreachable;
        EXPECT_STREQ(parsed(s)["reason"].as<const char *>(), "unreachable");
        s.reason = LinkReason::LoginRefused;
        EXPECT_STREQ(parsed(s)["reason"].as<const char *>(), "loginRefused");
    }

    TEST(HaStatusJsonTest, InvalidSettingsHaveNoBroker)
    {
        LinkStatus s;
        s.state = LinkPhase::Failing;
        s.reason = LinkReason::SettingsInvalid;
        s.failuresInARow = 1;
        s.hasBroker = false;
        expectSameJson("{\n"
                       "  \"state\": \"failing\",\n"
                       "  \"reason\": \"settingsInvalid\",\n"
                       "  \"failuresInARow\": 1,\n"
                       "  \"connectedForSeconds\": null,\n"
                       "  \"lastUpSecondsAgo\": null,\n"
                       "  \"broker\": null\n"
                       "}",
                       format(s));
    }

    TEST(HaStatusJsonTest, EscapesQuotesAndBackslashesInTheAddress)
    {
        // Validation never lets these through; the reply stays valid JSON
        // anyway, and the address reads back as it was. A line break is
        // escaped now; before spec 005 it became '?'.
        LinkStatus s = contractExample();
        std::strcpy(s.brokerAddress, "a\"b\\c\nd");
        EXPECT_STREQ(parsed(s)["broker"]["address"].as<const char *>(), "a\"b\\c\nd");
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
        EXPECT_THAT(body, HasSubstr("\"failuresInARow\": 4294967295,"));
        EXPECT_THAT(body, HasSubstr("\"connectedForSeconds\": 18446744073709551615,"));
        EXPECT_THAT(body, HasSubstr("\"lastUpSecondsAgo\": 18446744073709551615,"));
        EXPECT_THAT(body, HasSubstr("\"port\": 65535"));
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

    TEST(HaStatusJsonTest, RunningOutOfMemoryFails)
    {
        LimitedAllocator stingy(16);
        std::vector<char> buffer(HaStatusJson::BUFFER_SIZE);
        EXPECT_FALSE(formatHaStatusJson(contractExample(), buffer.data(), buffer.size(), stingy));
        EXPECT_GT(stingy.refusedRequests(), 0u);
    }

    TEST(HaStatusJsonTest, EnoughMemorySucceeds)
    {
        LimitedAllocator generous(64 * 1024);
        std::vector<char> buffer(HaStatusJson::BUFFER_SIZE);
        ASSERT_TRUE(formatHaStatusJson(contractExample(), buffer.data(), buffer.size(), generous));
        EXPECT_EQ(std::string(buffer.data()), format(contractExample()));
        EXPECT_GT(generous.bytesHandedOut(), 0u);
        EXPECT_EQ(generous.refusedRequests(), 0u);
    }

    TEST(HaStatusJsonTest, WorksWithoutAnAllocator)
    {
        // The form LightWebServer calls.
        std::vector<char> buffer(HaStatusJson::BUFFER_SIZE);
        ASSERT_TRUE(formatHaStatusJson(contractExample(), buffer.data(), buffer.size()));
        expectSameJson("{\"state\":\"failing\",\"reason\":\"loginRefused\",\"failuresInARow\":3,"
                       "\"connectedForSeconds\":null,\"lastUpSecondsAgo\":912,"
                       "\"broker\":{\"address\":\"192.168.178.20\",\"port\":1883}}",
                       buffer.data());
    }

    TEST(HaStatusJsonTest, HasNoUserOrPasswordField)
    {
        const std::string body = format(contractExample());
        EXPECT_THAT(body, Not(HasSubstr("user")));
        EXPECT_THAT(body, Not(HasSubstr("password")));
    }
}
