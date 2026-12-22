#include <cstdint>
#include <memory>
#include <ostream>
#include <string>
#include <vector>

#include <gmock/gmock.h>

#include "BuildInfo.h"
#include "OtaUpdater.h"
#include "../mocks/MockOtaDependencies.h"

using ::testing::_;
using ::testing::Mock;
using ::testing::StrEq;
using ::testing::StrictMock;
using ::testing::TestParamInfo;
using ::testing::Values;
using ::testing::ValuesIn;
using ::testing::WithParamInterface;

// Prints LastInstallResult by name in failure messages. It lives in the
// global namespace, next to the enum, so GoogleTest finds it.
void PrintTo(LastInstallResult result, std::ostream *os)
{
    switch (result)
    {
    case LastInstallResult::None:
        *os << "None";
        return;
    case LastInstallResult::Failed:
        *os << "Failed";
        return;
    case LastInstallResult::NoUpdate:
        *os << "NoUpdate";
        return;
    case LastInstallResult::Succeeded:
        *os << "Succeeded";
        return;
    }
    *os << "LastInstallResult(" << static_cast<int>(result) << ")";
}

// Prints CheckResult by name in failure messages.
void PrintTo(CheckResult result, std::ostream *os)
{
    switch (result)
    {
    case CheckResult::None:
        *os << "None";
        return;
    case CheckResult::FetchFailed:
        *os << "FetchFailed";
        return;
    case CheckResult::InvalidVersion:
        *os << "InvalidVersion";
        return;
    case CheckResult::UpToDate:
        *os << "UpToDate";
        return;
    case CheckResult::UpdateFound:
        *os << "UpdateFound";
        return;
    }
    *os << "CheckResult(" << static_cast<int>(result) << ")";
}

// Row types of the parameterized tables. They live in a named namespace, not
// the anonymous one: GoogleTest stores the row in a class with external
// linkage, and GCC warns (-Wsubobject-linkage) if its type has internal linkage.
namespace ota_cases
{
    // ---- Version decision: does a check install? ------------------

    struct DecisionCase
    {
        bool fetchOk;
        const char *available; // version the source reports; unused if fetchOk is false
        bool installs;
        const char *name;
    };

    void PrintTo(const DecisionCase &c, std::ostream *os)
    {
        *os << "{fetchOk=" << c.fetchOk << ", available=\"" << c.available
            << "\", installs=" << c.installs << "}";
    }

    // ---- Running version: firmware that is not a plain release -------------

    struct RunningCase
    {
        const char *running;   // version baked into the running firmware
        const char *available; // version the source reports
        bool installs;
        const char *name;
    };

    void PrintTo(const RunningCase &c, std::ostream *os)
    {
        *os << "{running=\"" << c.running << "\", available=\"" << c.available
            << "\", installs=" << c.installs << "}";
    }

    // ---- Status report: what getUpdateStatus() returns ---------------------

    struct StatusCase
    {
        bool fetchOk;
        const char *available; // version the source reports; unused if fetchOk is false
        bool querySucceeded;
        bool availableValid;
        bool updateAvailable;
        const char *expectedAvailable;
        const char *name;
    };

    void PrintTo(const StatusCase &c, std::ostream *os)
    {
        *os << "{fetchOk=" << c.fetchOk << ", available=\"" << c.available
            << "\", querySucceeded=" << c.querySucceeded
            << ", availableValid=" << c.availableValid
            << ", updateAvailable=" << c.updateAvailable
            << ", expectedAvailable=\"" << c.expectedAvailable << "\"}";
    }

    // ---- First automatic check: at once, whatever the clock reads ----------

    struct FirstCheckCase
    {
        uint32_t nowMs; // clock at the first tick()
        const char *name;
    };

    void PrintTo(const FirstCheckCase &c, std::ostream *os)
    {
        *os << "{nowMs=" << c.nowMs << "}";
    }

    // ---- Regular interval after a check that reached the server ------------

    struct IntervalCase
    {
        const char *available; // version the source reports
        bool installs;         // true: an update, whose install fails
        const char *name;
    };

    void PrintTo(const IntervalCase &c, std::ostream *os)
    {
        *os << "{available=\"" << c.available << "\", installs=" << c.installs << "}";
    }

    // ---- Periodic check: is it due, counted from an earlier check? ---------

    struct ElapsedCase
    {
        uint32_t lastCheckMs;
        uint32_t nowMs;
        bool due;
        const char *name;
    };

    void PrintTo(const ElapsedCase &c, std::ostream *os)
    {
        *os << "{lastCheckMs=" << c.lastCheckMs << ", nowMs=" << c.nowMs
            << ", due=" << c.due << "}";
    }

    // ---- Last install: what an install attempt leaves in the status -------

    struct InstallOutcomeCase
    {
        FirmwareUpdateResult installerResult;
        const char *installerError; // contract: empty unless Failed
        LastInstallResult expectedResult;
        const char *expectedError;
        const char *name;
    };

    void PrintTo(const InstallOutcomeCase &c, std::ostream *os)
    {
        *os << "{installerResult=" << static_cast<int>(c.installerResult)
            << ", installerError=\"" << c.installerError << "\", expectedResult=";
        ::PrintTo(c.expectedResult, os);
        *os << ", expectedError=\"" << c.expectedError << "\"}";
    }

    // ---- Last install: the installer's error text, limited and sanitized ---

    struct ErrorTextCase
    {
        std::string installerError;
        std::string expectedError;
        const char *name;
    };

    void PrintTo(const ErrorTextCase &c, std::ostream *os)
    {
        // Printed as lengths: the texts may hold control characters.
        *os << "{installerError.size()=" << c.installerError.size()
            << ", expectedError.size()=" << c.expectedError.size() << "}";
    }
}

using ota_cases::DecisionCase;
using ota_cases::ElapsedCase;
using ota_cases::ErrorTextCase;
using ota_cases::FirstCheckCase;
using ota_cases::InstallOutcomeCase;
using ota_cases::IntervalCase;
using ota_cases::RunningCase;
using ota_cases::StatusCase;

namespace
{
    const char *FIRMWARE_URL = "https://example.test/firmware.bin";
    constexpr uint32_t CHECK_INTERVAL_MS = 100;
    constexpr uint32_t RETRY_BASE_MS = 60000; // the release default; capped by the 100 ms interval

    // Every test gets fresh doubles and a fresh updater. The StrictMocks turn
    // any call a test did not expect (for example an install) into a failure.
    class OtaUpdaterTest : public ::testing::Test
    {
    protected:
        BuildInfo buildInfo{"1.2.3", "a1b2c3", "2026-01-01T12:00:00"};
        StrictMock<MockVersionSource> versionSource;
        StrictMock<MockFirmwareInstaller> firmwareInstaller;
        FakeClock clock;
        FakeWallClock wallClock; // no real time
        FakeLightState lights;   // off: automatic installs run at once
        StrictMock<MockInstallListener> installListener;

        OtaUpdater updater{
            buildInfo,
            FIRMWARE_URL,
            versionSource,
            firmwareInstaller,
            clock,
            wallClock,
            lights,
            installListener,
            CHECK_INTERVAL_MS,
            RETRY_BASE_MS};
    };

    // Names each parameterized case after its row's `name` field, so a
    // failure reads e.g. ".../at_100ms_not_due" instead of ".../3".
    template <typename Case>
    std::string RowName(const TestParamInfo<Case> &info)
    {
        return info.param.name;
    }

    class UpdateDecisionTest : public OtaUpdaterTest, public WithParamInterface<DecisionCase>
    {
    };

    class RunningVersionTest : public OtaUpdaterTest, public WithParamInterface<RunningCase>
    {
    };

    class UpdateStatusTest : public OtaUpdaterTest, public WithParamInterface<StatusCase>
    {
    };

    class FirstCheckTest : public OtaUpdaterTest, public WithParamInterface<FirstCheckCase>
    {
    };

    class IntervalAfterCheckTest : public OtaUpdaterTest, public WithParamInterface<IntervalCase>
    {
    };

    class ElapsedSinceLastCheckTest : public OtaUpdaterTest, public WithParamInterface<ElapsedCase>
    {
    };

