#pragma once

#include <cstddef>
#include <cstdint>

// The broker settings of the Home Assistant link and their validation
// (specs/003-home-assistant-integration, data-model.md "BrokerSettings",
// "Validation"). Plain C++, no Arduino headers.
struct BrokerSettings
{
    static constexpr std::size_t ADDRESS_MAX = 63;
    static constexpr std::size_t USER_MAX = 63;
    static constexpr std::size_t PASSWORD_MAX = 127;
    static constexpr std::uint16_t DEFAULT_PORT = 1883;

    // IPv4 address or DNS host name; empty means "HA link off" (FR-017).
    char address[ADDRESS_MAX + 1] = {};
    std::uint16_t port = DEFAULT_PORT;
    // Empty means no login.
    char user[USER_MAX + 1] = {};
    // Secret (FR-022): never logged, shown or sent anywhere but the MQTT
    // CONNECT packet.
    char password[PASSWORD_MAX + 1] = {};
};

// Same address, port, user and password.
bool sameSettings(const BrokerSettings &a, const BrokerSettings &b);

// Empty: nothing saved, or the address is empty (link off). Valid: usable.
// Invalid: the stored record is unreadable or its values fail validation;
// only loading produces it (FR-020c).
enum class SettingsState
{
    Empty,
    Valid,
    Invalid
};

// The four fields of a submitted form as text. A missing field is "" (never
// nullptr). The strings only need to live for the call they are passed to.
struct SettingsForm
{
    const char *address = "";
    const char *port = "";
    const char *user = "";
    const char *password = "";
};

// What the settings page may show. Never the password, only whether one is
// stored (FR-020b, FR-022).
struct SettingsView
{
    char address[BrokerSettings::ADDRESS_MAX + 1] = {};
    char port[6] = {}; // as text: "1883", or what a rejected form submitted
    char user[BrokerSettings::USER_MAX + 1] = {};
    bool passwordStored = false;
};

// The view of a rejected form: its address, port and user as submitted,
// cut to the view's sizes, so the owner can correct them (contracts/ha-http.md
// POST 400). Never the submitted password.
SettingsView viewOfForm(const SettingsForm &form, bool passwordStored);

// Parses a port as typed: 1 to 5 digits, value 1-65535. Nothing else (no
// sign, no spaces). Returns false and leaves `port` alone otherwise.
bool parsePort(const char *text, std::uint16_t &port);

// Checks a submitted form against data-model.md "Validation", every rule but
// the changed-user one (that needs the stored settings; see
// BrokerSettingsService::submit()). Returns nullptr if it passes, or the page
// message of the first rule it breaks.
const char *validateForm(const SettingsForm &form);

// Checks stored values against data-model.md "Validation" (the rules that
// don't need a form). Returns nullptr if they pass, or the page message.
const char *validateSettings(const BrokerSettings &settings);
