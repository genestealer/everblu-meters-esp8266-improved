/**
 * @file test_schedule_manager.cpp
 * @brief Unit tests for ScheduleManager - schedule logic, timezone conversion, auto-alignment
 *
 * Test registration lives in test_runner.cpp.
 */

#include <unity.h>
#include <ctime>
#include <cstring>
#include <string>
#include <Arduino.h>
#include "native_fakes.h"
#include "services/schedule_manager.h"

// Wrapper to drive ScheduleManager using the legacy isReadingDay signature
static bool isReadingDay(struct tm *ptm, const char *schedule)
{
    ScheduleManager::setSchedule(schedule);
    return ScheduleManager::isReadingDay(ptm);
}

/**
 * Helper to create a tm structure for a specific day of week
 * @param dayOfWeek 0 = Sunday, 1 = Monday, ..., 6 = Saturday
 */
struct tm createTmForDay(int dayOfWeek)
{
    struct tm timeinfo = {};
    timeinfo.tm_wday = dayOfWeek;
    timeinfo.tm_year = 125; // 2025
    timeinfo.tm_mon = 1;    // February
    timeinfo.tm_mday = 10;  // Arbitrary date
    timeinfo.tm_hour = 12;
    timeinfo.tm_min = 0;
    timeinfo.tm_sec = 0;
    return timeinfo;
}

/**
 * Test: Monday-Friday schedule includes all weekdays
 */
void test_schedule_monday_friday(void)
{
    struct tm monday = createTmForDay(1);
    struct tm tuesday = createTmForDay(2);
    struct tm wednesday = createTmForDay(3);
    struct tm thursday = createTmForDay(4);
    struct tm friday = createTmForDay(5);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_TRUE(isReadingDay(&monday, "Monday-Friday"));
    TEST_ASSERT_TRUE(isReadingDay(&tuesday, "Monday-Friday"));
    TEST_ASSERT_TRUE(isReadingDay(&wednesday, "Monday-Friday"));
    TEST_ASSERT_TRUE(isReadingDay(&thursday, "Monday-Friday"));
    TEST_ASSERT_TRUE(isReadingDay(&friday, "Monday-Friday"));
    TEST_ASSERT_FALSE(isReadingDay(&saturday, "Monday-Friday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Monday-Friday"));
}

/**
 * Test: Monday-Saturday schedule includes Monday through Saturday
 */
void test_schedule_monday_saturday(void)
{
    struct tm monday = createTmForDay(1);
    struct tm tuesday = createTmForDay(2);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_TRUE(isReadingDay(&monday, "Monday-Saturday"));
    TEST_ASSERT_TRUE(isReadingDay(&tuesday, "Monday-Saturday"));
    TEST_ASSERT_TRUE(isReadingDay(&saturday, "Monday-Saturday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Monday-Saturday"));
}

/**
 * Test: Monday-Sunday schedule includes ALL days (CRITICAL - this was the bug)
 * Sunday (dayOfWeek = 0) MUST be included
 */
void test_schedule_monday_sunday_includes_sunday(void)
{
    struct tm monday = createTmForDay(1);
    struct tm tuesday = createTmForDay(2);
    struct tm wednesday = createTmForDay(3);
    struct tm thursday = createTmForDay(4);
    struct tm friday = createTmForDay(5);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    // All days must be true for Monday-Sunday schedule
    TEST_ASSERT_TRUE(isReadingDay(&monday, "Monday-Sunday"));
    TEST_ASSERT_TRUE(isReadingDay(&tuesday, "Monday-Sunday"));
    TEST_ASSERT_TRUE(isReadingDay(&wednesday, "Monday-Sunday"));
    TEST_ASSERT_TRUE(isReadingDay(&thursday, "Monday-Sunday"));
    TEST_ASSERT_TRUE(isReadingDay(&friday, "Monday-Sunday"));
    TEST_ASSERT_TRUE(isReadingDay(&saturday, "Monday-Sunday"));

    // CRITICAL: Sunday (dayOfWeek = 0) MUST return true
    // This was the bug: previous code returned (dayOfWeek != 0) which excluded Sunday
    TEST_ASSERT_TRUE(isReadingDay(&sunday, "Monday-Sunday"));
}

