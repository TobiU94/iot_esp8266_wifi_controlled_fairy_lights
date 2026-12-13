#include <ostream>
#include <string>

#include <gmock/gmock.h>

#include "OtaStatusJson.h"
#include "OtaUpdater.h"

using ::testing::TestParamInfo;
using ::testing::Values;
using ::testing::WithParamInterface;

namespace
{
    // A status as getUpdateStatus() returns it, with no install attempted.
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

    // The v0.4.0 body, with the values that vary.
    std::string v040Body(const std::string &available, const char *availableValid,
                         const char *updateAvailable, const char *installResult,
                         const std::string &installError)
    {
        return "{\n"
               "  \"current\": \"0.4.0\",\n"
               "  \"available\": " + available + ",\n"
               "  \"availableValid\": " + availableValid + ",\n"
               "  \"updateAvailable\": " + updateAvailable + ",\n"
               "  \"lastInstall\": {\n"
               "    \"result\": \"" + installResult + "\",\n"
               "    \"error\": " + installError + "\n"
               "  }\n"
               "}";
    }
}

// ---- v0.4.0 body: the fields that existed before this feature --------------

TEST(OtaStatusJsonTest, ValidNewerRelease)
{
    const OtaStatus status = makeStatus("0.4.0", "0.5.0", true, true, true);

    EXPECT_EQ(format(status), v040Body("\"0.5.0\"", "true", "true", "none", "null"));
}

TEST(OtaStatusJsonTest, InvalidVersionTxtIsReportedAsNull)
{
    // The raw text of an invalid version.txt is never echoed into the JSON.
    const OtaStatus status = makeStatus("0.4.0", "not a version", true, false, false);

    EXPECT_EQ(format(status), v040Body("null", "false", "false", "none", "null"));
}

TEST(OtaStatusJsonTest, FailedLookupIsReportedAsNull)
{
    const OtaStatus status = makeStatus("0.4.0", "", false, false, false);

    EXPECT_EQ(format(status), v040Body("null", "false", "false", "none", "null"));
}

TEST(OtaStatusJsonTest, FailedInstallCarriesItsError)
{
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastInstall.result = LastInstallResult::Failed;
    status.lastInstall.error = "File Not Found (404)";

    EXPECT_EQ(format(status),
              v040Body("\"0.4.0\"", "true", "false", "failed", "\"File Not Found (404)\""));
}

namespace ota_status_json_cases
{
    struct ResultNameCase
    {
        LastInstallResult result;
        const char *expectedName;
        const char *name;
    };

    void PrintTo(const ResultNameCase &c, std::ostream *os)
    {
        *os << "{expectedName=\"" << c.expectedName << "\"}";
    }
}

using ota_status_json_cases::ResultNameCase;

class InstallResultNameTest : public ::testing::Test, public WithParamInterface<ResultNameCase>
{
};

TEST_P(InstallResultNameTest, IsWrittenByNameWithNullErrorUnlessFailed)
{
    const ResultNameCase &c = GetParam();
    OtaStatus status = makeStatus("0.4.0", "0.4.0", true, true, false);
    status.lastInstall.result = c.result;

    EXPECT_EQ(format(status), v040Body("\"0.4.0\"", "true", "false", c.expectedName, "null"));
}

INSTANTIATE_TEST_SUITE_P(
    AllButFailed, InstallResultNameTest,
    Values(ResultNameCase{LastInstallResult::None, "none", "None"},
           ResultNameCase{LastInstallResult::NoUpdate, "noUpdate", "NoUpdate"},
           ResultNameCase{LastInstallResult::Succeeded, "succeeded", "Succeeded"}),
    [](const TestParamInfo<ResultNameCase> &info)
    { return std::string(info.param.name); });

TEST(OtaStatusJsonTest, RunningVersionFarTooLongDoesNotFit)
{
    // The running version comes from the build and has no enforced limit; a
    // version that doesn't fit gives an error instead of a cut-off reply.
    const OtaStatus status = makeStatus(std::string(300, '9'), "0.5.0", true, true, true);

    char buffer[OtaStatusJson::BUFFER_SIZE];
    EXPECT_FALSE(formatOtaStatusJson(status, buffer, sizeof(buffer)));
}
