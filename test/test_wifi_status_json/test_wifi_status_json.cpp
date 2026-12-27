#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <gmock/gmock.h>

#include "WifiStatusJson.h"
#include "../support/JsonEquivalence.h"
#include "../support/LimitedAllocator.h"

using ::testing::HasSubstr;
using ::testing::Not;

namespace
{
    // The example of specs/004-wifi-reconnect/contracts/wifi-status.md.
    ConnectionRecord contractExample()
    {
        ConnectionRecord r;
        r.phase = WifiPhase::Joined;
        r.hasFirstJoin = true;
        r.firstJoinAfterSeconds = 42;
        r.hasJoinedFor = true;
        r.joinedForSeconds = 3600;
        r.losses = 2;
        r.hasLastLoss = true;
        r.lastLossSeconds = 300;
        r.startedBySelfRestart = false;
        return r;
    }

    std::string format(const ConnectionRecord &record)
    {
        std::vector<char> buffer(WifiStatusJson::BUFFER_SIZE);
        EXPECT_TRUE(formatWifiStatusJson(record, buffer.data(), buffer.size()));
        return std::string(buffer.data());
    }

    // Content, not layout: each case parses to the same JSON as before
    // (specs/005-arduinojson-formatters research R7).
    TEST(WifiStatusJsonTest, MatchesTheContractExample)
    {
        expectSameJson("{\n"
                       "  \"firstJoinAfterSeconds\": 42,\n"
                       "  \"joinedForSeconds\": 3600,\n"
                       "  \"losses\": 2,\n"
                       "  \"lastLossSeconds\": 300,\n"
                       "  \"startedBySelfRestart\": false\n"
                       "}",
                       format(contractExample()));
    }

    TEST(WifiStatusJsonTest, MatchesTheNewLayoutExactly)
    {
        // The library's layout: \r\n line endings, none after the closing
        // brace (specs/005-arduinojson-formatters contracts/json-outputs.md).
        EXPECT_EQ(format(contractExample()),
                  "{\r\n"
                  "  \"firstJoinAfterSeconds\": 42,\r\n"
                  "  \"joinedForSeconds\": 3600,\r\n"
                  "  \"losses\": 2,\r\n"
                  "  \"lastLossSeconds\": 300,\r\n"
                  "  \"startedBySelfRestart\": false\r\n"
                  "}");
    }

    TEST(WifiStatusJsonTest, NoLossYetGivesNullAndZero)
    {
        ConnectionRecord r = contractExample();
        r.losses = 0;
        r.hasLastLoss = false;
        r.lastLossSeconds = 0;
        r.startedBySelfRestart = true;
        expectSameJson("{\n"
                       "  \"firstJoinAfterSeconds\": 42,\n"
                       "  \"joinedForSeconds\": 3600,\n"
                       "  \"losses\": 0,\n"
                       "  \"lastLossSeconds\": null,\n"
                       "  \"startedBySelfRestart\": true\n"
                       "}",
                       format(r));
    }

    TEST(WifiStatusJsonTest, NotJoinedGivesNullJoinTimes)
    {
        ConnectionRecord r; // before the first join; the lamp can't answer then
        expectSameJson("{\n"
                       "  \"firstJoinAfterSeconds\": null,\n"
                       "  \"joinedForSeconds\": null,\n"
                       "  \"losses\": 0,\n"
                       "  \"lastLossSeconds\": null,\n"
                       "  \"startedBySelfRestart\": false\n"
                       "}",
                       format(r));
    }

    ConnectionRecord longestRecord()
    {
        ConnectionRecord r = contractExample();
        r.firstJoinAfterSeconds = UINT32_MAX;
        r.joinedForSeconds = UINT64_MAX;
        r.losses = UINT32_MAX;
        r.lastLossSeconds = UINT32_MAX;
        r.startedBySelfRestart = false;
        return r;
    }

    TEST(WifiStatusJsonTest, LongestReplyFitsTheBuffer)
    {
        const std::string json = format(longestRecord());
        EXPECT_THAT(json, HasSubstr("\"firstJoinAfterSeconds\": 4294967295,"));
        EXPECT_THAT(json, HasSubstr("\"joinedForSeconds\": 18446744073709551615,"));
        EXPECT_THAT(json, HasSubstr("\"losses\": 4294967295,"));
        EXPECT_THAT(json, HasSubstr("\"lastLossSeconds\": 4294967295,"));
        EXPECT_LT(json.size(), WifiStatusJson::BUFFER_SIZE);
    }

    TEST(WifiStatusJsonTest, BufferOneByteTooSmallFails)
    {
        const ConnectionRecord r = longestRecord();
        const std::size_t needed = format(r).size() + 1; // with the '\0'
        std::vector<char> buffer(needed - 1);
        EXPECT_FALSE(formatWifiStatusJson(r, buffer.data(), buffer.size()));
        std::vector<char> exact(needed);
        EXPECT_TRUE(formatWifiStatusJson(r, exact.data(), exact.size()));
    }

    TEST(WifiStatusJsonTest, RunningOutOfMemoryFails)
    {
        LimitedAllocator stingy(16);
        std::vector<char> buffer(WifiStatusJson::BUFFER_SIZE);
        EXPECT_FALSE(formatWifiStatusJson(contractExample(), buffer.data(), buffer.size(), stingy));
        EXPECT_GT(stingy.refusedRequests(), 0u);
    }

    TEST(WifiStatusJsonTest, EnoughMemorySucceeds)
    {
        LimitedAllocator generous(64 * 1024);
        std::vector<char> buffer(WifiStatusJson::BUFFER_SIZE);
        ASSERT_TRUE(formatWifiStatusJson(contractExample(), buffer.data(), buffer.size(), generous));
        EXPECT_EQ(std::string(buffer.data()), format(contractExample()));
        EXPECT_GT(generous.bytesHandedOut(), 0u);
        EXPECT_EQ(generous.refusedRequests(), 0u);
    }

    TEST(WifiStatusJsonTest, WorksWithoutAnAllocator)
    {
        // The form LightWebServer calls.
        std::vector<char> buffer(WifiStatusJson::BUFFER_SIZE);
        ASSERT_TRUE(formatWifiStatusJson(contractExample(), buffer.data(), buffer.size()));
        expectSameJson("{\"firstJoinAfterSeconds\":42,\"joinedForSeconds\":3600,\"losses\":2,"
                       "\"lastLossSeconds\":300,\"startedBySelfRestart\":false}",
                       buffer.data());
    }

    TEST(WifiStatusJsonTest, ContainsNoNetworkNameAddressOrPassword)
    {
        const std::string json = format(contractExample());
        EXPECT_THAT(json, Not(HasSubstr("ssid")));
        EXPECT_THAT(json, Not(HasSubstr("SSID")));
        EXPECT_THAT(json, Not(HasSubstr("name")));
        EXPECT_THAT(json, Not(HasSubstr("ip")));
        EXPECT_THAT(json, Not(HasSubstr("pass")));
        EXPECT_THAT(json, Not(HasSubstr("psk")));
    }
}
