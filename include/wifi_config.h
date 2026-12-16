#pragma once

#include <cstdint>

// Times of the Wi-Fi supervisor (specs/004-wifi-reconnect, data-model.md "Times").
// Each can be shortened for on-device trial runs with -D WIFI_<NAME>=<ms>, for
// example through PLATFORMIO_BUILD_FLAGS (quickstart.md); release builds use
// the defaults. An empty value falls back to the default, as in ota_config.h.

// How long the lamp tries its saved network at power-on before it opens the
// setup network (research R4).
#if !defined(WIFI_FIRST_ATTEMPT_MS) || (WIFI_FIRST_ATTEMPT_MS + 0) == 0
#undef WIFI_FIRST_ATTEMPT_MS
#define WIFI_FIRST_ATTEMPT_MS 30000UL
#endif

// Interval of the explicit join attempts while not joined; keeps the rejoin
// within 2 minutes (spec FR-003, research R3).
#if !defined(WIFI_RETRY_INTERVAL_MS) || (WIFI_RETRY_INTERVAL_MS + 0) == 0
#undef WIFI_RETRY_INTERVAL_MS
#define WIFI_RETRY_INTERVAL_MS 30000UL
#endif

// How long the setup network stays open when a saved network exists but can't
// be reached at power-on: 5 minutes, once per power-on (owner decision Q1).
#if !defined(WIFI_PORTAL_WINDOW_MS) || (WIFI_PORTAL_WINDOW_MS + 0) == 0
#undef WIFI_PORTAL_WINDOW_MS
#define WIFI_PORTAL_WINDOW_MS 300000UL
#endif

// Time offline, with the lights off, before the lamp restarts itself as a last
// resort: 1 hour (owner decision Q3, spec FR-012).
#if !defined(WIFI_SELF_RESTART_MS) || (WIFI_SELF_RESTART_MS + 0) == 0
#undef WIFI_SELF_RESTART_MS
#define WIFI_SELF_RESTART_MS 3600000UL
#endif

struct WifiConfig
{
    static constexpr uint32_t FIRST_ATTEMPT_MS = WIFI_FIRST_ATTEMPT_MS;
    static constexpr uint32_t RETRY_INTERVAL_MS = WIFI_RETRY_INTERVAL_MS;
    static constexpr uint32_t PORTAL_WINDOW_MS = WIFI_PORTAL_WINDOW_MS;
    static constexpr uint32_t SELF_RESTART_MS = WIFI_SELF_RESTART_MS;
};
