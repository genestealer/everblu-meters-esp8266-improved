/**
 * @file schedule_manager.cpp
 * @brief Implementation of schedule management
 */

#include "schedule_manager.h"
#include "../core/logging.h"

// Static member initialization
const char *ScheduleManager::s_schedule = "Monday-Friday";
int ScheduleManager::s_readHourUtc = 10;
int ScheduleManager::s_readMinuteUtc = 0;
int ScheduleManager::s_readHourLocal = 10;
int ScheduleManager::s_readMinuteLocal = 0;
int ScheduleManager::s_timezoneOffsetMinutes = 0;

void ScheduleManager::begin(const char *schedule, int readHourUtc, int readMinuteUtc, int timezoneOffsetMinutes)
{
    s_timezoneOffsetMinutes = timezoneOffsetMinutes;
    setSchedule(schedule);
    setReadingTimeFromUtc(readHourUtc, readMinuteUtc);

    LOG_I("everblu_meter", "Initialized: schedule=%s, read_time=%02d:%02d UTC (offset=%d min)",
          s_schedule, s_readHourUtc, s_readMinuteUtc, s_timezoneOffsetMinutes);
}

bool ScheduleManager::isValidSchedule(const char *schedule)
{
    if (schedule == nullptr)
    {
        return false;
    }

    return (strcmp(schedule, "Monday-Friday") == 0 ||
            strcmp(schedule, "Monday-Saturday") == 0 ||
            strcmp(schedule, "Monday-Sunday") == 0 ||
            strcmp(schedule, "Monday") == 0 ||
            strcmp(schedule, "Tuesday") == 0 ||
            strcmp(schedule, "Wednesday") == 0 ||
            strcmp(schedule, "Thursday") == 0 ||
            strcmp(schedule, "Friday") == 0 ||
            strcmp(schedule, "Saturday") == 0 ||
            strcmp(schedule, "Sunday") == 0);
}

void ScheduleManager::setSchedule(const char *schedule)
{
    if (isValidSchedule(schedule))
    {
        s_schedule = schedule;
        LOG_I("everblu_meter", "Reading schedule set to: %s", s_schedule);
    }
    else
    {
        LOG_W("everblu_meter", "Invalid schedule '%s' - falling back to 'Monday-Friday'",
              schedule ? schedule : "(null)");
        s_schedule = "Monday-Friday";
    }
}

const char *ScheduleManager::getSchedule()
{
    return s_schedule;
}

bool ScheduleManager::isReadingDay(struct tm *ptm)
{
    return matchesReadingDay(s_schedule, ptm);
}

static const char *const DAY_NAMES[7] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                         "Thursday", "Friday", "Saturday"};

bool ScheduleManager::isKnownSchedule(const char *schedule)
{
    if (schedule == nullptr)
        return false;
    if (strcmp(schedule, "Monday-Friday") == 0 || strcmp(schedule, "Monday-Saturday") == 0 ||
        strcmp(schedule, "Monday-Sunday") == 0)
        return true;
    for (const char *day : DAY_NAMES)
    {
        if (strcmp(schedule, day) == 0)
            return true;
    }
    return false;
}

bool ScheduleManager::matchesReadingDay(const char *schedule, const struct tm *ptm)
{
    if (!ptm)
        return false;

    if (schedule == nullptr)
    {
        schedule = "Monday-Friday";
    }

    if (!isKnownSchedule(schedule))
    {
        // Unknown schedule: skip the read rather than guessing a day.
        LOG_W("everblu_meter", "Unknown reading_schedule '%s'; skipping scheduled read.", schedule);
        return false;
    }

    // ptm->tm_wday: 0=Sunday, 1=Monday, ..., 6=Saturday
    const int dayOfWeek = ptm->tm_wday;

    if (strcmp(schedule, "Monday-Friday") == 0)
    {
        return dayOfWeek >= 1 && dayOfWeek <= 5; // Monday-Friday
    }
    if (strcmp(schedule, "Monday-Saturday") == 0)
    {
        return dayOfWeek >= 1 && dayOfWeek <= 6; // Monday-Saturday
    }
    if (strcmp(schedule, "Monday-Sunday") == 0)
    {
        return true; // All days including Sunday (dayOfWeek 0-6)
    }
    // Single day reading schedule
    return dayOfWeek >= 0 && dayOfWeek <= 6 && strcmp(schedule, DAY_NAMES[dayOfWeek]) == 0;
}

