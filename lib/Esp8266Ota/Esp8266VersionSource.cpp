#include "Esp8266VersionSource.h"
#include <string>
#include <utility>

#include <Arduino.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>

#include "Esp8266ResponseHeadSource.h"
#include "HttpsUrl.h"
#include "RedirectFollower.h"
#include "ota_config.h"
#include "ReleaseVersion.h"

namespace
{
    // At most this many bytes of version.txt are read; a longer body is cut
    // off here instead of being buffered whole (the lamp has only a few dozen
    // KB of free heap). It must stay larger than ReleaseVersion::MAX_LENGTH:
    // then a cut-off body is always too long for a release version, and the
    // core rejects it as invalid instead of reading a valid-looking prefix.
    constexpr size_t MAX_RESPONSE_BYTES = 64;
    static_assert(MAX_RESPONSE_BYTES > ReleaseVersion::MAX_LENGTH,
                  "a cut-off version.txt must never fit a release version");

    // A Print target for HTTPClient::writeToPrint() that keeps the first
    // MAX_RESPONSE_BYTES bytes. Once full, it reports that it can never take
    // more (no output timeout), so the core's stream copy stops reading.
    class BoundedBody : public Print
    {
    public:
        size_t write(uint8_t c) override
        {
            return write(&c, 1);
        }

        size_t write(const uint8_t *buffer, size_t size) override
        {
            const size_t room = MAX_RESPONSE_BYTES - _length;
            const size_t count = size < room ? size : room;
            memcpy(_data + _length, buffer, count);
            _length += count;
            return count;
        }

        int availableForWrite() override
        {
            return static_cast<int>(MAX_RESPONSE_BYTES - _length);
        }

        bool outputCanTimeout() override
        {
            return false;
        }

        bool isFull() const
        {
            return _length == MAX_RESPONSE_BYTES;
        }

        // The body with leading and trailing whitespace removed (CI writes
        // version.txt with echo, which adds a newline).
        std::string trimmed() const
        {
            size_t begin = 0;
            size_t end = _length;
            while (begin < end && isspace(static_cast<unsigned char>(_data[begin])))
            {
                ++begin;
            }
            while (end > begin && isspace(static_cast<unsigned char>(_data[end - 1])))
            {
                --end;
            }
            return std::string(_data + begin, end - begin);
        }

    private:
        char _data[MAX_RESPONSE_BYTES];
        size_t _length = 0;
    };
}

Esp8266VersionSource::Esp8266VersionSource(const char *versionUrl, uint16_t timeoutMs)
    : _versionUrl(versionUrl), _timeoutMs(timeoutMs) {};

VersionFetch Esp8266VersionSource::fetchAvailableVersion()
{
    // The lookup blocks loop(); its duration is logged so the limit in
    // research R11 can be checked on the lamp (quickstart step 11).
    Serial.println("Fetching version.txt");
    const uint32_t startMs = millis();

    const VersionFetch fetch = fetchOnce();

    const uint32_t durationMs = millis() - startMs;
    if (fetch.ok)
    {
        Serial.printf("version.txt: ok after %u ms\n", durationMs);
    }
    else
    {
        Serial.printf("version.txt: failed (%s) after %u ms\n", fetch.error.c_str(), durationMs);
    }
    return fetch;
}

VersionFetch Esp8266VersionSource::fetchOnce()
{
    // GitHub's redirects carry a 4 KB header that the core's HTTP client
    // can't store, so the redirects are followed first with a streaming
    // parser; the HTTP client then reads only the final host's small head
    // (.specify/bugs/ota-update-failure). The two steps run one after the
    // other, in separate frames: nested, they left the 4 KB loop stack only
    // 32 bytes when called from the /ota/status handler (2026-12-27).
    VersionFetch fetch;
    std::string finalUrl;
    if (!findFinalUrl(finalUrl, fetch.error))
    {
        return fetch;
    }
    return download(std::move(finalUrl));
}

bool Esp8266VersionSource::findFinalUrl(std::string &finalUrl, std::string &error)
{
    Esp8266ResponseHeadSource heads(_timeoutMs);
    UrlResolution target = resolveFinalUrl(heads, _versionUrl, MAX_REDIRECTS, OtaConfig::REDIRECT_HOST);
    if (!target.ok)
    {
        error = target.error;
        return false;
    }
    // Only the host: the final URL carries a signature.
    Serial.printf("version.txt: %d redirect(s) to %s\n", target.redirects, hostOf(target.url).c_str());
    // Status 0: the final host wasn't requested yet; the download does that.
    if (target.status != 0 && target.status != HTTP_CODE_OK)
    {
        char status[sizeof("HTTP -2147483648")];
        snprintf(status, sizeof(status), "HTTP %d", target.status);
        error = status;
        return false;
    }
    finalUrl = std::move(target.url);
    return true;
}

VersionFetch Esp8266VersionSource::download(std::string finalUrl)
{
    VersionFetch fetch;

    WiFiClientSecure client;
    client.setInsecure(); // TODO: ultimately replace by safe connection

    // HTTPClient keeps its own copy of the URL; ours is released before the
    // TLS session starts, to leave it the most heap.
    HTTPClient http;
    {
        const String url(finalUrl.c_str());
        std::string().swap(finalUrl);
        http.begin(client, url);
    }
#ifdef SERIAL_DEBUG
    Serial.printf("[heap %lu ms] version.txt download: free %u, largest block %u\n", millis(), ESP.getFreeHeap(),
                  ESP.getMaxFreeBlockSize());
#endif
    http.setTimeout(_timeoutMs); // explicit HTTP waits; connect/TLS keep the TLS client's 15 s
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setRedirectLimit(3);

    const int httpCode = http.GET();

    if (httpCode != HTTP_CODE_OK)
    {
        // Negative codes are the client's own errors (connection refused,
        // read timeout ...); positive ones are the server's HTTP status.
        if (httpCode < 0)
        {
            fetch.error = HTTPClient::errorToString(httpCode).c_str();
        }
        else
        {
            char status[sizeof("HTTP -2147483648")];
            snprintf(status, sizeof(status), "HTTP %d", httpCode);
            fetch.error = status;
        }
        Serial.printf("Version request failed: HTTP %d\n", httpCode);
        http.end(); // ensure clean shutdown of HTTPClient, even if request failed
        return fetch;
    }

    BoundedBody body;
    const int bytesRead = http.writeToPrint(&body);
    http.end();

    // A full buffer means the body was at least MAX_RESPONSE_BYTES long. The
    // copy then reports an error because it stopped early; that is expected,
    // and the cut-off body is passed on for the core to reject.
    if (bytesRead < 0 && !body.isFull())
    {
        fetch.error = HTTPClient::errorToString(bytesRead).c_str();
        Serial.printf("Version response read failed: %s\n", fetch.error.c_str());
        return fetch;
    }

    fetch.ok = true;
    fetch.version = body.trimmed();
    return fetch;
}
