#include "HaLink.h"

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
}

LinkEvent HaLink::tick(const NetworkInfo &network)
{
    (void)network;
    return LinkEvent{};
}

LinkStatus HaLink::status() const
{
    return LinkStatus{};
}

void HaLink::onMessage(const char *topic, const std::uint8_t *payload, std::size_t length)
{
    (void)topic;
    (void)payload;
    (void)length;
}
