#include <cstdint>
#include <cstring>
#include <ostream>
#include <string>

#include <gmock/gmock.h>

#include "../support/JsonEquivalence.h"
#include "../support/LimitedAllocator.h"
#include "OtaStatusJson.h"
#include "OtaUpdater.h"
#include "ReleaseVersion.h"

using ::testing::TestParamInfo;
using ::testing::Values;
using ::testing::WithParamInterface;

// Body of GET /ota/status: specs/002-ota-check-observability/contracts/ota-status.md,
// layout per specs/005-arduinojson-formatters/contracts/json-outputs.md.

namespace
{
    // A status as getUpdateStatus() returns it, with no check and no install
    // attempted since boot.
    OtaStatus makeStatus(const std::string &current, const std::string &available,
                         bool querySucceeded, bool availableValid, bool updateAvailable)
    {
        OtaStatus status{};
        status.currentVersion = current;
        status.availableVersion = available;
        status.querySucceeded = querySucceeded;
        status.availableValid = availableValid;
        status.updateAvailable = updateAvailable;
        return status;
    }

    EventAge ago(uint64_t seconds)
    {
        EventAge age;
        age.happened = true;
        age.agoSeconds = seconds;
        return age;
    }

    // Formats into a buffer of OtaStatusJson::BUFFER_SIZE, as the web server
    // does, and returns the body ("<does not fit>" if formatting failed).
    std::string format(const OtaStatus &status)
    {
        char buffer[OtaStatusJson::BUFFER_SIZE];
        if (!formatOtaStatusJson(status, buffer, sizeof(buffer)))
        {
            return "<does not fit>";
        }
        return std::string(buffer);
    }

    // Expects `actual` to carry the same JSON value as `expected`. The expected
    // bodies below are the replies before feature 005, kept as the record of
    // the content; the layout is pinned once, in MatchesTheNewLayoutExactly
    // (specs/005-arduinojson-formatters research R7).
    void expectBody(const std::string &actual, const std::string &expected)
    {
        expectSameJson(expected, actual);
    }

    // The "lastCheck" object; values as written into the JSON.
    std::string checkObject(const std::string &result, const std::string &error,
                            const std::string &failures, const std::string &agoSeconds,
                            const std::string &at = "null")
    {
        return "  \"lastCheck\": {\n"
               "    \"result\": \"" + result + "\",\n"
               "    \"error\": " + error + ",\n"
               "    \"consecutiveFailures\": " + failures + ",\n"
               "    \"agoSeconds\": " + agoSeconds + ",\n"
               "    \"at\": " + at + "\n"
               "  },\n";
    }

    // The "lastInstall" object; values as written into the JSON.
    std::string installObject(const std::string &result, const std::string &error,
                              const std::string &agoSeconds, const std::string &at = "null")
    {
        return "  \"lastInstall\": {\n"
               "    \"result\": \"" + result + "\",\n"
               "    \"error\": " + error + ",\n"
               "    \"agoSeconds\": " + agoSeconds + ",\n"
               "    \"at\": " + at + "\n"
               "  },\n";
    }

    const std::string NO_CHECK = checkObject("none", "null", "0", "null");
    const std::string NO_INSTALL = installObject("none", "null", "null");

    // The whole body. The first four fields are unchanged from v0.4.0.
    std::string body(const std::string &available, const char *availableValid,
                     const char *updateAvailable, const std::string &lastCheck,
                     const std::string &lastInstall, const std::string &nextCheckInSeconds = "0",
                     const std::string &waitingUpdate = "null")
    {
        return "{\n"
               "  \"current\": \"0.4.0\",\n"
               "  \"available\": " + available + ",\n"
               "  \"availableValid\": " + availableValid + ",\n"
               "  \"updateAvailable\": " + updateAvailable + ",\n" +
               lastCheck + lastInstall +
               "  \"nextCheckInSeconds\": " + nextCheckInSeconds + ",\n"
               "  \"waitingUpdate\": " + waitingUpdate + "\n"
               "}";
    }
}

// ---- v0.4.0 fields: unchanged in meaning and value (FR-006) ----------------

