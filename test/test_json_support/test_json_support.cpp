#include <string>

#include <ArduinoJson.h>
#include <gtest/gtest-spi.h>
#include <gtest/gtest.h>

#include "../support/JsonEquivalence.h"
#include "../support/LimitedAllocator.h"

// Tests of the shared helpers in test/support/ (specs/005-arduinojson-formatters
// research R3, R7). The formatter suites rely on them, so they are checked first.

TEST(JsonEquivalenceTest, LayoutDoesNotMatter)
{
    const std::string pretty = "{\n  \"a\": 1,\n  \"b\": {\n    \"c\": null\n  }\n}";
    const std::string prettyCrLf = "{\r\n  \"a\": 1,\r\n  \"b\": {\r\n    \"c\": null\r\n  }\r\n}";
    const std::string compact = "{\"a\":1,\"b\":{\"c\":null}}";

    EXPECT_EQ(compactJson(pretty), compact);
    EXPECT_EQ(compactJson(prettyCrLf), compact);
    expectSameJson(pretty, prettyCrLf);
}

TEST(JsonEquivalenceTest, KeyOrderMatters)
{
    EXPECT_NE(compactJson("{\"a\":1,\"b\":2}"), compactJson("{\"b\":2,\"a\":1}"));
}

TEST(JsonEquivalenceTest, NullIsNotZero)
{
    EXPECT_NE(compactJson("{\"a\":null}"), compactJson("{\"a\":0}"));
}

TEST(JsonEquivalenceTest, StringIsNotNumber)
{
    EXPECT_NE(compactJson("{\"a\":\"1\"}"), compactJson("{\"a\":1}"));
}

TEST(JsonEquivalenceTest, MissingKeyMatters)
{
    EXPECT_NE(compactJson("{\"a\":1,\"b\":2}"), compactJson("{\"a\":1}"));
}

TEST(JsonEquivalenceTest, InvalidJsonIsReportedAsAFailure)
{
    EXPECT_NONFATAL_FAILURE(compactJson("{\"a\":"), "not valid JSON");
}

TEST(JsonEquivalenceTest, LargestUnsigned64BitValueSurvives)
{
    EXPECT_EQ(compactJson("{\"age\": 18446744073709551615}"),
              "{\"age\":18446744073709551615}");
}

TEST(LimitedAllocatorTest, NoMemoryOverflowsTheDocument)
{
    LimitedAllocator allocator(0);
    {
        JsonDocument doc(&allocator);
        doc["text"] = std::string("a value that has to be copied");
        EXPECT_TRUE(doc.overflowed());
    }
    EXPECT_GT(allocator.refusedRequests(), 0u);
    EXPECT_EQ(allocator.bytesHandedOut(), 0u);
}

TEST(LimitedAllocatorTest, EnoughMemoryDoesNotOverflow)
{
    LimitedAllocator allocator(64 * 1024);
    {
        JsonDocument doc(&allocator);
        doc["text"] = std::string("a value that has to be copied");
        EXPECT_FALSE(doc.overflowed());
    }
    EXPECT_EQ(allocator.refusedRequests(), 0u);
    EXPECT_GT(allocator.bytesHandedOut(), 0u);
}