    class InstallOutcomeTest : public OtaUpdaterTest, public WithParamInterface<InstallOutcomeCase>
    {
    };

    class ErrorTextTest : public OtaUpdaterTest, public WithParamInterface<ErrorTextCase>
    {
    };

    // ---- Installer result: never changes the version decision --------------

    class InstallerResultTest : public OtaUpdaterTest, public WithParamInterface<FirmwareUpdateResult>
    {
    };

    std::string InstallerResultName(const TestParamInfo<FirmwareUpdateResult> &info)
    {
        switch (info.param)
        {
        case FirmwareUpdateResult::Failed:
            return "failed";
        case FirmwareUpdateResult::NoUpdate:
            return "no_update";
        case FirmwareUpdateResult::Succeeded:
            return "succeeded";
        }
        return "unknown";
    }
}

// O0
TEST_F(OtaUpdaterTest, CurrentVersionComesFromBuildInfo)
{
    EXPECT_STREQ("1.2.3", updater.getCurrentFirmwareVersion());
}

// O1-O3, V1-V25: install only when the fetch succeeds and version.txt is a
// plain release MAJOR.MINOR.PATCH that is strictly newer than the running
// "1.2.3" (constitution Principle III: an unparseable version is invalid,
// never newer). If it installs, the firmware URL is passed down to the
// installer.
TEST_P(UpdateDecisionTest, InstallsOnlyForNewerRelease)
{
    const DecisionCase &c = GetParam();

    if (c.fetchOk)
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion(c.available));
    }
    else
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(FetchFails());
    }

    if (c.installs)
    {
        EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
        EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
            .WillOnce(InstallReturns(FirmwareUpdateResult::Succeeded));
    }
    else
    {
        EXPECT_CALL(firmwareInstaller, install(_)).Times(0);
    }

    updater.checkForUpdateNow();
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    UpdateDecisionTest,
    Values(
        DecisionCase{false, "", false, "fetch_fails_no_install"},       // O1
        DecisionCase{true, "1.2.3", false, "same_version_no_install"},  // O2
        DecisionCase{true, "1.2.4", true, "newer_version_installs"},    // O3
        // Newer releases, compared numerically per part (V1-V5)
        DecisionCase{true, "1.3.0", true, "newer_minor_installs"},
        DecisionCase{true, "2.0.0", true, "newer_major_installs"},
        DecisionCase{true, "1.10.0", true, "numeric_not_lexical_installs"},
        DecisionCase{true, "1.2.10", true, "numeric_patch_installs"},
        DecisionCase{true, "4294967295.0.0", true, "uint32_max_major_installs"},
        // Older releases: never a downgrade (V6-V9)
        DecisionCase{true, "1.2.2", false, "older_patch_no_install"},
        DecisionCase{true, "1.1.9", false, "older_minor_no_install"},
        DecisionCase{true, "0.9.9", false, "older_major_no_install"},
        DecisionCase{true, "0.0.0", false, "zero_version_no_install"},
        // Invalid version.txt: never treated as newer (V10-V25)
        DecisionCase{true, "", false, "empty_no_install"},
        DecisionCase{true, "garbage", false, "garbage_no_install"},
        DecisionCase{true, "<!DOCTYPE html><html></html>", false, "html_no_install"},
        DecisionCase{true, "v1.2.4", false, "v_prefix_no_install"},
        DecisionCase{true, "1.2", false, "two_parts_no_install"},
        DecisionCase{true, "1.2.4.5", false, "four_parts_no_install"},
        DecisionCase{true, "1..4", false, "empty_part_no_install"},
        DecisionCase{true, "1.2.", false, "trailing_dot_no_install"},
        DecisionCase{true, "01.2.4", false, "leading_zero_no_install"},
        DecisionCase{true, "1.2.-4", false, "negative_part_no_install"},
        DecisionCase{true, " 1.2.4", false, "whitespace_no_install"},
        DecisionCase{true, "1.2.4-dev.1", false, "prerelease_no_install"},
        DecisionCase{true, "1.3.0-rc.1", false, "release_candidate_no_install"},
        DecisionCase{true, "1.2.4+abc", false, "build_metadata_no_install"},
        DecisionCase{true, "4294967296.0.0", false, "uint32_overflow_no_install"},
        DecisionCase{true, "1111111111111111111111111111111111111111111111111111111111111111", false, "over_long_no_install"}),
    RowName<DecisionCase>);

// R1-R7: a running firmware that is not a plain release (debug build, empty
// version of a local build, CI pre-release, or the BuildInfo fallback) is
// replaced by any valid release, even a lower one. An invalid version.txt is
// still never installed.
TEST_P(RunningVersionTest, NonReleaseFirmwareIsReplacedOnlyByValidRelease)
{
    const RunningCase &c = GetParam();
    buildInfo = BuildInfo{c.running, "a1b2c3", "2026-01-01T12:00:00"};

    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion(c.available));
    if (c.installs)
    {
        EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
        EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
            .WillOnce(InstallReturns(FirmwareUpdateResult::Succeeded));
    }
    else
    {
        EXPECT_CALL(firmwareInstaller, install(_)).Times(0);
    }

    updater.checkForUpdateNow();
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    RunningVersionTest,
    Values(
        RunningCase{"debugBuild", "1.2.3", true, "debug_build_replaced"},           // R1
        RunningCase{"", "1.2.3", true, "empty_local_build_replaced"},              // R2
        RunningCase{"1.2.3-dev.7", "1.2.3", true, "prerelease_replaced"},          // R3
        RunningCase{"1.2.5-dev.7", "1.2.3", true, "prerelease_replaced_by_lower"}, // R4
        RunningCase{"0.0.0-dev", "0.0.0", true, "fallback_replaced_by_zero"},      // R5
        RunningCase{"debugBuild", "garbage", false, "debug_build_keeps_on_invalid"}, // R6
        RunningCase{"", "", false, "empty_local_build_keeps_on_empty"}),          // R7
    RowName<RunningCase>);

// O4-O6, S1-S4: getUpdateStatus() reports all five fields and never installs, even
// when an update is available.
TEST_P(UpdateStatusTest, ReportsAllFieldsWithoutInstalling)
{
    const StatusCase &c = GetParam();

    if (c.fetchOk)
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion(c.available));
    }
    else
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(FetchFails());
    }
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_EQ(c.querySucceeded, status.querySucceeded);
    EXPECT_EQ(c.availableValid, status.availableValid); // stays false if the query fails
    EXPECT_EQ(c.updateAvailable, status.updateAvailable); // stays at its default if the query fails
    EXPECT_EQ("1.2.3", status.currentVersion);            // from the build info
    EXPECT_EQ(c.expectedAvailable, status.availableVersion); // not touched by a failed query
    EXPECT_EQ(LastInstallResult::None, status.lastInstall.result); // no install attempted
    EXPECT_EQ("", status.lastInstall.error);
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    UpdateStatusTest,
    Values(
        StatusCase{false, "", false, false, false, "", "fetch_fails"},          // O4
        StatusCase{true, "1.2.3", true, true, false, "1.2.3", "same_version"}, // O5
        StatusCase{true, "1.2.4", true, true, true, "1.2.4", "newer_version"}, // O6
        // S1-S4: an older or invalid version.txt is never reported as an
        // update; availableValid tells "invalid" apart from "not newer"
        StatusCase{true, "1.2.2", true, true, false, "1.2.2", "older_version"},
        StatusCase{true, "", true, false, false, "", "empty_version"},
        StatusCase{true, "garbage", true, false, false, "garbage", "garbage_version"},
        StatusCase{true, "1.2.4-dev.1", true, false, false, "1.2.4-dev.1", "prerelease_version"}),
    RowName<StatusCase>);

// O7-O9 (feature 002, US2): the first tick() after a start checks at once,
// whatever the internal clock reads; a tick() right after it doesn't check
// again. The versions match, so nothing is installed.
TEST_P(FirstCheckTest, RunsAtOnceAndOnlyOnce)
{
    const FirstCheckCase &c = GetParam();
    clock.currentMs = c.nowMs;
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);

    // With no expectation set, the StrictMock fails on any fetch.
    updater.tick();
    clock.currentMs = c.nowMs + 1u;
    updater.tick();
}

