#pragma once

#include <cstdint>
#include <string>

#include <gmock/gmock.h>

#include "ILightState.h"
#include "OtaDependencies.h"

// Test doubles for the OTA contracts
// (specs/001-googletest-migration/contracts/test-doubles.md).
// The mocks are used as ::testing::StrictMock<...>, so any call a test did not
// expect fails the test.

// Contract fidelity: a successful fetch returns ok with the version and no
// error (use ReturnsVersion below); a failed fetch (server unavailable)
// returns !ok with an empty version and the adapter's reason (use FetchFails).
class MockVersionSource : public IVersionSource
{
public:
    MOCK_METHOD(VersionFetch, fetchAvailableVersion, (), (override));
};

// Contract fidelity: install() returns a FirmwareUpdateResult value and an
// error text that is empty unless the result is Failed (use InstallReturns
// below). Match the URL with StrEq(...), which compares content, not pointers.
class MockFirmwareInstaller : public IFirmwareInstaller
{
public:
    MOCK_METHOD(FirmwareInstallOutcome, install, (const char *firmwareUrl), (override));
};

// A fake, not a mock: tests set the time directly and expect no calls.
// Covers the full uint32_t range, so it wraps like the ESP8266's millis().
class FakeClock : public IClock
{
public:
    uint32_t currentMs = 0;

    uint32_t millis() const override
    {
        return currentMs;
    }
};

// The real time as the updater sees it; a test sets `known` and
// `epochSeconds` directly.
class FakeWallClock : public IWallClock
{
public:
    bool known = false;
    int64_t epochSeconds = 0;

    bool utcNow(int64_t &now) const override
    {
        if (known)
        {
            now = epochSeconds;
        }
        return known;
    }
};

// The lights as the updater sees them; a test sets `on` directly.
class FakeLightState : public ILightState
{
public:
    bool on = false;

    bool lightsOn() const override
    {
        return on;
    }
};

// Action for a successful version fetch that returns `version`.
inline auto ReturnsVersion(const std::string &version)
{
    return ::testing::Return(VersionFetch{true, version, ""});
}

// Action for a failed version fetch, with the adapter's reason `error`.
inline auto FetchFails(const std::string &error = "")
{
    return ::testing::Return(VersionFetch{false, "", error});
}

// Action for an install attempt: returns `result` with an `error` text, which
// the contract allows only for Failed.
inline auto InstallReturns(FirmwareUpdateResult result, const std::string &error = "")
{
    return ::testing::Return(FirmwareInstallOutcome{result, error});
}
