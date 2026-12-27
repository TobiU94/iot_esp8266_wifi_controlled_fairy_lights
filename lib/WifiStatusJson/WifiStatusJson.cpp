#include "WifiStatusJson.h"

#include <cstdint>
#include <cstdio> // for snprintf
#include <cstring>

namespace
{
    constexpr std::size_t NUMBER_BUFFER_SIZE = WifiStatusJson::MAX_UINT64_DIGITS + 1;

    // Writes `value` in decimal. Done by hand: the ESP8266's printf is not
    // guaranteed to support %llu.
    void writeUnsigned(uint64_t value, char (&out)[NUMBER_BUFFER_SIZE])
    {
        char digits[WifiStatusJson::MAX_UINT64_DIGITS];
        std::size_t count = 0;
        do
        {
            digits[count++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0);

        for (std::size_t i = 0; i < count; ++i)
        {
            out[i] = digits[count - 1 - i];
        }
        out[count] = '\0';
    }

    // The value, or null if there is none.
    void writeOptional(bool has, uint64_t value, char (&out)[NUMBER_BUFFER_SIZE])
    {
        if (has)
        {
            writeUnsigned(value, out);
        }
        else
        {
            std::strcpy(out, "null");
        }
    }
}

bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size)
{
    char firstJoin[NUMBER_BUFFER_SIZE];
    char joinedFor[NUMBER_BUFFER_SIZE];
    char losses[NUMBER_BUFFER_SIZE];
    char lastLoss[NUMBER_BUFFER_SIZE];
    writeOptional(record.hasFirstJoin, record.firstJoinAfterSeconds, firstJoin);
    writeOptional(record.hasJoinedFor, record.joinedForSeconds, joinedFor);
    writeUnsigned(record.losses, losses);
    writeOptional(record.hasLastLoss, record.lastLossSeconds, lastLoss);

    const int written = std::snprintf(buffer, size, WifiStatusJson::FORMAT, firstJoin, joinedFor, losses,
                                      lastLoss, record.startedBySelfRestart ? "true" : "false");
    return written >= 0 && static_cast<std::size_t>(written) < size;
}

bool formatWifiStatusJson(const ConnectionRecord &record, char *buffer, std::size_t size,
                          ArduinoJson::Allocator &allocator)
{
    (void)allocator; // not used yet
    return formatWifiStatusJson(record, buffer, size);
}