INSTANTIATE_TEST_SUITE_P(
    Start,
    FirstCheckTest,
    Values(
        FirstCheckCase{0, "clock_at_0"},
        FirstCheckCase{123456, "clock_at_123456"},
        FirstCheckCase{UINT32_MAX - 1u, "clock_just_before_wrap"}),
    RowName<FirstCheckCase>);

// US2: a manual check before the first tick() is not an automatic check, so
// the first tick() still checks at once.
TEST_F(OtaUpdaterTest, ManualCheckDoesNotDelayTheFirstAutomaticCheck)
{
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);
    EXPECT_CALL(versionSource, fetchAvailableVersion())
        .WillOnce(ReturnsVersion("1.2.3"))  // manual
        .WillOnce(ReturnsVersion("1.2.3")); // first automatic

    clock.currentMs = 10;
    updater.checkForUpdateNow();
    clock.currentMs = 11;
    updater.tick();
}

// FR-012, FR-014: after an automatic check that reached the server, the next
// one is due once the regular interval has elapsed since it started (>=),
// whether version.txt was current, invalid, or an update whose install failed.
TEST_P(IntervalAfterCheckTest, NextCheckAfterTheInterval)
{
    const IntervalCase &c = GetParam();

    clock.currentMs = 1000;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion(c.available));
    if (c.installs)
    {
        EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
        EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
            .WillOnce(InstallReturns(FirmwareUpdateResult::Failed, "File Not Found (404)"));
    }
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);
    Mock::VerifyAndClearExpectations(&firmwareInstaller);

    clock.currentMs = 1000 + CHECK_INTERVAL_MS - 1; // not due
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);

    clock.currentMs = 1000 + CHECK_INTERVAL_MS; // due
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.tick();
}

INSTANTIATE_TEST_SUITE_P(
    Outcomes,
    IntervalAfterCheckTest,
    Values(
        IntervalCase{"1.2.3", false, "up_to_date"},
        IntervalCase{"garbage", false, "invalid_version"},
        IntervalCase{"1.2.4", true, "update_found_install_failed"}),
    RowName<IntervalCase>);

// Boundaries of O11 and O13: the elapsed time since the last automatic check
// decides (due at >= the interval), computed with unsigned wrap-around, so a
// check shortly before the uint32_t timer wraps is followed by the next one
// exactly one interval later, not earlier and not never.
TEST_P(ElapsedSinceLastCheckTest, RunsOnlyAfterIntervalSinceLastCheck)
{
    const ElapsedCase &c = GetParam();

    // Establish the last automatic check (the first tick() checks at once).
    clock.currentMs = c.lastCheckMs;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);

    clock.currentMs = c.nowMs;
    if (c.due)
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    }
    else
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion()).Times(0);
    }
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.tick();
}

INSTANTIATE_TEST_SUITE_P(
    Interval,
    ElapsedSinceLastCheckTest,
    Values(
        ElapsedCase{101, 200, false, "last_101_now_200_not_due"},
        ElapsedCase{101, 201, true, "last_101_now_201_due"},
        // Last check 10 ms before the wrap; elapsed = (now - last) mod 2^32.
        ElapsedCase{UINT32_MAX - 10u, UINT32_MAX - 5u, false, "rollover_elapsed_5_not_due"},
        ElapsedCase{UINT32_MAX - 10u, 88, false, "rollover_elapsed_99_not_due"},
        ElapsedCase{UINT32_MAX - 10u, 89, true, "rollover_elapsed_100_due"}),
    RowName<ElapsedCase>);

// O10
TEST_F(OtaUpdaterTest, ManualCheckBypassesInterval)
{
    clock.currentMs = 99;

    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdateNow();
}

// O11
TEST_F(OtaUpdaterTest, PeriodicCheckPreservesRolloverSafeElapsedTime)
{
    const uint32_t timeNearRollover = UINT32_MAX - 10u;

    // The first check happens shortly before the uint32_t timer wraps around
    // (the first tick() always checks).
    clock.currentMs = timeNearRollover;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);

    // The clock has wrapped. Only 31 ms have elapsed since timeNearRollover,
    // although the last check's clock value is a huge number: no check yet. With no
    // expectation set, the StrictMock fails on any fetch.
    clock.currentMs = 20;
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);

    // 100 ms after the wrap, (100 - (UINT32_MAX - 10)) mod 2^32 = 111 ms have
    // elapsed, which exceeds the interval: the second check runs.
    clock.currentMs = 100;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.tick();
}

// O12: whatever the installer reports, the update decision was already made:
// an update is available, so it fetches once and installs once, passing the
// firmware URL down.
TEST_P(InstallerResultTest, IsNotConfusedWithVersionDecision)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.4"));
    EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL))).WillOnce(InstallReturns(GetParam()));

    updater.checkForUpdateNow();
}

INSTANTIATE_TEST_SUITE_P(
    Results,
    InstallerResultTest,
    Values(
        FirmwareUpdateResult::Failed,
        FirmwareUpdateResult::NoUpdate,
        FirmwareUpdateResult::Succeeded),
    InstallerResultName);

// O13
TEST_F(OtaUpdaterTest, ManualCheckDoesNotResetPeriodicCheckTimer)
{
    // Establish the periodic check timestamp at 101 ms.
    clock.currentMs = 101;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);

    // A manual check fetches immediately, but must not update the periodic
    // check timestamp.
    clock.currentMs = 150;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateNow();
    Mock::VerifyAndClearExpectations(&versionSource);

    // 99 ms after the periodic check at 101 ms: not due (but 50 ms after the
    // manual check, so a timer moved by it would fail below). With no
    // expectation set, the StrictMock fails on any fetch.
    clock.currentMs = 200;
    updater.tick();
    Mock::VerifyAndClearExpectations(&versionSource);

    // Exactly the interval after the periodic check at 101 ms: due (>=).
    clock.currentMs = 201;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
    updater.tick();
}

// ---- Last install attempt (bug ota-install-result-discarded) ----------------

// L1: an install attempt's outcome is kept and reported by getUpdateStatus(),
// with the installer's error text for a failure. Before the fix the outcome
// was thrown away.
TEST_P(InstallOutcomeTest, IsReportedInStatus)
{
    const InstallOutcomeCase &c = GetParam();

    EXPECT_CALL(versionSource, fetchAvailableVersion())
        .WillOnce(ReturnsVersion("1.2.4"))  // the manual check: an update
        .WillOnce(ReturnsVersion("1.2.4")); // the status query
    EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
        .WillOnce(InstallReturns(c.installerResult, c.installerError));

    updater.checkForUpdateNow();
    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_EQ(c.expectedResult, status.lastInstall.result);
    EXPECT_EQ(c.expectedError, status.lastInstall.error);
}

INSTANTIATE_TEST_SUITE_P(
    Results,
    InstallOutcomeTest,
    Values(
        InstallOutcomeCase{FirmwareUpdateResult::Failed, "File Not Found (404)",
                           LastInstallResult::Failed, "File Not Found (404)", "failed_with_error"},
        InstallOutcomeCase{FirmwareUpdateResult::Failed, "",
                           LastInstallResult::Failed, "", "failed_without_error"},
        InstallOutcomeCase{FirmwareUpdateResult::NoUpdate, "",
                           LastInstallResult::NoUpdate, "", "no_update"},
        InstallOutcomeCase{FirmwareUpdateResult::Succeeded, "",
                           LastInstallResult::Succeeded, "", "succeeded"}),
    RowName<InstallOutcomeCase>);

// L2: the periodic check records the outcome too.
TEST_F(OtaUpdaterTest, PeriodicCheckRecordsInstallOutcome)
{
    clock.currentMs = CHECK_INTERVAL_MS + 1; // due
    EXPECT_CALL(versionSource, fetchAvailableVersion())
        .WillOnce(ReturnsVersion("1.2.4"))
        .WillOnce(ReturnsVersion("1.2.4"));
    EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
        .WillOnce(InstallReturns(FirmwareUpdateResult::Failed, "Not Enough space"));

    updater.tick();
    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_EQ(LastInstallResult::Failed, status.lastInstall.result);
    EXPECT_EQ("Not Enough space", status.lastInstall.error);
}

