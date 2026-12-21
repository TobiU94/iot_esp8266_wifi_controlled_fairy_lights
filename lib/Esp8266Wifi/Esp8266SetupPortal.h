#pragma once

#include <WiFiManager.h>

#include "WifiDependencies.h"

// ISetupPortal on WiFiManager 2.0.17, pinned exactly in platformio.ini
// because this adapter works around its internals (research R1, R6, R6a).
//
// The setup network FairyLight-Setup is open (no password); see README.
// process() may block up to about 22 s while submitted details are tried
// (setSaveConnectTimeout(20) plus WiFiManager's 2 s close delay; research R5,
// FR-013 exception). close() blocks about 1 s (WiFiManager's shutdown delay).
// Neither happens after the first join of a boot.
//
// Verification: on-device, quickstart §3 and §4: passed 2026-12-16 and
// 2026-12-21 (specs/004-wifi-reconnect/tasks.md T034, T035).
class Esp8266SetupPortal : public ISetupPortal
{
public:
    explicit Esp8266SetupPortal(const IWifiStation &station);
    ~Esp8266SetupPortal() override;

    void open() override;
    void close() override;
    bool isOpen() const override;
    bool hasClient() const override;
    PortalResult process() override;

private:
    // Keeps the saved network's details in RAM, so a failed new network can
    // be undone (research R6). Never printed.
    void rememberSavedNetwork();
    void restoreSavedNetwork();
    void forgetBuffers();

    const IWifiStation &_station;
    WiFiManager _manager;
    bool _open = false;
    bool _configured = false;

    bool _hadSavedNetwork = false;
    char _savedSsid[33] = {};
    char _savedPassword[65] = {};
};
