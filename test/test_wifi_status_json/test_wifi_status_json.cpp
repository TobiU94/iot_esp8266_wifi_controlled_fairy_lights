#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <gmock/gmock.h>

#include "WifiStatusJson.h"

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

    TEST(WifiStatusJsonTest, MatchesTheContractExampleExactly)
    {
        EXPECT_EQ(format(contractExample()),
                  "{\n"
                  "  \"firstJoinAfterSeconds\": 42,\n"
                  "  \"joinedForSeconds\": 3600,\n"
                  "  \"losses\": 2,\n"
                  "  \"lastLossSeconds\": 300,\n"
                  "  \"startedBySelfRestart\": false\n"
                  "}");
    }

    TEST(WifiStatusJsonTest, NoLossYetGivesNullAndZero)
    {
        ConnectionRecord r = contractExample();
        r.losses = 0;
        r.hasLastLoss = false;
        r.lastLossSeconds = 0;
        r.startedBySelfRestart = true;
        EXPECT_EQ(format(r),
                  "{\n"
                  "  \"firstJoinAfterSeconds\": 42,\n"
                  "  \"joinedForSeconds\": 3600,\n"
                  "  \"losses\": 0,\n"
                  "  \"lastLossSeconds\": null,\n"
                  "  \"startedBySelfRestart\": true\n"
                  "}");
    }

    TEST(WifiStatusJsonTest, NotJoinedGivesNullJoinTimes)
    {
        ConnectionRecord r; // before the first join; the lamp can't answer then
        EXPECT_EQ(format(r),
                  "{\n"
                  "  \"firstJoinAfterSeconds\": null,\n"
                  "  \"joinedForSeconds\": null,\n"
                  "  \"losses\": 0,\n"
                  "  \"lastLossSeconds\": null,\n"
                  "  \"startedBySelfRestart\": false\n"
                  "}");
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
