# Concept: Memory headroom for reliable OTA and the planned lamp variants

- **Slug**: platform-change
- **Created**: 2026-12-28 (revised the same day: shortlist widened at the owner's request)
- **Recommended option**: C — Move to a new board, chosen by a comparative proof (no board
  chosen yet)

The owner's criteria for a new board: inexpensive, resolves the shortage, future-proof; any
board family (research, Users & Demand). Options C and D below are families of approaches;
within C, the board is left open on purpose.

## Options

### Option A — Do nothing (keep the ESP8266 and the retries)

- **Sketch**: The lamp stays as released in `v0.8.0`. Updates install after a few attempts
  through the updater's retry; a failed download never replaces the firmware. The variants are
  built on the same board and the same margin.
- **Appetite**: none.
- **Trade-offs**: costs nothing now and keeps all verified behavior. It meets none of the goals:
  installs stay at 3–7 attempts, crashes keep switching the lights off, and every variant feature
  shrinks a TLS margin of 240–1,464 B (`fix.md`). Likely outcome: a variant's release stops
  installing by OTA and has to be fixed by USB.
- **Rabbit holes**: none to build; the risk is deferred to the variants.

### Option B — Free heap on the ESP8266 (smallest thing that could work)

- **Sketch**: Keep the hardware. Apply the savings already listed in the bug's follow-ups:
  constant log texts move from RAM to flash, the three status replies share one buffer, and a
  manual update check runs from the main loop instead of inside the web request. Measure the
  lowest free heap during each TLS session before and after.
- **Appetite**: small (days), if the savings land as listed.
- **Trade-offs**:
  - **Wins:** no hardware work, no port, no re-verification; helps today's lamp at once.
  - **Sacrifices:** a one-off few KB at best. The TLS session's 16.7 KB buffer and 6.2 KB stack
    are fixed, and about 32 KB is free outside TLS. Every variant feature spends from the same
    pool, so the shortage returns. Doesn't meet the "lasting headroom" goal.
  - **Risk:** the savings are untried; the gain may fall short of the 3–4 KB target.
- **Rabbit holes**: an open-ended memory hunt with every variant.

### Option C — Move to a new board with ample RAM

- **Sketch**: The lamp gets a new controller board with hundreds of KB of RAM instead of about
  80 KB. On the outside everything stays the same: relay, web endpoints, Home Assistant, Wi-Fi
  setup portal and OTA from GitHub Releases. The core logic and its tests carry over; the
  hardware adapters are rewritten for the new board's framework; the release pipeline builds for
  it. The one existing lamp is rebuilt and flashed once by USB. The variants start with ample
  headroom.

  **The board is chosen by a comparative proof, not up front.** Candidates (research, Candidate
  Platforms):

  | Candidate | Why it is on the list | Its main question |
  |---|---|---|
  | **ESP32-C3** | Cheapest (~€2–4); WiFiManager-supported family | Enough GPIOs for the variants? |
  | **ESP32-C6** or **ESP32-S3** | Most future-proof radio (C6: Wi-Fi 6, Thread/Matter) or most pins and maturity (S3) | C6: maturity and tooling (Arduino core 3.x); S3: price |
  | **Raspberry Pi Pico 2 W** | Its Arduino core mirrors the ESP8266 API (BearSSL, web server, EEPROM emulation): possibly the smallest port; long production commitments | No WiFiManager (setup portal); OTA via a staged image in the file system; community PlatformIO platform |

  **Form factor counts now** (photos, 2026-12-28): the lamp is a Wemos D1 mini with a D1 mini
  relay shield. D1-mini-compatible ESP32-family boards ("ESP32 D1 mini", Lolin C3/S3 Mini) take
  the shield as is; the Pico 2 W and DevKit-style boards need three wires or an adapter. That
  tilts the choice towards the ESP32 family, but doesn't decide it.

  The proof takes two boards from different families (the classic ESP32 DevKit already on the
  owner's desk, and for example a Pico 2 W or an ESP32-C3 board, about €3–7) and measures the same things on both: the lowest free heap during a TLS
  session to GitHub and during a full OTA install of a `0.8.0`-sized image, how its OTA scheme
  behaves when an install is interrupted, the pin levels at power-on, how the relay shield
  connects, and how much adapter code would have to change. The results go into
  `research.md` and decide the board.
- **Appetite**: medium (a few weeks), as a budget: the proof about 3–4 days for two boards, then
  the adapters ported in small PRs, then the lamp rebuilt and re-verified on the device (specs
  002–005 checks). Confidence in the size is low to medium; the port's share depends on the board
  (ESP32 family: different storage, OTA and TLS library; Pico: no WiFiManager).
- **Trade-offs**:
  - **Wins:** meets the goals for today's lamp *and* the variants. Memory stops being the
    constraint for features; likely more pins for buttons; room for certificate validation
    later; a comparison instead of a confirmation of a guess.
  - **Sacrifices:** every adapter (about 1,860 lines) and every on-device verification is redone;
    the ESP8266 library workarounds stop counting as evidence; hardware time to open and rewire
    the lamp; the proof costs a few days and two boards.
  - **Risks:** power-on behavior (lights off from power-on, spec 004 FR-010), the relay module's
    logic level and its connection to a board with a different pin layout, Wi-Fi and broker settings to enter again once, and tooling that
    depends on community-maintained PlatformIO platforms for most candidates.
- **Rabbit holes**:
  - **Analysis paralysis:** five plausible boards. The proof's two-board limit and fixed
    measurements stop the comparison from becoming open-ended.
  - **Setup portal:** WiFiManager's internals that `lib/Esp8266Wifi` works around (spec 004
    R1, R3, R6) may behave differently on the ESP32 core, and there is no WiFiManager on the Pico.
  - **OTA scheme vs. Principle III:** each family recovers from an interrupted install in its
    own way (A/B partitions vs. staged image). It must be shown on the device, not assumed.
  - **Mixed fleet:** an ESP8266 lamp that still checks `releases/latest` when the first
    new-board `firmware.bin` is published would try to install the wrong chip's firmware.
    Rebuild the one lamp first, or change the asset name.
  - **Keeping both boards:** doubles builds, CI, assets and checks. Retire the ESP8266 build.
  - **Governing documents:** constitution Principle VIII names the ESP8266's limits;
    `CLAUDE.md`, env and adapter names say ESP8266. A MINOR amendment and doc updates belong to
    the change.
  - **Scope creep:** certificate validation, Matter, new features or core restructuring "while
    we're at it".

### Option D — Take TLS off the lamp, keep the ESP8266

- **Sketch**: The lamp no longer opens TLS sessions for updates. Either a device in the home
  (Home Assistant or a small server) fetches each release from GitHub and pushes it to the lamp
  over the local network, or the lamp downloads a signed image over plain HTTP from a mirror and
  checks its signature itself.
- **Appetite**: small to medium (one to a few weeks), mostly the update path and the mirror or
  push service.
- **Trade-offs**:
  - **Wins:** no new hardware; removes the TLS memory peak, the cause of today's crashes; a
    signed image is a real integrity check, which `setInsecure()` isn't today.
  - **Sacrifices:** breaks the non-goal "release host stays GitHub Releases" and the lamp's
    self-contained unattended update; a second device or a mirror becomes part of every update
    and must stay up. It doesn't give the variants general memory headroom: the 32 KB pool
    stays.
- **Rabbit holes**: hosting and securing the mirror or the push service; key handling for
  signing in CI; what happens when the helper device is down.

## Recommendation

**Option C, with the board chosen by the comparative proof.** It is the only option that meets
both of the owner's needs: reliable OTA on today's lamp, and headroom for the planned variants
(research, Users & Demand). Option B helps today's lamp but can't make lasting headroom. Option
D removes the TLS peak but breaks a non-goal, adds an always-on dependency, and leaves the
variants squeezed. Option A meets no goal.

Within C, no board is chosen. All shortlisted boards are believed to clear the 23 KB TLS
requirement by a wide margin, so the decision rests on what the research hasn't measured:
the real heap margin during a GitHub OTA install, the OTA scheme's recovery behavior, the relay
shield's connection, power-on pin levels, porting effort and tooling. The proof compares two families on
exactly those points. If neither board shows a clear margin, the decision falls back to Option
B, with D as the alternative if the owner accepts a helper device.

Option B's savings should not be done before C: they would be thrown away with the ESP8266
adapters. The ESP8266 build should be retired, not kept alongside.

## Out of Scope (for the recommended option)

- Designing the variants' extra features; they get their own specs on the new board.
- Any change to the lamp's functional behavior, HTTP endpoints, Home Assistant interface, Wi-Fi
  setup flow or release versioning.
- Changing the release host (GitHub Releases).
- Certificate validation for the TLS connections (enabled by the headroom, but its own spec).
- Matter/Thread support, even if the chosen board offers it.
- Keeping an ESP8266 build alongside the new one.
- Restructuring the core logic or the contracts beyond what the new adapters need.
- Options B's and D's changes.

## Assumptions to Validate

- Each board tested in the proof keeps a heap margin well above 3–4 KB (likely tens of KB) during
  a GitHub TLS session and a full OTA install. (Unmeasured today.)
- The chosen board's OTA scheme leaves the old firmware running after an interrupted install
  (Principle III), shown on the device.
- The chosen board's Arduino core and libraries (setup portal, MQTT, JSON, web server, mDNS,
  storage) cover what the adapters need, with at most small changes to the contracts.
- The chosen board can hold the relay off from power-on (spec 004 FR-010), with its boot-time pin
  levels documented.
- It drives the existing relay shield (by jumper wires, an adapter or a compatible form
  factor) and runs on USB power. Fit is no requirement: the board sits in the wooden base plate.
- Its OTA layout has room for an update image with margin for the variants' growth.
- Its PlatformIO platform is maintained well enough for a project that pins tool versions.
- The owner accepts re-entering Wi-Fi and broker settings once on the rebuilt lamp.
- The one ESP8266 lamp is rebuilt before the first new-board release is published.
- Prices and board sizes in the shortlist hold (from general knowledge, not checked).
