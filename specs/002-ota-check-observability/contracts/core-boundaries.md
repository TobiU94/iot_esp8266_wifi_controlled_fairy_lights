# Contract: core boundaries

**Feature**: [../spec.md](../spec.md) | **Research**: [../research.md](../research.md)

Contracts between the natively tested core (`lib/OtaUpdater/`) and the ESP8266 adapters,
per constitution Principle I. Plain C++, no Arduino headers. Each contract has a
GoogleMock double in `test/mocks/`, used as a `StrictMock`.

## Changed: `IVersionSource` (research R3)

```cpp
struct VersionFetch
{
    bool ok = false;
    std::string version; // body of version.txt if ok
    std::string error;   // reason if !ok, raw; the core shortens and sanitizes it
};

class IVersionSource
{
public:
    virtual ~IVersionSource() = default;
    virtual VersionFetch fetchAvailableVersion() = 0;
};
```

Adapter `Esp8266VersionSource`: `error` is `HTTPClient::errorToString(code)` for
negative codes, else `"HTTP <code>"` for a non-200 answer. It sets
`http.setTimeout(OtaConfig::HTTP_TIMEOUT_MS)` (5000) explicitly for the HTTP waits;
connect and TLS handshake keep the library's fixed 15 s, so one lookup blocks for at most
about 100 s in the worst case (research R11).

## New: `IWallClock` (research R4, R5)

```cpp
class IWallClock
{
public:
    virtual ~IWallClock() = default;
    // True and the UTC time in seconds since 1970 if the platform has a time;
    // false otherwise. Plausibility is checked by the core, not here.
    virtual bool utcNow(int64_t &epochSeconds) const = 0;
};
```

Adapter `Esp8266WallClock`: `begin()` calls `configTime(0, 0, "pool.ntp.org",
"time.google.com")` once Wi-Fi is up; `utcNow()` reads `time(nullptr)` and returns false
while it is 0. Never blocks.

## New: `ILightState` (research R6)

In its own header `lib/Hal/ILightState.h`, next to `IHal.h`:

```cpp
class ILightState
{
public:
    virtual ~ILightState() = default;
    virtual bool lightsOn() const = 0; // commanded relay state
};
```

Implemented by `RelayController` (the commanded state, Principle II).

## Unchanged: `IFirmwareInstaller`, `IClock`

## `OtaUpdater` public surface

```cpp
OtaUpdater(const BuildInfo &, const char *firmwareUrl,
           IVersionSource &, IFirmwareInstaller &, IClock &,
           IWallClock &, ILightState &,
           uint32_t checkIntervalMs, uint32_t retryBaseMs);

void tick();               // every loop() pass: due checks, waiting install
void checkForUpdateNow();  // /ota/check-now: installs at once, schedule untouched
OtaStatus getUpdateStatus();
const char *getCurrentFirmwareVersion() const;
```

`checkForUpdate()` and `checkForUpdateIfDue()` are removed (replaced by `tick()`).
`OtaStatus` gains `lastCheck`, `nextCheckInSeconds`, `waitingUpdate`, and per record an
age in seconds and an optional UTC time. The JSON is built by the pure formatter in
`lib/OtaStatusJson/` (natively tested) and sent by `LightWebServer`; the ISO 8601
formatting of a UTC time is a pure core function.

## Composition (`src/main.cpp`)

```text
setup():  WiFiManager.autoConnect()  → wallClock.begin()  → (first tick() checks at once)
loop():   server.handleClient(); MDNS.update(); otaUpdater.tick();
```
