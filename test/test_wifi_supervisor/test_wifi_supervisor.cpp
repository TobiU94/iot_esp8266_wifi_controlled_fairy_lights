#include <cstdint>

#include <gmock/gmock.h>

#include "WifiSupervisor.h"
#include "../mocks/MockWifiDependencies.h"

using ::testing::Return;
using ::testing::StrictMock;

namespace
{
    // Short, distinct times, so a test can tell them apart.
    constexpr uint32_t FIRST_ATTEMPT_MS = 3000;
    constexpr uint32_t RETRY_MS = 1000;
    constexpr uint32_t WINDOW_MS = 10000;
    constexpr uint32_t RESTART_MS = 60000;

    class WifiSupervisorTest : public ::testing::Test
    {
    protected:
        StrictMock<MockWifiStation> station;
        StrictMock<MockSetupPortal> portal;
        FakeClock clock;
        WifiSupervisor supervisor{station, portal, clock,
                                  WifiTimes{FIRST_ATTEMPT_MS, RETRY_MS, WINDOW_MS, RESTART_MS}};
    };

    TEST_F(WifiSupervisorTest, ConstructsWithoutTouchingItsDependencies)
    {
        EXPECT_FALSE(supervisor.joinedOnce());
    }
}