int ScheduleManager::dateKey(const struct tm *ptm)
{
    if (!ptm)
        return -1;

    return (ptm->tm_year + 1900) * 1000 + ptm->tm_yday;
}

void ScheduleManager::setReadingTimeFromLocal(int hourLocal, int minuteLocal)
{
    s_readHourLocal = constrain(hourLocal, 0, 23);
    s_readMinuteLocal = constrain(minuteLocal, 0, 59);

    recalculateUtcFromLocal();
}

void ScheduleManager::setReadingTimeFromUtc(int hourUtc, int minuteUtc)
{
    s_readHourUtc = constrain(hourUtc, 0, 23);
    s_readMinuteUtc = constrain(minuteUtc, 0, 59);

    recalculateLocalFromUtc();
}

int ScheduleManager::getReadingHourUtc()
{
    return s_readHourUtc;
}

int ScheduleManager::getReadingMinuteUtc()
{
    return s_readMinuteUtc;
}

int ScheduleManager::getReadingHourLocal()
{
    return s_readHourLocal;
}

int ScheduleManager::getReadingMinuteLocal()
{
    return s_readMinuteLocal;
}

bool ScheduleManager::autoAlignToMeterWindow(int meterTimeStartHour, int meterTimeEndHour, bool useMidpoint)
{
    int timeStart = constrain(meterTimeStartHour, 0, 23);
    int timeEnd = constrain(meterTimeEndHour, 0, 23);

    const int aligned = alignedReadMinuteOfDay(timeStart * 60, timeEnd * 60, s_readMinuteLocal, useMidpoint);
    if (aligned < 0)
    {
        TS_PRINTLN("[SCHEDULE] [WARN] Cannot auto-align: meter window is invalid (0 hours)");
        return false;
    }

    setReadingTimeFromLocal(aligned / 60, aligned % 60);

    LOG_I("everblu_meter", "Auto-aligned reading time to %02d:%02d local-offset (%02d:%02d UTC) "
                           "(meter window %02d-%02d local)",
          s_readHourLocal, s_readMinuteLocal, s_readHourUtc, s_readMinuteUtc, timeStart, timeEnd);

    return true;
}

int ScheduleManager::alignedReadMinuteOfDay(int windowStartMinute, int windowEndMinute, int readMinute,
                                            bool useMidpoint)
{
    const int day = 24 * 60;
    const int start = ((windowStartMinute % day) + day) % day;
    const int end = ((windowEndMinute % day) + day) % day;
    const int window = (end - start + day) % day;

    if (window == 0)
    {
        return -1;
    }

    int aligned = start;
    if (useMidpoint)
    {
        aligned += ((window / 60) / 2) * 60;
    }
    aligned += constrain(readMinute, 0, 59);

    return aligned % day;
}

int ScheduleManager::getTimezoneOffsetMinutes()
{
    return s_timezoneOffsetMinutes;
}

void ScheduleManager::setTimezoneOffset(int offsetMinutes)
{
    s_timezoneOffsetMinutes = offsetMinutes;
    recalculateLocalFromUtc();
    LOG_I("everblu_meter", "Timezone offset set to %d minutes", s_timezoneOffsetMinutes);
}

void ScheduleManager::recalculateLocalFromUtc()
{
    localReadingTime(s_readHourUtc, s_readMinuteUtc, s_timezoneOffsetMinutes,
                     s_readHourLocal, s_readMinuteLocal);
}

void ScheduleManager::localReadingTime(int hourUtc, int minuteUtc, int offsetMinutes,
                                       int &hourLocalOut, int &minuteLocalOut)
{
    const int totalUtcMin = constrain(hourUtc, 0, 23) * 60 + constrain(minuteUtc, 0, 59);
    int localMin = (totalUtcMin + offsetMinutes) % (24 * 60);

    if (localMin < 0)
    {
        localMin += 24 * 60;
    }

    hourLocalOut = localMin / 60;
    minuteLocalOut = localMin % 60;
}

void ScheduleManager::recalculateUtcFromLocal()
{
    int totalLocalMin = s_readHourLocal * 60 + s_readMinuteLocal;
    int utcMin = (totalLocalMin - s_timezoneOffsetMinutes) % (24 * 60);

    if (utcMin < 0)
    {
        utcMin += 24 * 60;
    }

    s_readHourUtc = utcMin / 60;
    s_readMinuteUtc = utcMin % 60;
}
