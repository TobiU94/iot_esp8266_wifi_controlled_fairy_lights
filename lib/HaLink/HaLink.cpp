#include "HaLink.h"

#include <cstring>

namespace
{
    LinkEvent eventOf(LinkEventType type)
    {
        LinkEvent event;
        event.type = type;
        return event;
    }

    bool payloadIs(const std::uint8_t *payload, std::size_t length, const char *text)
    {
        return length == std::strlen(text) && std::memcmp(payload, text, length) == 0;
    }
}

HaLink::HaLink(IBrokerClient &client, BrokerSettingsService &settings, ILightControl &lightControl,
               const ILightState &lightState, const IClock &clock, const LampIdentity &identity,
               const char *firmwareVersion, LinkTimes times)
    : _client(client), _settings(settings), _lightControl(lightControl), _lightState(lightState), _clock(clock),
      _identity(identity), _firmwareVersion(firmwareVersion), _times(times), _topics{}, _phase(LinkPhase::Off),
      _reason(LinkReason::None), _failures(0), _held{}, _uptimeMs(0), _lastSeenMs(0), _nextAttemptAt(0),
      _connectedAt(0), _lastDownAt(0), _everUp(false), _seenRevision(0), _seenRetryRequests(0), _wasJoined(false),
      _hasReported(false), _reportedOn(false), _forceReport(false), _message(MessageKind::None), _messageLength(0)
{
}

void HaLink::begin()
{
    _topics = HaMessages::makeTopics(_identity);
    _lastSeenMs = _clock.millis();
    _seenRevision = _settings.revision();
    _seenRetryRequests = _settings.retryRequests();
    switch (_settings.state())
    {
    case SettingsState::Empty:
        _phase = LinkPhase::Off;
        break;
    case SettingsState::Valid:
        _phase = LinkPhase::Connecting;
        _nextAttemptAt = _uptimeMs; // due now
        break;
    case SettingsState::Invalid:
        break;
    }
}

LinkEvent HaLink::tick(const NetworkInfo &network)
{
    refreshUptime();

    // Back on the Wi-Fi: attempt at once, without waiting for the backoff
    // (research R12).
    const bool rejoined = network.joined && !_wasJoined;
    _wasJoined = network.joined;
    if (rejoined && (_phase == LinkPhase::Connecting || _phase == LinkPhase::Failing))
    {
        _nextAttemptAt = _uptimeMs;
    }

    switch (_phase)
    {
    case LinkPhase::Off:
        return LinkEvent{};
    case LinkPhase::Connected:
        return tickConnected(network);
    case LinkPhase::Connecting:
    case LinkPhase::Failing:
        break;
    }
    if (!network.joined || _uptimeMs < _nextAttemptAt)
    {
        return LinkEvent{};
    }
    return attempt(network);
}

LinkEvent HaLink::tickConnected(const NetworkInfo &network)
{
    // No "offline" on a loss: the broker publishes the will when it notices.
    if (!network.joined)
    {
        return lose(ConnectingCause::WifiLost);
    }
    if (!_client.isConnected())
    {
        return lose(ConnectingCause::Lost);
    }

    // At most one message per tick; onMessage() only records it.
    _message = MessageKind::None;
    _client.poll(*this);
    switch (_message)
    {
    case MessageKind::On:
    case MessageKind::Off:
    {
        const bool on = _message == MessageKind::On;
        if (on)
        {
            _lightControl.turnOn();
        }
        else
        {
            _lightControl.turnOff();
        }
        LinkEvent event = eventOf(LinkEventType::Command);
        event.on = on;
        return event;
    }
    case MessageKind::Ignored:
    {
        // Nothing switches; HA is told the real state again (FR-008).
        _forceReport = true;
        LinkEvent event = eventOf(LinkEventType::CommandIgnored);
        event.payloadLength = _messageLength;
        return event;
    }
    case MessageKind::HaOnline:
        // HA restarted: announce again, so it has config, availability and
        // state even if the broker lost its retained messages (FR-004).
        announce(network);
        return eventOf(LinkEventType::Reannounced);
    case MessageKind::None:
        break;
    }

    // Every switch, whatever its source, is reported: compare the commanded
    // state with the one last reported (FR-006, research R9).
    const bool on = _lightState.lightsOn();
    if (_forceReport || !_hasReported || on != _reportedOn)
    {
        if (publishState())
        {
            LinkEvent event = eventOf(LinkEventType::StateReported);
            event.on = on;
            return event;
        }
    }
    return LinkEvent{};
}

