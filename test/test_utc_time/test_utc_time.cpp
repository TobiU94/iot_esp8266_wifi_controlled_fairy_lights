#include <cstdint>
#include <string>

#include <gmock/gmock.h>

#include "UtcTime.h"

using ::testing::TestParamInfo;
using ::testing::Values;
using ::testing::WithParamInterface;

// Pure UTC helpers: specs/002-ota-check-observability, research R4, R5.

namespace utc_cases
{
    struct IsoCase
    {
        int64_t epochSeconds;
        const char *expected;
        const char *name;
    };

    void PrintTo(const IsoCase &c, std::ostream *os)
    {
        *os << "{epochSeconds=" << c.epochSeconds << ", expected=\"" << c.expected << "\"}";
    }

    struct ParseCase
    {
        const char *text;
        bool ok;
        int64_t epochSeconds; // checked only if ok
        const char *name;
    };

    void PrintTo(const ParseCase &c, std::ostream *os)
    {
        *os << "{text=\"" << c.text << "\", ok=" << c.ok << ", epochSeconds=" << c.epochSeconds << "}";
    }
}

using utc_cases::IsoCase;
using utc_cases::ParseCase;

namespace
{
    template <typename Case>
    std::string RowName(const TestParamInfo<Case> &info)
    {
        return info.param.name;
    }

    std::string iso(int64_t epochSeconds)
    {
        char out[UtcTime::ISO_BUFFER_SIZE];
        UtcTime::formatIso(epochSeconds, out);
        return out;
    }

    class FormatIsoTest : public ::testing::Test, public WithParamInterface<IsoCase>
    {
    };

    class ParseBuildTimestampTest : public ::testing::Test, public WithParamInterface<ParseCase>
    {
    };
}

// U1: ISO 8601 UTC, including leap days, year ends and a century year that
// is not a leap year.
TEST_P(FormatIsoTest, WritesIsoUtc)
{
    EXPECT_EQ(GetParam().expected, iso(GetParam().epochSeconds));
}

INSTANTIATE_TEST_SUITE_P(
    Dates,
    FormatIsoTest,
    Values(
        IsoCase{0, "1970-01-01T00:00:00Z", "epoch"},
        IsoCase{1797120000, "2026-12-13T00:00:00Z", "spec_date"},
        IsoCase{1797182463, "2026-12-13T17:21:03Z", "time_of_day"},
        IsoCase{1835395199, "2028-02-28T23:59:59Z", "before_leap_day"},
        IsoCase{1835395200, "2028-02-29T00:00:00Z", "leap_day"},
        IsoCase{1835481600, "2028-03-01T00:00:00Z", "after_leap_day"},
        IsoCase{1830297599, "2027-12-31T23:59:59Z", "year_end"},
        IsoCase{1830297600, "2028-01-01T00:00:00Z", "new_year"},
        IsoCase{4107456000, "2100-02-28T00:00:00Z", "century_feb_28"},
        IsoCase{4107542400, "2100-03-01T00:00:00Z", "century_not_leap"}),
    RowName<IsoCase>);

// U2: only "YYYY-MM-DDTHH:MM:SS" with fields in range parses.
TEST_P(ParseBuildTimestampTest, ParsesOnlyIsoBuildTimes)
{
    const ParseCase &c = GetParam();
    int64_t epochSeconds = -1;

    EXPECT_EQ(c.ok, UtcTime::parseBuildTimestamp(c.text, epochSeconds));
    if (c.ok)
    {
        EXPECT_EQ(c.epochSeconds, epochSeconds);
    }
}

INSTANTIATE_TEST_SUITE_P(
    Texts,
    ParseBuildTimestampTest,
    Values(
        ParseCase{"2026-12-13T01:29:21", true, 1797125361, "ci_build_time"},
        ParseCase{"2028-02-29T00:00:00", true, 1835395200, "leap_day"},
        ParseCase{"1970-01-01T00:00:00", true, 0, "epoch"},
        ParseCase{"19700101-101010", false, 0, "debug_build"},
        ParseCase{"Dec 13 2026 10:00:00", false, 0, "compiler_date"},
        ParseCase{"", false, 0, "empty"},
        ParseCase{"2026-12-13T01:29:21Z", false, 0, "trailing_z"},
        ParseCase{"2026-12-13T01:29", false, 0, "too_short"},
        ParseCase{"2026-13-01T00:00:00", false, 0, "month_13"},
        ParseCase{"2026-00-01T00:00:00", false, 0, "month_0"},
        ParseCase{"2026-02-29T00:00:00", false, 0, "feb_29_not_leap"},
        ParseCase{"2026-04-31T00:00:00", false, 0, "april_31"},
        ParseCase{"2026-12-00T00:00:00", false, 0, "day_0"},
        ParseCase{"2026-12-13T24:00:00", false, 0, "hour_24"},
        ParseCase{"2026-12-13T00:60:00", false, 0, "minute_60"},
        ParseCase{"2026-12-13T00:00:60", false, 0, "second_60"},
        ParseCase{"2026-12-13T0a:00:00", false, 0, "not_a_digit"},
        ParseCase{"1969-12-31T23:59:59", false, 0, "before_1970"}),
    RowName<ParseCase>);

TEST(ParseBuildTimestampTest, NullIsNotABuildTime)
{
    int64_t epochSeconds = 0;
    EXPECT_FALSE(UtcTime::parseBuildTimestamp(nullptr, epochSeconds));
}

// U3: the floor is the build time if it parses, else the fixed floor.
TEST(PlausibilityFloorTest, BuildTimeOrFixedFloor)
{
    EXPECT_EQ(1797125361, UtcTime::plausibilityFloor("2026-12-13T01:29:21"));
    EXPECT_EQ(UtcTime::FIXED_PLAUSIBILITY_FLOOR, UtcTime::plausibilityFloor("19700101-101010"));
    EXPECT_EQ(UtcTime::FIXED_PLAUSIBILITY_FLOOR, UtcTime::plausibilityFloor("Dec 13 2026 10:00:00"));
    EXPECT_EQ(UtcTime::FIXED_PLAUSIBILITY_FLOOR, UtcTime::plausibilityFloor(nullptr));
    EXPECT_EQ(1797120000, UtcTime::FIXED_PLAUSIBILITY_FLOOR); // 2026-12-13T00:00:00Z
}