TEST(OtaStatusJsonTest, ValidNewerRelease)
{
    const OtaStatus status = makeStatus("0.4.0", "0.5.0", true, true, true);

    expectBody(format(status), body("\"0.5.0\"", "true", "true", NO_CHECK, NO_INSTALL));
}

TEST(OtaStatusJsonTest, InvalidVersionTxtIsReportedAsNull)
{
    // The raw text of an invalid version.txt is never echoed into the JSON.
    const OtaStatus status = makeStatus("0.4.0", "not a version", true, false, false);

    expectBody(format(status), body("null", "false", "false", NO_CHECK, NO_INSTALL));
}

TEST(OtaStatusJsonTest, FailedLookupIsReportedAsNull)
{
    const OtaStatus status = makeStatus("0.4.0", "", false, false, false);

    expectBody(format(status), body("null", "false", "false", NO_CHECK, NO_INSTALL));
}

TEST(OtaStatusJsonTest, FailedInstallCarriesItsErrorAndAge)
{
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastInstall.result = LastInstallResult::Failed;
    status.lastInstall.error = "File Not Found (404)";
    status.lastInstall.age = ago(42);

    expectBody(format(status),
              body("\"0.4.0\"", "true", "false", NO_CHECK,
                   installObject("failed", "\"File Not Found (404)\"", "42")));
}

namespace ota_status_json_cases
{
    struct InstallNameCase
    {
        LastInstallResult result;
        const char *expectedName;
        const char *name;
    };

    void PrintTo(const InstallNameCase &c, std::ostream *os)
    {
        *os << "{expectedName=\"" << c.expectedName << "\"}";
    }

    struct CheckNameCase
    {
        CheckResult result;
        const char *expectedName;
        const char *name;
    };

    void PrintTo(const CheckNameCase &c, std::ostream *os)
    {
        *os << "{expectedName=\"" << c.expectedName << "\"}";
    }
}

using ota_status_json_cases::CheckNameCase;
using ota_status_json_cases::InstallNameCase;

class InstallResultNameTest : public ::testing::Test, public WithParamInterface<InstallNameCase>
{
};

TEST_P(InstallResultNameTest, IsWrittenByNameWithNullErrorUnlessFailed)
{
    const InstallNameCase &c = GetParam();
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastInstall.result = c.result;
    status.lastInstall.age = ago(7);

    expectBody(format(status),
              body("\"0.4.0\"", "true", "false", NO_CHECK, installObject(c.expectedName, "null", "7")));
}

INSTANTIATE_TEST_SUITE_P(
    AllButFailed, InstallResultNameTest,
    Values(InstallNameCase{LastInstallResult::NoUpdate, "noUpdate", "NoUpdate"},
           InstallNameCase{LastInstallResult::Succeeded, "succeeded", "Succeeded"}),
    [](const TestParamInfo<InstallNameCase> &info)
    { return std::string(info.param.name); });

// ---- lastCheck (FR-004, FR-007) --------------------------------------------

class CheckResultNameTest : public ::testing::Test, public WithParamInterface<CheckNameCase>
{
};

TEST_P(CheckResultNameTest, IsWrittenByNameWithNullErrorUnlessFetchFailed)
{
    const CheckNameCase &c = GetParam();
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastCheck.result = c.result;
    status.lastCheck.age = ago(95);

    expectBody(format(status),
              body("\"0.4.0\"", "true", "false", checkObject(c.expectedName, "null", "0", "95"), NO_INSTALL));
}

INSTANTIATE_TEST_SUITE_P(
    AllButFetchFailed, CheckResultNameTest,
    Values(CheckNameCase{CheckResult::InvalidVersion, "invalidVersion", "InvalidVersion"},
           CheckNameCase{CheckResult::UpToDate, "upToDate", "UpToDate"},
           CheckNameCase{CheckResult::UpdateFound, "updateFound", "UpdateFound"}),
    [](const TestParamInfo<CheckNameCase> &info)
    { return std::string(info.param.name); });

