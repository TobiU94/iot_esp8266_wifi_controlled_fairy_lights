#pragma once

#include <cstddef>
#include <cstdint>

// Raw bytes of the one broker settings record
// (specs/003-home-assistant-integration/contracts/core-boundaries.md).
// Adapter: Esp8266SettingsStorage (core EEPROM, research R7). Plain C++,
// no Arduino headers. `length` is the record size, fixed at compile time.
class ISettingsStorage
{
public:
    virtual ~ISettingsStorage() = default;

    // Fills `buffer` with the stored bytes (an erased sector reads 0xFF).
    // False only if the storage can't be read at all.
    virtual bool read(std::uint8_t *buffer, std::size_t length) = 0;

    // Erases and writes the record; true once it's committed. Blocks for
    // tens of ms. A power cut during it leaves a record the codec rejects.
    virtual bool write(const std::uint8_t *buffer, std::size_t length) = 0;
};
