#pragma once

#include <cstdint>

// Times of the Home Assistant link (specs/003-home-assistant-integration,
// data-model.md "LinkTimes"). Each can be changed for on-device trial runs
// with -D HA_<NAME>=<value>, for example through PLATFORMIO_BUILD_FLAGS;
// release builds use the defaults. An empty value falls back to the
// default, as in wifi_config.h.

// Wait after the first failed attempt to reach the broker; it doubles up to
// RETRY_MAX_MS (FR-015: 5 s, 10 s, 20 s, then 30 s).
#if !defined(HA_RETRY_FIRST_MS) || (HA_RETRY_FIRST_MS + 0) == 0
#undef HA_RETRY_FIRST_MS
#define HA_RETRY_FIRST_MS 5000UL
#endif

#if !defined(HA_RETRY_MAX_MS) || (HA_RETRY_MAX_MS + 0) == 0
#undef HA_RETRY_MAX_MS
#define HA_RETRY_MAX_MS 30000UL
#endif

// Wait after a refused login or with invalid stored settings: waiting won't
// fix them, so the lamp asks rarely (FR-015).
#if !defined(HA_SLOW_RETRY_MS) || (HA_SLOW_RETRY_MS + 0) == 0
#undef HA_SLOW_RETRY_MS
#define HA_SLOW_RETRY_MS 300000UL
#endif

// MQTT keepalive. The broker drops the lamp after 1.5 times this without a
// packet, so a blocked loop() of up to 15 s (a normal update check) doesn't
// make the lamp unavailable in HA (research R3).
#if !defined(HA_KEEPALIVE_S) || (HA_KEEPALIVE_S + 0) == 0
#undef HA_KEEPALIVE_S
#define HA_KEEPALIVE_S 30
#endif

// Bounds of one connection attempt in the adapter (research R2): DNS and TCP
// connect, and the wait for the broker's reply (PubSubClient counts whole
// seconds, at least 1).
#if !defined(HA_CONNECT_TIMEOUT_MS) || (HA_CONNECT_TIMEOUT_MS + 0) == 0
#undef HA_CONNECT_TIMEOUT_MS
#define HA_CONNECT_TIMEOUT_MS 300
#endif

#if !defined(HA_REPLY_TIMEOUT_S) || (HA_REPLY_TIMEOUT_S + 0) == 0
#undef HA_REPLY_TIMEOUT_S
#define HA_REPLY_TIMEOUT_S 1
#endif

struct HaConfig
{
    static constexpr uint32_t RETRY_FIRST_MS = HA_RETRY_FIRST_MS;
    static constexpr uint32_t RETRY_MAX_MS = HA_RETRY_MAX_MS;
    static constexpr uint32_t SLOW_RETRY_MS = HA_SLOW_RETRY_MS;
    static constexpr uint16_t KEEPALIVE_S = HA_KEEPALIVE_S;
    static constexpr uint32_t CONNECT_TIMEOUT_MS = HA_CONNECT_TIMEOUT_MS;
    static constexpr uint16_t REPLY_TIMEOUT_S = HA_REPLY_TIMEOUT_S;
};
