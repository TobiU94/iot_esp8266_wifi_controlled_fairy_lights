#include "Esp8266ResponseHeadSource.h"

#include <memory>
#include <new>

#include <Arduino.h>
#include <WiFiClientSecure.h>

#include "HttpsUrl.h"
#include "RedirectFollower.h"
#include "ResponseHeadParser.h"

namespace
{
    // Room for the Location, taken from the heap before the TLS session
    // starts (not on the stack: the 4 KB loop stack overflowed with a 1.5 KB
    // buffer, 2026-12-27). GitHub's signed URL is 905 characters
    // (2026-12-27); a longer Location fails as "Location too long".
    constexpr size_t LOCATION_CAPACITY = 1024;

    // Debug builds only: the heap around each TLS session (the third session
    // of GitHub's chain once failed for lack of memory).
    void logHeap(const char *when, const std::string &host)
    {
#ifdef SERIAL_DEBUG
        Serial.printf("[heap %lu ms] head %s %s: free %u, largest block %u, free stack %u\n", millis(), when,
                      host.c_str(), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(), ESP.getFreeContStack());
#else
        (void)when;
        (void)host;
#endif
    }

    bool send(WiFiClientSecure &client, const char *text, size_t length)
    {
        return client.write(reinterpret_cast<const uint8_t *>(text), length) == length;
    }

    bool send(WiFiClientSecure &client, const char *text)
    {
        return send(client, text, strlen(text));
    }

    bool send(WiFiClientSecure &client, const std::string &text)
    {
        return send(client, text.data(), text.size());
    }
}

Esp8266ResponseHeadSource::Esp8266ResponseHeadSource(uint32_t timeoutMs) : _timeoutMs(timeoutMs) {}

ResponseHead Esp8266ResponseHeadSource::fetchHead(const std::string &url)
{
    ResponseHead head;

    HttpsUrl target;
    if (!parseHttpsUrl(url, target))
    {
        head.error = "unsupported URL";
        return head;
    }

    // Nothing may be allocated while the TLS session is open: it holds most
    // of the heap, and a failed allocation aborts (an install attempt once
    // did, 2026-12-27). So the Location buffer is taken before connecting,
    // and the request is sent in pieces, its target straight from the URL.
    std::unique_ptr<char[]> location(new (std::nothrow) char[LOCATION_CAPACITY]);
    if (!location)
    {
        head.error = "out of memory";
        return head;
    }
    ResponseHeadParser parser(location.get(), LOCATION_CAPACITY);
    char port[sizeof(":65535")] = "";
    if (target.port != 443)
    {
        snprintf(port, sizeof(port), ":%u", static_cast<unsigned>(target.port));
    }

    logHeap("before", target.host);
    WiFiClientSecure client;
    client.setInsecure(); // as the version source and the installer; TODO: validate certificates
    client.setTimeout(_timeoutMs);
#ifdef SERIAL_DEBUG
    const uint32_t connectStartMs = millis();
#endif
    const bool connected = client.connect(target.host.c_str(), target.port);
#ifdef SERIAL_DEBUG
    Serial.printf("[ota] connect %s: %s after %lu ms (TLS error %d)\n", target.host.c_str(),
                  connected ? "ok" : "failed", millis() - connectStartMs, client.getLastSSLError());
#endif
    if (!connected)
    {
        // A TLS error has a BearSSL code (-1000: out of memory). 0 means the
        // name lookup or TCP failed, or the handshake hit the TLS client's
        // fixed 15 s timeout: GitHub's download host stalls it now and then
        // (2026-12-27, .specify/bugs/ota-update-failure/fix.md).
        const int tlsError = client.getLastSSLError();
        head.error = tlsError != 0 ? "TLS error " + std::to_string(tlsError) : "connection failed";
        return head;
    }

    // The same User-Agent the ESP8266 core's HTTP client sent before.
    const bool sent = send(client, "GET ") && (!target.targetNeedsSlash || send(client, "/")) &&
                      send(client, url.data() + target.targetBegin, target.targetLength) &&
                      send(client, " HTTP/1.1\r\nHost: ") &&
                      send(client, target.host) && send(client, port) &&
                      send(client, "\r\nUser-Agent: ESP8266HTTPClient\r\nConnection: close\r\n\r\n");
    if (!sent)
    {
        client.stop();
        logHeap("after", target.host);
        head.error = "request not sent";
        return head;
    }

    uint8_t chunk[64]; // small: this runs deep in the 4 KB loop stack
    const char *readError = nullptr; // fixed texts: no allocation in the session
    const uint32_t startMs = millis();
    while (!parser.isComplete() && !parser.failed())
    {
        if (parser.hasLocation() && isRedirectStatus(parser.statusCode()))
        {
            break; // the rest of a redirect's head isn't needed
        }

        const int count = client.read(chunk, sizeof(chunk));
        if (count > 0)
        {
            parser.feed(reinterpret_cast<const char *>(chunk), static_cast<size_t>(count));
            continue;
        }
        if (!client.connected())
        {
            readError = "connection closed before the response head ended";
            break;
        }
        if (millis() - startMs >= _timeoutMs)
        {
            readError = "read timeout";
            break;
        }
        yield(); // let the Wi-Fi stack run while waiting for data
    }
    client.stop();
    logHeap("after", target.host);

    if (parser.failed())
    {
        head.error = parser.error();
        return head;
    }
    if (readError != nullptr)
    {
        head.error = readError;
        return head;
    }

    head.ok = true;
    head.status = parser.statusCode();
    if (parser.hasLocation())
    {
        head.location = parser.location();
    }
    return head;
}
