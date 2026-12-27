#include <string>

#include <gtest/gtest.h>

#include "HttpsUrl.h"

// URL handling of the OTA redirect fix (.specify/bugs/ota-update-failure).

TEST(HttpsUrlTest, SplitsAUrl)
{
    const std::string url = "https://github.com/owner/repo/releases/latest/download/version.txt";
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl(url, parts));

    EXPECT_EQ(parts.host, "github.com");
    EXPECT_EQ(parts.port, 443);
    EXPECT_EQ(requestTarget(url, parts), "/owner/repo/releases/latest/download/version.txt");
    EXPECT_FALSE(parts.targetNeedsSlash);
    EXPECT_EQ(url.compare(parts.targetBegin, parts.targetLength, "/owner/repo/releases/latest/download/version.txt"),
              0); // in place, not copied
}

TEST(HttpsUrlTest, KeepsTheQuery)
{
    const std::string url = "https://host.example/a/b?sp=r&sig=x%2By";
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl(url, parts));

    EXPECT_EQ(parts.host, "host.example");
    EXPECT_EQ(requestTarget(url, parts), "/a/b?sp=r&sig=x%2By");
}

TEST(HttpsUrlTest, DropsTheFragment)
{
    const std::string url = "https://host.example/a?q=1#part";
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl(url, parts));

    EXPECT_EQ(requestTarget(url, parts), "/a?q=1");
}

TEST(HttpsUrlTest, MissingPathBecomesSlash)
{
    const std::string bare = "https://host.example";
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl(bare, parts));
    EXPECT_TRUE(parts.targetNeedsSlash);
    EXPECT_EQ(requestTarget(bare, parts), "/");

    const std::string query = "https://host.example?q=1";
    ASSERT_TRUE(parseHttpsUrl(query, parts));
    EXPECT_EQ(parts.host, "host.example");
    EXPECT_EQ(requestTarget(query, parts), "/?q=1");

    const std::string fragment = "https://host.example#top";
    ASSERT_TRUE(parseHttpsUrl(fragment, parts));
    EXPECT_EQ(requestTarget(fragment, parts), "/");
}

TEST(HttpsUrlTest, ReadsAnExplicitPort)
{
    const std::string url = "https://host.example:8443/a";
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl(url, parts));

    EXPECT_EQ(parts.host, "host.example");
    EXPECT_EQ(parts.port, 8443);
    EXPECT_EQ(requestTarget(url, parts), "/a");
}

TEST(HttpsUrlTest, SchemeIsCaseInsensitive)
{
    HttpsUrl parts;
    EXPECT_TRUE(parseHttpsUrl("HTTPS://host.example/a", parts));
    EXPECT_EQ(parts.host, "host.example");
}

TEST(HttpsUrlTest, RejectsWhatTheLampCannotRequest)
{
    for (const char *url : {"http://host.example/a", "ftp://host.example/a", "https://", "https:///a",
                            "https://user:pw@host.example/a", "https://[::1]/a", "https://host.example:0/a",
                            "https://host.example:65536/a", "https://host.example:ab/a", "https://host.example:/a",
                            "https://host.example/a b", "https://host.example/a\r\nX: y", "host.example/a", ""})
    {
        HttpsUrl parts;
        EXPECT_FALSE(parseHttpsUrl(url, parts)) << url;
    }
}

TEST(HttpsUrlTest, ResolvesAnAbsoluteLocation)
{
    std::string resolved;
    ASSERT_TRUE(resolveLocation("https://github.com/a", "https://release-assets.githubusercontent.com/b?sig=1",
                                resolved));

    EXPECT_EQ(resolved, "https://release-assets.githubusercontent.com/b?sig=1");
}

TEST(HttpsUrlTest, ResolvesASchemeRelativeLocation)
{
    std::string resolved;
    ASSERT_TRUE(resolveLocation("https://github.com/a", "//other.example/b", resolved));

    EXPECT_EQ(resolved, "https://other.example/b");
}

TEST(HttpsUrlTest, ResolvesAnAbsolutePathOnTheSameHost)
{
    std::string resolved;
    ASSERT_TRUE(resolveLocation("https://github.com/owner/repo/releases/latest/download/firmware.bin",
                                "/owner/repo/releases/download/v0.7.0/firmware.bin", resolved));
    EXPECT_EQ(resolved, "https://github.com/owner/repo/releases/download/v0.7.0/firmware.bin");

    ASSERT_TRUE(resolveLocation("https://host.example:8443/a?q=1", "/b", resolved));
    EXPECT_EQ(resolved, "https://host.example:8443/b");
}

TEST(HttpsUrlTest, RefusesOtherLocations)
{
    for (const char *location : {"http://host.example/b", "b/c", "../b", "", "ftp://host.example/b",
                                 "https://user@host.example/b"})
    {
        std::string resolved = "unchanged";
        EXPECT_FALSE(resolveLocation("https://github.com/a", location, resolved)) << location;
        EXPECT_EQ(resolved, "unchanged") << location;
    }
}

TEST(HttpsUrlTest, RefusesAPathRelativeToABadUrl)
{
    std::string resolved;
    EXPECT_FALSE(resolveLocation("http://github.com/a", "/b", resolved));
}

TEST(HttpsUrlTest, HostOfAUrl)
{
    EXPECT_EQ(hostOf("https://release-assets.githubusercontent.com/x?sig=secret"),
              "release-assets.githubusercontent.com");
    EXPECT_EQ(hostOf("https://host.example:8443/a"), "host.example");
    EXPECT_EQ(hostOf("http://host.example/a"), "");
}
