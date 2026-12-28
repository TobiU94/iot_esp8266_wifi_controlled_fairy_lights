#pragma once

#include <WiFiClient.h>
#include <PubSubClient.h>

#include "HaLinkDependencies.h"
#include "HaMessages.h"

// IBrokerClient on PubSubClient 2.8 (specs/003-home-assistant-integration
// contracts/core-boundaries.md, research R1-R4). It only carries out what
// HaLink decides; it never retries, reconnects or logs by itself.
//
// Blocking bounds of one connect() (research R2): DNS and TCP connect are
// bounded by the WiFiClient timeout (connectTimeoutMs, 300 ms), the wait
// for the broker's reply by PubSubClient's socket timeout (replyTimeoutS,
// 1 s). Worst case, a broker that accepts TCP but never answers: about
// 1.6 s. poll() reads at most one arrived packet and doesn't wait.
//
// Verification: on-device, quickstart §3-§7: passed 2026-12-22 and
// 2026-12-23 (specs/003-home-assistant-integration/tasks.md T058-T062,
// T071): an attempt took 303 ms against a silent host, at most 66 ms
// against a refusing port, and a 3.2 s update check kept the link. The
// 1.6 s worst case and a 15 s block (research R3) remain unverified.
// The fixed buffer size of spec 005 passed on 2026-12-27/28: Home
// Assistant found the device and switched it, and 11 reconnects each
// announced it (specs/005-arduinojson-formatters/tasks.md T041, T042).
//
// The password is passed to PubSubClient only; it is never logged.
class Esp8266BrokerClient : public IBrokerClient
{
public:
    Esp8266BrokerClient(std::uint32_t connectTimeoutMs, std::uint16_t replyTimeoutS);

    // Sizes PubSubClient's buffer for the discovery config. False if the
    // buffer couldn't be allocated; every connect() then fails.
    bool begin();

    ConnectResult connect(const BrokerSettings &settings, const ConnectOptions &options) override;
    bool publish(const char *topic, const char *payload, bool retained) override;
    bool subscribe(const char *topic) override;
    void poll(IBrokerMessageHandler &handler) override;
    bool isConnected() const override;
    void disconnect() override;

    // PubSubClient's buffer, its own setting (spec 005 research R11). It
    // must hold the largest packet: the config on its topic, plus the MQTT
    // fixed header and the topic length field (checked below).
    static constexpr std::size_t BUFFER_SIZE = 576;
    static_assert(BUFFER_SIZE >= HaMessages::CONFIG_BUFFER_SIZE + MQTT_MAX_HEADER_SIZE + 2
                                     + sizeof(HaMessages::Topics::config),
                  "the MQTT buffer must hold the discovery config on its topic "
                  "(specs/005-arduinojson-formatters research R11)");

private:
    WiFiClient _wifiClient;
    mutable PubSubClient _mqtt; // connected() isn't const in PubSubClient
    std::uint16_t _replyTimeoutS;
    bool _ready = false;

    // PubSubClient keeps a pointer to the host name, so it lives here.
    char _address[BrokerSettings::ADDRESS_MAX + 1] = {};

    IBrokerMessageHandler *_handler = nullptr; // set only during poll()
};
