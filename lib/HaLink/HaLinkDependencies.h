#pragma once

#include <cstddef>
#include <cstdint>

#include "BrokerSettings.h"

// The contracts of the Home Assistant link with the MQTT broker
// (specs/003-home-assistant-integration/contracts/core-boundaries.md). Plain
// C++, no Arduino headers. Adapter: Esp8266BrokerClient (PubSubClient).

enum class ConnectResult
{
    Connected,
    Unreachable, // DNS, TCP or reply timeout, or CONNACK "server unavailable"
    LoginRefused // CONNACK codes 1, 2, 4, 5: waiting won't fix them
};

struct ConnectOptions
{
    const char *clientId = "";  // LampIdentity::id
    const char *willTopic = ""; // availability topic; the will is "offline", retained
    std::uint16_t keepAliveSeconds = 0;
};

// Receives the messages the client reads in poll().
class IBrokerMessageHandler
{
public:
    virtual ~IBrokerMessageHandler() = default;

    // Called from poll() only. `payload` isn't NUL-terminated and is valid
    // only during the call.
    virtual void onMessage(const char *topic, const std::uint8_t *payload, std::size_t length) = 0;
};

class IBrokerClient
{
public:
    virtual ~IBrokerClient() = default;

    // Opens a new connection (an old socket is dropped without DISCONNECT)
    // and sends CONNECT with a clean session, the client ID, the login (none
    // if the user is empty), the last will and the keepalive. Blocks at most
    // the bound of research R2 (1.6 s). Never logs or returns the password.
    virtual ConnectResult connect(const BrokerSettings &settings, const ConnectOptions &options) = 0;

    // QoS 0. False if not connected or the write failed.
    virtual bool publish(const char *topic, const char *payload, bool retained) = 0;

    // QoS 0. False on failure.
    virtual bool subscribe(const char *topic) = 0;

    // Keeps the connection alive and reads at most one packet; a PUBLISH is
    // passed to `handler`. Doesn't block beyond reading an arrived packet.
    virtual void poll(IBrokerMessageHandler &handler) = 0;

    virtual bool isConnected() const = 0;

    // Sends DISCONNECT and closes: the broker then doesn't publish the will,
    // so the link publishes "offline" itself first. Idempotent.
    virtual void disconnect() = 0;
};
