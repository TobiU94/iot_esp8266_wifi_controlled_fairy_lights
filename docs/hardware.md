# Hardware

This page describes the electronics of the lamp as it is built today, and how to work on it
safely. It covers the parts, the wiring, the switched 230 V circuit and the checks after a
hardware change.

Recorded on 2026-12-28 from the owner's photos of the one existing lamp (`ESP-7AD611`) and from
the owner. The photos are not in the repository; "photo" in the tables below refers to them.
Where something was read from the usual circuit rather than checked on the board, it says so.

> **Danger: 230 V.** The relay switches the fairy lights on mains voltage. Whenever the fairy
> lights are plugged into a wall socket, the relay's screw terminals and the tracks under them
> carry 230 V. **Pull the fairy lights' mains plug before touching the lamp's electronics**,
> and plug it back in only after the work is finished. The firmware provides no electrical
> protection of any kind (constitution, Principle II).

## Parts

| Part | What it is | How it was identified |
|---|---|---|
| Controller board | "D1 mini" ESP8266 board, most likely a clone: `ESP8266MOD` module (ESP-12 style, 2.4 GHz 802.11b/g/n), CH340G USB-serial chip, micro-USB, RESET button | Board markings, photo |
| Relay shield | Wemos-style D1 mini relay shield, v1 (signal fixed to `D1`; no pads to choose another pin) | Marked "relay shield" on the underside, photo |
| Relay | `SRD-05VDC-SL-C`: 5 V coil; contacts rated 10 A 250 VAC, 10 A 125 VAC, 10 A 30 VDC, 10 A 28 VDC | Relay markings, photo |
| Relay driver (on the shield) | One SOT-23 transistor, resistors marked `102` (1 kΩ) and two `103` (10 kΩ), a diode across the coil | Parts seen in a photo; the tracks weren't traced |
| Housing | The boards sit in the lamp's wooden base plate | Owner |

The firmware builds for PlatformIO's `nodemcuv2` board, not `d1_mini`. Both are ESP8266 boards
with 4 MB flash and the same pin names, `D1` being GPIO5 on both, so the firmware runs on the
D1 mini as it is. The flash size of this module isn't printed on it; 4 MB is usual for ESP-12
modules and matches the build.

## Wiring

```text
 USB 5 V ──► D1 mini ──(stacked headers)──► relay shield
                │  D1 (GPIO5) ─► transistor ─► relay coil (5 V from the 5V pin)
                │
             3.3 V logic           230 V side: screw terminals
                                   ┌─────┬─────┬─────┐
                                   │ NC  │ COM │ NO  │
                                   │ ─   │ ●   │ ●   │  ● = wired to the fairy lights
                                   └─────┴─────┴─────┘
```

- **Power:** the D1 mini is powered by USB only. The relay coil takes its 5 V from the shield's
  `5V` pin, which is the USB supply.
- **Relay signal:** `D1` (GPIO5), set in `src/main.cpp` (`RelayController relay(hal, D1)`). High
  switches the relay on.
- **Switched circuit:** the fairy lights' mains circuit runs through the **COM** (middle) and
  **NO** screw terminals; **NC is empty**. So the lights are **off whenever the relay has no
  power**: with the board unplugged, at power-on, during a restart or a crash.
- **Reading of the driver circuit** (from the usual Wemos v1 circuit, not traced on this board):
  the 1 kΩ resistor feeds the transistor's base, one 10 kΩ resistor pulls the signal low, and
  the diode absorbs the coil's switch-off spike. A 3.3 V signal is enough to switch the relay,
  and the pull-down keeps it off while the pin is not yet driven at boot.

## Behavior at power-on

The firmware switches the relay off as the first step of `setup()`, and the lights stay off
until a command switches them on (spec 004, FR-010; see README, "Wi-Fi and the Lights at
Power-On"). Before that, for roughly 100–300 ms after power-on, the pin's level is set by the
hardware. With the shield's pull-down and the NO wiring, the expected result is lights off; a
short click at power-on has not been ruled out.

## Safety

- **Work without mains.** Pull the fairy lights' mains plug before unplugging, rewiring or
  touching the boards. USB power alone is safe to work with.
- **Testing:** test firmware and boards on USB power, away from the lamp. Test the relay
  unloaded or with a low-voltage load, never with the fairy lights on 230 V.
- **Ratings:** the relay is rated 10 A at 250 VAC, far more than fairy lights draw. The shield
  itself has no rating of its own printed on it.
- **Isolation:** the distance between the 230 V tracks and the low-voltage side of this shield
  hasn't been checked. Cheap relay shields are reported to keep that distance small, so treat
  the whole stack as live while the mains plug is in.
- **Firmware:** the firmware only commands the relay. It doesn't detect the relay's real state
  (there is no feedback) and gives no electrical protection.

### Not documented yet

- How the mains cable enters the base plate, its strain relief, and whether there is a fuse.
- The fairy lights' power draw.
- Whether the wooden base plate keeps the 230 V terminals out of reach when assembled.

## Checks after a hardware change

Run these after any change to the board, the relay or the wiring. All of them are done with
the mains plug pulled while hands are on the electronics.

1. **Unpowered means off:** with the fairy lights plugged in and the lamp's USB cable pulled,
   the lights are off.
2. **Off from power-on:** plug the USB cable in; the lights stay off while the lamp starts and
   joins Wi-Fi.
3. **Switching:** `/on` and `/off` (or Home Assistant) switch the lights.
4. **After a restart:** after an update restart, the lights are off until switched on again.
5. **Record** the date, firmware version and results in the spec's tasks, as on-device
   evidence (constitution, Principle VII).
