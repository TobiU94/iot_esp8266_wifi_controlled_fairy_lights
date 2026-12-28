#pragma once
#include <cstdint>
#include <string>

#include "HttpRedirectDependencies.h"

// Sends one GET over TLS and reads only the response head, through
// ResponseHeadParser, so no header line is ever stored whole (GitHub's 4 KB
// header broke the ESP8266 core's HTTP client; .specify/bugs/ota-update-failure).
// It stops reading as soon as a redirect's Location is known, or at the end
// of the head, and never reads the body.
//
// Verification route (constitution Principle VI): on the lamp, a version
// check and a full OTA install from GitHub's release. Passed 2026-12-27/28:
// version checks, and OTA installs of v0.7.0 and v0.8.0, each after retries
// (TLS sessions leave little heap; specs/005-arduinojson-formatters/tasks.md
// T042, T045, and .specify/bugs/ota-update-failure/fix.md).
class Esp8266ResponseHeadSource : public IResponseHeadSource
{
public:
    // timeoutMs bounds the wait for the response head after the request was
    // sent; connect and TLS handshake keep the TLS client's fixed 15 s.
    explicit Esp8266ResponseHeadSource(uint32_t timeoutMs);
    ResponseHead fetchHead(const std::string &url) override;

private:
    uint32_t _timeoutMs;
};
