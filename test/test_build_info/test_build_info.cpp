#include <gtest/gtest.h>

#include "BuildInfo.h"

// Tests of the build-time check on the running version (include/BuildInfo.h,
// specs/005-arduinojson-formatters research R6). It replaces the run-time `?`
// replacement of control characters in the Home Assistant discovery config.

// The same cases at compile time, where the firmware uses the check.
static_assert(hasNoControlCharacters("0.7.0"), "a release version is accepted");
static_assert(hasNoControlCharacters(""), "an empty version is accepted");
static_assert(hasNoControlCharacters("debugBuild"), "the debug version is accepted");
static_assert(hasNoControlCharacters("0.0.0-dev"), "the fallback version is accepted");
static_assert(hasNoControlCharacters("\x7f"), "only characters below 0x20 are refused");
static_assert(!hasNoControlCharacters("1.0\n"), "a line break is refused");
static_assert(!hasNoControlCharacters("\x01"), "the first control character is refused");
static_assert(!hasNoControlCharacters("1.0\x1f"), "the last control character is refused");

TEST(BuildInfoTest, AcceptsTheVersionsTheBuildUses)
{
    EXPECT_TRUE(hasNoControlCharacters("0.7.0"));
    EXPECT_TRUE(hasNoControlCharacters(""));
    EXPECT_TRUE(hasNoControlCharacters("debugBuild"));
    EXPECT_TRUE(hasNoControlCharacters("0.0.0-dev"));
}

TEST(BuildInfoTest, RefusesALineBreak)
{
    EXPECT_FALSE(hasNoControlCharacters("1.0\n"));
}

TEST(BuildInfoTest, RefusesTheFirstAndLastControlCharacters)
{
    EXPECT_FALSE(hasNoControlCharacters("\x01"));
    EXPECT_FALSE(hasNoControlCharacters("1.0\x1f"));
}

TEST(BuildInfoTest, AcceptsDelete)
{
    // 0x7f isn't below 0x20: JSON allows it raw, and the library writes it raw.
    EXPECT_TRUE(hasNoControlCharacters("\x7f"));
}

TEST(BuildInfoTest, TheBuiltInVersionPasses)
{
    EXPECT_TRUE(hasNoControlCharacters(FIRMWARE_VERSION));
}
