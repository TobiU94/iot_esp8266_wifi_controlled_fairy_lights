#include <string>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "../mocks/MockHttpRedirectDependencies.h"
#include "RedirectFollower.h"

// The redirect follower of the OTA fix (.specify/bugs/ota-update-failure).

using ::testing::InSequence;
using ::testing::Return;
using ::testing::StrictMock;
using ::testing::TestWithParam;
using ::testing::Values;

namespace
{
    const std::string START = "https://github.com/owner/repo/releases/latest/download/firmware.bin";
    const std::string TAGGED = "https://github.com/owner/repo/releases/download/v0.7.0/firmware.bin";
    const std::string SIGNED = "https://release-assets.githubusercontent.com/asset/1?sp=r&sig=secret";
}

class RedirectFollowerTest : public ::testing::Test
{
protected:
    StrictMock<MockResponseHeadSource> source;
};

TEST_F(RedirectFollowerTest, UrlWithoutRedirectIsTheFinalUrl)
{
    EXPECT_CALL(source, fetchHead(START)).WillOnce(Return(HeadReturns(200)));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.url, START);
    EXPECT_EQ(resolution.status, 200);
    EXPECT_EQ(resolution.redirects, 0);
    EXPECT_EQ(resolution.error, "");
}

// GitHub's chain for a release asset, as seen on 2026-12-27.
TEST_F(RedirectFollowerTest, FollowsGithubsReleaseChain)
{
    InSequence order;
    EXPECT_CALL(source, fetchHead(START))
        .WillOnce(Return(HeadReturns(302, "/owner/repo/releases/download/v0.7.0/firmware.bin")));
    EXPECT_CALL(source, fetchHead(TAGGED)).WillOnce(Return(HeadReturns(302, SIGNED)));
    EXPECT_CALL(source, fetchHead(SIGNED)).WillOnce(Return(HeadReturns(200)));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.url, SIGNED);
    EXPECT_EQ(resolution.status, 200);
    EXPECT_EQ(resolution.redirects, 2);
}

TEST_F(RedirectFollowerTest, FinalErrorStatusIsReported)
{
    EXPECT_CALL(source, fetchHead(START)).WillOnce(Return(HeadReturns(404)));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.status, 404);
    EXPECT_EQ(resolution.url, START);
}

TEST_F(RedirectFollowerTest, FailedRequestIsPassedOn)
{
    InSequence order;
    EXPECT_CALL(source, fetchHead(START)).WillOnce(Return(HeadReturns(302, SIGNED)));
    EXPECT_CALL(source, fetchHead(SIGNED)).WillOnce(Return(HeadFails("connection failed")));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_FALSE(resolution.ok);
    EXPECT_EQ(resolution.error, "connection failed");
    EXPECT_EQ(resolution.redirects, 1);
}

TEST_F(RedirectFollowerTest, RedirectWithoutLocationFails)
{
    EXPECT_CALL(source, fetchHead(START)).WillOnce(Return(HeadReturns(302)));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_FALSE(resolution.ok);
    EXPECT_EQ(resolution.error, "redirect without Location (HTTP 302)");
}

TEST_F(RedirectFollowerTest, RedirectToPlainHttpIsRefused)
{
    EXPECT_CALL(source, fetchHead(START)).WillOnce(Return(HeadReturns(301, "http://github.com/x")));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_FALSE(resolution.ok);
    EXPECT_EQ(resolution.error, "unsupported redirect target (HTTP 301)");
}

TEST_F(RedirectFollowerTest, StopsAfterTheRedirectLimit)
{
    EXPECT_CALL(source, fetchHead(START)).Times(3).WillRepeatedly(Return(HeadReturns(302, START)));

    const UrlResolution resolution = resolveFinalUrl(source, START, 2);

    EXPECT_FALSE(resolution.ok);
    EXPECT_EQ(resolution.error, "too many redirects (2)");
    EXPECT_EQ(resolution.redirects, 2);
}

TEST_F(RedirectFollowerTest, DefaultLimitAllowsFiveRedirects)
{
    EXPECT_CALL(source, fetchHead(START)).Times(MAX_REDIRECTS + 1).WillRepeatedly(Return(HeadReturns(302, START)));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_FALSE(resolution.ok);
    EXPECT_EQ(resolution.redirects, MAX_REDIRECTS);
}

