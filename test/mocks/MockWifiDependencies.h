#pragma once

#include <gmock/gmock.h>

#include "HalFakes.h"
#include "WifiDependencies.h"

// Test doubles for the Wi-Fi contracts
// (specs/004-wifi-reconnect/contracts/core-boundaries.md). Used as
// ::testing::StrictMock<...>, so any call a test did not expect fails it.

// Contract fidelity: tryJoin() returns at once, so a test never joins the
// station inside it; it lets isJoined() turn true on a later tick.
// hasSavedNetwork() and isJoined() are pure reads.
class MockWifiStation : public IWifiStation
{
public:
    MOCK_METHOD(bool, hasSavedNetwork, (), (const, override));
    MOCK_METHOD(void, tryJoin, (), (override));
    MOCK_METHOD(bool, isJoined, (), (const, override));
};

// Contract fidelity: open() and close() return at once; close() is
// idempotent. process() returns NewNetworkJoined only together with a
// station that reads isJoined() true, and after NewNetworkFailed the portal
// is still open. hasClient() is meaningful only while open.
class MockSetupPortal : public ISetupPortal
{
public:
    MOCK_METHOD(void, open, (), (override));
    MOCK_METHOD(void, close, (), (override));
    MOCK_METHOD(bool, isOpen, (), (const, override));
    MOCK_METHOD(bool, hasClient, (), (const, override));
    MOCK_METHOD(PortalResult, process, (), (override));
};

// Contract fidelity: startedBySelfRestart() is a pure read. The real
// restartForWifi() never returns; the mock has to, so a test expects it once
// and checks nothing that depends on the lamp still running afterwards.
class MockRestartControl : public IRestartControl
{
public:
    MOCK_METHOD(bool, startedBySelfRestart, (), (const, override));
    MOCK_METHOD(void, restartForWifi, (), (override));
};
