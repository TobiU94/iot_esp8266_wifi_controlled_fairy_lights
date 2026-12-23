#include "Esp8266BrokerClient.h"

#include <cstring>

static_assert(Esp8266BrokerClient::BUFFER_SIZE <= UINT16_MAX, "PubSubClient takes a 16-bit buffer size");

Esp8266BrokerClient::Esp8266BrokerClient(std::uint32_t connectTimeoutMs, std::uint16_t replyTimeoutS)
    : _mqtt(_wifiClient), _replyTimeoutS(replyTimeoutS)
{
    _wifiClient.setTimeout(connectTimeoutMs);
}

bool Esp8266BrokerClient::begin()
{
    _mqtt.setSocketTimeout(_replyTimeoutS);
    _mqtt.setCallback([this](char *topic, uint8_t *payload, unsigned int length)
                      {
            if (_handler != nullptr)
            {
                _handler->onMessage(topic, payload, length);
            } });
    _ready = _mqtt.setBufferSize(static_cast<uint16_t>(BUFFER_SIZE));
    return _ready;
}

ConnectResult Esp8266BrokerClient::connect(const BrokerSettings &settings, const ConnectOptions &options)
{
    if (!_ready)
    {
        return ConnectResult::Unreachable;
    }
    // PubSubClient::connect() does nothing while it thinks it is connected;
    // the contract wants a new connection.
    _wifiClient.stop();

    std::strncpy(_address, settings.address, sizeof(_address) - 1);
    _address[sizeof(_address) - 1] = '\0';
    IPAddress ip;
    if (ip.fromString(_address))
    {
        _mqtt.setServer(ip, settings.port);
    }
    else
    {
        _mqtt.setServer(_address, settings.port); // resolved inside connect(), bounded by the timeout
    }
    _mqtt.setKeepAlive(options.keepAliveSeconds);

    const bool withLogin = settings.user[0] != '\0';
    const char *user = withLogin ? settings.user : nullptr;
    const char *password = withLogin ? settings.password : nullptr;
    if (_mqtt.connect(options.clientId, user, password, options.willTopic, 0, true, HaMessages::OFFLINE, true))
    {
        return ConnectResult::Connected;
    }

    switch (_mqtt.state())
    {
    case MQTT_CONNECT_BAD_PROTOCOL:
    case MQTT_CONNECT_BAD_CLIENT_ID:
    case MQTT_CONNECT_BAD_CREDENTIALS:
    case MQTT_CONNECT_UNAUTHORIZED:
        return ConnectResult::LoginRefused;
    default: // timeouts, TCP or DNS failure, CONNACK 3 (server unavailable)
        return ConnectResult::Unreachable;
    }
}

bool Esp8266BrokerClient::publish(const char *topic, const char *payload, bool retained)
{
    return _mqtt.publish(topic, payload, retained);
}

bool Esp8266BrokerClient::subscribe(const char *topic)
{
    return _mqtt.subscribe(topic, 0);
}

void Esp8266BrokerClient::poll(IBrokerMessageHandler &handler)
{
    _handler = &handler;
    _mqtt.loop();
    _handler = nullptr;
}

bool Esp8266BrokerClient::isConnected() const
{
    return _mqtt.connected();
}

void Esp8266BrokerClient::disconnect()
{
    if (_mqtt.connected())
    {
        _mqtt.disconnect(); // DISCONNECT, then the socket is closed
    }
    else
    {
        _wifiClient.stop();
    }
}
