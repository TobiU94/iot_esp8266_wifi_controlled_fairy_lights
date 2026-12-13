#pragma once

#ifndef OTA_CHECK_INTERVAL_MS
#define OTA_CHECK_INTERVAL_MS (24UL * 60UL * 60UL * 1000UL)
#endif

struct OtaConfig
{
    static constexpr const char *VERSION_URL = "https://github.com/TobiU94/iot_esp8266_wifi_controlled_fairy_lights/releases/latest/download/version.txt";
    static constexpr const char *FIRMWARE_URL = "https://github.com/TobiU94/iot_esp8266_wifi_controlled_fairy_lights/releases/latest/download/firmware.bin";
    static constexpr unsigned long CHECK_INTERVAL_MS = OTA_CHECK_INTERVAL_MS;

    // Bound of each network wait of a version lookup (connect, TLS handshake,
    // response). With DNS (10 s, fixed) and GitHub's redirect to a second
    // host, one lookup blocks for at most about 60 s, typically 2-4 s
    // (specs/002-ota-check-observability/research.md R11).
    static constexpr unsigned int HTTP_TIMEOUT_MS = 5000;
};