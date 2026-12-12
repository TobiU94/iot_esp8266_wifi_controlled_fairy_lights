#include <cstdint>
#include <ostream>
#include <string>

#include <gtest/gtest.h>

#include "ReleaseVersion.h"

using ::testing::TestParamInfo;
using ::testing::Values;
using ::testing::WithParamInterface;

// Row types live in a named namespace (see test_ota_updater.cpp for why).
namespace release_version_cases
{
    struct ValidCase
    {
        const char *text;
        uint32_t major;
        uint32_t minor;
        uint32_t patch;
        const char *name;
    };

    void PrintTo(const ValidCase &c, std::ostream *os)
    {
        *os << "{text=\"" << c.text << "\"}";
    }

    struct InvalidCase
    {
        std::string text; // std::string, so rows can hold embedded '\0'
        const char *name;
    };

    void PrintTo(const InvalidCase &c, std::ostream *os)
    {
        *os << "{text=\"" << c.text << "\"}";
    }

    struct OrderCase
    {
        const char *newer;
        const char *older;
        const char *name;
    };

    void PrintTo(const OrderCase &c, std::ostream *os)
    {
        *os << "{newer=\"" << c.newer << "\", older=\"" << c.older << "\"}";
    }
}

using release_version_cases::InvalidCase;
using release_version_cases::OrderCase;
using release_version_cases::ValidCase;

namespace
{
    template <typename Case>
    std::string RowName(const TestParamInfo<Case> &info)
    {
        return info.param.name;
    }

    ReleaseVersion parsed(const char *text)
    {
        ReleaseVersion version;
        EXPECT_TRUE(ReleaseVersion::parse(text, version)) << text;
        return version;
    }

    class ValidReleaseVersionTest : public ::testing::Test, public WithParamInterface<ValidCase>
    {
    };

    class InvalidReleaseVersionTest : public ::testing::Test, public WithParamInterface<InvalidCase>
    {
    };

    class ReleaseVersionOrderTest : public ::testing::Test, public WithParamInterface<OrderCase>
    {
    };
}

// P1-P6: a plain MAJOR.MINOR.PATCH parses into its three numbers.
TEST_P(ValidReleaseVersionTest, ParsesAllThreeParts)
{
    const ValidCase &c = GetParam();
    ReleaseVersion version;

    ASSERT_TRUE(ReleaseVersion::parse(c.text, version));
    EXPECT_EQ(c.major, version.major);
    EXPECT_EQ(c.minor, version.minor);
    EXPECT_EQ(c.patch, version.patch);
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    ValidReleaseVersionTest,
    Values(
        ValidCase{"0.0.0", 0, 0, 0, "all_zero"},
        ValidCase{"0.2.2", 0, 2, 2, "current_release_shape"},
        ValidCase{"1.2.3", 1, 2, 3, "simple"},
        ValidCase{"10.20.30", 10, 20, 30, "multi_digit"},
        ValidCase{"4294967295.4294967295.4294967295", UINT32_MAX, UINT32_MAX, UINT32_MAX, "uint32_max_parts"},
        ValidCase{"1.0.10", 1, 0, 10, "zero_inside"}),
    RowName<ValidCase>);

// I1-I22: anything else is rejected, and the output stays untouched.
TEST_P(InvalidReleaseVersionTest, IsRejectedWithoutTouchingOutput)
{
    const InvalidCase &c = GetParam();
    ReleaseVersion version;
    version.major = 7;
    version.minor = 8;
    version.patch = 9;

    EXPECT_FALSE(ReleaseVersion::parse(c.text, version));
    EXPECT_EQ(7u, version.major);
    EXPECT_EQ(8u, version.minor);
    EXPECT_EQ(9u, version.patch);
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    InvalidReleaseVersionTest,
    Values(
        InvalidCase{"", "empty"},
        InvalidCase{"garbage", "garbage"},
        InvalidCase{"debugBuild", "debug_build_name"},
        InvalidCase{"v1.2.3", "v_prefix"},
        InvalidCase{"1", "one_part"},
        InvalidCase{"1.2", "two_parts"},
        InvalidCase{"1.2.3.4", "four_parts"},
        InvalidCase{".1.2", "leading_dot"},
        InvalidCase{"1.2.", "trailing_dot"},
        InvalidCase{"1..3", "empty_part"},
        InvalidCase{"01.2.3", "leading_zero_major"},
        InvalidCase{"1.02.3", "leading_zero_minor"},
        InvalidCase{"1.2.03", "leading_zero_patch"},
        InvalidCase{"1.2.-3", "minus_sign"},
        InvalidCase{"1.2.+3", "plus_sign"},
        InvalidCase{" 1.2.3", "leading_space"},
        InvalidCase{"1.2.3\n", "trailing_newline"},
        InvalidCase{"1.2.3-dev.7", "prerelease"},
        InvalidCase{"1.2.3+abc", "build_metadata"},
        InvalidCase{"4294967296.0.0", "uint32_overflow"},
        InvalidCase{"99999999999999999999.0.0", "uint64_overflow"},
        InvalidCase{std::string("1.2.3\0", 6), "embedded_nul"}),
    RowName<InvalidCase>);

// L1-L2: the length limit is exactly the longest possible release version.
TEST(ReleaseVersionLengthTest, LongestReleaseVersionFitsTheLimit)
{
    const std::string longest = "4294967295.4294967295.4294967295";
    ASSERT_EQ(ReleaseVersion::MAX_LENGTH, longest.size());

    ReleaseVersion version;
    EXPECT_TRUE(ReleaseVersion::parse(longest, version));
}

TEST(ReleaseVersionLengthTest, LongerTextIsRejected)
{
    ReleaseVersion version;
    EXPECT_FALSE(ReleaseVersion::parse(std::string(ReleaseVersion::MAX_LENGTH + 1, '1'), version));
    EXPECT_FALSE(ReleaseVersion::parse(std::string(10000, '1'), version));
}

// C1-C8: comparison is numeric, part by part, major first.
TEST_P(ReleaseVersionOrderTest, NewerIsNewerAndNotTheOtherWayRound)
{
    const OrderCase &c = GetParam();

    EXPECT_TRUE(parsed(c.newer).isNewerThan(parsed(c.older)));
    EXPECT_FALSE(parsed(c.older).isNewerThan(parsed(c.newer)));
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    ReleaseVersionOrderTest,
    Values(
        OrderCase{"1.2.4", "1.2.3", "patch"},
        OrderCase{"1.3.0", "1.2.9", "minor_beats_patch"},
        OrderCase{"2.0.0", "1.9.9", "major_beats_minor"},
        OrderCase{"1.10.0", "1.9.0", "numeric_minor"},
        OrderCase{"1.2.10", "1.2.9", "numeric_patch"},
        OrderCase{"10.0.0", "9.99.99", "numeric_major"},
        OrderCase{"0.0.1", "0.0.0", "from_zero"},
        OrderCase{"4294967295.0.0", "4294967294.4294967295.4294967295", "uint32_max"}),
    RowName<OrderCase>);

// C9: equal versions are not newer than each other.
TEST(ReleaseVersionEqualTest, EqualIsNotNewer)
{
    EXPECT_FALSE(parsed("1.2.3").isNewerThan(parsed("1.2.3")));
}