TEST(OtaStatusJsonTest, FailedFetchCarriesItsReasonAndFailureCount)
{
    OtaStatus status = makeStatus("0.4.0", "", false, false, false);
    status.lastCheck.result = CheckResult::FetchFailed;
    status.lastCheck.error = "connection refused";
    status.lastCheck.consecutiveFailures = 3;
    status.lastCheck.age = ago(0);

    expectBody(format(status),
              body("null", "false", "false",
                   checkObject("fetchFailed", "\"connection refused\"", "3", "0"), NO_INSTALL));
}

// ---- at: UTC time of each event (FR-008, FR-010) ----------------------------

TEST(OtaStatusJsonTest, EventTimesAreWrittenAsIsoUtc)
{
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastCheck.result = CheckResult::UpToDate;
    status.lastCheck.age = ago(8);
    status.lastCheck.age.atKnown = true;
    status.lastCheck.age.atEpochSeconds = 1797182455; // 2026-12-13T17:20:55Z
    status.lastInstall.result = LastInstallResult::Failed;
    status.lastInstall.error = "File Not Found (404)";
    status.lastInstall.age = ago(3600);
    status.lastInstall.age.atKnown = true;
    status.lastInstall.age.atEpochSeconds = 1797178863; // 2026-12-13T16:21:03Z

    expectBody(format(status),
              body("\"0.4.0\"", "true", "false",
                   checkObject("upToDate", "null", "0", "8", "\"2026-12-13T17:20:55Z\""),
                   installObject("failed", "\"File Not Found (404)\"", "3600", "\"2026-12-13T16:21:03Z\"")));
}

TEST(OtaStatusJsonTest, EventTimeIsNullWhileUnknown)
{
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastCheck.result = CheckResult::UpToDate;
    status.lastCheck.age = ago(8); // atKnown false

    expectBody(format(status),
              body("\"0.4.0\"", "true", "false", checkObject("upToDate", "null", "0", "8", "null"), NO_INSTALL));
}

// ---- nextCheckInSeconds (FR-016) -------------------------------------------

TEST(OtaStatusJsonTest, NextCheckInSecondsIsWritten)
{
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastCheck.result = CheckResult::UpToDate;
    status.lastCheck.age = ago(5);
    status.nextCheckInSeconds = 86395;

    expectBody(format(status),
              body("\"0.4.0\"", "true", "false", checkObject("upToDate", "null", "0", "5"), NO_INSTALL,
                   "86395"));
}

// ---- waitingUpdate (FR-026) ------------------------------------------------

TEST(OtaStatusJsonTest, WaitingUpdateCarriesItsVersion)
{
    OtaStatus status = makeStatus("0.4.0", "0.5.0", true, true, true);
    status.lastCheck.result = CheckResult::UpdateFound;
    status.lastCheck.age = ago(12);
    status.nextCheckInSeconds = 86388;
    status.waitingUpdate.waiting = true;
    status.waitingUpdate.version = "0.5.0";

    expectBody(format(status),
              body("\"0.5.0\"", "true", "true", checkObject("updateFound", "null", "0", "12"), NO_INSTALL,
                   "86388", "{\"version\": \"0.5.0\"}"));
}

// ---- Size: every reply fits the buffer the web server provides --------------

namespace
{
    // Every field at its longest: the running version at the limit the
    // buffer guarantees, a 32-character release version, 64-character error
    // texts (as OtaUpdater limits them) and the largest integers.
    OtaStatus largestStatus()
    {
        OtaStatus status = makeStatus(std::string(OtaStatusJson::MAX_CURRENT_LENGTH, '9'),
                                      std::string(ReleaseVersion::MAX_LENGTH, '1'), true, true, false);
        status.lastCheck.result = CheckResult::InvalidVersion; // longest check result name
        status.lastCheck.error = std::string(MAX_REPORTED_ERROR_LENGTH, 'e');
        status.lastCheck.consecutiveFailures = UINT32_MAX;
        status.lastCheck.age = ago(UINT64_MAX);
        status.lastCheck.age.atKnown = true;
        status.lastCheck.age.atEpochSeconds = 253402300799; // 9999-12-31T23:59:59Z
        status.lastInstall.result = LastInstallResult::Failed;
        status.lastInstall.error = std::string(MAX_REPORTED_ERROR_LENGTH, 'e');
        status.lastInstall.age = ago(UINT64_MAX);
        status.lastInstall.age.atKnown = true;
        status.lastInstall.age.atEpochSeconds = 253402300799;
        status.nextCheckInSeconds = UINT32_MAX;
        status.waitingUpdate.waiting = true;
        status.waitingUpdate.version = std::string(ReleaseVersion::MAX_LENGTH, '2');
        return status;
    }

