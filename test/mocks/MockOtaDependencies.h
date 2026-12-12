#pragma once

#include <cstdint>
#include <string>

#include <gmock/gmock.h>

#include "OtaDependencies.h"

// Test doubles for the OTA contracts
// (specs/001-googletest-migration/contracts/test-doubles.md).
// The mocks are used as ::testing::StrictMock<...>, so any call a test did not
// expect fails the test.

// Contract fidelity: a successful fetch writes the version and returns true
// (use ReturnsVersion below). A failed fetch (server unavailable) is
// Return(false) with the out-parameter left untouched, as the real adapter
// behaves.
class MockVersionSource : public IVersionSource
{
public:
    MOCK_METHOD(bool, fetchAvailableVersion, (std::string & availableVersion), (override));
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

// Action for a successful version fetch: writes `version` into the
// out-parameter and returns true.
inline auto ReturnsVersion(const std::string &version)
{
    return ::testing::DoAll(::testing::SetArgReferee<0>(version), ::testing::Return(true));
}

// Action for an install attempt: returns `result` with an `error` text, which
// the contract allows only for Failed.
inline auto InstallReturns(FirmwareUpdateResult result, const std::string &error = "")
{
    return ::testing::Return(FirmwareInstallOutcome{result, error});
}
