#include <cstdint>
#include <ostream>
#include <string>

#include <gmock/gmock.h>

#include "BuildInfo.h"
#include "OtaUpdater.h"
#include "../mocks/MockOtaDependencies.h"

using ::testing::_;
using ::testing::Mock;
using ::testing::Return;
using ::testing::StrEq;
using ::testing::StrictMock;
using ::testing::TestParamInfo;
using ::testing::Values;
using ::testing::WithParamInterface;

// Row types of the parameterized tables. They live in a named namespace, not
// the anonymous one: GoogleTest stores the row in a class with external
// linkage, and GCC warns (-Wsubobject-linkage) if its type has internal linkage.
namespace ota_cases
{
    // ---- Version decision: does checkForUpdate() install? ------------------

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

    // ---- Status report: what getUpdateStatus() returns ---------------------

    struct StatusCase
    {
        bool fetchOk;
        const char *available; // version the source reports; unused if fetchOk is false
        bool querySucceeded;
        bool updateAvailable;
        const char *expectedAvailable;
        const char *name;
    };

    void PrintTo(const StatusCase &c, std::ostream *os)
    {
        *os << "{fetchOk=" << c.fetchOk << ", available=\"" << c.available
            << "\", querySucceeded=" << c.querySucceeded
            << ", updateAvailable=" << c.updateAvailable
            << ", expectedAvailable=\"" << c.expectedAvailable << "\"}";
    }

    // ---- Periodic check: is it due, counted from start (last check at 0)? --

    struct DueCase
    {
        uint32_t nowMs;
        bool due;
        const char *name;
    };

    void PrintTo(const DueCase &c, std::ostream *os)
    {
        *os << "{nowMs=" << c.nowMs << ", due=" << c.due << "}";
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
}

using ota_cases::DecisionCase;
using ota_cases::DueCase;
using ota_cases::ElapsedCase;
using ota_cases::StatusCase;

namespace
{
    const char *FIRMWARE_URL = "https://example.test/firmware.bin";
    constexpr uint32_t CHECK_INTERVAL_MS = 100;

    // Every test gets fresh doubles and a fresh updater. The StrictMocks turn
    // any call a test did not expect (for example an install) into a failure.
    class OtaUpdaterTest : public ::testing::Test
    {
    protected:
        BuildInfo buildInfo{"1.2.3", "a1b2c3", "2026-01-01T12:00:00"};
        StrictMock<MockVersionSource> versionSource;
        StrictMock<MockFirmwareInstaller> firmwareInstaller;
        FakeClock clock;

        OtaUpdater updater{
            buildInfo,
            FIRMWARE_URL,
            versionSource,
            firmwareInstaller,
            clock,
            CHECK_INTERVAL_MS};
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

    class UpdateStatusTest : public OtaUpdaterTest, public WithParamInterface<StatusCase>
    {
    };

    class PeriodicCheckDueTest : public OtaUpdaterTest, public WithParamInterface<DueCase>
    {
    };

    class ElapsedSinceLastCheckTest : public OtaUpdaterTest, public WithParamInterface<ElapsedCase>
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

// O1-O3: install only when the fetch succeeds and the version differs
// (the build info says "1.2.3"). If it installs, the firmware URL is passed
// down to the installer.
TEST_P(UpdateDecisionTest, InstallsOnlyForDifferentVersion)
{
    const DecisionCase &c = GetParam();

    if (c.fetchOk)
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion(c.available));
    }
    else
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(Return(false));
    }

    if (c.installs)
    {
        EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
            .WillOnce(Return(FirmwareUpdateResult::Succeeded));
    }
    else
    {
        EXPECT_CALL(firmwareInstaller, install(_)).Times(0);
    }

    updater.checkForUpdate();
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    UpdateDecisionTest,
    Values(
        DecisionCase{false, "", false, "fetch_fails_no_install"},       // O1
        DecisionCase{true, "1.2.3", false, "same_version_no_install"},  // O2
        DecisionCase{true, "1.2.4", true, "newer_version_installs"}),   // O3
    RowName<DecisionCase>);

// O4-O6: getUpdateStatus() reports all four fields and never installs, even
// when an update is available.
TEST_P(UpdateStatusTest, ReportsAllFieldsWithoutInstalling)
{
    const StatusCase &c = GetParam();

    if (c.fetchOk)
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion(c.available));
    }
    else
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(Return(false));
    }
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_EQ(c.querySucceeded, status.querySucceeded);
    EXPECT_EQ(c.updateAvailable, status.updateAvailable); // stays at its default if the query fails
    EXPECT_EQ("1.2.3", status.currentVersion);            // from the build info
    EXPECT_EQ(c.expectedAvailable, status.availableVersion); // not touched by a failed query
}

INSTANTIATE_TEST_SUITE_P(
    Versions,
    UpdateStatusTest,
    Values(
        StatusCase{false, "", false, false, "", "fetch_fails"},          // O4
        StatusCase{true, "1.2.3", true, false, "1.2.3", "same_version"}, // O5
        StatusCase{true, "1.2.4", true, true, "1.2.4", "newer_version"}), // O6
    RowName<StatusCase>);