// L3 (decision D2): checks that install nothing (fetch failed, invalid,
// same or older version) leave the stored outcome alone; only the next
// install attempt replaces it, error text included.
TEST_F(OtaUpdaterTest, OnlyTheNextInstallAttemptReplacesTheOutcome)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion())
        .WillOnce(ReturnsVersion("1.2.4")) // install attempt: fails
        .WillOnce(FetchFails())           // fetch failed
        .WillOnce(ReturnsVersion("garbage")) // invalid version.txt
        .WillOnce(ReturnsVersion("1.2.3")) // same version
        .WillOnce(ReturnsVersion("1.2.2")) // older version
        .WillOnce(ReturnsVersion("1.2.3")) // status query
        .WillOnce(ReturnsVersion("1.2.4")) // next install attempt: no update
        .WillOnce(ReturnsVersion("1.2.4")); // status query
    EXPECT_CALL(installListener, installStarting()).Times(2); // spec 003 FR-016a
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
        .WillOnce(InstallReturns(FirmwareUpdateResult::Failed, "File Not Found (404)"))
        .WillOnce(InstallReturns(FirmwareUpdateResult::NoUpdate));

    for (int check = 0; check < 5; ++check)
    {
        updater.checkForUpdateNow();
    }
    OtaStatus status = updater.getUpdateStatus();
    EXPECT_EQ(LastInstallResult::Failed, status.lastInstall.result);
    EXPECT_EQ("File Not Found (404)", status.lastInstall.error);

    updater.checkForUpdateNow();
    status = updater.getUpdateStatus();
    EXPECT_EQ(LastInstallResult::NoUpdate, status.lastInstall.result);
    EXPECT_EQ("", status.lastInstall.error);
}

// L4 (decision D4): the stored outcome is reported even when the status
// query itself can't fetch version.txt.
TEST_F(OtaUpdaterTest, OutcomeIsReportedWhenStatusQueryFails)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion())
        .WillOnce(ReturnsVersion("1.2.4"))
        .WillOnce(FetchFails());
    EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
        .WillOnce(InstallReturns(FirmwareUpdateResult::Failed, "HTTP error: connection failed"));

    updater.checkForUpdateNow();
    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_FALSE(status.querySucceeded);
    EXPECT_EQ(LastInstallResult::Failed, status.lastInstall.result);
    EXPECT_EQ("HTTP error: connection failed", status.lastInstall.error);
}

// L5 (decision D1): the error text is cut to LastInstall::MAX_ERROR_LENGTH
// characters, and every character that is not printable ASCII, and '"' and
// '\', is replaced by '?', so the web layer can write it into JSON as it is.
TEST_P(ErrorTextTest, IsLimitedAndSanitized)
{
    const ErrorTextCase &c = GetParam();

    EXPECT_CALL(versionSource, fetchAvailableVersion())
        .WillOnce(ReturnsVersion("1.2.4"))
        .WillOnce(ReturnsVersion("1.2.4"));
    EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
    EXPECT_CALL(firmwareInstaller, install(_))
        .WillOnce(InstallReturns(FirmwareUpdateResult::Failed, c.installerError));

    updater.checkForUpdateNow();
    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_EQ(c.expectedError, status.lastInstall.error);
}

// Shared by the install error (L5) and the check error (C2): both are
// limited and sanitized the same way.
const std::vector<ErrorTextCase> ERROR_TEXT_CASES = {
    ErrorTextCase{"Update error: ERROR[4]: Not Enough Space",
                  "Update error: ERROR[4]: Not Enough Space", "plain_text_kept"},
    ErrorTextCase{std::string(64, 'x'), std::string(64, 'x'), "max_length_kept"},
    ErrorTextCase{std::string(64, 'x') + "y", std::string(64, 'x'), "over_max_length_cut"},
    ErrorTextCase{std::string(300, 'x'), std::string(64, 'x'), "long_text_cut"},
    ErrorTextCase{"say \"hi\"", "say ?hi?", "quotes_replaced"},
    ErrorTextCase{"C:\\path", "C:?path", "backslash_replaced"},
    ErrorTextCase{"a\nb\tc\rd", "a?b?c?d", "control_chars_replaced"},
    ErrorTextCase{std::string("a\0b", 3), "a?b", "nul_replaced"},
    ErrorTextCase{"del\x7f", "del?", "del_replaced"},
    ErrorTextCase{"caf\xc3\xa9", "caf??", "non_ascii_replaced"},
    ErrorTextCase{" ~", " ~", "printable_bounds_kept"}};

INSTANTIATE_TEST_SUITE_P(Texts, ErrorTextTest, ValuesIn(ERROR_TEXT_CASES), RowName<ErrorTextCase>);

// ---- Last check (feature 002, User Story 1) ---------------------------------
// specs/002-ota-check-observability/data-model.md, CheckRecord.

namespace check_cases
{
    // What the version source and installer do in one check.
    enum class Outcome
    {
        FetchFails,
        InvalidVersion,
        NotNewer,
        NewerInstallFails,
        NewerInstallNoUpdate
    };

    struct CheckOutcomeCase
    {
        bool automatic; // tick() if true, else checkForUpdateNow()
        Outcome outcome;
        CheckResult expectedResult;
        LastInstallResult expectedInstall;
        const char *name;
    };

    void PrintTo(const CheckOutcomeCase &c, std::ostream *os)
    {
        *os << "{automatic=" << c.automatic << ", outcome=" << static_cast<int>(c.outcome)
            << ", expectedResult=";
        ::PrintTo(c.expectedResult, os);
        *os << ", expectedInstall=";
        ::PrintTo(c.expectedInstall, os);
        *os << "}";
    }
}

using check_cases::CheckOutcomeCase;
using check_cases::Outcome;

namespace
{
    // Helpers for the check tests: each sets up exactly the calls it expects,
    // so the StrictMocks still catch anything else (for example an install).
    class LastCheckTest : public OtaUpdaterTest
    {
    protected:
        // Runs one check that fetches with `fetchAction`. An automatic check
        // advances the clock past the interval first, so it is due.
        template <typename FetchAction>
        void check(FetchAction fetchAction, bool automatic = false)
        {
            EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(fetchAction);
            if (automatic)
            {
                clock.currentMs += CHECK_INTERVAL_MS + 1;
                updater.tick();
            }
            else
            {
                updater.checkForUpdateNow();
            }
        }

        // A check that finds an update; the install returns `result`.
        void checkFindingUpdate(FirmwareUpdateResult result, bool automatic = false)
        {
            EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
            EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
                .WillOnce(InstallReturns(result, result == FirmwareUpdateResult::Failed ? "File Not Found (404)" : ""));
            check(ReturnsVersion("1.2.4"), automatic);
        }

        // A status query whose own live lookup finds the running version.
        OtaStatus queryStatus()
        {
            EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
            return updater.getUpdateStatus();
        }
    };

    class CheckOutcomeTest : public LastCheckTest, public WithParamInterface<CheckOutcomeCase>
    {
    };

    class CheckErrorTextTest : public LastCheckTest, public WithParamInterface<ErrorTextCase>
    {
    };
}

// C0 (US1 scenario 1): before any check, the last check is "none", without
// an age, and so is the last install.
TEST_F(LastCheckTest, NoneBeforeTheFirstCheck)
{
    const OtaStatus status = queryStatus();

    EXPECT_EQ(CheckResult::None, status.lastCheck.result);
    EXPECT_EQ("", status.lastCheck.error);
    EXPECT_EQ(0u, status.lastCheck.consecutiveFailures);
    EXPECT_FALSE(status.lastCheck.age.happened);
    EXPECT_FALSE(status.lastInstall.age.happened);
}

