#pragma once

#include <gmock/gmock.h>

#include "BrokerSettingsDependencies.h"

// Test double for ISettingsStorage
// (specs/003-home-assistant-integration/contracts/core-boundaries.md). Used
// as ::testing::StrictMock, so a write a test did not expect fails it.
class MockSettingsStorage : public ISettingsStorage
{
public:
    // Contract fidelity: fills exactly `length` bytes (0xFF if never written);
    // false only if the storage can't be read at all.
    MOCK_METHOD(bool, read, (std::uint8_t * buffer, std::size_t length), (override));
    // Contract fidelity: true once the whole record is committed; a test that
    // returns false must expect the old record to stay readable or corrupt.
    MOCK_METHOD(bool, write, (const std::uint8_t *buffer, std::size_t length), (override));
};
