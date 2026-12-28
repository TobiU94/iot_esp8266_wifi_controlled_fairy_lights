# Idea Intake: Use an established C++ JSON library

- **Slug**: json-framework
- **Created**: 2026-12-27
- **Source**: pasted text (via `/speckit-assess-intake`), with a pointer to this repository
- **Type**: exploration

## Idea (as captured)

> "As we are concerned with json representations and stuff in this solution,
> does it make sense to utilize an established json framework for C++ like
> nlohmann or stuff"

## Restated

The idea is to find out whether the firmware should build and/or parse its
JSON with an established third-party C++ JSON library (nlohmann/json was
named as an example) and stop writing it by hand.

## Origin & Context

- **Raised by**: the project owner, 2026-12-27.
- **Trigger**: [NEEDS CLARIFICATION: was there a specific bug, an escaping
  concern, upcoming JSON work (for example new endpoints or MQTT payloads),
  or is this general hygiene?]

### Where JSON appears in the repository today (recorded, not evaluated)

- `/ota/status` body: `lib/OtaStatusJson/`
- `/wifi/status` body: `lib/WifiStatusJson/`
- `/ha/status` body: `lib/HaStatusJson/`
- Home Assistant MQTT discovery config and payloads: `lib/HaLink/HaMessages.*`
  (comments mention JSON escaping of the firmware version)
- `lib/OtaUpdater/OtaUpdater.cpp`: `sanitizeText()` replaces `"`, `\` and
  non-printable characters with `?` so error text "can be written into JSON
  without escaping"
- `lib/LightWebServer/LightWebServer.cpp` serves the bodies above
- `platformio.ini` currently pins no JSON library; existing dependencies
  (WiFiManager, PubSubClient, GoogleTest) are pinned exactly, with on-device
  checks required before an update
- Core logic must compile in `-e native` with `std::string` and no Arduino
  headers (constitution Principle I, CLAUDE.md architecture table)

## First-Glance Unknowns

- [NEEDS CLARIFICATION: Is the scope generating JSON only, or also parsing
  it (for example the OTA version source's response, or MQTT commands)?]
- [NEEDS CLARIFICATION: Which candidate libraries are in scope: nlohmann/json
  only, or also embedded-oriented ones (for example ArduinoJson)?]
- [NEEDS CLARIFICATION: What flash, RAM and heap-fragmentation budget does the
  ESP8266 (NodeMCU v2) have left, given OTA needs room for a second image?]
- [NEEDS CLARIFICATION: Does a candidate library build with the ESP8266
  toolchain (xtensa GCC 10.3, gnu++17, exceptions/RTTI settings) and with the
  native test environment alike?]
- [NEEDS CLARIFICATION: Would the change alter any byte of the existing JSON
  bodies or MQTT payloads that Home Assistant or other clients rely on?]
- [NEEDS CLARIFICATION: Which known problems (escaping, maintainability, test
  effort) would it solve, and are any of them present today?]
- [NEEDS CLARIFICATION: How does a new third-party dependency fit the
  constitution's rules on dependencies and the unattended OTA path?]
