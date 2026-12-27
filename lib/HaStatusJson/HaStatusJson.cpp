#include "HaStatusJson.h"

#include <cstdint>
#include <cstdio> // for snprintf
#include <cstring>

namespace
{
    constexpr std::size_t NUMBER_BUFFER_SIZE = HaStatusJson::MAX_UINT64_DIGITS + 1;

    // Writes `value` in decimal. Done by hand: the ESP8266's printf is not
    // guaranteed to support %llu.
    void writeUnsigned(uint64_t value, char (&out)[NUMBER_BUFFER_SIZE])
    {
        char digits[HaStatusJson::MAX_UINT64_DIGITS];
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

    const char *stateName(LinkPhase phase)
    {
        switch (phase)
        {
        case LinkPhase::Connecting:
            return "connecting";
        case LinkPhase::Connected:
            return "connected";
        case LinkPhase::Failing:
            return "failing";
        case LinkPhase::Off:
        default:
            return "off";
        }
    }

    // The reason as a quoted JSON string, or null.
    const char *reasonValue(LinkReason reason)
    {
        switch (reason)
        {
        case LinkReason::Unreachable:
            return "\"unreachable\"";
        case LinkReason::LoginRefused:
            return "\"loginRefused\"";
        case LinkReason::SettingsInvalid:
            return "\"settingsInvalid\"";
        case LinkReason::None:
        default:
            return "null";
        }
    }

    // Escapes '"' and '\' with a backslash and replaces control characters
    // with '?', as HaMessages does. Validated addresses contain none of them.
    void escapeAddress(const char *address, char (&out)[HaStatusJson::MAX_ESCAPED_ADDRESS + 1])
    {
        std::size_t n = 0;
        for (std::size_t i = 0; address[i] != '\0' && i < BrokerSettings::ADDRESS_MAX; ++i)
        {
            const char c = address[i];
            if (c == '"' || c == '\\')
            {
                out[n++] = '\\';
                out[n++] = c;
            }
            else if (static_cast<unsigned char>(c) < 0x20)
            {
                out[n++] = '?';
            }
            else
            {
                out[n++] = c;
            }
        }
        out[n] = '\0';
    }

    // The broker object, or null.
    bool writeBroker(const LinkStatus &status, char (&out)[HaStatusJson::BROKER_BUFFER_SIZE])
    {
        if (!status.hasBroker)
        {
            std::strcpy(out, "null");
            return true;
        }
        char address[HaStatusJson::MAX_ESCAPED_ADDRESS + 1];
        escapeAddress(status.brokerAddress, address);
        char port[NUMBER_BUFFER_SIZE];
        writeUnsigned(status.brokerPort, port);
        const int written = std::snprintf(out, sizeof(out), HaStatusJson::BROKER_FORMAT, address, port);
        return written >= 0 && static_cast<std::size_t>(written) < sizeof(out);
    }
}

bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size)
{
    char failures[NUMBER_BUFFER_SIZE];
    char connectedFor[NUMBER_BUFFER_SIZE];
    char lastUp[NUMBER_BUFFER_SIZE];
    char broker[HaStatusJson::BROKER_BUFFER_SIZE];
    writeUnsigned(status.failuresInARow, failures);
    writeOptional(status.hasConnectedFor, status.connectedForSeconds, connectedFor);
    writeOptional(status.hasLastUp, status.lastUpSecondsAgo, lastUp);
    if (!writeBroker(status, broker))
    {
        return false;
    }

    const int written = std::snprintf(buffer, size, HaStatusJson::FORMAT, stateName(status.state),
                                      reasonValue(status.reason), failures, connectedFor, lastUp, broker);
    return written >= 0 && static_cast<std::size_t>(written) < size;
}

bool formatHaStatusJson(const LinkStatus &status, char *buffer, std::size_t size,
                        ArduinoJson::Allocator &allocator)
{
    (void)allocator; // not used yet
    return formatHaStatusJson(status, buffer, size);
}
