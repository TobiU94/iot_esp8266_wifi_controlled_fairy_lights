#pragma once

#ifndef OTA_CHECK_INTERVAL_MS
#define OTA_CHECK_INTERVAL_MS (24UL * 60UL * 60UL * 1000UL)
#endif

// Wait before the first retry after a failed automatic check; it doubles with
// each further failure, up to OTA_CHECK_INTERVAL_MS. Optional in debug builds:
// an unset environment variable reaches the compiler as an empty value, which
// falls back to the default here.
#if !defined(OTA_RETRY_BASE_MS) || (OTA_RETRY_BASE_MS + 0) == 0
#undef OTA_RETRY_BASE_MS
#define OTA_RETRY_BASE_MS 60000UL
#endif

struct OtaConfig
{
    static constexpr const char *VERSION_URL = "https://github.com/TobiU94/iot_esp8266_wifi_controlled_fairy_lights/releases/latest/download/version.txt";
    static constexpr const char *FIRMWARE_URL = "https://github.com/TobiU94/iot_esp8266_wifi_controlled_fairy_lights/releases/latest/download/firmware.bin";
    // The host whose redirects the lamp reads itself: their 4 KB header is
    // more than the core's HTTP client can store. The first URL on another
    // host goes to the HTTP client, which follows any further redirects
    // (.specify/bugs/ota-update-failure).
    static constexpr const char *REDIRECT_HOST = "github.com";
    static constexpr unsigned long CHECK_INTERVAL_MS = OTA_CHECK_INTERVAL_MS;
    static constexpr unsigned long RETRY_BASE_MS = OTA_RETRY_BASE_MS;

    // Bound of the HTTP client's waits for a version lookup's response header
    // and body. Connect and TLS handshake keep the ESP8266 TLS client's fixed
    // 15 s, and DNS its fixed 10 s; with GitHub's redirect to a second host,
    // one lookup blocks for at most about 100 s, measured 3-4 s normally
    // (specs/002-ota-check-observability/research.md R11).
    static constexpr unsigned int HTTP_TIMEOUT_MS = 5000;
};