// C1 (FR-001; US1 scenarios 3-5): every check, manual or automatic, records
// how it ended. A found update stays "UpdateFound" whatever the install did;
// the install outcome is recorded separately.
TEST_P(CheckOutcomeTest, IsRecorded)
{
    const CheckOutcomeCase &c = GetParam();

    switch (c.outcome)
    {
    case Outcome::FetchFails:
        check(FetchFails("connection refused"), c.automatic);
        break;
    case Outcome::InvalidVersion:
        check(ReturnsVersion("garbage"), c.automatic);
        break;
    case Outcome::NotNewer:
        check(ReturnsVersion("1.2.3"), c.automatic);
        break;
    case Outcome::NewerInstallFails:
        checkFindingUpdate(FirmwareUpdateResult::Failed, c.automatic);
        break;
    case Outcome::NewerInstallNoUpdate:
        checkFindingUpdate(FirmwareUpdateResult::NoUpdate, c.automatic);
        break;
    }
    const OtaStatus status = queryStatus();

    EXPECT_EQ(c.expectedResult, status.lastCheck.result);
    EXPECT_EQ(c.expectedInstall, status.lastInstall.result);
}

INSTANTIATE_TEST_SUITE_P(
    Outcomes,
    CheckOutcomeTest,
    Values(
        CheckOutcomeCase{false, Outcome::FetchFails, CheckResult::FetchFailed, LastInstallResult::None, "manual_fetch_failed"},
        CheckOutcomeCase{false, Outcome::InvalidVersion, CheckResult::InvalidVersion, LastInstallResult::None, "manual_invalid"},
        CheckOutcomeCase{false, Outcome::NotNewer, CheckResult::UpToDate, LastInstallResult::None, "manual_up_to_date"},
        CheckOutcomeCase{false, Outcome::NewerInstallFails, CheckResult::UpdateFound, LastInstallResult::Failed, "manual_update_install_failed"},
        CheckOutcomeCase{false, Outcome::NewerInstallNoUpdate, CheckResult::UpdateFound, LastInstallResult::NoUpdate, "manual_update_install_no_update"},
        CheckOutcomeCase{true, Outcome::FetchFails, CheckResult::FetchFailed, LastInstallResult::None, "automatic_fetch_failed"},
        CheckOutcomeCase{true, Outcome::InvalidVersion, CheckResult::InvalidVersion, LastInstallResult::None, "automatic_invalid"},
        CheckOutcomeCase{true, Outcome::NotNewer, CheckResult::UpToDate, LastInstallResult::None, "automatic_up_to_date"},
        CheckOutcomeCase{true, Outcome::NewerInstallFails, CheckResult::UpdateFound, LastInstallResult::Failed, "automatic_update_install_failed"},
        CheckOutcomeCase{true, Outcome::NewerInstallNoUpdate, CheckResult::UpdateFound, LastInstallResult::NoUpdate, "automatic_update_install_no_update"}),
    RowName<CheckOutcomeCase>);

// C2 (FR-002): the reason of a failed fetch is kept, limited and sanitized
// like an install error.
TEST_P(CheckErrorTextTest, IsLimitedAndSanitized)
{
    const ErrorTextCase &c = GetParam();

    check(FetchFails(c.installerError));
    const OtaStatus status = queryStatus();

    EXPECT_EQ(CheckResult::FetchFailed, status.lastCheck.result);
    EXPECT_EQ(c.expectedError, status.lastCheck.error);
}

INSTANTIATE_TEST_SUITE_P(Texts, CheckErrorTextTest, ValuesIn(ERROR_TEXT_CASES), RowName<ErrorTextCase>);

// C3 (FR-002): the reason belongs to a failed fetch only; the next check
// that reaches the server clears it.
TEST_F(LastCheckTest, ErrorIsClearedByTheNextCheckThatReachesTheServer)
{
    check(FetchFails("connection refused"));
    EXPECT_EQ("connection refused", queryStatus().lastCheck.error);

    check(ReturnsVersion("1.2.3"));
    const OtaStatus status = queryStatus();

    EXPECT_EQ(CheckResult::UpToDate, status.lastCheck.result);
    EXPECT_EQ("", status.lastCheck.error);
}

// C4 (FR-003): failed fetches in a row are counted, manual and automatic
// alike; any check that reaches the server resets the count, including one
// that finds version.txt invalid or finds an update.
TEST_F(LastCheckTest, CountsConsecutiveFetchFailures)
{
    EXPECT_EQ(0u, queryStatus().lastCheck.consecutiveFailures);

    check(FetchFails(), false);
    EXPECT_EQ(1u, queryStatus().lastCheck.consecutiveFailures);
    check(FetchFails(), true);
    EXPECT_EQ(2u, queryStatus().lastCheck.consecutiveFailures);

    check(ReturnsVersion("garbage"));
    EXPECT_EQ(0u, queryStatus().lastCheck.consecutiveFailures);

    check(FetchFails(), true);
    EXPECT_EQ(1u, queryStatus().lastCheck.consecutiveFailures);
    check(ReturnsVersion("1.2.3"), true);
    EXPECT_EQ(0u, queryStatus().lastCheck.consecutiveFailures);

    check(FetchFails());
    EXPECT_EQ(1u, queryStatus().lastCheck.consecutiveFailures);
    checkFindingUpdate(FirmwareUpdateResult::Failed);
    EXPECT_EQ(0u, queryStatus().lastCheck.consecutiveFailures);
}

// C5 (FR-005, SC-006): a status query looks up version.txt itself but is not
// a check: 20 queries, failing and finding a newer release, change nothing
// and never install (the StrictMock installer fails the test if they do).
TEST_F(LastCheckTest, StatusQueriesDoNotCountAsChecks)
{
    check(FetchFails("connection refused"));

    for (int query = 0; query < 20; ++query)
    {
        if (query % 2 == 0)
        {
            EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(FetchFails("timeout"));
        }
        else
        {
            EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.4"));
        }
        const OtaStatus status = updater.getUpdateStatus();

        EXPECT_EQ(CheckResult::FetchFailed, status.lastCheck.result) << "query " << query;
        EXPECT_EQ("connection refused", status.lastCheck.error) << "query " << query;
        EXPECT_EQ(1u, status.lastCheck.consecutiveFailures) << "query " << query;
    }
}

// ---- Event ages (FR-007; data-model.md "Event times") ----------------------

// A1: the age is whole seconds since the event, rounded down.
TEST_F(LastCheckTest, AgeIsWholeSecondsSinceTheCheck)
{
    clock.currentMs = 1000;
    check(ReturnsVersion("1.2.3"));

    clock.currentMs = 1000 + 95900;
    const OtaStatus status = queryStatus();

    EXPECT_TRUE(status.lastCheck.age.happened);
    EXPECT_EQ(95u, status.lastCheck.age.agoSeconds);
    EXPECT_FALSE(status.lastInstall.age.happened); // no install attempted
}

// A2 (US1 scenario 5): the check and the install attempt each have their
// own age.
TEST_F(LastCheckTest, CheckAndInstallHaveTheirOwnAges)
{
    clock.currentMs = 1000;
    checkFindingUpdate(FirmwareUpdateResult::Failed); // install attempt at 1 s
    clock.currentMs = 31000;
    check(ReturnsVersion("1.2.3")); // last check at 31 s

    clock.currentMs = 61000;
    const OtaStatus status = queryStatus();

    EXPECT_TRUE(status.lastCheck.age.happened);
    EXPECT_EQ(30u, status.lastCheck.age.agoSeconds);
    EXPECT_TRUE(status.lastInstall.age.happened);
    EXPECT_EQ(60u, status.lastInstall.age.agoSeconds);
}

// A3: an age stays correct when the internal clock wraps between the event
// and the query.
TEST_F(LastCheckTest, AgeIsCorrectAcrossClockWrap)
{
    clock.currentMs = UINT32_MAX - 999; // 1 s before the wrap
    check(ReturnsVersion("1.2.3"));

    clock.currentMs = 4000; // 5 s later, after the wrap
    const OtaStatus status = queryStatus();

    EXPECT_EQ(5u, status.lastCheck.age.agoSeconds);
}