TEST_F(RedirectFollowerTest, UnsupportedStartUrlSendsNoRequest)
{
    const UrlResolution resolution = resolveFinalUrl(source, "http://github.com/x");

    EXPECT_FALSE(resolution.ok);
    EXPECT_EQ(resolution.error, "unsupported URL");
}

TEST_F(RedirectFollowerTest, ErrorsNeverContainAUrl)
{
    EXPECT_CALL(source, fetchHead(START)).WillOnce(Return(HeadReturns(302, "ftp://secret.example/sig=1")));

    const UrlResolution resolution = resolveFinalUrl(source, START);

    EXPECT_EQ(resolution.error.find("secret"), std::string::npos);
    EXPECT_EQ(resolution.error.find("://"), std::string::npos);
}

// Only github.com's redirects carry the 4 KB header; a URL on another host
// is left to the HTTP client, which saves a TLS session on the lamp, the one
// that most often ran out of memory (2026-12-27).
TEST_F(RedirectFollowerTest, StopsBeforeAnotherHostWithoutRequestingIt)
{
    InSequence order;
    EXPECT_CALL(source, fetchHead(START))
        .WillOnce(Return(HeadReturns(302, "/owner/repo/releases/download/v0.7.0/firmware.bin")));
    EXPECT_CALL(source, fetchHead(TAGGED)).WillOnce(Return(HeadReturns(302, SIGNED)));

    const UrlResolution resolution = resolveFinalUrl(source, START, MAX_REDIRECTS, "github.com");

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.url, SIGNED);
    EXPECT_EQ(resolution.status, 0);
    EXPECT_EQ(resolution.redirects, 2);
    EXPECT_EQ(resolution.error, "");
}

TEST_F(RedirectFollowerTest, StartOnAnotherHostSendsNoRequest)
{
    const UrlResolution resolution = resolveFinalUrl(source, SIGNED, MAX_REDIRECTS, "github.com");

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.url, SIGNED);
    EXPECT_EQ(resolution.status, 0);
    EXPECT_EQ(resolution.redirects, 0);
}

TEST_F(RedirectFollowerTest, FollowedHostIsComparedWithoutCase)
{
    const std::string mixedCase = "https://GitHub.com/owner/repo/releases/latest/download/firmware.bin";
    EXPECT_CALL(source, fetchHead(mixedCase)).WillOnce(Return(HeadReturns(200)));

    const UrlResolution resolution = resolveFinalUrl(source, mixedCase, MAX_REDIRECTS, "github.com");

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.status, 200);
}

TEST_F(RedirectFollowerTest, FollowedHostAnswerWithoutRedirectIsFinal)
{
    EXPECT_CALL(source, fetchHead(START)).WillOnce(Return(HeadReturns(404)));

    const UrlResolution resolution = resolveFinalUrl(source, START, MAX_REDIRECTS, "github.com");

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.status, 404);
    EXPECT_EQ(resolution.url, START);
}

TEST_F(RedirectFollowerTest, HostThatOnlyEndsLikeTheFollowedOneIsNotFollowed)
{
    const std::string lookalike = "https://notgithub.com/owner/repo/firmware.bin";

    const UrlResolution resolution = resolveFinalUrl(source, lookalike, MAX_REDIRECTS, "github.com");

    EXPECT_TRUE(resolution.ok);
    EXPECT_EQ(resolution.status, 0);
}

class RedirectStatusTest : public TestWithParam<int>
{
};

TEST_P(RedirectStatusTest, IsARedirect)
{
    EXPECT_TRUE(isRedirectStatus(GetParam()));
}

INSTANTIATE_TEST_SUITE_P(RedirectCodes, RedirectStatusTest, Values(301, 302, 303, 307, 308));

class NonRedirectStatusTest : public TestWithParam<int>
{
};

TEST_P(NonRedirectStatusTest, IsNoRedirect)
{
    EXPECT_FALSE(isRedirectStatus(GetParam()));
}

// 304 Not Modified and 300 Multiple Choices carry no Location to follow.
INSTANTIATE_TEST_SUITE_P(OtherCodes, NonRedirectStatusTest, Values(200, 204, 300, 304, 305, 306, 400, 404, 500));
