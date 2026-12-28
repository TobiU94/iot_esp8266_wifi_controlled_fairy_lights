#include <cstddef>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "ResponseHeadParser.h"

// The response-head parser of the OTA redirect fix
// (.specify/bugs/ota-update-failure/assessment.md).

namespace
{
    // The Location capacity the lamp's adapter uses.
    constexpr std::size_t CAPACITY = 1536;

    // A parser with its own Location buffer (the parser itself allocates
    // nothing; the caller provides the room).
    struct Parsed
    {
        explicit Parsed(std::size_t capacity = CAPACITY) : buffer(capacity), parser(buffer.data(), buffer.size())
        {
        }
        Parsed(const Parsed &) = delete;
        Parsed &operator=(const Parsed &) = delete;

        void feed(const std::string &text)
        {
            parser.feed(text.data(), text.size());
        }

        std::vector<char> buffer;
        ResponseHeadParser parser;
    };

    std::string locationOf(const std::string &head)
    {
        Parsed parsed;
        parsed.feed(head);
        return parsed.parser.location();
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
    Parsed parsed;
    parsed.feed("HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_FALSE(parser.failed());
    EXPECT_EQ(parser.statusCode(), 200);
    EXPECT_FALSE(parser.hasLocation());
}

TEST(ResponseHeadParserTest, KeepsTheLocationOfARedirect)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\nLocation: " + SIGNED_URL + "\r\nContent-Length: 0\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 302);
    ASSERT_TRUE(parser.hasLocation());
    EXPECT_EQ(parser.location(), SIGNED_URL);
}

// The bug: github.com's redirect carries a 4,203-byte header before the
// Location. It must be skipped, not stored, and the Location still read.
TEST(ResponseHeadParserTest, SkipsGithubsLongHeaderAndStillReadsTheLocation)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\n" + longHeader(4203 - 25) + "location: " + SIGNED_URL + "\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 302);
    ASSERT_TRUE(parser.hasLocation());
    EXPECT_EQ(parser.location(), SIGNED_URL);
}

TEST(ResponseHeadParserTest, SkipsAHeaderOfAnyLength)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\n" + longHeader(100000) + "Location: " + SIGNED_URL + "\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.location(), SIGNED_URL);
}

TEST(ResponseHeadParserTest, HeaderNameIsCaseInsensitive)
{
    EXPECT_EQ(locationOf("HTTP/1.1 302 Found\r\nLOCATION: /a\r\n\r\n"), "/a");
    EXPECT_EQ(locationOf("HTTP/1.1 302 Found\r\nlocation: /b\r\n\r\n"), "/b");
    EXPECT_EQ(locationOf("HTTP/1.1 302 Found\r\nLoCaTiOn: /c\r\n\r\n"), "/c");
}

TEST(ResponseHeadParserTest, SimilarHeaderNamesAreNotTheLocation)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\n"
                                            "Content-Location: /x\r\n"
                                            "Locations: /y\r\n"
                                            "Locatio: /z\r\n"
                                            "\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_FALSE(parser.hasLocation());
    EXPECT_EQ(parser.location(), "");
}

TEST(ResponseHeadParserTest, TrimsSpacesAroundTheLocation)
{
    EXPECT_EQ(locationOf("HTTP/1.1 302 Found\r\nLocation:   \t/path \t\r\n\r\n"), "/path");
    EXPECT_EQ(locationOf("HTTP/1.1 302 Found\r\nLocation:/path\r\n\r\n"), "/path");
}

TEST(ResponseHeadParserTest, KeepsOnlyTheFirstLocation)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\nLocation: /first\r\nLocation: /second\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_EQ(parser.location(), "/first");
}

TEST(ResponseHeadParserTest, AcceptsBareLineFeeds)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 301 Moved\nLocation: /a\n\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 301);
    EXPECT_EQ(parser.location(), "/a");
}

TEST(ResponseHeadParserTest, StatusLineWithoutReasonPhrase)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 302\r\nLocation: /a\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.statusCode(), 302);
}

TEST(ResponseHeadParserTest, IsNotCompleteBeforeTheEmptyLine)
{
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\nLocation: /a\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_FALSE(parser.isComplete());
    EXPECT_FALSE(parser.failed());
    EXPECT_EQ(parser.statusCode(), 302);
    EXPECT_TRUE(parser.hasLocation());
}

TEST(ResponseHeadParserTest, LocationCountsOnlyOnceItsLineEnded)
{
    Parsed parsed;
    ResponseHeadParser &parser = parsed.parser;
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
    Parsed parsed;
    ResponseHeadParser &parser = parsed.parser;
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
    Parsed parsed;
    parsed.feed("HTTP/1.1 200 OK\r\n\r\nLocation: /body\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_FALSE(parser.hasLocation());
}

TEST(ResponseHeadParserTest, LocationOfTheBuffersCapacityFits)
{
    const std::string location = "/" + std::string(CAPACITY - 1, 'a');
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\nLocation: " + location + "\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.isComplete());
    EXPECT_EQ(parser.location(), location);
}

TEST(ResponseHeadParserTest, LongerLocationFails)
{
    const std::string location = "/" + std::string(CAPACITY, 'a');
    Parsed parsed;
    parsed.feed("HTTP/1.1 302 Found\r\nLocation: " + location + "\r\n\r\n");
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_TRUE(parser.failed());
    EXPECT_FALSE(parser.isComplete());
    EXPECT_FALSE(parser.hasLocation());
    EXPECT_STREQ(parser.error(), "Location too long");
}

TEST(ResponseHeadParserTest, MalformedStatusLinesFail)
{
    for (const char *head : {"FOO 200 OK\r\n\r\n", "HTTP/1.1 2x0 OK\r\n\r\n", "HTTP/1.1 20\r\n\r\n",
                             "HTTP/1.1 2000 OK\r\n\r\n", "HTTP/1.1\r\n\r\n", "\r\n"})
    {
        Parsed parsed;
        parsed.feed(head);
        const ResponseHeadParser &parser = parsed.parser;
        EXPECT_TRUE(parser.failed()) << head;
        EXPECT_EQ(parser.statusCode(), 0) << head;
        EXPECT_STREQ(parser.error(), "malformed status line") << head;
    }
}

// On the lamp, nothing may be allocated while a TLS session holds most of
// the heap: an install attempt once aborted with an OOM there (2026-12-27).
// So the Location goes into the caller's buffer, here one just large enough.
TEST(ResponseHeadParserTest, WritesTheLocationIntoTheCallersBuffer)
{
    const std::string location = "/" + std::string(904, 'a'); // as long as GitHub's signed URL
    Parsed parsed(location.size());
    parsed.feed("HTTP/1.1 302 Found\r\n" + longHeader(4203 - 25) + "Location: " + location + "\r\n\r\n");

    EXPECT_TRUE(parsed.parser.isComplete());
    EXPECT_EQ(std::string(parsed.buffer.begin(), parsed.buffer.end()), location);
    EXPECT_EQ(parsed.parser.location(), location);
}

TEST(ResponseHeadParserTest, NothingIsReadBeforeInput)
{
    Parsed parsed;
    const ResponseHeadParser &parser = parsed.parser;

    EXPECT_FALSE(parser.isComplete());
    EXPECT_FALSE(parser.failed());
    EXPECT_EQ(parser.statusCode(), 0);
    EXPECT_FALSE(parser.hasLocation());
}