// A4: an install attempt can be older than the internal clock's range
// (2^32 ms, about 49.7 days); its age keeps counting as long as the updater
// sees the clock regularly (every loop() pass in the firmware).
TEST_F(LastCheckTest, InstallAgeBeyondTheClockRange)
{
    checkFindingUpdate(FirmwareUpdateResult::Failed); // install attempt at 0 ms

    constexpr uint32_t STEP_MS = 0x80000000u; // 2^31 ms
    EXPECT_CALL(versionSource, fetchAvailableVersion()).Times(3).WillRepeatedly(FetchFails());
    for (int step = 0; step < 3; ++step)
    {
        clock.currentMs += STEP_MS;
        updater.tick();
    }
    const OtaStatus status = queryStatus();

    // 3 * 2^31 ms = 6,442,450,944 ms
    EXPECT_EQ(6442450u, status.lastInstall.age.agoSeconds);
    EXPECT_EQ(0u, status.lastCheck.age.agoSeconds);
}

// ---- Schedule with real timings: retries and next check (feature 002, US3) --

namespace
{
    constexpr uint32_t SECOND_MS = 1000;
    constexpr uint32_t MINUTE_MS = 60 * SECOND_MS;
    constexpr uint32_t DAY_MS = 24 * 60 * MINUTE_MS;

    // Builds the updater with the interval and retry base a test needs. Each
    // helper sets up exactly the calls it expects, so the StrictMocks catch
    // any check that runs at the wrong time.
    class ScheduleTest : public ::testing::Test
    {
    protected:
        BuildInfo buildInfo{"1.2.3", "a1b2c3", "2026-01-01T12:00:00"};
        StrictMock<MockVersionSource> versionSource;
        StrictMock<MockFirmwareInstaller> firmwareInstaller;
        FakeClock clock;
        FakeWallClock wallClock; // no real time
        FakeLightState lights;   // off: automatic installs run at once
        StrictMock<MockInstallListener> installListener;
        std::unique_ptr<OtaUpdater> updater;

        void start(uint32_t checkIntervalMs, uint32_t retryBaseMs, uint32_t startMs = 0)
        {
            clock.currentMs = startMs;
            updater = std::make_unique<OtaUpdater>(
                buildInfo, FIRMWARE_URL, versionSource, firmwareInstaller, clock,
                wallClock, lights, installListener, checkIntervalMs, retryBaseMs);
        }

        // A tick() that must run an automatic check, fetching with `action`.
        template <typename FetchAction>
        void autoCheck(FetchAction action)
        {
            EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(action);
            updater->tick();
            Mock::VerifyAndClearExpectations(&versionSource);
        }

        // The next automatic check is due exactly `waitMs` after the last one:
        // not 1 ms earlier, but at `waitMs`, where it fetches with `action`.
        template <typename FetchAction>
        void expectNextAutoCheckAfter(uint32_t waitMs, FetchAction action)
        {
            clock.currentMs += waitMs - 1;
            updater->tick(); // no expectation set: a fetch here fails the test
            Mock::VerifyAndClearExpectations(&versionSource);
            clock.currentMs += 1;
            autoCheck(action);
        }

        // nextCheckInSeconds from a status query, whose own live lookup finds
        // the running version.
        uint32_t nextCheckInSeconds()
        {
            EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
            const uint32_t seconds = updater->getUpdateStatus().nextCheckInSeconds;
            Mock::VerifyAndClearExpectations(&versionSource);
            return seconds;
        }

        // Wait after the n-th automatic failure in a row, as FR-013 states it:
        // base * 2^(n-1), at most the interval.
        static uint32_t expectedRetryWait(uint32_t n, uint32_t retryBaseMs, uint32_t checkIntervalMs)
        {
            uint64_t wait = retryBaseMs;
            for (uint32_t i = 1; i < n && wait < checkIntervalMs; ++i)
            {
                wait *= 2;
            }
            return wait < checkIntervalMs ? static_cast<uint32_t>(wait) : checkIntervalMs;
        }
    };
}

// R1 (FR-013, FR-017, SC-005): with a 24 h interval and a 60 s base,
// automatic failures in a row wait 1, 2, 4 ... 1024 min, then 24 h from the
// 12th failure on. 45 failures in a row: no shift overflow, never more than
// the interval.
TEST_F(ScheduleTest, FailedChecksAreRetriedWithDoublingWaitsUpToTheInterval)
{
    start(DAY_MS, MINUTE_MS);
    autoCheck(FetchFails("connection failed")); // failure 1

    EXPECT_EQ(1024u * MINUTE_MS, expectedRetryWait(11, MINUTE_MS, DAY_MS));
    EXPECT_EQ(DAY_MS, expectedRetryWait(12, MINUTE_MS, DAY_MS));
    for (uint32_t n = 1; n < 45; ++n)
    {
        SCOPED_TRACE(n);
        const uint32_t wait = expectedRetryWait(n, MINUTE_MS, DAY_MS);
        ASSERT_LE(wait, DAY_MS);
        expectNextAutoCheckAfter(wait, FetchFails("connection failed")); // failure n + 1
    }
}

// R2: with a 5 min interval and a 10 s base the cap comes earlier:
// 10, 20, 40, 80, 160 s, then 300 s.
TEST_F(ScheduleTest, ShortIntervalCapsTheRetriesEarlier)
{
    start(5 * MINUTE_MS, 10 * SECOND_MS);
    autoCheck(FetchFails());

    const uint32_t waitsSeconds[] = {10, 20, 40, 80, 160, 300, 300};
    for (uint32_t seconds : waitsSeconds)
    {
        SCOPED_TRACE(seconds);
        expectNextAutoCheckAfter(seconds * SECOND_MS, FetchFails());
    }
}

// R3 (FR-012): a retry that reaches the server returns to the interval.
TEST_F(ScheduleTest, SuccessfulRetryReturnsToTheInterval)
{
    start(DAY_MS, MINUTE_MS);
    autoCheck(FetchFails());
    expectNextAutoCheckAfter(1 * MINUTE_MS, FetchFails());
    expectNextAutoCheckAfter(2 * MINUTE_MS, ReturnsVersion("1.2.3"));
    expectNextAutoCheckAfter(DAY_MS, FetchFails());
    expectNextAutoCheckAfter(1 * MINUTE_MS, ReturnsVersion("1.2.3"));
}

// R4 (FR-015, research R9): a manual failure during a retry period counts as
// a failure, but doesn't move the next automatic check; the automatic wait
// after that check uses the count at that moment.
TEST_F(ScheduleTest, ManualFailureCountsButDoesNotMoveTheNextAutomaticCheck)
{
    start(DAY_MS, MINUTE_MS);
    autoCheck(FetchFails()); // failure 1: next automatic check after 1 min

    clock.currentMs += 30 * SECOND_MS;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(FetchFails());
    updater->checkForUpdateNow(); // failure 2
    Mock::VerifyAndClearExpectations(&versionSource);

    clock.currentMs -= 30 * SECOND_MS; // measure from the automatic check
    expectNextAutoCheckAfter(1 * MINUTE_MS, FetchFails()); // failure 3
    expectNextAutoCheckAfter(4 * MINUTE_MS, FetchFails()); // 2^(3-1) min
}

// R5 (SC-004): an outage that starts at an automatic check and ends at any
// minute up to 59 is noticed by an automatic check at most 35 min after it
// ends (24 h interval, 60 s base). Checked by ticking every second.
TEST_F(ScheduleTest, ShortOutageCostsAtMost35Minutes)
{
    for (uint32_t endMinute = 1; endMinute <= 59; ++endMinute)
    {
        SCOPED_TRACE(endMinute);
        start(DAY_MS, MINUTE_MS);
        const uint32_t endMs = endMinute * MINUTE_MS;
        std::vector<uint32_t> checkTimesMs;
        EXPECT_CALL(versionSource, fetchAvailableVersion())
            .WillRepeatedly([this, endMs, &checkTimesMs]()
                            {
                                checkTimesMs.push_back(clock.currentMs);
                                return clock.currentMs < endMs
                                           ? VersionFetch{false, "", "connection failed"}
                                           : VersionFetch{true, "1.2.3", ""}; });

        for (uint32_t t = 0; t <= endMs + 36 * MINUTE_MS; t += SECOND_MS)
        {
            clock.currentMs = t;
            updater->tick();
        }
        Mock::VerifyAndClearExpectations(&versionSource);

        uint32_t firstAfterEndMs = 0;
        bool found = false;
        for (uint32_t t : checkTimesMs)
        {
            if (t >= endMs)
            {
                firstAfterEndMs = t;
                found = true;
                break;
            }
        }
        ASSERT_TRUE(found);
        EXPECT_LE(firstAfterEndMs - endMs, 35 * MINUTE_MS);
    }
}

