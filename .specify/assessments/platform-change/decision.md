# Decision: Move the lamp to an ESP32-family board for memory headroom

- **Slug**: platform-change
- **Decided**: 2026-12-29 (replaces the needs-clarification decision of 2026-12-28)
- **Verdict**: go
- **Artifacts reviewed**: intake.md | research.md | problem.md | concept.md

## Scorecard

| Criterion | Rating | Justification |
|-----------|--------|---------------|
| Problem validity | strong | Measured on the lamp: 240–1,464 B free heap during TLS, installs at the 3rd to 7th attempt, 2 crash restarts in 21 checks (`fix.md`, `test.md`); the planned variants add load to that margin (owner, research: Users & Demand). |
| Evidence strength | adequate | Strong for the problem and, since the proof, for the fix's memory and OTA claims on a classic ESP32 (on-device, 2026-12-28/29: 21/21 checks, 12/12 installs at the first attempt, ≥ 130,832 B free during TLS, old image kept after 3 interrupted installs). Not stronger, because it was a test sketch, not the lamp firmware; one chip family only (the planned second-family comparison wasn't run); a reset, not a real power cut; no relay-pin check at boot. |
| Value vs. inaction | strong | Inaction keeps the retries and the crash-induced light changes, and each variant shrinks the margin further (problem.md: Cost of Inaction). The proof shows about 90× the lamp's TLS margin. |
| Feasibility / appetite | adequate | Medium appetite (a few weeks). Core logic and its 511 native tests carry over; about 1,860 lines of adapters are rewritten; the ESP32 core follows GitHub's redirects natively. The flash layout needs choosing: the test sketch alone fills 79.4 % of a default app slot. |
| Strategic fit | strong | Uses the contract layer of Principle I as intended; meets Principle III's reliable unattended OTA; Principle VIII's ESP8266 limits need a MINOR amendment, which belongs to the change. |
| Risk posture | adequate | Key risks are identified, with mitigations named but not yet shown: the partition layout can only be set by USB (choose it before the first flash), WiFiManager's workarounds may differ on the ESP32, the relay pin's level at boot, the one ESP8266 lamp must be rebuilt before the first ESP32 release, and a real power cut during a flash write is untested. |

## Verdict & Rationale

**Go.** The earlier verdict was blocked only on the unmeasured memory margin of a new board.
That is now measured on the device: during secure connections and full OTA installs from a
GitHub release, the classic ESP32 keeps over 130 KB free, compared with the lamp's 240–1,464 B.
Every check and install worked, and an interrupted install left the old firmware running. With
problem validity and value strong and evidence adequate, Option C meets the gate. The remaining
unknowns concern how the port is done, not whether it is worth doing, so they belong in the
spec: which ESP32-family board, its flash layout, its relay pin and the setup portal's behavior.

The concept planned a comparison of two chip families. Only the ESP32 was measured. It cleared
the bar by a wide margin, and the D1 mini form factor (the relay shield plugs straight in)
already favored the ESP32 family. So the go is for **the ESP32 family**, and the Pico 2 W
comparison is dropped as unnecessary. If the owner still wants that comparison, it can run
before the spec's board choice without reopening this decision.

## If needs-clarification

- Not applicable.

## If go — Handoff to `/speckit-specify`

- **Problem**: During TLS sessions to GitHub the ESP8266 lamp has under 1.6 KB of heap to spare,
  so OTA installs need several attempts and crashes restart the lamp with its lights off; the
  planned lamp variants must not inherit that shortage.
- **Chosen approach**: Option C. Move the lamp firmware to an ESP32-family board. Keep the core
  logic and contracts, rewrite the adapters (`lib/Esp8266*`, `lib/Hal/Esp8266Hal.h`,
  `lib/LightWebServer/`), switch the PlatformIO environments and the release build, and rebuild
  the one lamp by USB. Retire the ESP8266 build.
- **In scope**:
  - choosing the board: a D1-mini-form ESP32 ("ESP32 D1 mini", Lolin C3/S3 Mini) that takes
    the existing relay shield, or the DevKit with three wires;
  - the relay GPIO, quiet at boot;
  - a partition layout with room for the full firmware plus growth, fixed before the first
    flash;
  - adapters for Wi-Fi and the setup portal, settings storage, the restart marker, TLS, the
    OTA installer, the web server and mDNS;
  - deciding whether `lib/HttpRedirect/` is still needed;
  - CI and release assets;
  - a MINOR constitution amendment of Principle VIII;
  - updates to CLAUDE.md, the README and `docs/hardware.md`;
  - re-running the on-device checks of specs 002–005 on the new board;
  - the order of the rebuild and the first ESP32 release, so the ESP8266 lamp never sees an
    ESP32 image.
- **Out of scope**:
  - the variants' features;
  - any change to behavior, endpoints or the HA interface;
  - the release host;
  - certificate validation (a separate spec);
  - Matter or Thread;
  - keeping an ESP8266 build;
  - core restructuring beyond what the adapters need;
  - Options B and D.
- **Success metrics**:
  - OTA installs at the first attempt, N of N, on the lamp firmware;
  - 0 crashes or restarts during checks and installs;
  - lowest free heap during TLS well above 3–4 KB (the proof: about 130 KB);
  - free heap and flash left for the variants;
  - 0 stalled TLS handshakes;
  - lights off from power-on (spec 004 FR-010).
- **Carried-forward open questions**:
  - [NEEDS CLARIFICATION: Which board: a D1-mini-form ESP32 with the shield plugged in, or the
    DevKit with wires? And which chip: classic ESP32, C3 or S3?]
  - [NEEDS CLARIFICATION: The partition layout and the flash reserve for the variants.]
  - [NEEDS CLARIFICATION: The first-attempt target N and its test conditions.]
  - [NEEDS CLARIFICATION: The headroom target after a variant's features are added.]
  - [NEEDS CLARIFICATION: Do the WiFiManager 2.0.17 workarounds (spec 004 R1, R3, R6) still
    apply on the ESP32 core, or in what form?]
  - [NEEDS CLARIFICATION: Should a real power cut during a flash write be tested, beyond the
    EN-reset test?]
  - [NEEDS CLARIFICATION: Will anyone other than the owner run the lamps?]
  - The relay pin's level at boot is checked per board, with no relay load, under the agreed
    mains rule.
  - Wi-Fi and broker settings are entered again once on the rebuilt lamp.
  - The proof's temporary test repository was deleted after the decision; a repeat download
    test needs a new one.
