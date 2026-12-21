#include "BrokerSettingsCodec.h"

#include <cstring>

namespace BrokerSettingsCodec
{
    namespace
    {
        const std::uint8_t MAGIC[4] = {'F', 'L', 'H', 'A'};

        // Copies a field into the record and zero-fills the rest of it.
        void putText(Record &record, std::size_t offset, std::size_t size, const char *text)
        {
            std::memset(record + offset, 0, size);
            std::memcpy(record + offset, text, std::strlen(text));
        }

        // False if the field has no NUL within its size.
        bool getText(const Record &record, std::size_t offset, std::size_t size, char *text)
        {
            const void *end = std::memchr(record + offset, '\0', size);
            if (end == nullptr)
            {
                return false;
            }
            std::memcpy(text, record + offset, size);
            return true;
        }

        std::uint32_t storedCrc(const Record &record)
        {
            std::uint32_t crc = 0;
            for (std::size_t i = 0; i < 4; ++i)
            {
                crc |= static_cast<std::uint32_t>(record[CRC_OFFSET + i]) << (8 * i);
            }
            return crc;
        }
    }

    std::uint32_t crc32(const std::uint8_t *data, std::size_t length)
    {
        std::uint32_t crc = 0xFFFFFFFFu;
        for (std::size_t i = 0; i < length; ++i)
        {
            crc ^= data[i];
            for (int bit = 0; bit < 8; ++bit)
            {
                crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
            }
        }
        return ~crc;
    }

    void encode(const BrokerSettings &settings, Record &record)
    {
        std::memcpy(record + MAGIC_OFFSET, MAGIC, sizeof(MAGIC));
        record[VERSION_OFFSET] = FORMAT_VERSION;
        putText(record, ADDRESS_OFFSET, sizeof(settings.address), settings.address);
        record[PORT_OFFSET] = static_cast<std::uint8_t>(settings.port & 0xFF);
        record[PORT_OFFSET + 1] = static_cast<std::uint8_t>(settings.port >> 8);
        putText(record, USER_OFFSET, sizeof(settings.user), settings.user);
        putText(record, PASSWORD_OFFSET, sizeof(settings.password), settings.password);
        const std::uint32_t crc = crc32(record, CRC_OFFSET);
        for (std::size_t i = 0; i < 4; ++i)
        {
            record[CRC_OFFSET + i] = static_cast<std::uint8_t>(crc >> (8 * i));
        }
    }

    SettingsState decode(const Record &record, BrokerSettings &settings)
    {
        settings = BrokerSettings{};
        if (std::memcmp(record + MAGIC_OFFSET, MAGIC, sizeof(MAGIC)) != 0)
        {
            return SettingsState::Empty; // never saved (an erased sector reads 0xFF)
        }
        BrokerSettings decoded;
        const bool intact = record[VERSION_OFFSET] == FORMAT_VERSION && storedCrc(record) == crc32(record, CRC_OFFSET)
                            && getText(record, ADDRESS_OFFSET, sizeof(decoded.address), decoded.address)
                            && getText(record, USER_OFFSET, sizeof(decoded.user), decoded.user)
                            && getText(record, PASSWORD_OFFSET, sizeof(decoded.password), decoded.password);
        if (!intact)
        {
            return SettingsState::Invalid;
        }
        decoded.port = static_cast<std::uint16_t>(record[PORT_OFFSET] | (record[PORT_OFFSET + 1] << 8));
        if (validateSettings(decoded) != nullptr)
        {
            return SettingsState::Invalid;
        }
        settings = decoded;
        return decoded.address[0] == '\0' ? SettingsState::Empty : SettingsState::Valid;
    }
}
