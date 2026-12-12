# Contract: Test Doubles

Test doubles for the production contracts in `lib/Hal/IHal.h` and
`lib/OtaUpdater/OtaDependencies.h`. These contracts are unchanged. The doubles
must honor them (constitution, Principle IX, Liskov substitution).

## `MockHal` : `IHal` (`test/mocks/MockHal.h`)

| Method | Mocked as | Notes |
|---|---|---|
| `void pinMode(uint8_t pin, uint8_t mode)` | `MOCK_METHOD(void, pinMode, (uint8_t, uint8_t), (override))` | |
| `void digitalWrite(uint8_t pin, uint8_t value)` | `MOCK_METHOD(void, digitalWrite, (uint8_t, uint8_t), (override))` | Values are `IHal::PIN_LOW` or `IHal::PIN_HIGH` |
| `int digitalRead(uint8_t pin)` | `MOCK_METHOD(int, digitalRead, (uint8_t), (override))` | Core logic doesn't call it today. A test that needs it must set `Return(IHal::PIN_LOW or PIN_HIGH)`, and must not present the result as a measured relay state |

Tests use `::testing::StrictMock<MockHal>`.

## `MockVersionSource` : `IVersionSource` (`test/mocks/MockOtaDependencies.h`)

| Method | Mocked as |
|---|---|
| `bool fetchAvailableVersion(std::string &availableVersion)` | `MOCK_METHOD(bool, fetchAvailableVersion, (std::string &), (override))` |

Allowed behaviors:
- **Success**: `DoAll(SetArgReferee<0>(std::string("1.2.4")), Return(true))`.
- **Failure (unavailable)**: `Return(false)`, with the out-parameter left
  untouched.

A small helper `ReturnsVersion("1.2.4")` MAY wrap the success action so tests
read cleanly. Fetching an empty or malformed version is an *invalid* state
(Principle II) that is not yet specified. Tests in this feature don't use it
([research R10](../research.md)).

## `MockFirmwareInstaller` : `IFirmwareInstaller`

| Method | Mocked as |
|---|---|
| `FirmwareUpdateResult install(const char *firmwareUrl)` | `MOCK_METHOD(FirmwareUpdateResult, install, (const char *), (override))` |

- Match the URL with `StrEq(FIRMWARE_URL)`, comparing the content, not the
  pointer.
- Return only values of `FirmwareUpdateResult` (`Failed`, `NoUpdate`,
  `Succeeded`).
- "Never installs" is expressed by `StrictMock` (no expectation) or by
  `EXPECT_CALL(installer, install(_)).Times(0)` where stating it helps the
  reader.

## `FakeClock` : `IClock`

```text
uint32_t currentMs = 0;                      // set by the test
uint32_t millis() const override;            // returns currentMs
```

- It is a fake, not a mock: there are no call expectations, and tests set the
  time directly.
- Its range is the full `uint32_t`, so it wraps after `UINT32_MAX` like the
  ESP8266's `millis()`.
- Renamed from `MockClock`. It now marks `millis()` with `override`, which the
  current spy is missing.

## Removed

The hand-written spies' counters and "last value" fields (`fetchCalls`,
`installCalls`, `lastFirmwareUrl`, `lastPin`, `lastValue`, `lastMode`,
`pinModeCalls`, `digitalWriteCalls`) are removed. GoogleMock expectations
replace them.
