#pragma once

#include <string> // std::string, not Arduino's String: must compile natively

// The head (status line and headers) of one HTTP response, as far as the
// redirect follower needs it (.specify/bugs/ota-update-failure).
struct ResponseHead
{
    // True if a status line was read; then status is set. False if the
    // request failed (no connection, timeout, malformed reply); then error
    // says why.
    bool ok = false;
    int status = 0;
    // The Location header's value, as sent, if the response had one; else
    // empty. It may be a signed, short-lived URL: never log it.
    std::string location;
    // Why the request failed, as plain text, if !ok; else empty. Never
    // contains a URL.
    std::string error;
};

// Sends one GET request and reads only the head of the response; the body is
// never read. Implemented by the ESP8266 adapter with a TLS connection.
class IResponseHeadSource
{
public:
    virtual ~IResponseHeadSource() = default;

    virtual ResponseHead fetchHead(const std::string &url) = 0;
};
