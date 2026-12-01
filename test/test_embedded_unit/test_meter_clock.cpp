/**
 * @file test_meter_clock.cpp
 * @brief Host tests for MeterClock (meter clock offset and corrected wake window)
 */

#include <unity.h>

#include "services/meter_clock.h"
#include "services/schedule_manager.h"

namespace
{
    // 2025-06-15 12:00:00 UTC
    const time_t NOON_UTC = 1749988800;
}

void test_meter_clock_behind_shifts_window_later(void)
{
    // UK summer time (UTC+1) while the meter clock stayed on GMT: an hour behind.
    const MeterWakeWindow w = MeterClock::compute("2025-06-15 12:00:00", 6, 18, NOON_UTC, 60);

    TEST_ASSERT_TRUE(w.offsetKnown());
    TEST_ASSERT_EQUAL_INT32(-60, w.clockOffsetMinutes);
    TEST_ASSERT_EQUAL(7 * 60, w.wakeLocalMinute);
    TEST_ASSERT_EQUAL(19 * 60, w.sleepLocalMinute);
}

void test_meter_clock_drift_is_rounded_to_the_nearest_minute(void)
{
    // 7 min 31 s fast rounds to 8 minutes
    MeterWakeWindow w = MeterClock::compute("2025-06-15 12:07:31", 8, 18, NOON_UTC, 0);
    TEST_ASSERT_EQUAL_INT32(8, w.clockOffsetMinutes);
    TEST_ASSERT_EQUAL(7 * 60 + 52, w.wakeLocalMinute);

    // 31 s slow rounds to -1 minute, 29 s slow to 0
    w = MeterClock::compute("2025-06-15 11:59:29", 8, 18, NOON_UTC, 0);
    TEST_ASSERT_EQUAL_INT32(-1, w.clockOffsetMinutes);
    w = MeterClock::compute("2025-06-15 11:59:31", 8, 18, NOON_UTC, 0);
    TEST_ASSERT_EQUAL_INT32(0, w.clockOffsetMinutes);
    TEST_ASSERT_EQUAL(8 * 60, w.wakeLocalMinute);
}

void test_meter_clock_correction_wraps_past_midnight(void)
{
    // Meter 90 minutes fast: a 00:00 wake is really 22:30 the previous evening.
    const MeterWakeWindow w = MeterClock::compute("2025-06-15 13:30:00", 0, 6, NOON_UTC, 0);

    TEST_ASSERT_EQUAL(22 * 60 + 30, w.wakeLocalMinute);
    TEST_ASSERT_EQUAL(4 * 60 + 30, w.sleepLocalMinute);
}

void test_meter_clock_wrong_date_keeps_the_time_of_day(void)
{
    // Same time of day, wrong date: the window is unchanged and the full
    // difference is still reported.
    const MeterWakeWindow w = MeterClock::compute("2025-06-14 12:00:00", 8, 18, NOON_UTC, 0);

    TEST_ASSERT_TRUE(w.offsetKnown());
    TEST_ASSERT_EQUAL_INT32(-24 * 60, w.clockOffsetMinutes);
    TEST_ASSERT_EQUAL(8 * 60, w.wakeLocalMinute);
    TEST_ASSERT_EQUAL(18 * 60, w.sleepLocalMinute);
}

void test_meter_clock_invalid_meter_clock_falls_back_to_raw_hours(void)
{
    const char *bad[] = {"", "2025-13-01 00:00:00", "2025-06-15 24:00:00", "2025-06-15", "garbage-string-here"};
    for (const char *text : bad)
    {
        const MeterWakeWindow w = MeterClock::compute(text, 8, 18, NOON_UTC, 60);
        TEST_ASSERT_TRUE_MESSAGE(w.espTimeValid, text);
        TEST_ASSERT_FALSE_MESSAGE(w.meterClockValid, text);
        TEST_ASSERT_FALSE_MESSAGE(w.offsetKnown(), text);
        TEST_ASSERT_EQUAL_MESSAGE(8 * 60, w.wakeLocalMinute, text);
        TEST_ASSERT_EQUAL_MESSAGE(18 * 60, w.sleepLocalMinute, text);
    }

    const MeterWakeWindow nullClock = MeterClock::compute(nullptr, 8, 18, NOON_UTC, 0);
    TEST_ASSERT_FALSE(nullClock.meterClockValid);
}

