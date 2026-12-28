#pragma once

#include <string>

#include <gmock/gmock.h>

#include "HttpRedirectDependencies.h"

// Test double for the redirect follower's contract
// (.specify/bugs/ota-update-failure). Used as ::testing::StrictMock<...>, so
// any request a test did not expect fails the test.

// Contract fidelity: a head that was read returns ok with its status, the
// Location if it had one, and no error (use HeadReturns below); a failed
// request returns !ok with status 0, no Location and a reason that contains
// no URL (use HeadFails).
class MockResponseHeadSource : public IResponseHeadSource
{
public:
    MOCK_METHOD(ResponseHead, fetchHead, (const std::string &url), (override));
};

inline ResponseHead HeadReturns(int status, const std::string &location = "")
{
    ResponseHead head;
    head.ok = true;
    head.status = status;
    head.location = location;
    return head;
}

inline ResponseHead HeadFails(const std::string &error)
{
    ResponseHead head;
    head.error = error;
    return head;
}