/**
 * Test: Monday schedule includes Monday
 */
void test_schedule_monday_only(void)
{
    struct tm monday = createTmForDay(1);
    struct tm tuesday = createTmForDay(2);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_TRUE(isReadingDay(&monday, "Monday"));
    TEST_ASSERT_FALSE(isReadingDay(&tuesday, "Monday"));
    TEST_ASSERT_FALSE(isReadingDay(&saturday, "Monday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Monday"));
}

/**
 * Test: Tuesday schedule includes Tuesday
 */
void test_schedule_tuesday_only(void)
{
    struct tm monday = createTmForDay(1);
    struct tm tuesday = createTmForDay(2);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_FALSE(isReadingDay(&monday, "Tuesday"));
    TEST_ASSERT_TRUE(isReadingDay(&tuesday, "Tuesday"));
    TEST_ASSERT_FALSE(isReadingDay(&saturday, "Tuesday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Tuesday"));
}

/**
 * Test: Wednesday schedule includes Wednesday
 */
void test_schedule_wednesday_only(void)
{
    struct tm monday = createTmForDay(1);
    struct tm wednesday = createTmForDay(3);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_FALSE(isReadingDay(&monday, "Wednesday"));
    TEST_ASSERT_TRUE(isReadingDay(&wednesday, "Wednesday"));
    TEST_ASSERT_FALSE(isReadingDay(&saturday, "Wednesday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Wednesday"));
}

/**
 * Test: Thursday schedule includes Thursday
 */
void test_schedule_thursday_only(void)
{
    struct tm monday = createTmForDay(1);
    struct tm thursday = createTmForDay(4);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_FALSE(isReadingDay(&monday, "Thursday"));
    TEST_ASSERT_TRUE(isReadingDay(&thursday, "Thursday"));
    TEST_ASSERT_FALSE(isReadingDay(&saturday, "Thursday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Thursday"));
}

/**
 * Test: Friday schedule includes Friday
 */
void test_schedule_friday_only(void)
{
    struct tm monday = createTmForDay(1);
    struct tm friday = createTmForDay(5);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_FALSE(isReadingDay(&monday, "Friday"));
    TEST_ASSERT_TRUE(isReadingDay(&friday, "Friday"));
    TEST_ASSERT_FALSE(isReadingDay(&saturday, "Friday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Friday"));
}

/**
 * Test: Saturday schedule includes Saturday
 */
void test_schedule_saturday_only(void)
{
    struct tm monday = createTmForDay(1);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_FALSE(isReadingDay(&monday, "Saturday"));
    TEST_ASSERT_TRUE(isReadingDay(&saturday, "Saturday"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "Saturday"));
}

/**
 * Test: Sunday schedule includes Sunday
 */
void test_schedule_sunday_only(void)
{
    struct tm monday = createTmForDay(1);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_FALSE(isReadingDay(&monday, "Sunday"));
    TEST_ASSERT_FALSE(isReadingDay(&saturday, "Sunday"));
    TEST_ASSERT_TRUE(isReadingDay(&sunday, "Sunday"));
}

/**
 * Test: Invalid schedule falls back to Monday-Friday schedule
 */
void test_schedule_invalid(void)
{
    struct tm monday = createTmForDay(1);
    struct tm sunday = createTmForDay(0);

    // Invalid schedule string should be treated as Monday-Friday:
    // weekdays are reading days, Sunday is not.
    TEST_ASSERT_TRUE(isReadingDay(&monday, "InvalidSchedule"));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, "InvalidSchedule"));
}

/**
 * Test: Empty schedule string falls back to Monday-Friday
 */
void test_schedule_empty(void)
{
    struct tm monday = createTmForDay(1);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_TRUE(isReadingDay(&monday, ""));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, ""));
}

/**
 * Test: Null schedule string must not crash and falls back to Monday-Friday
 */
void test_schedule_null(void)
{
    struct tm monday = createTmForDay(1);
    struct tm sunday = createTmForDay(0);

    TEST_ASSERT_TRUE(isReadingDay(&monday, nullptr));
    TEST_ASSERT_FALSE(isReadingDay(&sunday, nullptr));
}

/**
 * Test: Null tm pointer must not crash and is never a reading day
 */
