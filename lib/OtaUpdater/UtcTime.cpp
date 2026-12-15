#include "UtcTime.h"

namespace
{
    constexpr int64_t SECONDS_PER_DAY = 86400;

    // Days since 1970-01-01 of a proleptic Gregorian date (Howard Hinnant's
    // days_from_civil; month 1-12).
    int64_t daysFromCivil(int64_t year, unsigned month, unsigned day)
    {
        year -= month <= 2 ? 1 : 0;
        const int64_t era = (year >= 0 ? year : year - 399) / 400;
        const unsigned yearOfEra = static_cast<unsigned>(year - era * 400);
        const unsigned dayOfYear = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
        const unsigned dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
        return era * 146097 + static_cast<int64_t>(dayOfEra) - 719468;
    }

    // Inverse of daysFromCivil (civil_from_days).
    void civilFromDays(int64_t days, int64_t &year, unsigned &month, unsigned &day)
    {
        days += 719468;
        const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
        const unsigned dayOfEra = static_cast<unsigned>(days - era * 146097);
        const unsigned yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
        const unsigned dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
        const unsigned monthIndex = (5 * dayOfYear + 2) / 153;
        day = dayOfYear - (153 * monthIndex + 2) / 5 + 1;
        month = monthIndex < 10 ? monthIndex + 3 : monthIndex - 9;
        year = static_cast<int64_t>(yearOfEra) + era * 400 + (month <= 2 ? 1 : 0);
    }

    bool isLeapYear(int64_t year)
    {
        return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    }

    unsigned daysInMonth(int64_t year, unsigned month)
    {
        static const unsigned DAYS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        return month == 2 && isLeapYear(year) ? 29 : DAYS[month - 1];
    }

    // Writes `value` as exactly `width` decimal digits (value < 10^width).
    char *writeDigits(char *out, unsigned value, int width)
    {
        for (int i = width - 1; i >= 0; --i)
        {
            out[i] = static_cast<char>('0' + value % 10);
            value /= 10;
        }
        return out + width;
    }

    // Reads exactly `width` decimal digits from `text`; false if any isn't one.
    bool readDigits(const char *text, int width, unsigned &value)
    {
        value = 0;
        for (int i = 0; i < width; ++i)
        {
            if (text[i] < '0' || text[i] > '9')
            {
                return false;
            }
            value = value * 10 + static_cast<unsigned>(text[i] - '0');
        }
        return true;
    }
}

namespace UtcTime
{
    void formatIso(int64_t epochSeconds, char (&out)[ISO_BUFFER_SIZE])
    {
        const int64_t days = epochSeconds / SECONDS_PER_DAY;
        const unsigned secondOfDay = static_cast<unsigned>(epochSeconds % SECONDS_PER_DAY);
        int64_t year;
        unsigned month;
        unsigned day;
        civilFromDays(days, year, month, day);

        char *p = out;
        p = writeDigits(p, static_cast<unsigned>(year), 4);
        *p++ = '-';
        p = writeDigits(p, month, 2);
        *p++ = '-';
        p = writeDigits(p, day, 2);
        *p++ = 'T';
        p = writeDigits(p, secondOfDay / 3600, 2);
        *p++ = ':';
        p = writeDigits(p, secondOfDay / 60 % 60, 2);
        *p++ = ':';
        p = writeDigits(p, secondOfDay % 60, 2);
        *p++ = 'Z';
        *p = '\0';
    }

    bool parseBuildTimestamp(const char *text, int64_t &epochSeconds)
    {
        // "YYYY-MM-DDTHH:MM:SS": digits at fixed positions, separators between.
        if (text == nullptr)
        {
            return false;
        }
        unsigned year, month, day, hour, minute, second;
        const bool shapeOk = readDigits(text, 4, year) && text[4] == '-' &&
                             readDigits(text + 5, 2, month) && text[7] == '-' &&
                             readDigits(text + 8, 2, day) && text[10] == 'T' &&
                             readDigits(text + 11, 2, hour) && text[13] == ':' &&
                             readDigits(text + 14, 2, minute) && text[16] == ':' &&
                             readDigits(text + 17, 2, second) && text[19] == '\0';
        if (!shapeOk || year < 1970 || month < 1 || month > 12 || day < 1 ||
            day > daysInMonth(year, month) || hour > 23 || minute > 59 || second > 59)
        {
            return false;
        }

        epochSeconds = daysFromCivil(year, month, day) * SECONDS_PER_DAY +
                       static_cast<int64_t>(hour) * 3600 + minute * 60 + second;
        return true;
    }

    int64_t plausibilityFloor(const char *buildTimestamp)
    {
        int64_t buildTime;
        return parseBuildTimestamp(buildTimestamp, buildTime) ? buildTime : FIXED_PLAUSIBILITY_FLOOR;
    }
}
