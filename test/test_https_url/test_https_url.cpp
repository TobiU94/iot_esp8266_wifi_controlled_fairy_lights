#include <string>

#include <gtest/gtest.h>

#include "HttpsUrl.h"

// URL handling of the OTA redirect fix (.specify/bugs/ota-update-failure).

TEST(HttpsUrlTest, SplitsAUrl)
{
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl("https://github.com/owner/repo/releases/latest/download/version.txt", parts));

    EXPECT_EQ(parts.host, "github.com");
    EXPECT_EQ(parts.port, 443);
    EXPECT_EQ(parts.target, "/owner/repo/releases/latest/download/version.txt");
}

TEST(HttpsUrlTest, KeepsTheQuery)
{
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl("https://host.example/a/b?sp=r&sig=x%2By", parts));

    EXPECT_EQ(parts.host, "host.example");
    EXPECT_EQ(parts.target, "/a/b?sp=r&sig=x%2By");
}

TEST(HttpsUrlTest, DropsTheFragment)
{
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl("https://host.example/a?q=1#part", parts));

    EXPECT_EQ(parts.target, "/a?q=1");
}

TEST(HttpsUrlTest, MissingPathBecomesSlash)
{
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl("https://host.example", parts));
    EXPECT_EQ(parts.target, "/");

    ASSERT_TRUE(parseHttpsUrl("https://host.example?q=1", parts));
    EXPECT_EQ(parts.host, "host.example");
    EXPECT_EQ(parts.target, "/?q=1");
}

TEST(HttpsUrlTest, ReadsAnExplicitPort)
{
    HttpsUrl parts;
    ASSERT_TRUE(parseHttpsUrl("https://host.example:8443/a", parts));

    EXPECT_EQ(parts.host, "host.example");
    EXPECT_EQ(parts.port, 8443);
    EXPECT_EQ(parts.target, "/a");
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