// N1 (FR-016): before the first check, the next one is due now.
TEST_F(ScheduleTest, NextCheckInSecondsIsZeroBeforeTheFirstCheck)
{
    start(DAY_MS, MINUTE_MS, 5000);

    EXPECT_EQ(0u, nextCheckInSeconds());
}

// N2: after an automatic check, the wait left, in whole seconds; status
// queries don't change it.
TEST_F(ScheduleTest, NextCheckInSecondsCountsDown)
{
    start(DAY_MS, MINUTE_MS);
    autoCheck(ReturnsVersion("1.2.3"));

    clock.currentMs = 10 * SECOND_MS + 500;
    EXPECT_EQ(86389u, nextCheckInSeconds()); // (86,400,000 - 10,500) / 1000
    EXPECT_EQ(86389u, nextCheckInSeconds()); // the query didn't move it
}

// N3: after a failed automatic check, the retry wait.
TEST_F(ScheduleTest, NextCheckInSecondsShowsTheRetryWait)
{
    start(DAY_MS, MINUTE_MS);
    autoCheck(FetchFails());

    EXPECT_EQ(60u, nextCheckInSeconds());
    expectNextAutoCheckAfter(1 * MINUTE_MS, FetchFails());
    EXPECT_EQ(120u, nextCheckInSeconds());
}

// N4: overdue (no tick() since the wait ended): 0, not a huge number.
TEST_F(ScheduleTest, NextCheckInSecondsIsZeroWhenOverdue)
{
    start(DAY_MS, MINUTE_MS);
    autoCheck(FetchFails());

    clock.currentMs = 1 * MINUTE_MS;
    EXPECT_EQ(0u, nextCheckInSeconds());
    clock.currentMs = 5 * MINUTE_MS;
    EXPECT_EQ(0u, nextCheckInSeconds());
}

// N5: correct across the 2^32 ms wrap of the internal clock.
TEST_F(ScheduleTest, NextCheckInSecondsAcrossTheClockWrap)
{
    start(DAY_MS, MINUTE_MS, UINT32_MAX - 999u);
    autoCheck(ReturnsVersion("1.2.3")); // 1000 ms before the wrap

    clock.currentMs = 4000; // 5000 ms after the check
    EXPECT_EQ(86395u, nextCheckInSeconds());
}

// N6: a manual check doesn't change it.
TEST_F(ScheduleTest, ManualCheckDoesNotChangeNextCheckInSeconds)
{
    start(DAY_MS, MINUTE_MS);
    autoCheck(ReturnsVersion("1.2.3"));

    clock.currentMs = 2 * SECOND_MS;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(FetchFails());
    updater->checkForUpdateNow();
    Mock::VerifyAndClearExpectations(&versionSource);

    EXPECT_EQ(86398u, nextCheckInSeconds());
}

// ---- Updates while the lights are on (feature 002, US4) ---------------------

namespace
{
    // The fixture's interval is 100 ms; check(..., true) advances the clock
    // by 101 ms and ticks, so every automatic check below is due.
    class WaitingUpdateTest : public LastCheckTest
    {
    protected:
        // An automatic check, with the lights on, that finds 1.2.4 and
        // postpones the install. Returns the clock at that check.
        uint32_t postponeUpdate()
        {
            lights.on = true;
            check(ReturnsVersion("1.2.4"), true);
            Mock::VerifyAndClearExpectations(&versionSource);
            Mock::VerifyAndClearExpectations(&firmwareInstaller);
            return clock.currentMs;
        }

        // The next install; it fails like the missing-firmware URL does.
        void expectInstall()
        {
            EXPECT_CALL(installListener, installStarting()); // spec 003 FR-016a
            EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
                .WillOnce(InstallReturns(FirmwareUpdateResult::Failed, "File Not Found (404)"));
        }

        // The automatic schedule is where a check at `lastAutoCheckMs` left
        // it: nothing 1 ms before the interval, a check at the interval.
        void expectNextAutomaticCheckAt(uint32_t dueMs)
        {
            clock.currentMs = dueMs - 1;
            updater.tick(); // no expectation: a fetch here fails the test
            Mock::VerifyAndClearExpectations(&versionSource);
            clock.currentMs = dueMs;
            EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));
            updater.tick();
            Mock::VerifyAndClearExpectations(&versionSource);
        }
    };
}

// W1 (FR-025): lights off, an automatic check that finds an update installs
// at once; nothing waits.
TEST_F(WaitingUpdateTest, LightsOffAutomaticUpdateInstallsAtOnce)
{
    expectInstall();
    check(ReturnsVersion("1.2.4"), true);

    const OtaStatus status = queryStatus();
    EXPECT_EQ(LastInstallResult::Failed, status.lastInstall.result);
    EXPECT_FALSE(status.waitingUpdate.waiting);
    EXPECT_EQ("", status.waitingUpdate.version);
}

// W2 (FR-021, FR-026): lights on, an automatic check that finds an update
// doesn't install; it reports the check as updateFound and the update as
// waiting, with the version it found.
TEST_F(WaitingUpdateTest, LightsOnAutomaticUpdateWaits)
{
    postponeUpdate(); // the StrictMock installer fails on any install

    const OtaStatus status = queryStatus();
    EXPECT_EQ(CheckResult::UpdateFound, status.lastCheck.result);
    EXPECT_EQ(LastInstallResult::None, status.lastInstall.result);
    EXPECT_TRUE(status.waitingUpdate.waiting);
    EXPECT_EQ("1.2.4", status.waitingUpdate.version);
}

// W3 (FR-022): while an update waits and the lights stay on, tick() does
// nothing; the first tick() after they go off installs without fetching
// again, clears the waiting update and records the install. The automatic
// schedule is where the postponing check left it.
TEST_F(WaitingUpdateTest, SwitchingOffInstallsTheWaitingUpdate)
{
    const uint32_t postponedAtMs = postponeUpdate();

    clock.currentMs = postponedAtMs + 10;
    updater.tick();
    clock.currentMs = postponedAtMs + 50;
    updater.tick();

    lights.on = false;
    expectInstall(); // and no fetch
    updater.tick();
    Mock::VerifyAndClearExpectations(&firmwareInstaller);
    updater.tick(); // installed once, not again

    const OtaStatus status = queryStatus();
    EXPECT_FALSE(status.waitingUpdate.waiting);
    EXPECT_EQ("", status.waitingUpdate.version);
    EXPECT_EQ(LastInstallResult::Failed, status.lastInstall.result);
    EXPECT_EQ("File Not Found (404)", status.lastInstall.error);
    EXPECT_TRUE(status.lastInstall.age.happened);

    expectNextAutomaticCheckAt(postponedAtMs + CHECK_INTERVAL_MS);
}

// W4 (FR-023, FR-012): the next automatic check, one interval after the
// postponing one, installs anyway if it finds an update again.
TEST_F(WaitingUpdateTest, NextAutomaticCheckInstallsAnyway)
{
    const uint32_t postponedAtMs = postponeUpdate();

    clock.currentMs = postponedAtMs + CHECK_INTERVAL_MS - 1;
    updater.tick(); // not due yet
    clock.currentMs = postponedAtMs + CHECK_INTERVAL_MS;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.4"));
    expectInstall();
    updater.tick(); // lights still on
    Mock::VerifyAndClearExpectations(&firmwareInstaller);

    const OtaStatus status = queryStatus();
    EXPECT_FALSE(status.waitingUpdate.waiting);
    EXPECT_EQ(LastInstallResult::Failed, status.lastInstall.result);
}

namespace waiting_cases
{
    struct ClearCase
    {
        bool automatic;        // tick() if true, else checkForUpdateNow()
        const char *available; // a version that is no update
        const char *name;
    };

    void PrintTo(const ClearCase &c, std::ostream *os)
    {
        *os << "{automatic=" << c.automatic << ", available=\"" << c.available << "\"}";
    }
}

using waiting_cases::ClearCase;

namespace
{
    class WaitingClearedTest : public WaitingUpdateTest, public WithParamInterface<ClearCase>
    {
    };
}

