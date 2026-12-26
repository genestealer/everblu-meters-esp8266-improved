/**
 * @file meter_clock.h
 * @brief Corrects the meter's wake/sleep window for its own clock error
 *
 * The meter reports its wake window (time_start / time_end) as whole hours on
 * its own internal clock, which is frequently wrong: it drifts, never follows
 * daylight saving and may have been set to a different zone. Comparing the
 * meter's clock (decoded from the same frame) with the ESP's synchronised clock
 * gives the offset needed to express the window in real local time.
 *
 * Pure C++ with no Arduino or ESPHome dependency, so it builds for ESP8266,
 * ESP32/ESPHome and the native test host alike.
 */

#ifndef METER_CLOCK_H
#define METER_CLOCK_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

/**
 * @struct MeterWakeWindow
 * @brief Meter wake window expressed in local (UTC + configured offset) time
 */
struct MeterWakeWindow
{
    bool espTimeValid = false;      // The ESP clock was set (>= 2021-01-01 UTC) when computed
    bool meterClockValid = false;   // The frame carried a parseable meter clock
    int32_t clockOffsetMinutes = 0; // Meter clock minus real local time; only meaningful when offsetKnown()
    int wakeLocalMinute = 0;        // Minute of the day (0-1439) the meter starts answering
    int sleepLocalMinute = 0;       // Minute of the day (0-1439) the meter stops answering

    /// True when the window has been corrected for a measured clock offset.
    bool offsetKnown() const { return espTimeValid && meterClockValid; }
};

/**
 * @class MeterClock
 * @brief Stateless helpers for the meter clock offset and corrected wake window
 */
class MeterClock
{
public:
    /**
     * @brief Whether a UTC timestamp looks like a synchronised clock
     *
     * Uses the same 2021-01-01 threshold as the rest of the firmware, so an
     * unset clock (1970) is never mistaken for real time.
     */
    static bool isValidUtc(time_t utc);

    /**
     * @brief Parse the meter clock string produced by the CC1101 decoder
     *
     * @param text "YYYY-MM-DD HH:MM:SS", as stored in tmeter_data::meter_time
     * @param secondsOut Output: the wall-clock value as seconds since 1970-01-01,
     *        with no time zone applied
     * @return false for an empty or malformed string
     */
    static bool parseMeterTime(const char *text, int64_t &secondsOut);

    /**
     * @brief Work out the meter's wake window in real local time
     *
     * When either clock is unavailable the raw hours are returned unchanged
     * (treated as local time) and offsetKnown() is false.
     *
     * The offset applied to the window is folded into +/-12 hours, so a meter
     * whose date is wrong but whose time of day is right still yields a correct
     * window. clockOffsetMinutes keeps the full, unfolded difference.
     *
     * @param meterTime tmeter_data::meter_time (may be empty)
     * @param startHour Raw time_start reported by the meter (0-23)
     * @param endHour Raw time_end reported by the meter (0-23)
     * @param utcNow Current UTC time from the ESP (0 or any pre-2021 value if unset)
     * @param tzOffsetMinutes Configured offset from UTC in minutes
     */
    static MeterWakeWindow compute(const char *meterTime, int startHour, int endHour,
                                   time_t utcNow, int tzOffsetMinutes);

    /**
     * @brief Next UTC instant at which a local minute-of-day occurs
     *
     * Always strictly after utcNow. Returns 0 when utcNow is not a valid time.
     */
    static time_t nextOccurrenceUtc(int localMinuteOfDay, time_t utcNow, int tzOffsetMinutes);

    /// Format a minute of the day as "HH:MM" (buffer of at least 6 bytes).
    static void formatHHMM(int minuteOfDay, char *buf, size_t len);

    /// Format a UTC instant as ISO 8601 "YYYY-MM-DDTHH:MM:SSZ" (buffer of at least 21 bytes).
    static void formatIsoUtc(time_t utc, char *buf, size_t len);

private:
    MeterClock() = delete;
};

#endif // METER_CLOCK_H
