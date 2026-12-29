# Idea Intake: Replace the ESP8266 base board for more memory headroom

- **Slug**: platform-change
- **Created**: 2026-12-28
- **Source**: pasted text
- **Type**: exploration

## Idea (as captured)

> "When implementing spec 005 we ran in the situation that OTA updated failed because of very
> narrow storage margins. So yesterday the option came up whether exchanging the esp8266 base
> board for a different one would give us more headroom. What is your take?"

## Restated

Replace the lamp's ESP8266 board (a Wemos D1 mini, as the photos later showed; the build targets
`board = nodemcuv2`) with a different microcontroller board, so that the firmware has more memory
headroom and OTA updates stop failing for lack of it.

## Origin & Context

- **Raised by**: the project owner, on 2026-12-27 (the "yesterday" of the input).
  [NEEDS CLARIFICATION: whether anyone else took part in the discussion]
- **Trigger**: OTA install failures during the release gate of spec 005
  (`specs/005-arduinojson-formatters/tasks.md`, T042/T045) and the bug
  `.specify/bugs/ota-update-failure/`. What the repository records, without judging it here:
  - The first failure (`Update failed: Wrong HTTP Code`) was GitHub's 4,203-byte redirect
    header, fixed by the `lib/HttpRedirect/` redirect step.
  - After that fix, the bug verification (`.specify/bugs/ota-update-failure/test.md`, result
    *partial*) records that each TLS session leaves under about 1.6 KB of **heap**, so installs
    of `v0.7.0` and `v0.8.0` needed 3 to 7 attempts (stalled handshakes, crashes, an OOM
    restart with `Exception (29)`). The owner accepted that for the release.
  - Firmware build of `0.8.0`: flash 542,409 B (51.9 %), static RAM 42,288 B (51.6 % of
    81,920 B).
  - The input speaks of "storage margins"; the records name heap (RAM) during TLS as the
    tight resource. Which one the idea targets is listed below as an unknown.

## First-Glance Unknowns

- [NEEDS CLARIFICATION: Which margin is meant: heap during TLS (what the records show), flash
  space for the OTA image, or both?]
- [NEEDS CLARIFICATION: Which replacement boards are in view (for example an ESP32 variant),
  or is that open?]
- [NEEDS CLARIFICATION: How many lamps exist or are planned? The on-device notes mention one
  lamp; a board swap means opening each lamp and flashing it by USB once.]
- [NEEDS CLARIFICATION: Must the new board fit the existing bottle, relay wiring and power
  supply?] (Answered later in `research.md`: fit is no requirement, the board sits in the wooden
  base plate; the relay shield is optional.)
- [NEEDS CLARIFICATION: Would lamps on ESP8266 and on the new board coexist, needing two
  firmware builds and two release assets in the OTA flow?]
- [NEEDS CLARIFICATION: Are there alternatives to compare that keep the hardware (for example
  smaller TLS buffers, freeing heap before an install, or a different download host)?]
- [NEEDS CLARIFICATION: How much of the code is ESP8266-specific? The adapters
  (`lib/Esp8266*`, `lib/Hal/Esp8266Hal.h`, `lib/LightWebServer/`) would change; how far the
  contracts and core logic carry over is unconfirmed.]
- [NEEDS CLARIFICATION: Budget, time and appetite for the change; is cost per board a factor?]
- [NEEDS CLARIFICATION: What would count as success, such as OTA installing at the first
  attempt in N of N tries?]
