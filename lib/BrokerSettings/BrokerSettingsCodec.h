#pragma once

#include <cstddef>
#include <cstdint>

#include "BrokerSettings.h"

// The flash record of the broker settings (data-model.md "SettingsRecord",
// research R7): magic "FLHA", format version 1, the four fields
// NUL-terminated in fixed sizes, port little-endian, and a CRC-32 over
// everything before it. Pure; the adapter only moves the bytes.
namespace BrokerSettingsCodec
{
    constexpr std::size_t MAGIC_OFFSET = 0;
    constexpr std::size_t VERSION_OFFSET = 4;
    constexpr std::size_t ADDRESS_OFFSET = 5;
    constexpr std::size_t PORT_OFFSET = ADDRESS_OFFSET + BrokerSettings::ADDRESS_MAX + 1;   // 69
    constexpr std::size_t USER_OFFSET = PORT_OFFSET + 2;                                    // 71
    constexpr std::size_t PASSWORD_OFFSET = USER_OFFSET + BrokerSettings::USER_MAX + 1;     // 135
    constexpr std::size_t CRC_OFFSET = PASSWORD_OFFSET + BrokerSettings::PASSWORD_MAX + 1;  // 263
    constexpr std::size_t RECORD_SIZE = CRC_OFFSET + 4;                                     // 267
    constexpr std::uint8_t FORMAT_VERSION = 1;

    using Record = std::uint8_t[RECORD_SIZE];

    // CRC-32 (IEEE 802.3, reflected, as zlib computes it).
    std::uint32_t crc32(const std::uint8_t *data, std::size_t length);

    // Writes the whole record; unused bytes of each field are 0.
    void encode(const BrokerSettings &settings, Record &record);

    // Wrong magic (also an erased sector, all 0xFF): Empty, `settings`
    // reset to the defaults. Right magic but a wrong version, a bad CRC, a
    // field without its NUL, or values that fail validateSettings(): Invalid,
    // `settings` reset to the defaults. Otherwise Empty if the address is
    // empty (the other fields are kept), else Valid.
    SettingsState decode(const Record &record, BrokerSettings &settings);
}
