#include <cstdint>

#include <gmock/gmock.h>

#include "BuildInfo.h"
#include "OtaUpdater.h"
#include "../mocks/MockOtaDependencies.h"

using ::testing::_;
using ::testing::Mock;
using ::testing::Return;
using ::testing::StrEq;
using ::testing::StrictMock;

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
}

// O0
TEST_F(OtaUpdaterTest, CurrentVersionComesFromBuildInfo)
{
    EXPECT_STREQ("1.2.3", updater.getCurrentFirmwareVersion());
}

// O1
TEST_F(OtaUpdaterTest, CheckForUpdateDoesNotInstallIfVersionFetchFails)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(Return(false));
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdate();
}

// O2
TEST_F(OtaUpdaterTest, CheckForUpdateDoesNotInstallIfVersionsMatch)
{
    // available version matches the updater's build info
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdate();
}

// O3
TEST_F(OtaUpdaterTest, CheckForUpdateTriggersInstallIfVersionMismatch)
{
    // available version does NOT match the build info: install is triggered,
    // and the firmware URL is passed down to the installer
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.4"));
    EXPECT_CALL(firmwareInstaller, install(StrEq(FIRMWARE_URL)))
        .WillOnce(Return(FirmwareUpdateResult::Succeeded));

    updater.checkForUpdate();
}

// O4: what getUpdateStatus() reports if retrieving the remote version fails
TEST_F(OtaUpdaterTest, UpdateStatusReportsFetchFailure)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(Return(false));

    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_FALSE(status.querySucceeded);
    EXPECT_FALSE(status.updateAvailable);          // still at its default
    EXPECT_EQ("1.2.3", status.currentVersion);     // from the build info
    EXPECT_TRUE(status.availableVersion.empty());  // not touched by a failed query
}

// O5
TEST_F(OtaUpdaterTest, UpdateStatusReportsMatchingVersion)
{
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_TRUE(status.querySucceeded);
    EXPECT_FALSE(status.updateAvailable);
    EXPECT_EQ("1.2.3", status.currentVersion);
    EXPECT_EQ("1.2.3", status.availableVersion);
}

// O6
TEST_F(OtaUpdaterTest, UpdateStatusReportsAvailableUpdate)
{
    // Requesting the status only reports an update; it never installs one.
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.4"));
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    const OtaStatus status = updater.getUpdateStatus();

    EXPECT_TRUE(status.querySucceeded);
    EXPECT_TRUE(status.updateAvailable);
    EXPECT_EQ("1.2.3", status.currentVersion);
    EXPECT_EQ("1.2.4", status.availableVersion);
}

// O7
TEST_F(OtaUpdaterTest, PeriodicCheckDoesNotRunBeforeInterval)
{
    clock.currentMs = 99; // elapsed time below the 100 ms interval

    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).Times(0);
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdateIfDue();
}

// O8
TEST_F(OtaUpdaterTest, PeriodicCheckDoesNotRunAtExactInterval)
{
    clock.currentMs = 100; // strict '>': exactly the interval is not due yet

    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).Times(0);
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdateIfDue();
}

// O9
TEST_F(OtaUpdaterTest, PeriodicCheckRunsAfterInterval)
{
    clock.currentMs = 101; // elapsed time exceeds the interval

    // versions match, so the check fetches but does not install
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    EXPECT_CALL(firmwareInstaller, install(_)).Times(0);

    updater.checkForUpdateIfDue();
}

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

// O12: the installer's result does not change the version decision
TEST_F(OtaUpdaterTest, InstallerResultIsNotConfusedWithVersionDecision)
{
    const FirmwareUpdateResult results[] = {
        FirmwareUpdateResult::Failed,
        FirmwareUpdateResult::NoUpdate,
        FirmwareUpdateResult::Succeeded};

    for (const FirmwareUpdateResult result : results)
    {
        // One set of fresh doubles per iteration (the fixture's members stay
        // unused here). PR 2 turns this loop into a parameterized test.
        StrictMock<MockVersionSource> localVersionSource;
        StrictMock<MockFirmwareInstaller> localInstaller;
        FakeClock localClock;
        OtaUpdater localUpdater{
            buildInfo,
            FIRMWARE_URL,
            localVersionSource,
            localInstaller,
            localClock,
            CHECK_INTERVAL_MS};

        // an update is available in principle
        EXPECT_CALL(localVersionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.4"));
        // the firmware URL is passed down to the installer in every case
        EXPECT_CALL(localInstaller, install(StrEq(FIRMWARE_URL))).WillOnce(Return(result));

        localUpdater.checkForUpdate();
    }
}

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
    // Kept one to one with the original, which asserted here without calling
    // checkForUpdateIfDue(); PR 2 adds the call.
    clock.currentMs = 201;
    Mock::VerifyAndClearExpectations(&versionSource);

    // 101 ms after the periodic check at 101 ms: the next periodic check runs.
    clock.currentMs = 202;
    EXPECT_CALL(versionSource, fetchAvailableVersion(_)).WillOnce(ReturnsVersion("1.2.3"));
    updater.checkForUpdateIfDue();
}