void test_schedule_null_tm_is_not_a_reading_day(void)
{
    ScheduleManager::setSchedule("Monday-Sunday");
    TEST_ASSERT_FALSE(ScheduleManager::isReadingDay(nullptr));
}

/**
 * Test: matchesReadingDay() defaults a null schedule to Monday-Friday
 *
 * setSchedule() substitutes its own default, so this branch is only reachable
 * through the stateless entry point that MeterReader calls with whatever its
 * config provider returns.
 */
void test_matches_reading_day_defaults_a_null_schedule_to_weekdays(void)
{
    struct tm monday = createTmForDay(1);
    struct tm saturday = createTmForDay(6);

    TEST_ASSERT_TRUE(ScheduleManager::matchesReadingDay(nullptr, &monday));
    TEST_ASSERT_FALSE(ScheduleManager::matchesReadingDay(nullptr, &saturday));
}

/**
 * Test: an unrecognised schedule never matches and says why (Copilot finding on #163)
 */
void test_matches_reading_day_warns_about_an_unknown_schedule(void)
{
    struct tm monday = createTmForDay(1);
    std::string log;
    NativeSerial::capture() = &log;
    const bool matched = ScheduleManager::matchesReadingDay("Everyday", &monday);
    NativeSerial::capture() = nullptr;

    TEST_ASSERT_FALSE(matched);
    TEST_ASSERT_TRUE(log.find("Unknown reading_schedule 'Everyday'") != std::string::npos);
    TEST_ASSERT_FALSE(ScheduleManager::isKnownSchedule("Everyday"));
    TEST_ASSERT_FALSE(ScheduleManager::isKnownSchedule(nullptr));
    TEST_ASSERT_TRUE(ScheduleManager::isKnownSchedule("Thursday"));
    TEST_ASSERT_TRUE(ScheduleManager::isKnownSchedule("Monday-Saturday"));
}

/**
 * Test: dateKey distinguishes the same day-of-year in different years
 */
void test_date_key_is_year_aware(void)
{
    struct tm day = {};
    day.tm_year = 125; // 2025
    day.tm_yday = 160;

    struct tm sameDayNextYear = day;
    sameDayNextYear.tm_year = 126; // 2026

    struct tm nextDay = day;
    nextDay.tm_yday = 161;

    TEST_ASSERT_EQUAL(ScheduleManager::dateKey(&day), ScheduleManager::dateKey(&day));
    TEST_ASSERT_NOT_EQUAL(ScheduleManager::dateKey(&day), ScheduleManager::dateKey(&sameDayNextYear));
    TEST_ASSERT_NOT_EQUAL(ScheduleManager::dateKey(&day), ScheduleManager::dateKey(&nextDay));
    TEST_ASSERT_EQUAL(-1, ScheduleManager::dateKey(nullptr));
}

/**
 * Test: All days of week for each schedule type (comprehensive)
 */
void test_all_schedules_all_days(void)
{
    const char *schedules[] = {
        "Monday-Friday",
        "Monday-Saturday",
        "Monday-Sunday"};

    const int expectedMonday[] = {1, 1, 1};    // Mon: yes, yes, yes
    const int expectedTuesday[] = {1, 1, 1};   // Tue: yes, yes, yes
    const int expectedWednesday[] = {1, 1, 1}; // Wed: yes, yes, yes
    const int expectedThursday[] = {1, 1, 1};  // Thu: yes, yes, yes
    const int expectedFriday[] = {1, 1, 1};    // Fri: yes, yes, yes
    const int expectedSaturday[] = {0, 1, 1};  // Sat: no, yes, yes
    const int expectedSunday[] = {0, 0, 1};    // Sun: no, no, yes

    struct tm monday = createTmForDay(1);
    struct tm tuesday = createTmForDay(2);
    struct tm wednesday = createTmForDay(3);
    struct tm thursday = createTmForDay(4);
    struct tm friday = createTmForDay(5);
    struct tm saturday = createTmForDay(6);
    struct tm sunday = createTmForDay(0);

    for (int s = 0; s < 3; s++)
    {
        TEST_ASSERT_EQUAL(expectedMonday[s], isReadingDay(&monday, schedules[s]));
        TEST_ASSERT_EQUAL(expectedTuesday[s], isReadingDay(&tuesday, schedules[s]));
        TEST_ASSERT_EQUAL(expectedWednesday[s], isReadingDay(&wednesday, schedules[s]));
        TEST_ASSERT_EQUAL(expectedThursday[s], isReadingDay(&thursday, schedules[s]));
        TEST_ASSERT_EQUAL(expectedFriday[s], isReadingDay(&friday, schedules[s]));
        TEST_ASSERT_EQUAL(expectedSaturday[s], isReadingDay(&saturday, schedules[s]));
        TEST_ASSERT_EQUAL(expectedSunday[s], isReadingDay(&sunday, schedules[s]));
    }
}

