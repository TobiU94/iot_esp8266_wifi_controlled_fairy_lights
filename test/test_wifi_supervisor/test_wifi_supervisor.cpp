#include <cstdint>
#include <ostream>

#include <gmock/gmock.h>

#include "WifiSupervisor.h"
#include "../mocks/MockWifiDependencies.h"

using ::testing::Mock;
using ::testing::Return;
using ::testing::StrictMock;

// Print the enums by name in failure messages. They live in the global
// namespace, next to the enums, so GoogleTest finds them.
void PrintTo(WifiPhase phase, std::ostream *os)
{
    static const char *const names[] = {"FirstAttempt", "SetupWindow", "SetupOnly",
                                        "Searching", "Joined", "Lost"};
    *os << names[static_cast<int>(phase)];
}

void PrintTo(WifiEventType type, std::ostream *os)
{
    static const char *const names[] = {"None", "Joined", "Lost", "Rejoined",
                                        "SetupOpened", "SetupClosed", "NewNetworkFailed",
                                        "SelfRestart"};
    *os << names[static_cast<int>(type)];
}

void PrintTo(SetupCloseReason reason, std::ostream *os)
{
    static const char *const names[] = {"None", "TimedOut", "SavedNetworkBack", "NewNetworkJoined"};
    *os << names[static_cast<int>(reason)];
}

namespace
{
    // Short, distinct times, so a test can tell them apart.
    constexpr uint32_t FIRST_ATTEMPT_MS = 3000;
    constexpr uint32_t RETRY_MS = 1000;
    constexpr uint32_t WINDOW_MS = 10000;
    constexpr uint32_t RESTART_MS = 60000;
    constexpr uint32_t HOUR_MS = 3600UL * 1000UL;

    class WifiSupervisorTest : public ::testing::Test
    {
    protected:
        StrictMock<MockWifiStation> station;
        StrictMock<MockSetupPortal> portal;
        StrictMock<MockRestartControl> restart;
        FakeLightState lights;
        FakeClock clock;
        WifiSupervisor supervisor{station, portal, restart, lights, clock,
                                  WifiTimes{FIRST_ATTEMPT_MS, RETRY_MS, WINDOW_MS, RESTART_MS}};

        // State the read-only calls report. Tests change it directly.
        bool savedNetwork = true;
        bool joined = false;
        bool client = false;
        bool selfRestarted = false; // this boot follows a self-restart
        int tryJoinCalls = 0;

        void SetUp() override
        {
            allowReads();
        }

        // Reads are pure (contracts/core-boundaries.md), so any number of them
        // is fine; the calls that act (tryJoin, open, close, process) are
        // expected per test.
        void allowReads()
        {
            EXPECT_CALL(station, hasSavedNetwork()).WillRepeatedly([this] { return savedNetwork; });
            EXPECT_CALL(station, isJoined()).WillRepeatedly([this] { return joined; });
            EXPECT_CALL(portal, hasClient()).WillRepeatedly([this] { return client; });
            EXPECT_CALL(portal, isOpen()).Times(0);
            EXPECT_CALL(restart, startedBySelfRestart()).WillRepeatedly([this] { return selfRestarted; });
            EXPECT_CALL(restart, restartForWifi()).Times(0);
        }

        // Accept any number of tryJoin() calls and count them.
        void countTryJoins()
        {
            EXPECT_CALL(station, tryJoin()).WillRepeatedly([this] { ++tryJoinCalls; });
        }

        // Ends the expectations set so far and starts a fresh set.
        void verifyAndReset()
        {
            Mock::VerifyAndClearExpectations(&station);
            Mock::VerifyAndClearExpectations(&portal);
            Mock::VerifyAndClearExpectations(&restart);
            tryJoinCalls = 0;
            allowReads();
        }

        WifiEvent tickAt(uint32_t msSinceStart)
        {
            clock.currentMs = _startMs + msSinceStart;
            return supervisor.tick();
        }

        void beginAt(uint32_t startMs)
        {
            _startMs = startMs;
            clock.currentMs = startMs;
            supervisor.begin();
        }

        // Saved network that doesn't answer: first attempt, setup window
        // opened and timed out. Returns with the phase Searching at
        // FIRST_ATTEMPT_MS + WINDOW_MS, and fresh expectations.
        void reachSearching(uint32_t startMs = 0)
        {
            EXPECT_CALL(station, tryJoin()).Times(2); // at begin(), at the close
            EXPECT_CALL(portal, open()).Times(1);
            EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
            EXPECT_CALL(portal, close()).Times(1);
            beginAt(startMs);
            tickAt(FIRST_ATTEMPT_MS);
            tickAt(FIRST_ATTEMPT_MS + WINDOW_MS);
            ASSERT_EQ(supervisor.record().phase, WifiPhase::Searching);
            verifyAndReset();
        }