    // Length of the reply without its '\0', from a buffer far larger than
    // any reply.
    std::size_t replyLength(const OtaStatus &status)
    {
        char big[8 * OtaStatusJson::BUFFER_SIZE];
        EXPECT_TRUE(formatOtaStatusJson(status, big, sizeof(big)));
        return strlen(big);
    }
}

// ---- Layout (specs/005-arduinojson-formatters/contracts/json-outputs.md) ---

TEST(OtaStatusJsonTest, MatchesTheNewLayoutExactly)
{
    // Every field set: \r\n line endings, two-space indent, ": " after each
    // key, and waitingUpdate over three lines. No line ending after the
    // closing brace.
    OtaStatus status = makeStatus("0.4.0", "0.5.0", true, true, true);
    status.lastCheck.result = CheckResult::FetchFailed;
    status.lastCheck.error = "connection refused";
    status.lastCheck.consecutiveFailures = 3;
    status.lastCheck.age = ago(UINT64_MAX);
    status.lastCheck.age.atKnown = true;
    status.lastCheck.age.atEpochSeconds = 1797182455; // 2026-12-13T17:20:55Z
    status.lastInstall.result = LastInstallResult::Failed;
    status.lastInstall.error = "File Not Found (404)";
    status.lastInstall.age = ago(3600);
    status.lastInstall.age.atKnown = true;
    status.lastInstall.age.atEpochSeconds = 1797178863; // 2026-12-13T16:21:03Z
    status.nextCheckInSeconds = 86388;
    status.waitingUpdate.waiting = true;
    status.waitingUpdate.version = "0.5.0";

    EXPECT_EQ(format(status),
              "{\r\n"
              "  \"current\": \"0.4.0\",\r\n"
              "  \"available\": \"0.5.0\",\r\n"
              "  \"availableValid\": true,\r\n"
              "  \"updateAvailable\": true,\r\n"
              "  \"lastCheck\": {\r\n"
              "    \"result\": \"fetchFailed\",\r\n"
              "    \"error\": \"connection refused\",\r\n"
              "    \"consecutiveFailures\": 3,\r\n"
              "    \"agoSeconds\": 18446744073709551615,\r\n"
              "    \"at\": \"2026-12-13T17:20:55Z\"\r\n"
              "  },\r\n"
              "  \"lastInstall\": {\r\n"
              "    \"result\": \"failed\",\r\n"
              "    \"error\": \"File Not Found (404)\",\r\n"
              "    \"agoSeconds\": 3600,\r\n"
              "    \"at\": \"2026-12-13T16:21:03Z\"\r\n"
              "  },\r\n"
              "  \"nextCheckInSeconds\": 86388,\r\n"
              "  \"waitingUpdate\": {\r\n"
              "    \"version\": \"0.5.0\"\r\n"
              "  }\r\n"
              "}");
}

// ---- Text in the running version (spec 005 Edge Cases) ---------------------

TEST(OtaStatusJsonTest, QuotesAndBackslashesInTheRunningVersionAreEscaped)
{
    const OtaStatus status = makeStatus("1.0\"x\\y", "0.5.0", true, true, true);

    expectBody(format(status),
               "{\"current\": \"1.0\\\"x\\\\y\", \"available\": \"0.5.0\", \"availableValid\": true,"
               " \"updateAvailable\": true,"
               " \"lastCheck\": {\"result\": \"none\", \"error\": null, \"consecutiveFailures\": 0,"
               " \"agoSeconds\": null, \"at\": null},"
               " \"lastInstall\": {\"result\": \"none\", \"error\": null, \"agoSeconds\": null, \"at\": null},"
               " \"nextCheckInSeconds\": 0, \"waitingUpdate\": null}");
}