LinkEvent HaLink::attempt(const NetworkInfo &network)
{
    ConnectOptions options;
    options.clientId = _identity.id;
    options.willTopic = _topics.availability;
    options.keepAliveSeconds = _times.keepAliveSeconds;
    const ConnectResult result = _client.connect(_settings.settings(), options);
    if (result != ConnectResult::Connected)
    {
        const LinkReason reason =
            result == ConnectResult::LoginRefused ? LinkReason::LoginRefused : LinkReason::Unreachable;
        ++_failures;
        // Only a new reason is logged; repeated failures show in the status
        // count (FR-021a).
        const bool changed = _phase != LinkPhase::Failing || _reason != reason;
        _phase = LinkPhase::Failing;
        _reason = reason;
        _nextAttemptAt = _uptimeMs + waitAfterFailure(reason);
        if (!changed)
        {
            return LinkEvent{};
        }
        LinkEvent event = eventOf(LinkEventType::Failing);
        event.reason = reason;
        return event;
    }
    _phase = LinkPhase::Connected;
    _reason = LinkReason::None;
    _failures = 0;
    _connectedAt = _uptimeMs;
    _everUp = true;
    _hasReported = false;

    // Delete a command retained while the lamp was away before subscribing,
    // so none is delivered (research R4); then announce (FR-004).
    _client.publish(_topics.command, "", true);
    _client.subscribe(_topics.command);
    _client.subscribe(HaMessages::HA_STATUS_TOPIC);
    announce(network);
    return eventOf(LinkEventType::Connected);
}

LinkEvent HaLink::lose(ConnectingCause cause)
{
    _phase = LinkPhase::Connecting;
    _lastDownAt = _uptimeMs;
    _nextAttemptAt = _uptimeMs; // due now; waits for the Wi-Fi if needed
    LinkEvent event = eventOf(LinkEventType::Connecting);
    event.cause = cause;
    return event;
}

// FR-015: an unreachable broker after 5 s, doubling up to 30 s; a refused
// login or invalid settings after 300 s, since waiting won't fix them.
std::uint32_t HaLink::waitAfterFailure(LinkReason reason) const
{
    if (reason != LinkReason::Unreachable)
    {
        return _times.slowRetryMs;
    }
    std::uint32_t wait = _times.retryFirstMs;
    for (std::uint32_t i = 1; i < _failures && wait < _times.retryMaxMs; ++i)
    {
        wait *= 2;
    }
    return wait < _times.retryMaxMs ? wait : _times.retryMaxMs;
}

void HaLink::announce(const NetworkInfo &network)
{
    char config[HaMessages::CONFIG_BUFFER_SIZE];
    if (HaMessages::formatDiscoveryConfig(_identity, _firmwareVersion, network.address, config, sizeof(config)))
    {
        _client.publish(_topics.config, config, true);
    }
    _client.publish(_topics.availability, HaMessages::ONLINE, true);
    publishState();
}

bool HaLink::publishState()
{
    const bool on = _lightState.lightsOn();
    if (!_client.publish(_topics.state, on ? HaMessages::ON : HaMessages::OFF, true))
    {
        _forceReport = true; // try again on the next tick
        return false;
    }
    _hasReported = true;
    _reportedOn = on;
    _forceReport = false;
    return true;
}

LinkStatus HaLink::status() const
{
    LinkStatus status;
    status.state = _phase;
    status.reason = _phase == LinkPhase::Failing ? _reason : LinkReason::None;
    status.failuresInARow = _failures;
    const std::uint64_t now = uptimeNow();
    if (_phase == LinkPhase::Connected)
    {
        status.hasConnectedFor = true;
        status.connectedForSeconds = (now - _connectedAt) / 1000;
    }
    else if (_everUp)
    {
        status.hasLastUp = true;
        status.lastUpSecondsAgo = (now - _lastDownAt) / 1000;
    }
    // The broker, never the login; none when off or the settings are invalid.
    if (_phase != LinkPhase::Off && _settings.state() == SettingsState::Valid)
    {
        status.hasBroker = true;
        std::strcpy(status.brokerAddress, _settings.settings().address);
        status.brokerPort = _settings.settings().port;
    }
    return status;
}

void HaLink::onMessage(const char *topic, const std::uint8_t *payload, std::size_t length)
{
    if (std::strcmp(topic, _topics.command) == 0)
    {
        if (payloadIs(payload, length, HaMessages::ON))
        {
            _message = MessageKind::On;
        }
        else if (payloadIs(payload, length, HaMessages::OFF))
        {
            _message = MessageKind::Off;
        }
        else
        {
            _message = MessageKind::Ignored;
            _messageLength = length;
        }
    }
    else if (std::strcmp(topic, HaMessages::HA_STATUS_TOPIC) == 0 && payloadIs(payload, length, HaMessages::ONLINE))
    {
        _message = MessageKind::HaOnline;
    }
}

void HaLink::refreshUptime()
{
    const std::uint32_t now = _clock.millis();
    _uptimeMs += static_cast<std::uint32_t>(now - _lastSeenMs); // wrap-safe delta
    _lastSeenMs = now;
}

std::uint64_t HaLink::uptimeNow() const
{
    return _uptimeMs + static_cast<std::uint32_t>(_clock.millis() - _lastSeenMs);
}