// W5 (FR-024): a later check, automatic or manual, that finds no update or
// invalid update information clears the waiting update without installing;
// switching the lights off then installs nothing.
TEST_P(WaitingClearedTest, ClearsWithoutInstalling)
{
    const ClearCase &c = GetParam();
    postponeUpdate();

    check(ReturnsVersion(c.available), c.automatic); // the installer must not be called
    lights.on = false;
    updater.tick();

    const OtaStatus status = queryStatus();
    EXPECT_FALSE(status.waitingUpdate.waiting);
    EXPECT_EQ(LastInstallResult::None, status.lastInstall.result);
}

INSTANTIATE_TEST_SUITE_P(
    Checks,
    WaitingClearedTest,
    Values(
        ClearCase{true, "1.2.3", "automatic_up_to_date"},
        ClearCase{true, "garbage", "automatic_invalid"},
        ClearCase{false, "1.2.3", "manual_up_to_date"},
        ClearCase{false, "garbage", "manual_invalid"}),
    RowName<ClearCase>);

// W6 (FR-024): a check that can't reach the server keeps the waiting update;
// switching the lights off still installs it.
TEST_F(WaitingUpdateTest, FailedCheckKeepsTheWaitingUpdate)
{
    postponeUpdate();
    check(FetchFails("connection failed"), true);

    OtaStatus status = queryStatus();
    EXPECT_TRUE(status.waitingUpdate.waiting);
    EXPECT_EQ("1.2.4", status.waitingUpdate.version);

    lights.on = false;
    expectInstall();
    updater.tick();
}

// W7 (FR-025, FR-015): a manual check that finds an update installs at once,
// with the lights on, and clears the waiting update; it doesn't move the
// automatic schedule.
TEST_F(WaitingUpdateTest, ManualCheckInstallsAtOnceWithLightsOn)
{
    const uint32_t postponedAtMs = postponeUpdate();

    clock.currentMs = postponedAtMs + 30;
    expectInstall();
    check(ReturnsVersion("1.2.4"), false);
    Mock::VerifyAndClearExpectations(&firmwareInstaller);

    const OtaStatus status = queryStatus();
    EXPECT_FALSE(status.waitingUpdate.waiting);
    EXPECT_EQ(LastInstallResult::Failed, status.lastInstall.result);

    expectNextAutomaticCheckAt(postponedAtMs + CHECK_INTERVAL_MS);
}

// W8 (FR-025): with the lights on and nothing waiting, a manual check that
// finds an update installs at once too.
TEST_F(WaitingUpdateTest, ManualCheckWithLightsOnAndNothingWaitingInstalls)
{
    lights.on = true;
    expectInstall();
    check(ReturnsVersion("1.2.4"), false);

    EXPECT_FALSE(queryStatus().waitingUpdate.waiting);
}

// ---- Real time of events (feature 002, US1 part B) --------------------------

namespace
{
    // The fixture's build time 2026-01-01T12:00:00 is the plausibility floor.
    constexpr int64_t BUILD_TIME = 1767268800;
    constexpr int64_t SOME_UTC = 1797182463; // 2026-12-13T17:21:03Z

    class EventTimeTest : public LastCheckTest
    {
    protected:
        // A failed install at clock 0 and a later failed check at 2 s, both
        // before any real time is known.
        void installThenCheck()
        {
            checkFindingUpdate(FirmwareUpdateResult::Failed);
            clock.currentMs = 2000;
            check(FetchFails());
        }
    };
}

// T1 (FR-010): without a real time, no event has one.
TEST_F(EventTimeTest, NoTimeWhileTheWallClockIsUnknown)
{
    installThenCheck();
    clock.currentMs = 10000;

    const OtaStatus status = queryStatus();
    EXPECT_FALSE(status.lastCheck.age.atKnown);
    EXPECT_FALSE(status.lastInstall.age.atKnown);
    EXPECT_EQ(8u, status.lastCheck.age.agoSeconds); // the ages still count
}

// T2 (FR-010): a time before the floor (the build time) is not plausible.
TEST_F(EventTimeTest, NoTimeBelowThePlausibilityFloor)
{
    installThenCheck();
    wallClock.known = true;
    wallClock.epochSeconds = BUILD_TIME - 1;

    EXPECT_FALSE(queryStatus().lastCheck.age.atKnown);

    wallClock.epochSeconds = BUILD_TIME + 3600;
    EXPECT_TRUE(queryStatus().lastCheck.age.atKnown);
}

// T3 (FR-008): once the time is known, each event's time is the real time now
// minus its age, also for events from before the time was known.
TEST_F(EventTimeTest, EventTimeIsNowMinusAge)
{
    installThenCheck(); // install at 0 s, check at 2 s
    clock.currentMs = 10000;
    wallClock.known = true;
    wallClock.epochSeconds = SOME_UTC;

    const OtaStatus status = queryStatus();
    EXPECT_TRUE(status.lastCheck.age.atKnown);
    EXPECT_EQ(SOME_UTC - 8, status.lastCheck.age.atEpochSeconds);
    EXPECT_TRUE(status.lastInstall.age.atKnown);
    EXPECT_EQ(SOME_UTC - 10, status.lastInstall.age.atEpochSeconds);
}

// T4: a record without an event has no time, even with a known real time.
TEST_F(EventTimeTest, NoTimeWithoutAnEvent)
{
    wallClock.known = true;
    wallClock.epochSeconds = SOME_UTC;

    const OtaStatus status = queryStatus();
    EXPECT_FALSE(status.lastCheck.age.atKnown);
    EXPECT_FALSE(status.lastInstall.age.atKnown);
}


// --- Spec 003 FR-016a, research R11: the install listener ---

namespace
{
    // The listener hears of each install attempt once, before the installer,
    // so the Home Assistant link can say "offline" first. StrictMock: a call
    // a test doesn't expect fails it.
    class InstallListenerTest : public OtaUpdaterTest
    {
    };
}

TEST_F(InstallListenerTest, AutomaticInstallTellsTheListenerFirst)
{
    {
        ::testing::InSequence sequence;
        EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.4"));
        EXPECT_CALL(installListener, installStarting());
        EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
            .WillOnce(InstallReturns(FirmwareUpdateResult::Succeeded));
    }

    updater.tick(); // the first tick checks at once; the lights are off
}

TEST_F(InstallListenerTest, ManualInstallTellsTheListenerFirst)
{
    {
        ::testing::InSequence sequence;
        EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.4"));
        EXPECT_CALL(installListener, installStarting());
        EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
            .WillOnce(InstallReturns(FirmwareUpdateResult::Succeeded));
    }

    updater.checkForUpdateNow();
}

TEST_F(InstallListenerTest, NotToldWithoutAnUpdate)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.3"));

    updater.checkForUpdateNow();
}

TEST_F(InstallListenerTest, NotToldWhenTheLookupFailsOrIsInvalid)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion())
        .WillOnce(FetchFails("connection failed"))
        .WillOnce(ReturnsVersion("not-a-version"));

    updater.checkForUpdateNow();
    updater.checkForUpdateNow();
}

TEST_F(InstallListenerTest, NotToldWhileAnUpdateWaitsForTheLightsToGoOff)
{
    lights.on = true;
    EXPECT_CALL(versionSource, fetchAvailableVersion()).WillOnce(ReturnsVersion("1.2.4"));
    updater.tick(); // the update waits
    Mock::VerifyAndClearExpectations(&installListener);

    lights.on = false;
    {
        ::testing::InSequence sequence;
        EXPECT_CALL(installListener, installStarting());
        EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
            .WillOnce(InstallReturns(FirmwareUpdateResult::Succeeded));
    }
    updater.tick();
}

TEST_F(InstallListenerTest, ToldAgainForALaterAttemptAfterAFailedOne)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion()).Times(2).WillRepeatedly(ReturnsVersion("1.2.4"));
    EXPECT_CALL(installListener, installStarting()).Times(2);
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
        .Times(2)
        .WillRepeatedly(InstallReturns(FirmwareUpdateResult::Failed, "File Not Found (404)"));

    updater.checkForUpdateNow();
    updater.checkForUpdateNow();
}
