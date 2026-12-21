#pragma once

#include <cstddef> // for std::size_t

#include "BrokerSettings.h"

// Builds the HTML of GET/POST /ha/settings from a SettingsView. Plain C++
// without Arduino headers, so the page is pinned by native tests
// (specs/003-home-assistant-integration/contracts/ha-http.md, research R8).
namespace HaSettingsPage
{
    // Longest message and link line the caller may pass. Both are the
    // firmware's own texts and are inserted as they are (not escaped).
    constexpr std::size_t MESSAGE_MAX = 100;
    constexpr std::size_t LINK_LINE_MAX = 100;

    // The longest escaped form of one character ("&quot;").
    constexpr std::size_t ESCAPE_MAX = 6;

    // Single source of truth for the page. The specifiers are, in order: the
    // message, address, port, user, the password note, and the link line.
    // The password input never has a value (FR-020b).
    constexpr char FORMAT[] =
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width\">"
        "<title>Fairy Lights: Home Assistant</title></head><body>\n"
        "<h1>Home Assistant broker</h1>\n"
        "<p><b>%s</b></p>\n"
        "<form method=\"post\" action=\"/ha/settings\">\n"
        "<p>Broker address (IP address or host name; empty switches the HA link off)<br>"
        "<input name=\"address\" maxlength=\"63\" value=\"%s\"></p>\n"
        "<p>Port<br><input name=\"port\" maxlength=\"5\" value=\"%s\"></p>\n"
        "<p>User (empty: no login)<br><input name=\"user\" maxlength=\"63\" value=\"%s\"></p>\n"
        "<p>Password (%s)<br>"
        "<input name=\"password\" type=\"password\" maxlength=\"127\" autocomplete=\"new-password\"></p>\n"
        "<p><input type=\"submit\" value=\"Save\"></p>\n"
        "</form>\n"
        "<p>%s</p>\n"
        "<p>This page has no login, and the connection to the broker is not encrypted.</p>\n"
        "</body></html>";

    constexpr char PASSWORD_STORED[] = "stored; leave empty to keep";
    constexpr char PASSWORD_NONE[] = "none stored";

    // Every page the format can produce: the format (its "%s" leave slack),
    // address, port and user escaped at their longest, the longer password
    // note, the message and the link line.
    constexpr std::size_t BUFFER_SIZE = sizeof(FORMAT) + ESCAPE_MAX * (BrokerSettings::ADDRESS_MAX
                                        + (sizeof(SettingsView::port) - 1) + BrokerSettings::USER_MAX)
                                        + sizeof(PASSWORD_STORED) + MESSAGE_MAX + LINK_LINE_MAX;
}

// Writes the page into `buffer` and returns true. `message` (may be "") is
// shown above the form, `linkLine` below it; each at most its _MAX length.
// Returns false if they are longer or the page doesn't fit into `size` bytes;
// the buffer content is then unspecified.
bool formatSettingsPage(const SettingsView &view, const char *message, const char *linkLine, char *buffer,
                        std::size_t size);
