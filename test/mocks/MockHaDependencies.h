#pragma once

#include <gmock/gmock.h>

#include <cstring>
#include <string>

#include "HaLinkDependencies.h"

// Test double for IBrokerClient
// (specs/003-home-assistant-integration/contracts/core-boundaries.md). Used
// as ::testing::StrictMock, so a call a test did not expect fails it.
class MockBrokerClient : public IBrokerClient
{
public:
    // Contract fidelity: returns at once in tests (the real bound is 1.6 s);
    // never sees a password other than the test's dummy.
    MOCK_METHOD(ConnectResult, connect, (const BrokerSettings &settings, const ConnectOptions &options), (override));
    // Contract fidelity: false only when not connected or the write failed.
    MOCK_METHOD(bool, publish, (const char *topic, const char *payload, bool retained), (override));
    MOCK_METHOD(bool, subscribe, (const char *topic), (override));
    // Contract fidelity: delivers at most one message per call; use
    // DeliverMessage() below.
    MOCK_METHOD(void, poll, (IBrokerMessageHandler & handler), (override));
    // Contract fidelity: a pure read.
    MOCK_METHOD(bool, isConnected, (), (const, override));
    // Contract fidelity: idempotent.
    MOCK_METHOD(void, disconnect, (), (override));
};

// Action for poll(): delivers one message to the handler, as the client does
// for one received PUBLISH.
inline auto DeliverMessage(std::string topic, std::string payload)
{
    return [topic, payload](IBrokerMessageHandler &handler)
    {
        handler.onMessage(topic.c_str(), reinterpret_cast<const std::uint8_t *>(payload.data()), payload.size());
    };
}
