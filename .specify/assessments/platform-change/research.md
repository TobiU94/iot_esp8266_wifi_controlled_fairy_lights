# Idea Research: Replace the ESP8266 base board for more memory headroom

- **Slug**: platform-change
- **Created**: 2026-12-28
- **Evidence confidence (overall)**: medium to high (high for the problem on the ESP8266,
  measured on the lamp; high for the classic ESP32's memory and OTA behavior, measured on the
  owner's DevKit on 2026-12-28/29; low for the other candidate boards, from general knowledge
  without fetched sources)

## Users & Demand

- There is one lamp (`ESP-7AD611`), next to the owner on USB, and one user, the owner. No other
  lamps or users are recorded. — [source: owner's on-device setup notes, as of 2026-12-27]
  (confidence: high)
- The demand is the owner's own, from observed behavior, not a stated wish: OTA installs during
  the spec 005 release gate needed retries. `v0.7.0` installed at the 5th and at the 7th attempt,
  and `v0.8.0` at the 3rd. — [source: `.specify/bugs/ota-update-failure/test.md`, Checks
  Performed; `fix.md`, Local Verification] (confidence: high)
- The owner already named the ESP32 move as the preferred lasting fix and accepted the ESP8266's
  heap margin only for the release. — [source: `fix.md`, Summary and Follow-ups] (confidence:
  high)
- **Planned lamps:** the owner has "a couple more" in mind, mostly variants of this lamp with
  extra pushbuttons and similar additions, and wants to avoid running into the heap shortage
  again on those. — [source: owner, in the assessment session, 2026-12-28] (confidence: high for
  the intent; the exact number and the extra features aren't fixed yet)
- **Implication to weigh (not a verdict):** the variants add features, and so code, RAM and
  flash, to a platform whose TLS margin is already under 1.6 KB. Freeing heap on the ESP8266 would
  have to cover those additions too. — ASSUMPTION that each variant uses more memory (confidence:
  medium)
- Whether the lamps will be given to other people isn't recorded. — gap (see Gaps)
- **Owner's criteria for a new board:** any board, not only an ESP32, as long as it is
  *inexpensive*, *resolves the memory shortage* and is *future-proof*. The solution space must not
  be narrowed too early. — [source: owner, in the assessment session, 2026-12-28] (confidence:
  high)

## Prior Art

- **Internal: redirect fix (bug `ota-update-failure`).** The lamp now reads GitHub's redirect
  heads byte by byte (`lib/HttpRedirect/`) and dropped the third TLS session. That ended the
  `Wrong HTTP Code` failure and 22 of 23 failed checks, but did not solve the heap margin. —
  [source: `fix.md`, Deviations] (confidence: high)
- **Internal: options for freeing heap on the ESP8266**, listed but not tried: move log formats
  to flash (`PSTR`/`printf_P`; `.rodata` holds 9.8 KB in RAM), share one buffer for the three
  status replies (1.8 KB), run `/ota/check-now` from `loop()` instead of the web handler. Target:
  at least 3–4 KB free at the lowest point of every TLS session. — [source: `fix.md`, Follow-ups]
  (confidence: high that they are listed; the heap they would actually free is unmeasured)
- **Internal: the architecture already plans for a port.** Core logic depends only on contracts
  (constitution Principle I), so it runs in native tests (511 of 511 test cases). — [source:
  `CLAUDE.md` Architecture; `test.md` Regression suite] (confidence: high)
- **Internal: size of the ESP8266-specific code.** The adapters (`lib/Esp8266Ota`,
  `lib/Esp8266Wifi`, `lib/Esp8266Ha`, `lib/Hal/Esp8266Hal.h`, `lib/LightWebServer`) and
  `src/main.cpp` total about 1,860 lines. The rest of `lib/` (contracts and core logic) is about
  4,190 lines. — [source: `wc -l` on the checkout, 2026-12-28] (confidence: high for the count;
  how much of the adapter code an ESP32 core would accept unchanged is an ASSUMPTION)
- **Internal: ESP8266-only APIs in use.** `EEPROM` (14 uses), `ESP.rtcUserMemoryRead/Write`,
  `ESP.getResetInfoPtr`, `ESP.getFreeContStack`, `ESP.getMaxFreeBlockSize`, `ESPhttpUpdate`,
  `ESP8266WebServer`, `ESP8266WiFi`, `ESP8266mDNS`, BearSSL's `setInsecure()`, and the pin name
  `D1` for the relay (`src/main.cpp:39`). — [source: `grep` over `lib/` and `src/`] (confidence:
  high)
- **Internal: pinned library internals.** `lib/Esp8266Wifi` works around WiFiManager 2.0.17's
  internals (spec 004 research R6a), and `lib/Esp8266Ha` relies on PubSubClient 2.8's blocking
  bounds (spec 003 research R1–R4). Each pin is to be updated "only with an on-device check". —
  [source: `platformio.ini` comments] (confidence: high that they are tied to versions; whether
  they behave the same on an ESP32 core is unknown)
- **External: the ESP32 Arduino core offers counterparts** (`WiFi`, `WebServer`, `ESPmDNS`,
  `HTTPUpdate`, `WiFiClientSecure` on mbedTLS, `Preferences`/NVS, `RTC_NOINIT_ATTR` memory), and
  WiFiManager, PubSubClient and ArduinoJson support the ESP32. — ASSUMPTION (general knowledge,
  not fetched) (confidence: medium)
- **External: the ESP8266 TLS buffer.** BearSSL can shrink its 16 KB receive buffer only if the
  server supports Max Fragment Length Negotiation, which large hosts like GitHub generally do not.
  This matches the 16,709-byte buffer measured on the lamp. — ASSUMPTION for GitHub's MFLN
  support (confidence: medium); [source: `fix.md` for the buffer size] (confidence: high)

## Market & Context

- **Cost of doing nothing:** OTA works but unreliably. Installs need several attempts, and each
  failure is a stalled handshake, an OOM abort or a Wi-Fi driver crash (`Exception (29)`). A
  crash restarts the lamp with the relay off, so a crash during a version check while the lights
  are on switches them off. An interrupted download never replaces the installed firmware. —
  [source: `fix.md`, Deviations] (confidence: high)
- **Today's workaround:** the updater's retry repeats the check or install; with one lamp on
  USB, a failed OTA can also be fixed by a USB flash. — [source: `fix.md`; on-device setup notes]
  (confidence: high)
- **Price:** ESP32 dev boards (for example ESP32-WROOM-32 or ESP32-C3 boards) cost a few
  euros, about the same as a D1 mini. — ASSUMPTION (confidence: low to medium)
- **Fit is no requirement:** the board sits in the lamp's wooden base plate, not in the bottle,
  so board size doesn't constrain the choice. — [source: owner, 2026-12-28] (confidence: high)
- **The lamp's hardware is a Wemos D1 mini stack, not a NodeMCU.** The photos show a D1 mini
  relay shield (header labels RST, A0, D0, D5–D8, 3V3; an "ON" LED mark) on a D1-mini-size base
  board with an ESP-12-style metal can. `platformio.ini` builds for `board = nodemcuv2`; both
  are ESP8266 boards with 4 MB flash and the same `D1` = GPIO5 mapping, so the firmware works,
  but the recorded board name is not the physical board. — [source: `docs/photos/20261228_220713.jpg`,
  `_220718.jpg`, `_220722.jpg`; base board close-ups with the shield unplugged, `_221242.jpg`,
  `_221245.jpg`] (confidence: high)
- **Base board in detail:** blue "D1 mini" board (silkscreen), most likely a clone: an
  `ESP8266MOD` module (ESP-12 style, 802.11b/g/n), a CH340G USB-serial chip (matches the CH340
  seen on the serial port in the on-device notes), micro-USB, a RESET button, female headers.
  Pin rows: RST, A0, D0, D5–D8, 3V3 and TX, RX, D1–D4, G, 5V. Flash size isn't printed; 4 MB is
  usual for ESP-12 modules and fits the 1 MB sketch area of the build. — [source: photos
  `_221242.jpg`, `_221245.jpg`] (confidence: high for what is printed; ASSUMPTION for the flash
  size)
- **Relay shield:** relay `SRD-05VDC-SL-C`, a 5 V coil, contacts rated 10 A 250 VAC / 10 A
  30 VDC, screw terminals for the switched circuit. Wemos-style relay shields drive the coil
  through a transistor from `D1`, with the coil on the 5 V pin, so a 3.3 V logic signal is
  enough. — [source: photo `_220713.jpg` for the relay's markings] (confidence: high);
  ASSUMPTION for the transistor driver and `D1` (confidence: medium; the firmware's use of `D1`,
  `src/main.cpp:39`, is consistent with it)
- **Relay shield in detail** (close-ups, `docs/photos/20261228_221712.jpg`, `_221719.jpg`,
  `_221721.jpg`): the underside is marked "relay shield" and carries one SOT-23 transistor,
  resistors marked `102` (1 kΩ) and two `103` (10 kΩ), and a glass diode across the coil
  (flyback). There are no solder-jumper pads for choosing the pin, so it looks like the v1 shield
  with the signal fixed to `D1`. The top has "NO" and "NC" marks at the terminals and an LED.
  Two of the three screw terminals are wired. — [source: photos] (confidence: high for the
  parts and marks; medium for the reading below)
  - **Reading:** a 1 kΩ base resistor and a 10 kΩ pull-down are the usual Wemos v1 circuit. A
    3.3 V pin then gives enough base current for the 5 V coil, and the pull-down keeps the relay
    off while the pin floats at boot. So the lights stay off from power-on (spec 004 FR-010)
    unless the new board drives that pin high or toggles it during boot. — ASSUMPTION from the
    usual circuit (confidence: medium; the tracks weren't traced)
- **Consequence for the new board:** a board in the D1 mini form factor would take the shield
  as is. Others need three wires (5 V, GND, signal) or an adapter.
- **The relay switches mains, 230 V AC.** The fairy lights run on mains; that is why this relay
  (contacts rated 10 A 250 VAC) was chosen. — [source: owner, 2026-12-28] (confidence: high)
  - **Consequences:** the lamp has mains on the relay's terminals, next to the low-voltage board.
    Any replacement relay module must be rated for mains and keep the mains side isolated from
    the logic side (clearance on the board). Constitution Principle II puts electrical safety
    (relay rating, supply, wiring, isolation of switched power) into the hardware documentation
    and verification plan; the firmware must not be assumed to provide protection. No such
    hardware documentation exists in the repository yet (grep for 230/220/mains: no hits). —
    [source: constitution Principle II; grep, 2026-12-28] (confidence: high)
  - **For the proof and the port:** the board work happens without mains. The proof needs no
    relay load at all; a relay test uses the relay unloaded or a low-voltage load. Rewiring the
    lamp happens only unplugged from the mains. — agreed by the owner as the working rule for
    this change (2026-12-28): all testing on the desk board on USB power; relay tests unloaded or
    with a low-voltage load; the fairy lights' mains plug pulled before the lamp is touched
  - Clone D1 mini relay shields are reported to have small clearances between the mains tracks
    and the logic side. — ASSUMPTION (confidence: low to medium; not checked on this shield)
- **The shield is optional:** the owner would give up the relay shield for a decent other board
  or option; the lamp's electronics are one GPIO driving a relay. — [source: owner, 2026-12-28]
  (confidence: high). The form factor is therefore a plus, not a requirement.
- **The relay pin is one constructor argument** (`RelayController relay(hal, D1)`,
  `src/main.cpp:39`). The contracts mention the ESP8266 only in comments (`IClock.h`,
  `WifiDependencies.h`, `BrokerSettingsDependencies.h`, `HaLinkDependencies.h`,
  `HttpRedirectDependencies.h`); no contract includes an ESP8266 header or type. — [source:
  grep over `lib/`, 2026-12-28] (confidence: high)
- **Board at hand:** a classic ESP32 dev board, "DevKit V1" style with 38 pins: `ESP-WROOM-32`
  module (FCC ID 2AC7Z-ESPWROOM32), CP2102 USB-serial chip, AMS1117 3.3 V regulator, micro-USB,
  EN and BOOT buttons, a 5 V pin (`V5`). Usable for the proof. — [source: photos
  `docs/photos/20261228_220607.jpg` to `_220626.jpg`] (confidence: high). Flash size (likely
  4 MB) isn't visible. — ASSUMPTION

### D1-mini-compatible ESP32-family boards (relay shield plugs straight in)

ASSUMPTION from general knowledge, not verified; confidence medium for the boards' existence,
low for which GPIO sits under the shield's `D1` on each:

| Board | Chip | RAM | Note |
|---|---|---|---|
| "ESP32 D1 mini" (MH-ET LIVE and clones) | classic ESP32 (WROOM-32) | 520 KB | Same chip as the desk board, so the proof's figures transfer directly; two pin rows, the outer one D1-mini-compatible |
| Lolin C3 Mini | ESP32-C3 | 400 KB | Cheap, Wi-Fi + BLE, RISC-V single core |
| Lolin S3 Mini | ESP32-S3 | 512 KB | Dual core, most future-proof of the three in compute |
| Lolin S2 Mini | ESP32-S2 | 320 KB | Single core, no Bluetooth; least future-proof |

For each, the GPIO under `D1` must be checked: some ESP32 pins are strapping pins or output a
signal at boot (on the classic ESP32, GPIO5 outputs a PWM signal during boot), which would
twitch the relay at power-on (spec 004 FR-010).
- **Platform maturity:** the ESP8266 Arduino core gets few releases (last major 3.1.x), while the
  ESP32 core is actively developed. — ASSUMPTION (confidence: medium; not fetched)

## Data & Constraints

- **The tight resource is heap during TLS, not flash.** Each TLS session leaves 240 to 1,464 B
  free; download sessions under 1.6 KB. One BearSSL session needs a 6,200-byte stack and a
  16,709-byte receive buffer, each in one piece. Free heap outside TLS: about 32 KB. — [source:
  `fix.md`; `specs/005-arduinojson-formatters/tasks.md` T042] (confidence: high, measured on the
  lamp)
- **Flash:** release `0.8.0` uses 542,409 B (51.9 % of the 1,044,464 B sketch area); static RAM
  42,288 B (51.6 % of 81,920 B). That 542 KB image installed by OTA, so the OTA flash budget
  (Principle III) holds today. — [source: `test.md`] (confidence: high). How much more growth it
  allows hasn't been calculated. — gap
- **Stack:** the version check left 256 B of the 4 KB loop stack free at its lowest point in the
  release build (32 B before the fix). — [source: `fix.md`] (confidence: high, measured for this
  path only)
- **ESP32 memory:** about 520 KB SRAM (ESP32) or 400 KB (ESP32-C3), typically well over 100 KB
  free heap with Wi-Fi running. An mbedTLS session takes tens of KB, so the margin per session is
  much larger than on the ESP8266. The default 4 MB layout has two OTA app partitions of about
  1.2–1.9 MB each. — ASSUMPTION (general knowledge; `fix.md` says "roughly ten times the free
  heap", also unsourced) (confidence: medium)
- **Migration path:** an ESP8266 can't install ESP32 firmware by OTA. The one lamp would be
  rebuilt and flashed by USB once. Principle III ("never unrecoverable without a USB cable")
  covers OTA releases, not a deliberate hardware swap. — [source: constitution Principle III]
  (confidence: high for the rule; reading it this way is an ASSUMPTION)
- **Release pipeline:** CI builds one `firmware.bin` from `nodemcuv2-release` and publishes it
  with `version.txt` under `releases/latest`. A lamp downloads whatever `firmware.bin` is there.
  If ESP8266 and ESP32 lamps coexisted, they would need separate assets or URLs. — [source:
  `.github/workflows/ci.yml` lines 109–153; `include/ota_config.h:18`] (confidence: high)
- **Governing text written for the ESP8266:** Principle VIII names the ESP8266's limits, and
  `CLAUDE.md`, the adapter names and the env names say "ESP8266"/`nodemcuv2`. A move would change
  documents, not only code. — [source: constitution Principle VIII; `CLAUDE.md`] (confidence:
  high)
- **Security:** all three TLS clients use `setInsecure()` with a TODO to validate certificates.
  The ESP8266's heap leaves no room for that; an ESP32 might. — [source: `lib/Esp8266Ota/*.cpp`;
  `fix.md` Follow-ups] (confidence: high for the TODO; room on the ESP32 is an ASSUMPTION)
- **Hardware:** the relay is on `D1` (GPIO5); the lamp is powered by USB only. — [source:
  `src/main.cpp:39`; on-device setup notes] (confidence: high). The relay shield, its 5 V coil
  and the 230 V wiring are described under Market & Context and in `docs/hardware.md`.

## Candidate Platforms

Widened on 2026-12-28 at the owner's request. All figures below are from general knowledge,
not fetched from datasheets or vendor pages: every row is an ASSUMPTION to verify, prices
especially (confidence: medium for RAM, low for prices and board sizes).

**What any candidate must clear:** one BearSSL TLS session needs about 23 KB in one piece
(16,709 B receive buffer + 6,200 B stack; `fix.md`, measured). mbedTLS on other chips has a
similar order of magnitude. A board with a few hundred KB of RAM clears this by a wide margin, so
the candidates differ mainly in price, size, tooling, porting effort and production lifetime.

### Shortlist

| Candidate | RAM | Price | For | Against |
|---|---|---|---|---|
| **ESP32-C3** (e.g. "SuperMini" boards) | ~400 KB | €2–4 | Cheapest, small, Wi-Fi + BLE, WiFiManager supports the ESP32 family | Fewer GPIOs (probably enough for a few buttons), single core, ESP32 core differs from the ESP8266 one (storage, OTA, TLS library) |
| **ESP32-C6** | ~512 KB | €5–10 | Wi-Fi 6 plus 802.15.4 (Thread/Zigbee, Matter): the most future-proof radio | Newer, so its libraries are less proven; needs Arduino core 3.x (see tooling) |
| **ESP32-S3** / classic ESP32 | 512 KB (+ PSRAM on some S3) | €4–8 | Most GPIOs, most mature, biggest community | Larger boards, higher power draw |
| **Raspberry Pi Pico 2 W** (RP2350 + CYW43439) | 520 KB | ~€7 | The `arduino-pico` core mirrors the ESP8266 core's API (BearSSL `WiFiClientSecure`, an `ESP8266WebServer`-style `WebServer`, EEPROM emulation, HTTP update, mDNS): **possibly the smallest port**. Raspberry Pi states long production commitments for its chips. | No WiFiManager, so the setup portal (spec 004) needs another library or its own code; OTA stages the new image in the file system and copies it at boot (a different failure model under Principle III); PlatformIO support is a community platform; 2.4 GHz only |
| **Raspberry Pi Pico W** (RP2040 + CYW43439) | 264 KB | ~€6 | As Pico 2 W | 2 MB flash: tight for a staged image beside a ~540 KB firmware |

### Weighed and set aside (recorded so the choice is auditable)

- **Realtek BW16 / Ameba (RTL8720DN)**: ~€4, ~512 KB, dual-band 2.4/5 GHz. Arduino core and OTA
  support are much less mature, small community. — ASSUMPTION (confidence: medium)
- **Arduino boards with Wi-Fi** (Nano 33 IoT, UNO R4 WiFi): €20+, and the application chip often
  has only 32 KB RAM, less than today. — ASSUMPTION (confidence: medium)
- **Linux single-board computer** (Raspberry Pi Zero 2 W, ~€20): far beyond the need; SD-card
  corruption on power cuts, slow boot, and every firmware rule of this repository would change.
  — ASSUMPTION (confidence: medium)
- **Other LibreTiny chips** (Beken BK7231 and similar): cheap, found in commercial smart plugs,
  but niche tooling. — ASSUMPTION (confidence: low)

### Keeping the ESP8266 by taking TLS off the lamp

- **Updates pushed over the home network:** Home Assistant or a small local server fetches the
  release from GitHub and sends it to the lamp without TLS. Conflicts with the non-goal "release
  host stays GitHub Releases" and the unattended model, and makes a second device part of the
  update path. — ASSUMPTION for feasibility (confidence: medium)
- **Plain-HTTP download of a signed image:** the ESP8266 core can check an image's signature
  (BearSSL signed updates) with far less memory than a TLS session. GitHub serves only HTTPS, so a
  plain-HTTP mirror is needed. Same conflict with the release host. — ASSUMPTION (confidence:
  medium)
- Neither gives the variants general memory headroom: they free the TLS peak only.

### Tooling and lifetime (cross-cutting)

- **PlatformIO:** the official `espressif32` platform is believed to stay on Arduino core 2.x,
  with core 3.x (needed for the ESP32-C6, and newer features) only in the community fork
  "pioarduino". The Pico boards also use a community PlatformIO platform. So most options
  depend on community-maintained tooling. — ASSUMPTION (confidence: medium; not verified
  recently)
- **Production lifetime:** Espressif and Raspberry Pi both publish longevity commitments for
  their chips; the dates aren't verified here. The ESP8266's own status isn't verified either.
  — ASSUMPTION (confidence: low)

## Proof on a Classic ESP32 (2026-12-28/29)

On-device measurements on the owner's DevKit, a throwaway test sketch outside the repository
(not committed, at the owner's request). Evidence type: on-device check of a test sketch, not
of the lamp firmware.

- **Board:** ESP32-D0WDQ6, chip revision 1 (an early revision; boards sold today carry v3 or
  later, with the same RAM), 4 MB flash, CP2102 USB chip. On USB power at the owner's desk,
  no relay, nothing on 230 V.
- **Software:** PlatformIO `espressif32@6.9.0` (Arduino core 2.x), WiFiManager 2.0.17 for the
  Wi-Fi setup, `WiFiClientSecure` with `setInsecure()` and `HTTPClient` with redirects followed,
  as the lamp does. A sampler task records the lowest free heap (8-bit capable) and the smallest
  largest-free-block every millisecond during each step.
- **Idle, after joining Wi-Fi:** about 194 KB free heap, largest free block 110 KB (the lamp:
  about 32 KB free).
- **Update check, 21 times** (`version.txt` of the lamp's real `releases/latest`, two
  redirects, GitHub's 4,203-byte header): **21 of 21 returned `200` and `0.8.0`**, no crash, no
  restart. Time per check 1.9–2.8 s. Lowest free heap during a TLS session **135,824 B**;
  largest free block **110,580 B**, unchanged during every check. Free heap fell by 1.4 KB over
  the first 10 checks, then stayed flat. The chip's own "lowest since boot" counter read higher
  (172,160 B) than the sampler; the lower figure counts.
- **Redirects:** the ESP32 core's `HTTPClient` follows GitHub's redirects, including the 4 KB
  header that broke the ESP8266's client, with no special code. Whether `lib/HttpRedirect/` is
  still needed on the ESP32 is a question for the spec.
- **Flash:** the test sketch alone (Wi-Fi, TLS, web server, WiFiManager) is 1,047,536 B, 79.4 %
  of an app slot in the default 4 MB layout (two OTA slots of 1,310,720 B). The full firmware
  adds MQTT, JSON and the lamp's logic, so it would come close to the slot limit. A layout with
  larger OTA slots is available, but **a partition layout can only be changed safely by USB**,
  so it has to be chosen before the first ESP32 lamp is flashed. (Principle III's OTA flash
  budget.)
- **Full OTA install from a GitHub release, 12 times.** Test images (1,047,536 B each, about
  twice the lamp's `0.8.0` image) were hosted on a temporary public GitHub repository, created
  only for this test and deleted afterwards, so the download went through the same unauthenticated
  `releases/latest/download` redirects as the lamp's. Installs alternated between two builds
  (tags A and B), so each one wrote the other slot. **12 of 12 installed at the first
  attempt**, each followed by a restart into the new tag and the other slot (`app0` ↔ `app1`).
  Time per install 17.3–18.5 s. Lowest free heap during an install **130,832 B**; largest free
  block 110,580 B, unchanged. No crash, panic or brownout in the serial log. (The lamp: 3–7
  attempts per install, 240–1,464 B free.)
- **Interrupted install, 3 times.** An install was started and the chip was reset through its
  EN line (the USB adapter's RTS), 5, 10 and 15 s into the download. **Each time the board
  restarted into the old image in its old slot** and joined Wi-Fi; the next install afterwards
  worked at the first attempt. An EN reset stops the chip as a power cut would, but it is not a
  real power loss: a USB pull during a flash write was not tested. (Principle III.)
- **Still to run:** the relay pin's level at boot (multimeter or LED on a candidate GPIO). It
  does not affect the memory question; it is a per-board check for the spec.

## Evidence Against the Idea

- **The heap can perhaps be freed on the ESP8266.** The listed savings (log formats to flash
  from 9.8 KB of `.rodata`, a shared 1.8 KB reply buffer) could reach the 3–4 KB target without
  new hardware. None of them has been tried or measured. — [source: `fix.md` Follow-ups]
- **The OTA path currently works.** Every recorded install succeeded in the end, an interrupted
  download never replaced the firmware, and the owner accepted this for release. — [source:
  `test.md`; `fix.md`]
- **The swap is a large change for one lamp.** All the adapters (about 1,860 lines), the pinned
  library workarounds (WiFiManager, PubSubClient), flash storage (`EEPROM` → NVS), RTC memory,
  reset reasons, the CI release, and the on-device checks of specs 002–005 would have to be
  redone. Each library workaround was verified only on the ESP8266. — [source: `platformio.ini`;
  grep over `lib/`]
- **New hardware risks:** different boot-time pin levels (spec 004 FR-010 requires the lights to
  be off from power-on, and `src/main.cpp:280` notes the pin level before `relay.begin()` is set
  by the hardware), the relay shield's pin layout and logic level, power draw on USB. — [source: `src/main.cpp`;
  ASSUMPTION for ESP32 behavior]
- **Unmeasured claim:** "roughly ten times the free heap" (`fix.md`) has no measurement or source
  in the repository.

## Gaps & Open Questions

- [NEEDS CLARIFICATION: Will anyone other than the owner run the lamps? (Answered in part:
  a couple more lamps are planned, mostly variants with pushbuttons and similar extras.)]
- [NEEDS CLARIFICATION: Which extras exactly (pushbuttons, sensors, LED effects…), and how many
  GPIOs do they need? This bears on the board choice.]
- [NEEDS CLARIFICATION: Which board from the shortlist (ESP32-C3, ESP32-C6/S3, Pico 2 W)?
  (Fit is no requirement: the board sits in the wooden base plate.)]
- Answered by photos (2026-12-28): the relay shield is a Wemos D1 mini relay shield with a 5 V
  coil on `D1`; the desk board is a classic ESP32 DevKit (ESP-WROOM-32).
- [NEEDS CLARIFICATION: Which GPIO lies under the shield's `D1` on each D1-mini-compatible
  ESP32 board, and is it quiet at boot?]
- Answered in part by photos (2026-12-28): no pin-selection pads, so the shield looks like v1,
  fixed to `D1`. Changing the relay pin would need a cut track and a wire.
- Answered by photo `docs/photos/20261228_230206.jpg` (2026-12-28): the wires are on COM (middle
  screw) and NO (the screw at the "NO" label); NC is empty. A relay without power means lights
  off, as spec 004 FR-010 relies on; a new board only has to keep the relay pin low during boot.
  (confidence: high)
- Answered (owner, 2026-12-28): the relay switches the fairy lights on 230 V AC mains.
- [NEEDS CLARIFICATION: If the shield is replaced, which mains-rated relay module, with what
  isolation? And should the hardware documentation that Principle II asks for (rating, supply,
  wiring, isolation) be written as part of this change?]
- [NEEDS CLARIFICATION: How does each shortlisted board's OTA scheme meet Principle III (an
  interrupted install leaves the old firmware running): A/B app partitions on the ESP32 family,
  an image staged in the file system on the Pico?]
- [NEEDS CLARIFICATION: Which PlatformIO platform would each board use, and how actively is it
  maintained?]
- [NEEDS CLARIFICATION: Setup portal on the Pico: an alternative to WiFiManager, or own code?]
- [NEEDS CLARIFICATION: How much heap would the ESP8266 savings actually free? A cheap
  measurement before deciding.]
- [NEEDS CLARIFICATION: Do WiFiManager 2.0.17's internals and PubSubClient 2.8's blocking bounds,
  which the adapters rely on, hold on the ESP32 core?]
- [NEEDS CLARIFICATION: How much the firmware image may grow before the ESP8266's OTA flash
  budget is at risk (not calculated).]
- [NEEDS CLARIFICATION: Is certificate validation a goal of this change, or out of scope?]
- [NEEDS CLARIFICATION: Would the ESP8266 build be kept (two targets) or retired?]
- External facts above (memory of every candidate, library support, prices, board sizes,
  PlatformIO platform status, production lifetimes, ESP8266 core activity) are unverified: they
  need the vendor datasheets, the cores' and libraries' READMEs, and the proof's measurements.

## Sources

- `.specify/bugs/ota-update-failure/fix.md`, `test.md` (repo)
- `specs/005-arduinojson-formatters/tasks.md` T042/T045 (repo)
- `.specify/memory/constitution.md` Principles I, III, VIII (repo)
- `platformio.ini`, `src/main.cpp`, `include/ota_config.h`, `.github/workflows/ci.yml`, `lib/`
  (repo)
- The owner's on-device setup notes (project memory, as of 2026-12-27)
- On-device proof on the owner's ESP32 DevKit, 2026-12-28/29: serial log and the test
  sketch's JSON results (scratch folder, not committed); test images on a temporary public
  GitHub repository created for the test (host: github.com, policy: allowlisted), deleted on
  2026-12-29 after the decision
- No web sources were fetched. The vendor datasheets (espressif.com) aren't on the URL safe
  list, so the external facts are tagged ASSUMPTION.