// O7-O9: the periodic check is due only once *more than* the interval has
// elapsed (strict '>'). When it runs, the versions match, so it fetches but
// does not install.
TEST_P(PeriodicCheckDueTest, RunsOnlyAfterInterval)
{
    const DueCase &c = GetParam();
    clock.currentMs = c.nowMs;

    if (c.due)
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    }
    else
    {
        // No action attached: Times(0) plus an action would print a
        // "Too many actions" warning (research.md R5).
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).Times(0);
    }
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdateIfDue();
}

INSTANTIATE_TEST_SUITE_P(
    Interval,
    PeriodicCheckDueTest,
    Values(
        DueCase{0, false, "at_0ms_not_due"},
        DueCase{1, false, "at_1ms_not_due"},
        DueCase{99, false, "at_99ms_not_due"},   // O7
        DueCase{100, false, "at_100ms_not_due"}, // O8: exactly the interval
        DueCase{101, true, "at_101ms_due"},      // O9
        DueCase{UINT32_MAX, true, "at_uint32_max_due"}),
    RowName<DueCase>);

// New in PR 2 (boundaries of O11 and O13): the elapsed time since the last
// periodic check decides, computed with unsigned wrap-around, so a check
// shortly before the uint32_t timer wraps is followed by the next one exactly
// one interval later, not earlier and not never.
TEST_P(ElapsedSinceLastCheckTest, RunsOnlyAfterIntervalSinceLastCheck)
{
    const ElapsedCase &c = GetParam();

    // Establish the last periodic check (due: more than 100 ms after 0).
    clock.currentMs = c.lastCheckMs;
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateIfDue();
    Mock::VerifyAndClearExpectations(&versionSource);

    clock.currentMs = c.nowMs;
    if (c.due)
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    }
    else
    {
        EXPECT_CALL(versionSource, fetchAvailableVersion(_)).Times(0);
    }
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdateIfDue();
}

INSTANTIATE_TEST_SUITE_P(
    Interval,
    ElapsedSinceLastCheckTest,
    Values(
        ElapsedCase{101, 201, false, "last_101_now_201_not_due"},
        ElapsedCase{101, 202, true, "last_101_now_202_due"},
        // Last check 10 ms before the wrap; elapsed = (now - last) mod 2^32.
        ElapsedCase{UINT32_MAX - 10u, UINT32_MAX - 5u, false, "rollover_elapsed_5_not_due"},
        ElapsedCase{UINT32_MAX - 10u, 89, false, "rollover_elapsed_100_not_due"},
        ElapsedCase{UINT32_MAX - 10u, 90, true, "rollover_elapsed_101_due"}),
    RowName<ElapsedCase>);

// O10
TEST_F(OtaUpdaterTest, ManualCheckBypassesInterval)
{
    clock.currentMs = 99;

    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdateNow();
}

// O11
TEST_F(OtaUpdaterTest, PeriodicCheckPreservesRolloverSafeElapsedTime)
{
    const uint32_t timeNearRollover = UINT32_MAX - 10u;

    // The first check happens shortly before the uint32_t timer wraps around.
    // now - _lastCheckMs (still 0) is far beyond the interval: fetch.
    clock.currentMs = timeNearRollover;
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateIfDue();
    Mock::VerifyAndClearExpectations(&versionSource);

    // The clock has wrapped. Only 31 ms have elapsed since timeNearRollover,
    // although _lastCheckMs is a huge number: no check yet. With no
    // expectation set, the StrictMock fails on any fetch.
    clock.currentMs = 20;
    updater.checkForUpdateIfDue();
    Mock::VerifyAndClearExpectations(&versionSource);

    // 100 ms after the wrap, (100 - (UINT32_MAX - 10)) mod 2^32 = 111 ms have
    // elapsed, which exceeds the interval: the second check runs.
    clock.currentMs = 100;
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateIfDue();
}

// O12: whatever the installer reports, the update decision was already made:
// an update is available, so it fetches once and installs once, passing the
// firmware URL down.
TEST_P(InstallerResultTest, IsNotConfusedWithVersionDecision)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.4"));
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL))).WillOnce(Return(GetParam()));

    updater.checkForUpdate();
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
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateIfDue();
    Mock::VerifyAndClearExpectations(&versionSource);

    // A manual check fetches immediately, but must not update the periodic
    // check timestamp.
    clock.currentMs = 150;
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateNow();
    Mock::VerifyAndClearExpectations(&versionSource);

    // Exactly 100 ms after the periodic check at 101 ms: not due (strict '>').
    // With no expectation set, the StrictMock fails on any fetch. (The Unity
    // original set the clock here but never called checkForUpdateIfDue().)
    clock.currentMs = 201;
    updater.checkForUpdateIfDue();
    Mock::VerifyAndClearExpectations(&versionSource);

    // 101 ms after the periodic check at 101 ms: the next periodic check runs.
    clock.currentMs = 202;
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateIfDue();
}
