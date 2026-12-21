#pragma once

// Contracts between the Wi-Fi supervisor (core) and the ESP8266 adapters
// (specs/004-wifi-reconnect/contracts/core-boundaries.md). Plain C++, no
// Arduino headers, so the core compiles in the native tests (Principle I).

// The lamp's connection to its saved home network.
class IWifiStation
{
public:
    virtual ~IWifiStation() = default;

    // A home network is saved on the lamp. Never exposes its name or password.
    virtual bool hasSavedNetwork() const = 0;

    // Starts (or restarts) joining the saved network and returns at once; the
    // result shows in isJoined() later. Writes nothing to flash. No effect
    // while joined.
    virtual void tryJoin() = 0;

    // Connected to the saved network and has an address. A router that is
    // off, out of range or a wrong password all read as false.
    virtual bool isJoined() const = 0;
};

// What happened while the setup pages were served.
enum class PortalResult
{
    Idle,             // nothing submitted
    NewNetworkJoined, // new details saved, and the station joined them
    NewNetworkFailed  // new details failed; the old ones are back (or erased
                      // on a lamp never set up); the portal stays open
};

// The lamp's own setup network, FairyLight-Setup.
class ISetupPortal
{
public:
    virtual ~ISetupPortal() = default;

    // Opens the setup network and returns at once. Keeps the station on if a
    // network is saved, leaves it off otherwise.
    virtual void open() = 0;

    // Closes it. Idempotent.
    virtual void close() = 0;

    virtual bool isOpen() const = 0;

    // At least one device is connected to the setup network.
    virtual bool hasClient() const = 0;

    // Serves the setup pages; call on every tick while open. May block up to
    // about 22 s while submitted details are tried; never blocks otherwise.
    virtual PortalResult process() = 0;
};

// Restarting the lamp as a last resort when Wi-Fi stays away (FR-012).
class IRestartControl
{
public:
    virtual ~IRestartControl() = default;

    // This boot follows restartForWifi(); false after a power-on, an OTA
    // restart or any other reset.
    virtual bool startedBySelfRestart() const = 0;

    // Marks the reason and restarts the lamp. Does not return.
    virtual void restartForWifi() = 0;
};
