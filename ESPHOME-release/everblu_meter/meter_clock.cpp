/**
 * @file meter_clock.cpp
 * @brief Implementation of the meter clock offset and corrected wake window
 */

#include "meter_clock.h"

#include <stdio.h>

namespace
{
    const int64_t MIN_VALID_EPOCH = 1609459200; // 2021-01-01 00:00:00 UTC
    const int MINUTES_PER_DAY = 24 * 60;
    const int64_t SECONDS_PER_DAY = 24 * 60 * 60;

    int64_t floorDiv(int64_t a, int64_t b)
    {
        int64_t q = a / b;
        if ((a % b != 0) && ((a < 0) != (b < 0)))
            q--;
        return q;
    }

    int wrapMinuteOfDay(int64_t minute)
    {
        return (int)(minute - floorDiv(minute, MINUTES_PER_DAY) * MINUTES_PER_DAY);
    }

    // Days since 1970-01-01 for a proleptic Gregorian date (H. Hinnant's
    // algorithm). Used instead of timegm(), which the ESP8266 core lacks.
    int64_t daysFromCivil(int64_t y, unsigned m, unsigned d)
    {
        y -= m <= 2;
        const int64_t era = (y >= 0 ? y : y - 399) / 400;
        const unsigned yoe = (unsigned)(y - era * 400);
        const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
        const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + (int64_t)doe - 719468;
    }

    void civilFromDays(int64_t z, int64_t &y, unsigned &m, unsigned &d)
    {
        z += 719468;
        const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
        const unsigned doe = (unsigned)(z - era * 146097);
        const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const unsigned mp = (5 * doy + 2) / 153;
        d = doy - (153 * mp + 2) / 5 + 1;
        m = mp < 10 ? mp + 3 : mp - 9;
        y = (int64_t)yoe + era * 400 + (m <= 2);
    }

    bool readNumber(const char *text, int digits, int &out)
    {
        int value = 0;
        for (int i = 0; i < digits; i++)
        {
            const char c = text[i];
            if (c < '0' || c > '9')
                return false;
            value = value * 10 + (c - '0');
        }
        out = value;
        return true;
    }
}

bool MeterClock::isValidUtc(time_t utc)
{
    return (int64_t)utc >= MIN_VALID_EPOCH;
}

bool MeterClock::parseMeterTime(const char *text, int64_t &secondsOut)
{
    if (text == nullptr)
        return false;

    // Fixed layout "YYYY-MM-DD HH:MM:SS"
    for (int i = 0; i < 19; i++)
    {
        if (text[i] == '\0')
            return false;
    }
    if (text[4] != '-' || text[7] != '-' || text[10] != ' ' || text[13] != ':' || text[16] != ':')
        return false;

    int year, month, day, hour, minute, second;
    if (!readNumber(text, 4, year) || !readNumber(text + 5, 2, month) || !readNumber(text + 8, 2, day) ||
        !readNumber(text + 11, 2, hour) || !readNumber(text + 14, 2, minute) || !readNumber(text + 17, 2, second))
        return false;

    if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59)
        return false;

    secondsOut = daysFromCivil(year, (unsigned)month, (unsigned)day) * SECONDS_PER_DAY +
                 (int64_t)hour * 3600 + (int64_t)minute * 60 + second;
    return true;
}

MeterWakeWindow MeterClock::compute(const char *meterTime, int startHour, int endHour,
                                    time_t utcNow, int tzOffsetMinutes)
{
    MeterWakeWindow window;

    const int start = startHour < 0 ? 0 : (startHour > 23 ? 23 : startHour);
    const int end = endHour < 0 ? 0 : (endHour > 23 ? 23 : endHour);

    window.espTimeValid = isValidUtc(utcNow);

    int64_t meterSeconds = 0;
    window.meterClockValid = parseMeterTime(meterTime, meterSeconds);

    int correctionMinutes = 0;
    if (window.offsetKnown())
    {
        const int64_t localNow = (int64_t)utcNow + (int64_t)tzOffsetMinutes * 60;
        const int64_t diffSeconds = meterSeconds - localNow;
        // Round half away from zero to the nearest minute
        const int64_t diffMinutes = diffSeconds >= 0 ? (diffSeconds + 30) / 60 : -((-diffSeconds + 30) / 60);
        window.clockOffsetMinutes = (int32_t)diffMinutes;

        // Fold into [-12 h, +12 h) so a wrong date does not disturb the time of day
        correctionMinutes = wrapMinuteOfDay(diffMinutes);
        if (correctionMinutes >= MINUTES_PER_DAY / 2)
            correctionMinutes -= MINUTES_PER_DAY;
    }

    window.wakeLocalMinute = wrapMinuteOfDay((int64_t)start * 60 - correctionMinutes);
    window.sleepLocalMinute = wrapMinuteOfDay((int64_t)end * 60 - correctionMinutes);
    return window;
}

time_t MeterClock::nextOccurrenceUtc(int localMinuteOfDay, time_t utcNow, int tzOffsetMinutes)
{
    if (!isValidUtc(utcNow))
        return 0;

    const int64_t tzSeconds = (int64_t)tzOffsetMinutes * 60;
    const int64_t localNow = (int64_t)utcNow + tzSeconds;
    const int64_t dayStart = floorDiv(localNow, SECONDS_PER_DAY) * SECONDS_PER_DAY;
    int64_t candidate = dayStart + (int64_t)wrapMinuteOfDay(localMinuteOfDay) * 60;
    if (candidate <= localNow)
        candidate += SECONDS_PER_DAY;
    return (time_t)(candidate - tzSeconds);
}

void MeterClock::formatHHMM(int minuteOfDay, char *buf, size_t len)
{
    if (buf == nullptr || len == 0)
        return;
    const int m = wrapMinuteOfDay(minuteOfDay);
    snprintf(buf, len, "%02d:%02d", m / 60, m % 60);
}

void MeterClock::formatIsoUtc(time_t utc, char *buf, size_t len)
{
    if (buf == nullptr || len == 0)
        return;
    const int64_t t = (int64_t)utc;
    const int64_t days = floorDiv(t, SECONDS_PER_DAY);
    const int64_t secs = t - days * SECONDS_PER_DAY;
    int64_t y;
    unsigned m, d;
    civilFromDays(days, y, m, d);
    snprintf(buf, len, "%04d-%02u-%02uT%02d:%02d:%02dZ", (int)y, m, d,
             (int)(secs / 3600), (int)((secs % 3600) / 60), (int)(secs % 60));
}