/**
 * Test: UTC reading time is converted to local using a positive (east) offset
 */
void test_reading_time_utc_to_local_positive_offset(void)
{
    ScheduleManager::begin("Monday-Friday", 22, 30, 120); // UTC+2

    TEST_ASSERT_EQUAL_INT(22, ScheduleManager::getReadingHourUtc());
    TEST_ASSERT_EQUAL_INT(30, ScheduleManager::getReadingMinuteUtc());
    // 22:30 UTC + 2h wraps past midnight to 00:30 local
    TEST_ASSERT_EQUAL_INT(0, ScheduleManager::getReadingHourLocal());
    TEST_ASSERT_EQUAL_INT(30, ScheduleManager::getReadingMinuteLocal());
    TEST_ASSERT_EQUAL_INT(120, ScheduleManager::getTimezoneOffsetMinutes());
}

/**
 * Test: UTC reading time is converted to local using a negative (west) offset
 */
void test_reading_time_utc_to_local_negative_offset(void)
{
    ScheduleManager::begin("Monday-Friday", 1, 15, -330); // UTC-5:30

    // 01:15 UTC - 5:30 wraps back to 19:45 local on the previous day
    TEST_ASSERT_EQUAL_INT(19, ScheduleManager::getReadingHourLocal());
    TEST_ASSERT_EQUAL_INT(45, ScheduleManager::getReadingMinuteLocal());
}

/**
 * Test: setting the local reading time round-trips back through UTC
 */
void test_reading_time_local_to_utc_roundtrip(void)
{
    ScheduleManager::begin("Monday-Friday", 10, 0, 60); // UTC+1
    ScheduleManager::setReadingTimeFromLocal(9, 45);

    TEST_ASSERT_EQUAL_INT(9, ScheduleManager::getReadingHourLocal());
    TEST_ASSERT_EQUAL_INT(45, ScheduleManager::getReadingMinuteLocal());
    TEST_ASSERT_EQUAL_INT(8, ScheduleManager::getReadingHourUtc());
    TEST_ASSERT_EQUAL_INT(45, ScheduleManager::getReadingMinuteUtc());
}

/**
 * Test: converting local back to UTC wraps to the previous day when the offset
 * pushes the local time past midnight (recalculateUtcFromLocal's negative branch)
 */
void test_reading_time_local_to_utc_wraps_to_previous_day(void)
{
    ScheduleManager::begin("Monday-Friday", 10, 0, 60); // UTC+1
    ScheduleManager::setReadingTimeFromLocal(0, 30);

    // 00:30 local - 1h offset wraps back to 23:30 UTC the previous day
    TEST_ASSERT_EQUAL_INT(23, ScheduleManager::getReadingHourUtc());
    TEST_ASSERT_EQUAL_INT(30, ScheduleManager::getReadingMinuteUtc());
}

/**
 * Test: getSchedule() reports whatever setSchedule()/begin() last accepted
 */
void test_get_schedule_reports_the_active_schedule(void)
{
    ScheduleManager::begin("Monday-Saturday", 10, 0, 0);
    TEST_ASSERT_EQUAL_STRING("Monday-Saturday", ScheduleManager::getSchedule());

    ScheduleManager::setSchedule("Friday");
    TEST_ASSERT_EQUAL_STRING("Friday", ScheduleManager::getSchedule());
}

/**
 * Test: setTimezoneOffset() updates both the stored offset and the derived
 * local reading time, matching what begin() does at startup
 */