TEST(OtaStatusJsonTest, EmptyRunningVersionIsWrittenAsEmptyString)
{
    const OtaStatus status = makeStatus("", "0.5.0", true, true, true);

    EXPECT_EQ(compactJson(format(status)).rfind("{\"current\":\"\",", 0), 0u);
}

// ---- Size: every reply fits the buffer the web server provides --------------

TEST(OtaStatusJsonTest, LargestReplyFits)
{
    const OtaStatus status = largestStatus();
    // FetchFailed carries the error, so check that case too.
    OtaStatus failedFetch = status;
    failedFetch.lastCheck.result = CheckResult::FetchFailed;

    char buffer[OtaStatusJson::BUFFER_SIZE];
    ASSERT_TRUE(formatOtaStatusJson(status, buffer, sizeof(buffer)));
    const std::string compact = compactJson(buffer);
    EXPECT_NE(std::string::npos, compact.find("\"agoSeconds\":18446744073709551615"));
    EXPECT_NE(std::string::npos, compact.find("\"consecutiveFailures\":4294967295"));
    EXPECT_NE(std::string::npos, compact.find("\"nextCheckInSeconds\":4294967295,"));
    EXPECT_NE(std::string::npos, compact.find("\"at\":\"9999-12-31T23:59:59Z\""));
    EXPECT_NE(std::string::npos,
              compact.find("\"waitingUpdate\":{\"version\":\"" + status.waitingUpdate.version + "\"}"));
    ASSERT_TRUE(formatOtaStatusJson(failedFetch, buffer, sizeof(buffer)));
}

TEST(OtaStatusJsonTest, BufferOneByteTooSmallFails)
{
    // No room for the '\0': the reply must not be reported as written.
    const OtaStatus status = largestStatus();
    const std::size_t length = replyLength(status);

    std::string buffer(length + 1, 'x');
    EXPECT_TRUE(formatOtaStatusJson(status, &buffer[0], length + 1));
    EXPECT_FALSE(formatOtaStatusJson(status, &buffer[0], length));
}

TEST(OtaStatusJsonTest, RunningVersionFarTooLongDoesNotFit)
{
    // The running version comes from the build and has no enforced limit; a
    // version that doesn't fit (here: as long as the whole buffer) gives an
    // error instead of a cut-off reply.
    const OtaStatus status = makeStatus(std::string(OtaStatusJson::BUFFER_SIZE, '9'), "0.5.0", true, true, true);

    char buffer[OtaStatusJson::BUFFER_SIZE];
    EXPECT_FALSE(formatOtaStatusJson(status, buffer, sizeof(buffer)));
}

// ---- Memory (specs/005-arduinojson-formatters research R3) -----------------

TEST(OtaStatusJsonTest, RunningOutOfMemoryFails)
{
    // Too little memory for the document: never a partial reply reported as
    // written, even though the buffer is large enough.
    LimitedAllocator allocator(64);
    char buffer[OtaStatusJson::BUFFER_SIZE];

    EXPECT_FALSE(formatOtaStatusJson(largestStatus(), buffer, sizeof(buffer), allocator));
    EXPECT_GT(allocator.refusedRequests(), 0u);
}

TEST(OtaStatusJsonTest, EnoughMemorySucceeds)
{
    LimitedAllocator allocator(64 * 1024);
    char buffer[OtaStatusJson::BUFFER_SIZE];

    ASSERT_TRUE(formatOtaStatusJson(largestStatus(), buffer, sizeof(buffer), allocator));
    EXPECT_EQ(std::string(buffer), format(largestStatus()));
}

TEST(OtaStatusJsonTest, WorksWithoutAnAllocator)
{
    // The form LightWebServer calls: the library's normal memory.
    const OtaStatus status = makeStatus("0.4.0", "0.5.0", true, true, true);
    char buffer[OtaStatusJson::BUFFER_SIZE];

    ASSERT_TRUE(formatOtaStatusJson(status, buffer, sizeof(buffer)));
    expectBody(buffer, body("\"0.5.0\"", "true", "true", NO_CHECK, NO_INSTALL));
}