        // Saved network that answers at once: Joined at 1 s, fresh expectations.
        void reachJoined()
        {
            EXPECT_CALL(station, tryJoin()).Times(1);
            beginAt(0);
            joined = true;
            ASSERT_EQ(tickAt(1000).type, WifiEventType::Joined);
            verifyAndReset();
        }

    private:
        uint32_t _startMs = 0;
    };

    TEST_F(WifiSupervisorTest, ConstructsWithoutTouchingItsDependencies)
    {
        EXPECT_FALSE(supervisor.joinedOnce());
    }

    // ---- US1: start and first attempt (T012) ---------------------------

    TEST_F(WifiSupervisorTest, BeginWithSavedNetworkTriesToJoinOnce)
    {
        EXPECT_CALL(station, tryJoin()).Times(1);
        beginAt(0);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::FirstAttempt);
        EXPECT_FALSE(supervisor.joinedOnce());
    }

    TEST_F(WifiSupervisorTest, JoinDuringFirstAttemptNeverOpensSetupNetwork)
    {
        EXPECT_CALL(station, tryJoin()).Times(1);
        beginAt(0);
        EXPECT_EQ(tickAt(1000).type, WifiEventType::None);
        joined = true;
        EXPECT_EQ(tickAt(2000).type, WifiEventType::Joined);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Joined);
        EXPECT_TRUE(supervisor.joinedOnce());
        for (uint32_t t = 3000; t <= FIRST_ATTEMPT_MS + 2 * WINDOW_MS; t += 500)
        {
            EXPECT_EQ(tickAt(t).type, WifiEventType::None);
        }
    }

    TEST_F(WifiSupervisorTest, FirstAttemptLastsExactlyFirstAttemptMs)
    {
        EXPECT_CALL(station, tryJoin()).Times(1);
        beginAt(0);
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS - 1).type, WifiEventType::None);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::FirstAttempt);

        EXPECT_CALL(portal, open()).Times(1);
        tickAt(FIRST_ATTEMPT_MS);
        EXPECT_NE(supervisor.record().phase, WifiPhase::FirstAttempt);
    }

    // ---- US1: retries (T013) -------------------------------------------

    TEST_F(WifiSupervisorTest, SearchingKicksOncePerRetryInterval)
    {
        reachSearching();
        countTryJoins();
        const uint32_t from = FIRST_ATTEMPT_MS + WINDOW_MS;
        for (uint32_t t = from + 100; t <= from + 10 * RETRY_MS; t += 100)
        {
            EXPECT_EQ(tickAt(t).type, WifiEventType::None);
        }
        EXPECT_EQ(tryJoinCalls, 10);
    }

    TEST_F(WifiSupervisorTest, SearchingKicksOncePerRetryIntervalAcrossMillisWrap)
    {
        reachSearching(0xFFFFFFFFUL - 15000UL); // millis() wraps 2 s into Searching
        countTryJoins();
        const uint32_t from = FIRST_ATTEMPT_MS + WINDOW_MS;
        for (uint32_t t = from + 100; t <= from + 10 * RETRY_MS; t += 100)
        {
            tickAt(t);
        }
        EXPECT_EQ(tryJoinCalls, 10);
    }

    TEST_F(WifiSupervisorTest, SearchingHasNoUpperLimit)
    {
        lights.on = true; // keeps the self-restart rule out of this test
        reachSearching();
        countTryJoins();
        const uint32_t from = FIRST_ATTEMPT_MS + WINDOW_MS;
        uint32_t t = from;
        while (t < from + 48 * HOUR_MS)
        {
            t += RETRY_MS;
            tickAt(t);
        }
        const int before = tryJoinCalls;
        for (int i = 0; i < 10; ++i)
        {
            t += RETRY_MS;
            tickAt(t);
        }
        EXPECT_EQ(tryJoinCalls - before, 10);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Searching);
    }

    TEST_F(WifiSupervisorTest, JoinWhileSearchingStopsTheKicks)
    {
        reachSearching();
        const uint32_t from = FIRST_ATTEMPT_MS + WINDOW_MS;
        joined = true;
        EXPECT_EQ(tickAt(from + 100).type, WifiEventType::Joined);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Joined);
        EXPECT_TRUE(supervisor.joinedOnce());
        for (uint32_t t = from + 200; t <= from + 10 * RETRY_MS; t += 100)
        {
            EXPECT_EQ(tickAt(t).type, WifiEventType::None);
        }
    }

    // ---- US1: the record after the first join (T014) -------------------

    TEST_F(WifiSupervisorTest, RecordsWhenTheFirstJoinHappened)
    {
        reachSearching();
        joined = true;
        tickAt(42000);
        const ConnectionRecord r = supervisor.record();
        EXPECT_TRUE(r.hasFirstJoin);
        EXPECT_EQ(r.firstJoinAfterSeconds, 42u);
        EXPECT_EQ(r.losses, 0u);
        EXPECT_FALSE(r.hasLastLoss);
        EXPECT_FALSE(r.hasOfflineFor);
        EXPECT_FALSE(r.startedBySelfRestart);
    }

    TEST_F(WifiSupervisorTest, RecordBeforeTheFirstJoinHasNoJoinTimes)
    {
        EXPECT_CALL(station, tryJoin()).Times(1);
        beginAt(0);
        tickAt(1000);
        const ConnectionRecord r = supervisor.record();
        EXPECT_FALSE(r.hasFirstJoin);
        EXPECT_FALSE(r.hasJoinedFor);
        EXPECT_FALSE(r.hasOfflineFor);
        EXPECT_FALSE(r.hasLastLoss);
        EXPECT_EQ(r.losses, 0u);
    }

    TEST_F(WifiSupervisorTest, JoinedForGrowsPast49Days)
    {
        reachJoined(); // joined at 1 s
        constexpr uint64_t DAY_MS = 24ULL * HOUR_MS;
        uint64_t elapsed = 1000; // since begin()
        for (int day = 0; day < 60; ++day)
        {
            elapsed += DAY_MS;
            tickAt(static_cast<uint32_t>(elapsed)); // wraps after 49.7 days
        }
        const ConnectionRecord r = supervisor.record();
        EXPECT_TRUE(r.hasJoinedFor);
        EXPECT_EQ(r.joinedForSeconds, 60ULL * 24 * 3600);
    }

    TEST_F(WifiSupervisorTest, JoinedForFollowsTheClockBetweenTicks)
    {
        reachJoined(); // joined at 1 s
        clock.currentMs = 31000;
        EXPECT_EQ(supervisor.record().joinedForSeconds, 30u);
    }

    TEST_F(WifiSupervisorTest, ReadingTheRecordChangesNothing)
    {
        reachJoined();
        tickAt(5000);
        const ConnectionRecord a = supervisor.record();
        const ConnectionRecord b = supervisor.record();
        EXPECT_EQ(a.phase, b.phase);
        EXPECT_EQ(a.firstJoinAfterSeconds, b.firstJoinAfterSeconds);
        EXPECT_EQ(a.joinedForSeconds, b.joinedForSeconds);
        EXPECT_EQ(a.losses, b.losses);
        EXPECT_EQ(tickAt(6000).type, WifiEventType::None);
    }

    // ---- US1: invariant (T015) -----------------------------------------

    // Once the lamp has joined in this boot, the setup network never opens
    // again (research R5: port 80 belongs to the lamp's web server from then
    // on). The StrictMock fails on any open().
    TEST_F(WifiSupervisorTest, NeverOpensSetupNetworkAfterTheFirstJoin)
    {
        lights.on = true; // keeps the self-restart rule out of this test
        reachJoined();
        countTryJoins();
        uint32_t t = 1000;
        for (int round = 0; round < 3; ++round)
        {
            joined = false;
            for (int s = 0; s < 3600; ++s) // an hour offline, a tick per second
            {
                t += 1000;
                tickAt(t);
            }
            joined = true;
            t += 1000;
            tickAt(t);
        }
        EXPECT_TRUE(supervisor.joinedOnce());
    }

    // ---- US2: no saved network (T017) ----------------------------------

    TEST_F(WifiSupervisorTest, NoSavedNetworkOpensSetupNetworkAtOnceAndNeverJoins)
    {
        savedNetwork = false;
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(station, tryJoin()).Times(0);
        beginAt(0);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupOnly);
        EXPECT_EQ(tickAt(10).type, WifiEventType::SetupOpened);
    }

    TEST_F(WifiSupervisorTest, SetupOnlyStaysOpenWithoutLimit)
    {
        savedNetwork = false;
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, close()).Times(0);
        EXPECT_CALL(station, tryJoin()).Times(0);
        int processCalls = 0;
        EXPECT_CALL(portal, process()).WillRepeatedly([&processCalls] {
            ++processCalls;
            return PortalResult::Idle;
        });
        beginAt(0);
        tickAt(10); // SetupOpened
        int ticks = 0;
        for (uint32_t t = 60000; t <= 24 * HOUR_MS; t += 60000)
        {
            EXPECT_EQ(tickAt(t).type, WifiEventType::None);
            ++ticks;
        }
        EXPECT_EQ(processCalls, ticks);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupOnly);
    }

    TEST_F(WifiSupervisorTest, SetupOnlyNewNetworkJoinedClosesThenReportsJoined)
    {
        savedNetwork = false;
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillOnce([this] {
            savedNetwork = true; // contract: saved and joined
            joined = true;
            return PortalResult::NewNetworkJoined;
        });
        EXPECT_CALL(portal, close()).Times(1);
        beginAt(0);
        tickAt(10); // SetupOpened

        const WifiEvent closed = tickAt(20000);
        EXPECT_EQ(closed.type, WifiEventType::SetupClosed);
        EXPECT_EQ(closed.closeReason, SetupCloseReason::NewNetworkJoined);
        EXPECT_EQ(tickAt(20010).type, WifiEventType::Joined);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Joined);
        EXPECT_TRUE(supervisor.joinedOnce());
        EXPECT_EQ(supervisor.record().firstJoinAfterSeconds, 20u);
        EXPECT_EQ(tickAt(20020).type, WifiEventType::None);
    }

    TEST_F(WifiSupervisorTest, SetupOnlyNewNetworkFailedKeepsItOpen)
    {
        savedNetwork = false;
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, close()).Times(0);
        EXPECT_CALL(portal, process())
            .WillOnce(Return(PortalResult::NewNetworkFailed))
            .WillRepeatedly(Return(PortalResult::Idle));
        beginAt(0);
        tickAt(10); // SetupOpened
        EXPECT_EQ(tickAt(20000).type, WifiEventType::NewNetworkFailed);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupOnly);
        EXPECT_EQ(tickAt(HOUR_MS).type, WifiEventType::None);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupOnly);
    }

    // ---- US2: the setup window (T018) ----------------------------------

    TEST_F(WifiSupervisorTest, FirstAttemptFailureOpensTheSetupWindow)
    {
        EXPECT_CALL(station, tryJoin()).Times(1);
        EXPECT_CALL(portal, open()).Times(1);
        beginAt(0);
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS).type, WifiEventType::SetupOpened);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupWindow);
    }

    TEST_F(WifiSupervisorTest, SetupWindowServesThePagesOnEveryTick)
    {
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).Times(5).WillRepeatedly(Return(PortalResult::Idle));
        countTryJoins();
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);
        for (uint32_t i = 1; i <= 5; ++i)
        {
            tickAt(FIRST_ATTEMPT_MS + i * 10);
        }
    }

    TEST_F(WifiSupervisorTest, SetupWindowClosesExactlyAtPortalWindowMs)
    {
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        countTryJoins();
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS + WINDOW_MS - 1).type, WifiEventType::None);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupWindow);

        EXPECT_CALL(portal, close()).Times(1);
        const WifiEvent closed = tickAt(FIRST_ATTEMPT_MS + WINDOW_MS);
        EXPECT_EQ(closed.type, WifiEventType::SetupClosed);
        EXPECT_EQ(closed.closeReason, SetupCloseReason::TimedOut);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Searching);
    }

    TEST_F(WifiSupervisorTest, SetupWindowNeverOpensTwicePerBoot)
    {
        lights.on = true; // keeps the self-restart rule out of this test
        reachSearching(); // the StrictMock now fails on any open()
        countTryJoins();
        const uint32_t from = FIRST_ATTEMPT_MS + WINDOW_MS;
        for (uint32_t t = from; t <= from + 10 * WINDOW_MS; t += 100)
        {
            tickAt(t);
        }
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Searching);
    }

    TEST_F(WifiSupervisorTest, SetupWindowKicksTheSavedNetworkEveryRetryInterval)
    {
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        EXPECT_CALL(station, tryJoin()).Times(1); // at begin()
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);
        Mock::VerifyAndClearExpectations(&station);
        allowReads();
        countTryJoins();
        for (uint32_t t = FIRST_ATTEMPT_MS + 100; t < FIRST_ATTEMPT_MS + WINDOW_MS; t += 100)
        {
            tickAt(t);
        }
        EXPECT_EQ(tryJoinCalls, static_cast<int>(WINDOW_MS / RETRY_MS) - 1);
    }

    // ---- US2: the saved network during the window (T019) ---------------

    TEST_F(WifiSupervisorTest, SavedNetworkBackClosesTheSetupWindowThenReportsJoined)
    {
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        countTryJoins();
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);

        EXPECT_CALL(portal, close()).Times(1);
        joined = true;
        const WifiEvent closed = tickAt(FIRST_ATTEMPT_MS + 4000);
        EXPECT_EQ(closed.type, WifiEventType::SetupClosed);
        EXPECT_EQ(closed.closeReason, SetupCloseReason::SavedNetworkBack);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Joined);
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS + 4010).type, WifiEventType::Joined);
        EXPECT_TRUE(supervisor.joinedOnce());
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS + 4020).type, WifiEventType::None);
    }

    // A device on the setup network pauses the kicks (research R3) but never
    // extends the window (FR-008).
    TEST_F(WifiSupervisorTest, ConnectedDevicePausesKicksButNotTheClose)
    {
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        EXPECT_CALL(station, tryJoin()).Times(1); // at begin()
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);
        Mock::VerifyAndClearExpectations(&station);
        allowReads();
        client = true;
        EXPECT_CALL(station, tryJoin()).Times(0);
        for (uint32_t t = FIRST_ATTEMPT_MS + 100; t < FIRST_ATTEMPT_MS + WINDOW_MS; t += 100)
        {
            tickAt(t);
        }
        Mock::VerifyAndClearExpectations(&station);
        allowReads();

        EXPECT_CALL(station, tryJoin()).Times(1); // the join started at the close
        EXPECT_CALL(portal, close()).Times(1);
        const WifiEvent closed = tickAt(FIRST_ATTEMPT_MS + WINDOW_MS);
        EXPECT_EQ(closed.type, WifiEventType::SetupClosed);
        EXPECT_EQ(closed.closeReason, SetupCloseReason::TimedOut);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Searching);
    }

    TEST_F(WifiSupervisorTest, ConnectedDeviceDoesNotStopTheSavedNetworkJoin)
    {
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        countTryJoins();
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);
        client = true;
        joined = true;
        EXPECT_CALL(portal, close()).Times(1);
        const WifiEvent closed = tickAt(FIRST_ATTEMPT_MS + 500);
        EXPECT_EQ(closed.closeReason, SetupCloseReason::SavedNetworkBack);
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS + 510).type, WifiEventType::Joined);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Joined);
    }

    // ---- US2: submitted details (T020) ---------------------------------

    TEST_F(WifiSupervisorTest, SetupWindowNewNetworkJoinedClosesThenReportsJoined)
    {
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process())
            .WillOnce(Return(PortalResult::Idle))
            .WillOnce([this] {
                joined = true; // contract: saved and joined
                return PortalResult::NewNetworkJoined;
            });
        countTryJoins();
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);
        tickAt(FIRST_ATTEMPT_MS + 100);

        EXPECT_CALL(portal, close()).Times(1);
        const WifiEvent closed = tickAt(FIRST_ATTEMPT_MS + 200);
        EXPECT_EQ(closed.type, WifiEventType::SetupClosed);
        EXPECT_EQ(closed.closeReason, SetupCloseReason::NewNetworkJoined);
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS + 300).type, WifiEventType::Joined);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Joined);
    }

    TEST_F(WifiSupervisorTest, SetupWindowNewNetworkFailedRestartsTheWindow)
    {
        EXPECT_CALL(portal, open()).Times(1); // never reopened
        const uint32_t failedAt = FIRST_ATTEMPT_MS + 8000;
        EXPECT_CALL(portal, process())
            .WillRepeatedly(Return(PortalResult::Idle));
        countTryJoins();
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);
        tickAt(failedAt - 100);

        EXPECT_CALL(portal, process())
            .WillOnce(Return(PortalResult::NewNetworkFailed))
            .WillRepeatedly(Return(PortalResult::Idle));
        EXPECT_EQ(tickAt(failedAt).type, WifiEventType::NewNetworkFailed);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupWindow);

        EXPECT_CALL(portal, close()).Times(0);
        EXPECT_EQ(tickAt(FIRST_ATTEMPT_MS + WINDOW_MS).type, WifiEventType::None);
        EXPECT_EQ(tickAt(failedAt + WINDOW_MS - 1).type, WifiEventType::None);
        Mock::VerifyAndClearExpectations(&portal);
        allowReads();

        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        EXPECT_CALL(portal, close()).Times(1);
        const WifiEvent closed = tickAt(failedAt + WINDOW_MS);
        EXPECT_EQ(closed.type, WifiEventType::SetupClosed);
        EXPECT_EQ(closed.closeReason, SetupCloseReason::TimedOut);
    }

    // Trying submitted details blocks process() for up to about 22 s (on the
    // lamp: about 11 s). The new window counts from the failure, when
    // process() returns, not from when it started (found on the lamp).
    TEST_F(WifiSupervisorTest, NewNetworkFailedWindowCountsFromTheEndOfTheAttempt)
    {
        constexpr uint32_t ATTEMPT_MS = 11000;
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        countTryJoins();
        beginAt(0);
        tickAt(FIRST_ATTEMPT_MS);

        const uint32_t savedAt = FIRST_ATTEMPT_MS + 2000;
        EXPECT_CALL(portal, process())
            .WillOnce([this] {
                clock.currentMs += ATTEMPT_MS; // the lamp tries the details
                return PortalResult::NewNetworkFailed;
            })
            .WillRepeatedly(Return(PortalResult::Idle));
        EXPECT_EQ(tickAt(savedAt).type, WifiEventType::NewNetworkFailed);
        const uint32_t failedAt = savedAt + ATTEMPT_MS;

        EXPECT_CALL(portal, close()).Times(0);
        EXPECT_EQ(tickAt(failedAt + WINDOW_MS - 1).type, WifiEventType::None);
        Mock::VerifyAndClearExpectations(&portal);
        allowReads();

        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        EXPECT_CALL(portal, close()).Times(1);
        EXPECT_EQ(tickAt(failedAt + WINDOW_MS).type, WifiEventType::SetupClosed);
    }

    TEST_F(WifiSupervisorTest, NewNetworkJoinedRecordsTheJoinAfterTheAttempt)
    {
        savedNetwork = false;
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillOnce([this] {
            clock.currentMs += 11000; // the lamp tries the details
            savedNetwork = true;
            joined = true;
            return PortalResult::NewNetworkJoined;
        });
        EXPECT_CALL(portal, close()).Times(1);
        beginAt(0);
        tickAt(10); // SetupOpened
        tickAt(20000); // saved at 20 s, joined at 31 s
        EXPECT_EQ(supervisor.record().firstJoinAfterSeconds, 31u);
    }

    // ---- US3: loss and rejoin (T022) -----------------------------------

    TEST_F(WifiSupervisorTest, LossIsReportedAndCounted)
    {
        reachJoined(); // joined at 1 s
        countTryJoins();
        joined = false;
        EXPECT_EQ(tickAt(10000).type, WifiEventType::Lost);
        ConnectionRecord r = supervisor.record();
        EXPECT_EQ(r.phase, WifiPhase::Lost);
        EXPECT_EQ(r.losses, 1u);
        EXPECT_FALSE(r.hasJoinedFor);
        EXPECT_TRUE(r.hasOfflineFor);
        EXPECT_EQ(r.offlineForSeconds, 0u);
        EXPECT_FALSE(r.hasLastLoss);

        tickAt(55000);
        r = supervisor.record();
        EXPECT_EQ(r.offlineForSeconds, 45u);
    }

    TEST_F(WifiSupervisorTest, LostKicksOncePerRetryIntervalAndNeverOpensSetupNetwork)
    {
        reachJoined();
        joined = false;
        tickAt(10000); // Lost
        countTryJoins(); // the StrictMock fails on any open()
        for (uint32_t t = 10100; t <= 10000 + 20 * RETRY_MS; t += 100)
        {
            EXPECT_EQ(tickAt(t).type, WifiEventType::None);
        }
        EXPECT_EQ(tryJoinCalls, 20);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Lost);
    }

    TEST_F(WifiSupervisorTest, RejoinReportsTheOutageAndRestartsJoinedFor)
    {
        lights.on = true; // keeps the self-restart rule out of this test
        reachJoined();
        countTryJoins();
        joined = false;
        tickAt(10000); // Lost
        tickAt(300000);
        joined = true;
        const WifiEvent rejoined = tickAt(610000);
        EXPECT_EQ(rejoined.type, WifiEventType::Rejoined);
        EXPECT_EQ(rejoined.outageSeconds, 600u);

        const ConnectionRecord r = supervisor.record();
        EXPECT_EQ(r.phase, WifiPhase::Joined);
        EXPECT_TRUE(r.hasLastLoss);
        EXPECT_EQ(r.lastLossSeconds, 600u);
        EXPECT_TRUE(r.hasJoinedFor);
        EXPECT_EQ(r.joinedForSeconds, 0u);
        EXPECT_FALSE(r.hasOfflineFor);
        EXPECT_EQ(r.firstJoinAfterSeconds, 1u); // the first join, not the rejoin
        EXPECT_EQ(r.losses, 1u);
    }

    TEST_F(WifiSupervisorTest, SecondLossCountsAndReplacesTheLastLoss)
    {
        lights.on = true; // keeps the self-restart rule out of this test
        reachJoined();
        countTryJoins();
        joined = false;
        tickAt(10000);
        joined = true;
        tickAt(610000); // 600 s outage
        joined = false;
        tickAt(700000);
        joined = true;
        tickAt(790000); // 90 s outage

        const ConnectionRecord r = supervisor.record();
        EXPECT_EQ(r.losses, 2u);
        EXPECT_EQ(r.lastLossSeconds, 90u);
    }

    // ---- US3: nothing else is touched (T023) ---------------------------

    // A whole loss-and-rejoin cycle makes only the expected calls: the
    // StrictMocks fail on anything else. The supervisor can't switch the
    // lights at all: the relay is not among its dependencies, and it only
    // reads the lights through a const ILightState& (FR-011, FR-012).
    TEST_F(WifiSupervisorTest, LossAndRejoinMakeOnlyTheExpectedCalls)
    {
        reachJoined();
        EXPECT_CALL(portal, open()).Times(0);
        EXPECT_CALL(portal, close()).Times(0);
        EXPECT_CALL(portal, process()).Times(0);
        EXPECT_CALL(station, tryJoin()).Times(3);
        joined = false;
        tickAt(10000); // Lost
        for (uint32_t t = 10500; t <= 10000 + 3 * RETRY_MS; t += 500)
        {
            tickAt(t);
        }
        joined = true;
        EXPECT_EQ(tickAt(10000 + 3 * RETRY_MS + 100).type, WifiEventType::Rejoined);
    }

    // ---- US3: brief drop (T024) ----------------------------------------

    TEST_F(WifiSupervisorTest, OneTickDropCountsAsALoss)
    {
        reachJoined();
        joined = false;
        EXPECT_EQ(tickAt(10000).type, WifiEventType::Lost);
        joined = true;
        const WifiEvent rejoined = tickAt(10010);
        EXPECT_EQ(rejoined.type, WifiEventType::Rejoined);
        EXPECT_EQ(rejoined.outageSeconds, 0u);
        EXPECT_EQ(supervisor.record().losses, 1u);
        EXPECT_EQ(supervisor.record().lastLossSeconds, 0u);
    }

    // ---- US3: self-restart after a loss (T040) -------------------------

    TEST_F(WifiSupervisorTest, LostWithLightsOffRestartsAfterSelfRestartMs)
    {
        reachJoined(); // joined at 1 s
        countTryJoins();
        joined = false;
        const uint32_t lostAt = 10000;
        tickAt(lostAt);
        EXPECT_EQ(tickAt(lostAt + RESTART_MS - 1).type, WifiEventType::None);

        const int kicksBefore = tryJoinCalls;
        EXPECT_EQ(tickAt(lostAt + RESTART_MS).type, WifiEventType::SelfRestart);
        EXPECT_EQ(tryJoinCalls, kicksBefore); // that tick calls nothing

        EXPECT_CALL(restart, restartForWifi()).Times(1);
        tickAt(lostAt + RESTART_MS + 10);
    }

    TEST_F(WifiSupervisorTest, LostWithLightsOnNeverRestarts)
    {
        reachJoined();
        countTryJoins();
        lights.on = true;
        joined = false;
        for (uint32_t t = 10000; t <= 10000 + 10 * RESTART_MS; t += 1000)
        {
            EXPECT_NE(tickAt(t).type, WifiEventType::SelfRestart);
        }
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Lost);
    }

    TEST_F(WifiSupervisorTest, RejoinRestartsTheCountFromTheNextLoss)
    {
        reachJoined();
        countTryJoins();
        joined = false;
        tickAt(10000); // Lost
        tickAt(10000 + RESTART_MS / 2);
        joined = true;
        tickAt(10000 + RESTART_MS - 1000); // Rejoined
        joined = false;
        const uint32_t secondLossAt = 10000 + RESTART_MS;
        tickAt(secondLossAt); // Lost again
        EXPECT_EQ(tickAt(secondLossAt + RESTART_MS - 1).type, WifiEventType::None);
        EXPECT_EQ(tickAt(secondLossAt + RESTART_MS).type, WifiEventType::SelfRestart);
    }

    // ---- US3: self-restart before the first join (T041) ----------------

    TEST_F(WifiSupervisorTest, NeverJoinedCountsFromBeginAndRestartsInSearching)
    {
        reachSearching(); // Searching from FIRST_ATTEMPT_MS + WINDOW_MS
        countTryJoins();
        EXPECT_EQ(tickAt(RESTART_MS - 1).type, WifiEventType::None);
        EXPECT_EQ(tickAt(RESTART_MS).type, WifiEventType::SelfRestart);
        EXPECT_CALL(restart, restartForWifi()).Times(1);
        tickAt(RESTART_MS + 10);
    }

    TEST_F(WifiSupervisorTest, NoRestartWhileTheSetupWindowIsOpen)
    {
        // Self-restart time shorter than first attempt plus window.
        constexpr uint32_t SHORT_RESTART_MS = 5000;
        WifiSupervisor shortRestart{station, portal, restart, lights, clock,
                                    WifiTimes{FIRST_ATTEMPT_MS, RETRY_MS, WINDOW_MS, SHORT_RESTART_MS}};
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        countTryJoins();
        clock.currentMs = 0;
        shortRestart.begin();
        clock.currentMs = FIRST_ATTEMPT_MS;
        shortRestart.tick(); // SetupOpened
        for (uint32_t t = FIRST_ATTEMPT_MS + 100; t < FIRST_ATTEMPT_MS + WINDOW_MS; t += 100)
        {
            clock.currentMs = t;
            EXPECT_NE(shortRestart.tick().type, WifiEventType::SelfRestart);
        }
        EXPECT_CALL(portal, close()).Times(1);
        clock.currentMs = FIRST_ATTEMPT_MS + WINDOW_MS;
        EXPECT_EQ(shortRestart.tick().type, WifiEventType::SetupClosed);
        clock.currentMs += 10; // the first tick after the close
        EXPECT_EQ(shortRestart.tick().type, WifiEventType::SelfRestart);
    }

    TEST_F(WifiSupervisorTest, NoRestartEverInSetupOnly)
    {
        savedNetwork = false;
        EXPECT_CALL(portal, open()).Times(1);
        EXPECT_CALL(portal, process()).WillRepeatedly(Return(PortalResult::Idle));
        beginAt(0);
        for (uint32_t t = 1000; t <= 10 * RESTART_MS; t += 1000)
        {
            EXPECT_NE(tickAt(t).type, WifiEventType::SelfRestart);
        }
        EXPECT_EQ(supervisor.record().phase, WifiPhase::SetupOnly);
    }

    // ---- US3: the start after a self-restart (T042) --------------------

    TEST_F(WifiSupervisorTest, StartAfterSelfRestartSearchesWithoutSetupNetwork)
    {
        selfRestarted = true;
        lights.on = true; // keeps a further restart out of this test
        countTryJoins(); // the StrictMock fails on any open()
        beginAt(0);
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Searching);
        EXPECT_TRUE(supervisor.record().startedBySelfRestart);
        EXPECT_EQ(tryJoinCalls, 1);
        for (uint32_t t = 1000; t <= 2 * (FIRST_ATTEMPT_MS + WINDOW_MS); t += 1000)
        {
            tickAt(t);
        }
        EXPECT_EQ(supervisor.record().phase, WifiPhase::Searching);
    }

    TEST_F(WifiSupervisorTest, StartAfterSelfRestartRestartsAgainIfStillOffline)
    {
        selfRestarted = true;
        countTryJoins();
        beginAt(0);
        EXPECT_EQ(tickAt(RESTART_MS - 1).type, WifiEventType::None);
        EXPECT_EQ(tickAt(RESTART_MS).type, WifiEventType::SelfRestart);
        EXPECT_CALL(restart, restartForWifi()).Times(1);
        tickAt(RESTART_MS + 10);
    }

    TEST_F(WifiSupervisorTest, NormalStartIsNotASelfRestart)
    {
        EXPECT_CALL(station, tryJoin()).Times(1);
        beginAt(0);
        EXPECT_FALSE(supervisor.record().startedBySelfRestart);
    }
}
