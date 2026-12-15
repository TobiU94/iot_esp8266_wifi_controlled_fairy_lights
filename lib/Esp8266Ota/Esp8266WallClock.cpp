#include "Esp8266WallClock.h"
#include <Arduino.h>
#include <time.h>

void Esp8266WallClock::begin()
{
    configTime(0, 0, "pool.ntp.org", "time.google.com");
}

bool Esp8266WallClock::utcNow(int64_t &epochSeconds) const
{
    const time_t now = time(nullptr);
    if (now <= 0)
    {
        return false;
    }
    epochSeconds = static_cast<int64_t>(now);
    return true;
}
