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
                                        "SetupOpened", "SetupClosed", "NewNetworkFailed"};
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
        FakeClock clock;
        WifiSupervisor supervisor{station, portal, clock,
                                  WifiTimes{FIRST_ATTEMPT_MS, RETRY_MS, WINDOW_MS, RESTART_MS}};

        // State the read-only calls report. Tests change it directly.
        bool savedNetwork = true;
        bool joined = false;
        bool client = false;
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
}