void test_set_timezone_offset_updates_local_reading_time(void)
{
    ScheduleManager::begin("Monday-Friday", 22, 30, 0);
    TEST_ASSERT_EQUAL_INT(22, ScheduleManager::getReadingHourLocal());

    ScheduleManager::setTimezoneOffset(120); // UTC+2

    TEST_ASSERT_EQUAL_INT(120, ScheduleManager::getTimezoneOffsetMinutes());
    // 22:30 UTC + 2h wraps past midnight to 00:30 local
    TEST_ASSERT_EQUAL_INT(0, ScheduleManager::getReadingHourLocal());
    TEST_ASSERT_EQUAL_INT(30, ScheduleManager::getReadingMinuteLocal());
}

/**
 * Test: out-of-range reading times are clamped rather than wrapped
 */
void test_reading_time_is_clamped(void)
{
    ScheduleManager::begin("Monday-Friday", 99, 99, 0);
    TEST_ASSERT_EQUAL_INT(23, ScheduleManager::getReadingHourUtc());
    TEST_ASSERT_EQUAL_INT(59, ScheduleManager::getReadingMinuteUtc());

    ScheduleManager::setReadingTimeFromUtc(-5, -5);
    TEST_ASSERT_EQUAL_INT(0, ScheduleManager::getReadingHourUtc());
    TEST_ASSERT_EQUAL_INT(0, ScheduleManager::getReadingMinuteUtc());
}

/**
 * Test: auto-alignment picks the midpoint of the meter wake window
 */
void test_auto_align_uses_window_midpoint(void)
{
    ScheduleManager::begin("Monday-Friday", 10, 0, 0);

    // Window 06:00-18:00 local is 12 hours wide, midpoint 12:00
    TEST_ASSERT_TRUE(ScheduleManager::autoAlignToMeterWindow(6, 18, true));
    TEST_ASSERT_EQUAL_INT(12, ScheduleManager::getReadingHourLocal());

    // Without midpoint, alignment lands on the start of the window
    TEST_ASSERT_TRUE(ScheduleManager::autoAlignToMeterWindow(6, 18, false));
    TEST_ASSERT_EQUAL_INT(6, ScheduleManager::getReadingHourLocal());
}

/**
 * Test: a zero-length meter window is rejected and leaves the time unchanged
 */
void test_auto_align_rejects_zero_length_window(void)
{
    ScheduleManager::begin("Monday-Friday", 10, 0, 0);

    TEST_ASSERT_FALSE(ScheduleManager::autoAlignToMeterWindow(8, 8, true));
    TEST_ASSERT_EQUAL_INT(10, ScheduleManager::getReadingHourLocal());
}

static size_t countOf(const std::string &text, const char *needle)
{
    size_t count = 0;
    for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
        count++;
    return count;
}

/**
 * Test: log lines from a file that does not include wifi_serial.h reach the Wi-Fi
 * serial monitor, and the USB port gets each line once (#278)
 */
void test_schedule_log_lines_reach_the_wifi_serial_monitor_once(void)
{
    ScheduleManager::begin("Monday-Friday", 10, 0, 0);
    struct tm monday = createTmForDay(1);
    std::string usb;
    std::string wifi;
    NativeSerial::capture() = &usb;
    wifiSerialCapture() = &wifi;
    ScheduleManager::matchesReadingDay("Everyday", &monday); // LOG_W
    ScheduleManager::autoAlignToMeterWindow(8, 8, true);     // TS_PRINTLN
    wifiSerialCapture() = nullptr;
    NativeSerial::capture() = nullptr;

    const char *logWarning = "Unknown reading_schedule 'Everyday'";
    const char *tsWarning = "Cannot auto-align: meter window is invalid";
    TEST_ASSERT_EQUAL_size_t(1, countOf(wifi, logWarning));
    TEST_ASSERT_EQUAL_size_t(1, countOf(wifi, tsWarning));
    TEST_ASSERT_EQUAL_size_t(1, countOf(usb, logWarning));
    TEST_ASSERT_EQUAL_size_t(1, countOf(usb, tsWarning));
    // Nothing, the timestamps included, goes to the UART without reaching the monitor.
    TEST_ASSERT_EQUAL_STRING(usb.c_str(), wifi.c_str());
}
