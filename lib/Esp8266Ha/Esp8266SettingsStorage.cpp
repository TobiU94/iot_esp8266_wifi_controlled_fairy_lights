#include "Esp8266SettingsStorage.h"

#include <EEPROM.h>
#include <string.h>

bool Esp8266SettingsStorage::read(std::uint8_t *buffer, std::size_t length)
{
    EEPROM.begin(length);
    memcpy(buffer, EEPROM.getConstDataPtr(), length);
    EEPROM.end(); // nothing changed, so nothing is written; frees the copy
    return true;
}

bool Esp8266SettingsStorage::write(const std::uint8_t *buffer, std::size_t length)
{
    EEPROM.begin(length);
    for (std::size_t i = 0; i < length; ++i)
    {
        EEPROM.write(static_cast<int>(i), buffer[i]);
    }
    const bool committed = EEPROM.commit();
    EEPROM.end();
    return committed;
}
