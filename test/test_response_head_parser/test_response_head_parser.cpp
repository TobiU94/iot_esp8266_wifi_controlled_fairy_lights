#include <cstddef>
#include <string>

#include <gtest/gtest.h>

#include "ResponseHeadParser.h"

// The response-head parser of the OTA redirect fix
// (.specify/bugs/ota-update-failure/assessment.md).

namespace
{
    ResponseHeadParser parse(const std::string &head)
    {
        ResponseHeadParser parser;
        parser.feed(head.data(), head.size());
        return parser;
    }

    // A header line as long as GitHub's Content-Security-Policy on
    // github.com's redirect (4,203 bytes on 2026-12-27), which the ESP8266
    // core's HTTP client could not store.
    std::string longHeader(std::size_t valueLength)
    {
        return "content-security-policy: " + std::string(valueLength, 'x') + "\r\n";
    }

    const std::string SIGNED_URL =
        "https://release-assets.githubusercontent.com/github-production-release-asset/1/2?sp=r&sig=abc";
}

TEST(ResponseHeadParserTest, ReadsTheStatusCode)
{
    const ResponseHeadParser parser = parse("HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_FALSE(parser.failed());
    EXPECT_EQ(parser.statusCode(), 200);
    EXPECT_FALSE(parser.hasLocation());
}

TEST(ResponseHeadParserTest, KeepsTheLocationOfARedirect)
{
    const ResponseHeadParser parser =
        parse("HTTP/1.1 302 Found\r\nLocation: " + SIGNED_URL + "\r\nContent-Length: 0\r\n\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 302);
    ASSERT_TRUE(parser.hasLocation());
    EXPECT_EQ(parser.location(), SIGNED_URL);
}

// The bug: github.com's redirect carries a 4,203-byte header before the
// Location. It must be skipped, not stored, and the Location still read.
TEST(ResponseHeadParserTest, SkipsGithubsLongHeaderAndStillReadsTheLocation)
{
    const ResponseHeadParser parser =
        parse("HTTP/1.1 302 Found\r\n" + longHeader(4203 - 25) + "location: " + SIGNED_URL + "\r\n\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 302);
    ASSERT_TRUE(parser.hasLocation());
    EXPECT_EQ(parser.location(), SIGNED_URL);
}

TEST(ResponseHeadParserTest, SkipsAHeaderOfAnyLength)
{
    const ResponseHeadParser parser =
        parse("HTTP/1.1 302 Found\r\n" + longHeader(100000) + "Location: " + SIGNED_URL + "\r\n\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.location(), SIGNED_URL);
}

TEST(ResponseHeadParserTest, HeaderNameIsCaseInsensitive)
{
    EXPECT_EQ(parse("HTTP/1.1 302 Found\r\nLOCATION: /a\r\n\r\n").location(), "/a");
    EXPECT_EQ(parse("HTTP/1.1 302 Found\r\nlocation: /b\r\n\r\n").location(), "/b");
    EXPECT_EQ(parse("HTTP/1.1 302 Found\r\nLoCaTiOn: /c\r\n\r\n").location(), "/c");
}

TEST(ResponseHeadParserTest, SimilarHeaderNamesAreNotTheLocation)
{
    const ResponseHeadParser parser = parse("HTTP/1.1 302 Found\r\n"
                                            "Content-Location: /x\r\n"
                                            "Locations: /y\r\n"
                                            "Locatio: /z\r\n"
                                            "\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_FALSE(parser.hasLocation());
    EXPECT_EQ(parser.location(), "");
}

TEST(ResponseHeadParserTest, TrimsSpacesAroundTheLocation)
{
    EXPECT_EQ(parse("HTTP/1.1 302 Found\r\nLocation:   \t/path \t\r\n\r\n").location(), "/path");
    EXPECT_EQ(parse("HTTP/1.1 302 Found\r\nLocation:/path\r\n\r\n").location(), "/path");
}

TEST(ResponseHeadParserTest, KeepsOnlyTheFirstLocation)
{
    const ResponseHeadParser parser = parse("HTTP/1.1 302 Found\r\nLocation: /first\r\nLocation: /second\r\n\r\n");

    EXPECT_EQ(parser.location(), "/first");
}

TEST(ResponseHeadParserTest, AcceptsBareLineFeeds)
{
    const ResponseHeadParser parser = parse("HTTP/1.1 301 Moved\nLocation: /a\n\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 301);
    EXPECT_EQ(parser.location(), "/a");
}

TEST(ResponseHeadParserTest, StatusLineWithoutReasonPhrase)
{
    const ResponseHeadParser parser = parse("HTTP/1.1 302\r\nLocation: /a\r\n\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 302);
}

TEST(ResponseHeadParserTest, IsNotCompleteBeforeTheEmptyLine)
{
    const ResponseHeadParser parser = parse("HTTP/1.1 302 Found\r\nLocation: /a\r\n");

    EXPECT_FALSE(parser.isComplete());
    EXPECT_FALSE(parser.failed());
    EXPECT_EQ(parser.statusCode(), 302);
    EXPECT_TRUE(parser.hasLocation());
}

TEST(ResponseHeadParserTest, LocationCountsOnlyOnceItsLineEnded)
{
    ResponseHeadParser parser;
    const std::string start = "HTTP/1.1 302 Found\r\nLocation: /pa";
    parser.feed(start.data(), start.size());
    EXPECT_FALSE(parser.hasLocation());

    const std::string rest = "th\r\n";
    parser.feed(rest.data(), rest.size());
    EXPECT_TRUE(parser.hasLocation());
    EXPECT_EQ(parser.location(), "/path");
}

TEST(ResponseHeadParserTest, ByteWiseFeedingGivesTheSameResult)
{
    const std::string head = "HTTP/1.1 302 Found\r\n" + longHeader(300) + "Location: " + SIGNED_URL + "\r\n\r\n";
    ResponseHeadParser parser;
    for (const char c : head)
    {
        parser.feed(c);
    }

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 302);
    EXPECT_EQ(parser.location(), SIGNED_URL);
}

TEST(ResponseHeadParserTest, IgnoresInputAfterTheHead)
{
    const ResponseHeadParser parser = parse("HTTP/1.1 200 OK\r\n\r\nLocation: /body\r\n\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_FALSE(parser.hasLocation());
}

TEST(ResponseHeadParserTest, LocationOfTheMaximumLengthFits)
{
    const std::string location = "/" + std::string(ResponseHeadParser::MAX_LOCATION_LENGTH - 1, 'a');
    const ResponseHeadParser parser = parse("HTTP/1.1 302 Found\r\nLocation: " + location + "\r\n\r\n");

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.location(), location);
}

TEST(ResponseHeadParserTest, LongerLocationFails)
{
    const std::string location = "/" + std::string(ResponseHeadParser::MAX_LOCATION_LENGTH, 'a');
    const ResponseHeadParser parser = parse("HTTP/1.1 302 Found\r\nLocation: " + location + "\r\n\r\n");

    EXPECT_TRUE(parser.failed());
    EXPECT_FALSE(parser.isComplete());
    EXPECT_FALSE(parser.hasLocation());
    EXPECT_EQ(parser.error(), "Location too long");
}

TEST(ResponseHeadParserTest, MalformedStatusLinesFail)
{
    for (const char *head : {"FOO 200 OK\r\n\r\n", "HTTP/1.1 2x0 OK\r\n\r\n", "HTTP/1.1 20\r\n\r\n",
                             "HTTP/1.1 2000 OK\r\n\r\n", "HTTP/1.1\r\n\r\n", "\r\n"})
    {
        const ResponseHeadParser parser = parse(head);
        EXPECT_TRUE(parser.failed()) << head;
        EXPECT_EQ(parser.statusCode(), 0) << head;
        EXPECT_EQ(parser.error(), "malformed status line") << head;
    }
}

TEST(ResponseHeadParserTest, NothingIsReadBeforeInput)
{
    const ResponseHeadParser parser;

    EXPECT_FALSE(parser.isComplete());
    EXPECT_FALSE(parser.failed());
    EXPECT_EQ(parser.statusCode(), 0);
    EXPECT_FALSE(parser.hasLocation());
}
