# Evidence: Host Test Suite on GoogleTest and GoogleMock

Every result is labeled with its evidence type (constitution, Principle VII):
**native test**, **firmware build**, **board upload** or **on-device**.
All runs are in the dev container: PlatformIO 6.2.0, host g++ 11.4, xtensa
GCC 10.3.0.

## Baseline (2026-12-12, `develop` at `df4bba0`, before any change)

### Native tests

- `pio test -e native`: **17 test cases, 17 succeeded**
  (`test_ota_updater` 14, `test_relay_controller` 3), in 00:00:05.398
  (PlatformIO's reported duration).

### Mutation matrix

Not applicable to the baseline.

### Firmware build

- `pio run -e nodemcuv2-release`: SUCCESS. The version strings are empty
  locally; CI injects them.
- Section sizes (`xtensa-lx106-elf-size -A firmware.elf`), equal to
  research.md R8:

  | Section | Bytes |
  |---|---|
  | `.text` | 468 |
  | `.text1` | 27983 |
  | `.irom0.text` | 457436 |
  | `.rodata` | 4528 |
  | `.data` | 1524 |
  | `.noinit` | 60 |
  | `.bss` | 26528 |

### Board upload: not run

### On-device: not run

### OTA: not run

Reason for all three: this feature changes no firmware (spec FR-012).

## PR 1 (`feature/001-googletest-migration`)

### Native tests

### Mutation matrix

### Firmware build

### Board upload: not run

### On-device: not run

### OTA: not run

Reason for all three: no firmware change (spec FR-012). Firmware sections are
unchanged; see "Firmware build".

## PR 2 (`feature/001-googletest-restructure`)

### Native tests

### Mutation matrix

### Firmware build

### Board upload: not run

### On-device: not run

### OTA: not run

Reason for all three: no firmware change (spec FR-012).
