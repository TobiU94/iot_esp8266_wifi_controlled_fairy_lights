#pragma once

#include <cstddef>
#include <cstdint>

#include "BrokerSettingsService.h"
#include "HaLinkDependencies.h"
#include "HaMessages.h"
#include "IClock.h"
#include "IInstallListener.h"
#include "ILightControl.h"
#include "ILightState.h"
#include "LampIdentity.h"

// Where the Home Assistant link stands
// (specs/003-home-assistant-integration/data-model.md "Link phases").
enum class LinkPhase
{
    Off,        // no broker address: no attempts (FR-017)
    Connecting, // valid settings, waiting for Wi-Fi or for the attempt due now
    Connected,  // link up, config, availability and state announced
    Failing     // the last attempt failed, or the stored settings are invalid
};

// Why the link is Failing.
enum class LinkReason
{
    None,
    Unreachable,    // DNS, TCP or reply timeout, or the broker is unavailable
    LoginRefused,   // the broker refused the login or the client
    SettingsInvalid // the stored settings can't be used
};

// Why the link went (back) to Connecting.
enum class ConnectingCause
{
    None,
    Lost,            // the broker connection dropped
    WifiLost,        // the lamp left the Wi-Fi
    SettingsChanged, // new settings were saved
    RetryRequested,  // an unchanged save asked for an attempt now (FR-020f)
    Install          // a firmware install starts (FR-016a)
};

enum class LinkEventType
{
    None,
    Connecting,     // `cause`
    Connected,
    Failing,        // `reason`; only when the reason changes (FR-021a)
    Off,
    Command,        // `on`: HA's command was applied
    CommandIgnored, // `payloadLength`: not ON or OFF (FR-008); never the payload
    Reannounced,    // HA restarted; config, availability and state sent again
    StateReported   // `on`: the commanded state was published
};

// One thing to log, returned by tick() (data-model.md "LinkEvent"). Never
// contains the password or a message payload.
struct LinkEvent
{
    LinkEventType type = LinkEventType::None;
    ConnectingCause cause = ConnectingCause::None;
    LinkReason reason = LinkReason::None;
    bool on = false;
    std::size_t payloadLength = 0;
    // Connected and Reannounced only: false when the discovery config could
    // not be built, so it was not published (availability and state still
    // were). True on every other event (spec 005 data-model.md
    // "LinkEvent.configSent", research R10).
    bool configSent = true;
};

// A snapshot for GET /ha/status (data-model.md "LinkStatus"). Each "or null"
// field is a has... flag plus the value. Never user or password.
struct LinkStatus
{
    LinkPhase state = LinkPhase::Off;
    LinkReason reason = LinkReason::None; // Failing only
    std::uint32_t failuresInARow = 0;
    bool hasConnectedFor = false; // Connected only
    std::uint64_t connectedForSeconds = 0;
    bool hasLastUp = false; // not Connected, and the link was up in this boot
    std::uint64_t lastUpSecondsAgo = 0;
    bool hasBroker = false; // false when Off or the settings are invalid
    char brokerAddress[BrokerSettings::ADDRESS_MAX + 1] = {};
    std::uint16_t brokerPort = 0;
};

// The waits of the link (data-model.md "LinkTimes", include/ha_config.h).
struct LinkTimes
{
    std::uint32_t retryFirstMs;
    std::uint32_t retryMaxMs;
    std::uint32_t slowRetryMs;
    std::uint16_t keepAliveSeconds;
};

// What main.cpp knows about the Wi-Fi on each tick.
struct NetworkInfo
{
    bool joined = false;
    const char *address = ""; // the lamp's IPv4 address as text
};

// The link state machine (data-model.md "Transitions"). One action per
// tick: an attempt, a message, or a report. The relay is switched only by
// a command (FR-012). Owns none of its dependencies.
class HaLink : public IBrokerMessageHandler, public IInstallListener
{
public:
    // `identity` is read in begin(), so it may be filled after construction.
    HaLink(IBrokerClient &client, BrokerSettingsService &settings, ILightControl &lightControl,
           const ILightState &lightState, const IClock &clock, const LampIdentity &identity,
           const char *firmwareVersion, LinkTimes times);

    // Chooses the start phase from the settings state. Call after the
    // settings' load().
    void begin();

    // Blocks only inside IBrokerClient::connect() (bounded).
    LinkEvent tick(const NetworkInfo &network);

    // A pure read.
    LinkStatus status() const;

    // IInstallListener (FR-016a): if connected, publishes "offline"
    // (retained) and disconnects at once, inside the call, because the
    // install blocks the lamp right after it. The next tick returns
    // Connecting (install) and the one after attempts at once, which only
    // happens if the install failed and the lamp is still running.
    void installStarting() override;

    // IBrokerMessageHandler: only records the message; tick() acts on it.
    void onMessage(const char *topic, const std::uint8_t *payload, std::size_t length) override;

private:
    void refreshUptime();
    std::uint64_t uptimeNow() const;
    LinkEvent tickConnected(const NetworkInfo &network);
    LinkEvent attempt(const NetworkInfo &network);
    // Returns false when the discovery config could not be built (research R10).
    bool announce(const NetworkInfo &network);
    bool publishState();
    LinkEvent lose(ConnectingCause cause);
    LinkEvent applySettings();
    LinkEvent failSettingsInvalid();
    LinkEvent tickWaiting(const NetworkInfo &network);
    std::uint32_t waitAfterFailure(LinkReason reason) const;

    enum class MessageKind
    {
        None,
        On,
        Off,
        Ignored,
        HaOnline
    };

    IBrokerClient &_client;
    BrokerSettingsService &_settings;
    ILightControl &_lightControl;
    const ILightState &_lightState;
    const IClock &_clock;
    const LampIdentity &_identity;
    const char *_firmwareVersion;
    LinkTimes _times;
    HaMessages::Topics _topics;

    LinkPhase _phase;
    LinkReason _reason;
    std::uint32_t _failures;
    LinkEvent _held; // returned by the next tick, before anything else

    std::uint64_t _uptimeMs; // 64-bit, so it never wraps (as in WifiSupervisor)
    std::uint32_t _lastSeenMs;
    std::uint64_t _nextAttemptAt;
    std::uint64_t _connectedAt;
    std::uint64_t _lastDownAt;
    bool _everUp;

    std::uint32_t _seenRevision;
    std::uint32_t _seenRetryRequests;
    bool _wasJoined;

    bool _hasReported;
    bool _reportedOn;
    bool _forceReport;

    MessageKind _message;
    std::size_t _messageLength;
};