void test_meter_clock_unset_esp_time_falls_back_to_raw_hours(void)
{
    // A manual read before NTP / Home Assistant time sync: the ESP clock is at or
    // near 1970, so no offset can be measured even though the meter clock is good.
    const time_t unset[] = {0, 1609459199};
    for (time_t now : unset)
    {
        const MeterWakeWindow w = MeterClock::compute("2025-06-15 12:00:00", 6, 18, now, 60);
        TEST_ASSERT_FALSE(w.espTimeValid);
        TEST_ASSERT_TRUE(w.meterClockValid);
        TEST_ASSERT_FALSE(w.offsetKnown());
        TEST_ASSERT_EQUAL(6 * 60, w.wakeLocalMinute);
        TEST_ASSERT_EQUAL(18 * 60, w.sleepLocalMinute);
        TEST_ASSERT_EQUAL(0, (long)MeterClock::nextOccurrenceUtc(6 * 60, now, 60));
    }

    TEST_ASSERT_TRUE(MeterClock::isValidUtc(1609459200));
}

void test_meter_clock_next_occurrence_today_or_tomorrow(void)
{
    // Later today
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 3600), (long)MeterClock::nextOccurrenceUtc(13 * 60, NOON_UTC, 0));
    // Exactly now rolls to tomorrow
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 86400), (long)MeterClock::nextOccurrenceUtc(12 * 60, NOON_UTC, 0));
    // Already passed today
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 20 * 3600), (long)MeterClock::nextOccurrenceUtc(8 * 60, NOON_UTC, 0));
}

void test_meter_clock_next_occurrence_honours_the_timezone(void)
{
    // UTC-5: local time is 07:00, so 08:00 local is 13:00 UTC the same day.
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 3600), (long)MeterClock::nextOccurrenceUtc(8 * 60, NOON_UTC, -300));

    // 23:30 UTC at UTC+1 is already 00:30 on the 16th locally, so the next local
    // midnight is the 17th: 23:00 UTC on the 16th.
    const time_t lateUtc = 1750030200; // 2025-06-15 23:30:00 UTC
    TEST_ASSERT_EQUAL((long)(lateUtc + 23 * 3600 + 1800), (long)MeterClock::nextOccurrenceUtc(0, lateUtc, 60));
}

void test_meter_clock_formatting(void)
{
    char buf[24];

    MeterClock::formatHHMM(22 * 60 + 30, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("22:30", buf);
    MeterClock::formatHHMM(-30, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("23:30", buf);

    MeterClock::formatIsoUtc(NOON_UTC, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("2025-06-15T12:00:00Z", buf);
    MeterClock::formatIsoUtc(951868799, buf, sizeof(buf)); // leap day
    TEST_ASSERT_EQUAL_STRING("2000-02-29T23:59:59Z", buf);
}

void test_aligned_read_minute_uses_the_corrected_window(void)
{
    // Whole-hour window, midpoint and start
    TEST_ASSERT_EQUAL(13 * 60, ScheduleManager::alignedReadMinuteOfDay(7 * 60, 19 * 60, 0, true));
    TEST_ASSERT_EQUAL(7 * 60, ScheduleManager::alignedReadMinuteOfDay(7 * 60, 19 * 60, 0, false));
    TEST_ASSERT_EQUAL(7 * 60 + 30, ScheduleManager::alignedReadMinuteOfDay(7 * 60, 19 * 60, 30, false));

    // A window shifted by a minute-level clock offset keeps that offset
    TEST_ASSERT_EQUAL(13 * 60 + 23, ScheduleManager::alignedReadMinuteOfDay(7 * 60 + 23, 19 * 60 + 23, 0, true));

    // Window crossing midnight (22:00-06:00): midpoint is 02:00
    TEST_ASSERT_EQUAL(2 * 60, ScheduleManager::alignedReadMinuteOfDay(22 * 60, 6 * 60, 0, true));

    // Empty window
    TEST_ASSERT_EQUAL(-1, ScheduleManager::alignedReadMinuteOfDay(8 * 60, 8 * 60, 0, true));
}
