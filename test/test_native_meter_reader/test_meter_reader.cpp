/**
 * @file test_meter_reader.cpp
 * @brief Host tests for the MeterReader orchestrator
 *
 * MeterReader owns the retry sequence, the post-failure cooldown, the schedule
 * gate and the order in which results reach Home Assistant. All of that is
 * reachable on the host through the injected interfaces plus the fake CC1101
 * driver in fakes.cpp, so none of it needs a radio to test.
 */

#include <unity.h>

#include <Arduino.h>

#include "native_fakes.h"
#include "services/meter_reader.h"

namespace
{
    FakeConfig g_config;
    FakeTime g_time;
    RecordingPublisher g_publisher;

    // Retry delay constant mirrored from meter_reader.cpp (file-local there).
    constexpr unsigned long RETRY_DELAY_MS = 5000;

    /// Construct a reader wired to the shared fakes and run begin().
    MeterReader makeReader()
    {
        MeterReader reader(&g_config, &g_time, &g_publisher);
        reader.begin();
        g_publisher.reset(); // Discard the boot-time publishes
        return reader;
    }

    /// Run loop() enough times to cross a retry deadline that has expired.
    void advanceAndLoop(MeterReader &reader, unsigned long ms)
    {
        nativeClockAdvance(ms);
        reader.loop();
    }

    /// Step the auto-started frequency scan to completion, as the host loop does.
    /// An empty narrow scan escalates to a full sweep on the trailing loop(), so
    /// keep draining until no further scan is started.
    void drainFrequencyScan(MeterReader &reader)
    {
        int guard = 0;
        do
        {
            while (FrequencyManager::isScanInProgress() && guard++ < 5000)
            {
                reader.loop();
            }
            reader.loop(); // One more pass so the reader publishes the resulting tuning
        } while (FrequencyManager::isScanInProgress() && guard < 5000);
    }
}

void meterReaderSetUp()
{
    resetAllFakes();
    g_config = FakeConfig();
    g_time = FakeTime();
    g_publisher.reset();
}

// ---------------------------------------------------------------------------
// Initialisation
// ---------------------------------------------------------------------------

void test_begin_reports_radio_failure(void)
{
    fakeRadio().initSucceeds = false;

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();

    TEST_ASSERT_FALSE(reader.isRadioConnected());
    TEST_ASSERT_EQUAL_STRING("unavailable", g_publisher.lastRadioState().c_str());
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Error"));
    TEST_ASSERT_TRUE(g_publisher.sawError("CC1101 radio not responding"));
}

void test_begin_tunes_radio_to_base_plus_stored_offset(void)
{
    // A calibration of +12 kHz survives from a previous run.
    StorageAbstraction::saveFloat("freq_offset", 0.012f, 0xABCD);
    g_config.frequency = 433.82f;

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();

    TEST_ASSERT_TRUE(reader.isRadioConnected());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.832f, fakeRadio().lastInitFrequency());
}

void test_begin_converts_utc_reading_time_to_local(void)
{
    // 23:30 UTC with a +90 minute offset lands at 01:00 the next local day.
    g_config.readHourUTC = 23;
    g_config.readMinuteUTC = 30;
    g_config.timezoneOffsetMinutes = 90;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    g_time.setUtc(2025, 6, 10, 23, 30, 0);
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

// ---------------------------------------------------------------------------
// Successful read
// ---------------------------------------------------------------------------

void test_successful_read_publishes_once_and_returns_to_idle(void)
{
    fakeRadio().responses.push_back(FakeRadio::success(98765));

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(98765, g_publisher.readings[0].data.volume);
    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
    TEST_ASSERT_EQUAL_STRING("Reading successful", g_publisher.lastStatus().c_str());

    // Active reading must be raised then cleared exactly once.
    TEST_ASSERT_EQUAL(2, (int)g_publisher.activeReadingFlags.size());
    TEST_ASSERT_TRUE(g_publisher.activeReadingFlags[0]);
    TEST_ASSERT_FALSE(g_publisher.activeReadingFlags[1]);

    unsigned long attempts = 0, successes = 0, failures = 0;
    reader.getStatistics(attempts, successes, failures);
    TEST_ASSERT_EQUAL_UINT32(1, attempts);
    TEST_ASSERT_EQUAL_UINT32(1, successes);
    TEST_ASSERT_EQUAL_UINT32(0, failures);
}

void test_successful_read_passes_configured_meter_identity(void)
{
    g_config.meterYear = 19;
    g_config.meterSerial = 987654;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL_UINT8(19, fakeRadio().calls[0].year);
    TEST_ASSERT_EQUAL_UINT32(987654, fakeRadio().calls[0].serial);
}

void test_successful_read_always_publishes_history_with_its_availability(void)
{
    tmeter_data withHistory = FakeRadio::success();
    withHistory.history_available = true;
    for (int i = 0; i < 13; i++)
    {
        withHistory.history[i] = (uint32_t)(1000 + i * 10);
    }
    fakeRadio().responses.push_back(withHistory);
    fakeRadio().responses.push_back(FakeRadio::success()); // history_available = false

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_EQUAL(1, g_publisher.historyPublishes);
    TEST_ASSERT_TRUE(g_publisher.historyAvailableFlags[0]);

    // The second read decoded no history, so it must publish again with
    // historyAvailable=false rather than leaving the first read's JSON behind.
    reader.triggerReading(false);
    TEST_ASSERT_EQUAL(2, g_publisher.historyPublishes);
    TEST_ASSERT_FALSE(g_publisher.historyAvailableFlags[1]);
}

void test_reading_is_skipped_when_publisher_not_ready(void)
{
    fakeRadio().responses.push_back(FakeRadio::success());
    MeterReader reader = makeReader();

    g_publisher.ready = false;
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());
}

// ---------------------------------------------------------------------------
// Retry sequence
// ---------------------------------------------------------------------------

void test_failed_read_schedules_retry_after_delay(void)
{
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_TRUE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING("Retry scheduled", g_publisher.lastStatus().c_str());

    // Nothing happens before the delay expires.
    advanceAndLoop(reader, RETRY_DELAY_MS - 1);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    advanceAndLoop(reader, 1);
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size());
}

void test_retry_sequence_keeps_active_reading_raised_until_it_ends(void)
{
    g_config.maxRetries = 3;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    advanceAndLoop(reader, RETRY_DELAY_MS);
    advanceAndLoop(reader, RETRY_DELAY_MS);

    TEST_ASSERT_EQUAL(3, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());

    // The sensor is cleared exactly once, at the very end: it must not drop to
    // false between attempts and make the sequence look finished.
    int clears = 0;
    for (bool flag : g_publisher.activeReadingFlags)
    {
        if (!flag)
        {
            clears++;
        }
    }
    TEST_ASSERT_EQUAL(1, clears);
    TEST_ASSERT_FALSE(g_publisher.activeReadingFlags.back());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
}

void test_read_gives_up_after_max_retries(void)
{
    g_config.maxRetries = 3;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    advanceAndLoop(reader, RETRY_DELAY_MS);
    advanceAndLoop(reader, RETRY_DELAY_MS);

    TEST_ASSERT_EQUAL(3, (int)fakeRadio().calls.size());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING("Failed after max retries", g_publisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());

    // No further attempts once the sequence has ended.
    advanceAndLoop(reader, RETRY_DELAY_MS * 4);
    TEST_ASSERT_EQUAL(3, (int)fakeRadio().calls.size());

    unsigned long attempts = 0, successes = 0, failures = 0;
    reader.getStatistics(attempts, successes, failures);
    TEST_ASSERT_EQUAL_UINT32(3, attempts);
    TEST_ASSERT_EQUAL_UINT32(0, successes);
    TEST_ASSERT_EQUAL_UINT32(1, failures);
}

void test_single_retry_configuration_fails_immediately(void)
{
    g_config.maxRetries = 1;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING("Failed after max retries", g_publisher.lastStatus().c_str());
}

void test_final_error_keeps_the_most_informative_failure(void)
{
    // A run of corrupted frames ending in one silent timeout is still an RF
    // quality problem, so the final message must not fall back to "no response".
    g_config.maxRetries = 3;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::CrcFailed));
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::CrcFailed));
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    advanceAndLoop(reader, RETRY_DELAY_MS);
    advanceAndLoop(reader, RETRY_DELAY_MS);

    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::CrcFailed, false),
                             g_publisher.lastError().c_str());
}

void test_no_reply_failure_reports_the_no_response_message(void)
{
    g_config.maxRetries = 2;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    advanceAndLoop(reader, RETRY_DELAY_MS);

    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::NoReply, false),
                             g_publisher.lastError().c_str());
}

void test_send_refused_ends_the_read_without_retries_or_a_scan(void)
{
    // A request the send allow-list refuses would be refused again on every
    // retry and every scan step, so the read ends at once with the firmware-bug text.
    g_config.maxRetries = 3;
    g_config.autoScanOnFailure = true;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::SendRefused));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    advanceAndLoop(reader, RETRY_DELAY_MS * 4);

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Retry scheduled"));
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::SendRefused, false),
                             g_publisher.lastError().c_str());
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::SendRefused, false),
                             g_publisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());

    unsigned long attempts = 0, successes = 0, failures = 0;
    reader.getStatistics(attempts, successes, failures);
    TEST_ASSERT_EQUAL_UINT32(1, failures);
}

void test_success_after_failures_clears_the_error(void)
{
    g_config.maxRetries = 3;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::CrcFailed));
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    advanceAndLoop(reader, RETRY_DELAY_MS);

    TEST_ASSERT_EQUAL_STRING("None", reader.getLastError());
    // The Last Error sensor must be cleared too, not only the reader's copy.
    TEST_ASSERT_EQUAL_STRING("None", g_publisher.lastError().c_str());

    // The retry counter must be clear, so the next failure starts from attempt 1.
    fakeRadio().responses.clear();
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    fakeRadio().calls.clear();
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING("Retry scheduled", g_publisher.lastStatus().c_str());
}

void test_zero_volume_reading_is_a_valid_reading(void)
{
    // An index of 0 is a real reading: a new or reset meter (#196,
    // RADIAN_READ_PROTOCOL.md section 10). Failures are marked by
    // tmeter_data::failure alone.
    tmeter_data zeroVolume = FakeRadio::success();
    zeroVolume.volume = 0;
    g_config.maxRetries = 1;
    fakeRadio().responses.push_back(zeroVolume);

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(0, g_publisher.readings[0].data.volume);
    TEST_ASSERT_EQUAL_STRING("Reading successful", g_publisher.lastStatus().c_str());
}

void test_a_gas_divisor_that_disagrees_with_the_meter_is_logged_once(void)
{
    // gas_volume_divisor stays an override, but a meter whose pulse value says
    // otherwise gets one warning, not one per read.
    g_config.meterIsGas = true;
    g_config.gasVolumeDivisor = 100;
    tmeter_data reading = FakeRadio::success(81415);
    reading.pulse_value = 4; // 1 L per pulse: the meter implies a divisor of 1000
    reading.has_pulse_value = true;
    fakeRadio().responses.push_back(reading);

    std::string log;
    NativeSerial::capture() = &log;
    MeterReader reader = makeReader();
    reader.triggerReading(false);
    reader.triggerReading(false);
    NativeSerial::capture() = nullptr;

    TEST_ASSERT_EQUAL(2, (int)g_publisher.readings.size());
    const std::string warning = "differs from the meter's pulse value";
    const size_t first = log.find(warning);
    TEST_ASSERT_TRUE_MESSAGE(first != std::string::npos, "no warning logged");
    TEST_ASSERT_TRUE_MESSAGE(log.find(warning, first + 1) == std::string::npos, "warning logged more than once");
}

void test_read_counter_of_zero_is_a_valid_reading(void)
{
    // The meter's read counter wraps 255 -> 0, so 0 is an ordinary value (#179).
    tmeter_data wrapped = FakeRadio::success(98765);
    wrapped.reads_counter = 0;
    g_config.maxRetries = 1;
    fakeRadio().responses.push_back(wrapped);

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(0, g_publisher.readings[0].data.reads_counter);
}

void test_frequency_estimate_does_not_move_the_offset(void)
{
    // FREQEST sampled at sync reads -1 or 0 at any tuning, so it must not retune (#179).
    fakeRadio().responses.push_back(FakeRadio::success(12345, 50));

    MeterReader reader = makeReader();
    for (int i = 0; i < 12; i++) reader.triggerReading(false);

    TEST_ASSERT_EQUAL(12, (int)g_publisher.readings.size());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, reader.getFrequencyOffset());
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);
}

// ---------------------------------------------------------------------------
// Concurrency guard and manual stop
// ---------------------------------------------------------------------------

void test_trigger_is_ignored_while_a_sequence_is_running(void)
{
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isReadingInProgress());

    reader.triggerReading(false);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_stop_cancels_a_pending_retry(void)
{
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    reader.stopReading();

    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING("Reading stopped", g_publisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());

    advanceAndLoop(reader, RETRY_DELAY_MS * 4);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_stop_when_idle_does_not_publish_state(void)
{
    MeterReader reader = makeReader();
    reader.stopReading();

    TEST_ASSERT_EQUAL(0, (int)g_publisher.statuses.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.radioStates.size());
}

// ---------------------------------------------------------------------------
// Scheduling
// ---------------------------------------------------------------------------

void test_scheduled_read_triggers_once_at_the_configured_time(void)
{
    // 2025-06-10 is a Tuesday.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    g_time.setUtc(2025, 6, 10, 9, 59, 59);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());

    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    // Edge detection: staying inside the same minute must not re-trigger.
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_scheduled_read_fires_when_sampled_mid_minute(void)
{
    // The schedule check only runs every SCHEDULE_CHECK_INTERVAL_MS, so the loop
    // may first observe the clock partway through the scheduled minute (for
    // example if a blocking read or frequency scan spanned the :00 second).
    // The read must still fire anywhere inside the scheduled minute, not only at
    // exactly HH:MM:00.
    // 2025-06-10 is a Tuesday.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    // First sample of the day lands at 10:00:30 - the :00 second was never seen.
    g_time.setUtc(2025, 6, 10, 10, 0, 30);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    // Still the same scheduled minute: the once-per-day guard must hold.
    g_time.setUtc(2025, 6, 10, 10, 0, 45);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_scheduled_read_clamps_out_of_range_hour(void)
{
    // A bad config (read_hour=27, read_minute=70) must not silently disable the
    // daily read. MeterReader clamps to 23:59 via the shared ScheduleManager
    // helper, so the read fires at the clamped time rather than at the wrapped
    // time the raw arithmetic would produce (27:70 UTC -> 04:10 local).
    // 2025-06-10 is a Tuesday.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 27;
    g_config.readMinuteUTC = 70;
    g_config.timezoneOffsetMinutes = 0;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    // The unclamped local time (04:10) must not trigger a read.
    g_time.setUtc(2025, 6, 10, 4, 10, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());

    // The clamped local time (23:59) must.
    g_time.setUtc(2025, 6, 10, 23, 59, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_scheduled_read_is_skipped_on_a_non_reading_day(void)
{
    // 2025-06-08 is a Sunday.
    g_config.schedule = "Monday-Friday";
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    g_time.setUtc(2025, 6, 8, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());
}

void test_reading_day_gate_covers_every_schedule_string(void)
{
    // MeterReader::isReadingDayForConfiguredSchedule() reads m_config live rather
    // than sharing ScheduleManager's static state (each instance can run its own
    // schedule, which multi-meter setups rely on), so it is a second, independent
    // implementation of the day-matching rules and needs its own coverage rather
    // than relying on ScheduleManager's tests.
    //
    // 2025-06-08..14 is Sunday..Saturday, one of each day of the week.
    struct Case
    {
        const char *schedule;
        int day; // 8 = Sunday .. 14 = Saturday
        bool expectRead;
    };
    const Case cases[] = {
        {"Monday-Friday", 8, false},   // Sunday
        {"Monday-Friday", 14, false},  // Saturday
        {"Monday-Friday", 10, true},   // Tuesday
        {"Monday-Saturday", 8, false}, // Sunday
        {"Monday-Saturday", 14, true}, // Saturday
        {"Monday-Sunday", 8, true},    // Sunday
        {"Monday-Sunday", 14, true},   // Saturday
        {"Sunday", 8, true},
        {"Sunday", 9, false},
        {"Monday", 9, true},
        {"Monday", 10, false},
        {"Tuesday", 10, true},
        {"Wednesday", 11, true},
        {"Thursday", 12, true},
        {"Friday", 13, true},
        {"Saturday", 14, true},
        {"Saturday", 8, false},
        {"Whenever I feel like it", 10, false}, // Unknown schedule: always skipped
    };

    for (const Case &c : cases)
    {
        meterReaderSetUp();
        g_config.schedule = c.schedule;
        g_config.readHourUTC = 10;
        g_config.readMinuteUTC = 0;
        fakeRadio().responses.push_back(FakeRadio::success());

        MeterReader reader = makeReader();
        g_time.setUtc(2025, 6, c.day, 10, 0, 0);
        nativeClockAdvance(1000);
        reader.loop();

        char message[96];
        snprintf(message, sizeof(message), "schedule='%s' day=%d expected %s",
                 c.schedule, c.day, c.expectRead ? "a read" : "no read");
        TEST_ASSERT_EQUAL_MESSAGE(c.expectRead ? 1 : 0, (int)fakeRadio().calls.size(), message);
    }
}

void test_scheduled_read_fires_again_on_the_same_day_of_year_next_year(void)
{
    // The once-per-day latch must be keyed on a full date. tm_yday alone restarts
    // at 0 every January, so day 160 of 2026 would compare equal to day 160 of
    // 2025 and the whole occurrence would be suppressed.
    // 2025-06-10 (Tuesday) and 2026-06-10 (Wednesday) share tm_yday 160.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    fakeRadio().responses.push_back(FakeRadio::success());
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    g_time.setUtc(2026, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size());
}

void test_scheduled_read_survives_a_scan_holding_the_radio(void)
{
    // A running scan owns the radio, so triggerReading() drops the read. The day
    // must not be latched in that case, or the occurrence is lost until tomorrow.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    MeterReader scanOwner = makeReader();

    scanOwner.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    // The scheduled minute arrives while the scan still holds the radio.
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    int before = (int)fakeRadio().calls.size();
    reader.loop();
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());

    FrequencyManager::requestScanCancel();
    drainFrequencyScan(scanOwner);

    // Same scheduled minute, scan finished: the read must still happen.
    fakeRadio().responses.push_back(FakeRadio::success());
    before = (int)fakeRadio().calls.size();
    g_time.setUtc(2025, 6, 10, 10, 0, 40);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(before + 1, (int)fakeRadio().calls.size());
}

void test_scheduled_read_survives_a_scan_that_outlasts_the_minute(void)
{
    // A staged scan easily runs for several minutes. Deferring only while the
    // clock is still inside the scheduled minute meant the occurrence was dropped
    // whenever the scan finished after it, so the day was skipped anyway. The
    // reader must remember the occurrence and service it when the radio is free.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    MeterReader scanOwner = makeReader();

    scanOwner.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    // The whole scheduled minute passes while the scan holds the radio.
    int before = (int)fakeRadio().calls.size();
    g_time.setUtc(2025, 6, 10, 10, 0, 20);
    nativeClockAdvance(1000);
    reader.loop();
    g_time.setUtc(2025, 6, 10, 10, 5, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());

    FrequencyManager::requestScanCancel();
    drainFrequencyScan(scanOwner);

    // Long past the scheduled minute, and the owed read must still happen.
    fakeRadio().responses.push_back(FakeRadio::success());
    before = (int)fakeRadio().calls.size();
    g_time.setUtc(2025, 6, 10, 10, 7, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(before + 1, (int)fakeRadio().calls.size());

    // Still one read per day: servicing the occurrence clears it.
    before = (int)fakeRadio().calls.size();
    g_time.setUtc(2025, 6, 10, 10, 8, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());
}

void test_scheduled_read_survives_a_cooldown_that_outlasts_the_minute(void)
{
    // The post-failure cooldown defers the occurrence for the same reason, and
    // outlasts the scheduled minute by design (the default is an hour).
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.maxRetries = 1;
    g_config.retryCooldownMs = 120000;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    // The scheduled minute arrives and passes while the cooldown is still running.
    g_time.setUtc(2025, 6, 10, 10, 0, 30);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    // Cooldown expired, minute long gone: the owed read must still happen.
    fakeRadio().responses.push_back(FakeRadio::success());
    g_time.setUtc(2025, 6, 10, 10, 3, 0);
    nativeClockAdvance(g_config.retryCooldownMs);
    reader.loop();
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size());
}

void test_scheduled_read_survives_a_read_retrying_through_the_minute(void)
{
    // A manual read was still retrying when the scheduled minute came and went. The
    // guard on a read in progress returned before the occurrence was remembered, so
    // the day's scheduled read was lost.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.maxRetries = 2;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 9, 59, 58); // Tuesday
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isReadingInProgress());

    // The scheduled minute is sampled while the retry is pending.
    g_time.setUtc(2025, 6, 10, 10, 0, 30);
    advanceAndLoop(reader, 1000);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    // The retry reads the meter once the minute has gone.
    g_time.setUtc(2025, 6, 10, 10, 1, 5);
    advanceAndLoop(reader, RETRY_DELAY_MS);
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());

    // The owed scheduled read still runs, and only once.
    g_time.setUtc(2025, 6, 10, 10, 1, 6);
    advanceAndLoop(reader, 1000);
    TEST_ASSERT_EQUAL(3, (int)fakeRadio().calls.size());
    advanceAndLoop(reader, 1000);
    TEST_ASSERT_EQUAL(3, (int)fakeRadio().calls.size());
}

void test_scheduled_read_is_not_owed_after_the_day_rolls_over(void)
{
    // An occurrence deferred by a scan belongs to the day it was due on. If the
    // blocker clears the next day, that day's own schedule decides, not the
    // stale occurrence: 2025-06-14 is a Saturday and not a reading day.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    MeterReader scanOwner = makeReader();

    scanOwner.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    // 2025-06-13 is a Friday: the occurrence is due, and deferred by the scan.
    g_time.setUtc(2025, 6, 13, 10, 0, 10);
    nativeClockAdvance(1000);
    reader.loop();

    FrequencyManager::requestScanCancel();
    drainFrequencyScan(scanOwner);

    fakeRadio().responses.push_back(FakeRadio::success());
    int before = (int)fakeRadio().calls.size();
    g_time.setUtc(2025, 6, 14, 11, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());
}

void test_scheduled_read_waits_for_time_sync(void)
{
    fakeRadio().responses.push_back(FakeRadio::success());
    MeterReader reader = makeReader();

    g_time.synced = false;
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());

    g_time.synced = true;
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_disabled_scheduled_readings_block_the_daily_read(void)
{
    // Issue #159: the opt-out must suppress the automatic daily read even on a
    // matching day at the configured minute.
    // 2025-06-10 is a Tuesday.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.scheduledReadingsDisabled = true;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());

    // Re-enabling must restore the schedule without needing a restart.
    g_config.scheduledReadingsDisabled = false;
    g_time.setUtc(2025, 6, 10, 10, 0, 30);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_disabled_scheduled_readings_still_allow_manual_reads(void)
{
    // The opt-out only gates shouldPerformScheduledRead(); on-demand reads must
    // keep working (issue #159).
    g_config.scheduledReadingsDisabled = true;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();
    reader.triggerReading(true);

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_cooldown_blocks_scheduled_reads_until_it_expires(void)
{
    g_config.maxRetries = 1;
    g_config.retryCooldownMs = 60000;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    // Still inside the cooldown: the schedule must not start another read.
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(g_config.retryCooldownMs - 1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    // Cooldown expired: the next matching schedule tick reads again.
    nativeClockAdvance(2000);
    reader.loop();
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size());
}

void test_cooldown_applies_to_a_failure_at_time_zero(void)
{
    // millis() legitimately returns 0 for the first millisecond after boot, so
    // the cooldown must not be keyed on the timestamp being non-zero.
    nativeClockSet(0);
    g_config.maxRetries = 1;
    g_config.retryCooldownMs = 60000;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_statistics_are_republished_periodically(void)
{
    MeterReader reader = makeReader();

    reader.loop();
    const int baseline = (int)g_publisher.statistics.size();

    nativeClockAdvance(300000);
    reader.loop();

    TEST_ASSERT_EQUAL(baseline + 1, (int)g_publisher.statistics.size());
}

// ---------------------------------------------------------------------------
// Frequency handling driven from the reader
// ---------------------------------------------------------------------------

void test_auto_scan_on_failure_runs_once_per_failure_streak(void)
{
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 1;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();

    reader.triggerReading(false);
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Auto frequency scan after failed reads"));

    // The scan is stepped from loop(), so it has to finish before the next read.
    drainFrequencyScan(reader);

    g_publisher.reset();
    reader.triggerReading(false);
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
}

void test_auto_scan_on_failure_is_rearmed_by_a_success(void)
{
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 1;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    drainFrequencyScan(reader);

    fakeRadio().responses.clear();
    fakeRadio().responses.push_back(FakeRadio::success());
    reader.triggerReading(false);

    fakeRadio().responses.clear();
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    g_publisher.reset();
    reader.triggerReading(false);

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
    drainFrequencyScan(reader);
}

void test_auto_scan_on_failure_is_rearmed_by_the_next_scheduled_read(void)
{
    // A scan only sweeps what the meter answers at that moment, so one that runs
    // while the meter is silent proves nothing. Re-arming solely on a successful
    // read left recovery switched off from then on, and the drift it exists to
    // correct was never scanned for again.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.frequency = 433.82f;
    StorageAbstraction::saveFloat("freq_offset", 0.0f, 0xABCD);

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop(); // The day's read fails and its recovery scan sweeps an empty band
    drainFrequencyScan(reader);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound);

    // The meter is reachable again the next day, well outside the narrow window.
    fakeRadio().carrierFrequency = 433.88f;
    fakeRadio().carrierWidthMHz = 0.006f;
    g_publisher.reset();
    g_time.setUtc(2025, 6, 11, 10, 0, 0);
    nativeClockAdvance(86400000UL);
    reader.loop();

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
    drainFrequencyScan(reader);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_TRUE(FrequencyManager::getOffset() > 0.020f);
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
}

void test_auto_scan_on_failure_escalates_to_a_full_sweep(void)
{
    // Crystal drift can exceed the narrow +-20 kHz recovery window. When that
    // window sweeps clean, the reader must widen to the full +-200 kHz sweep
    // rather than leave the meter unreachable until a manual Deep Scan.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 1;
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.88f; // +60 kHz: outside the narrow window

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    // The zoom locks on the first frequency that decodes, so the result sits at
    // the lower edge of the simulated response window rather than its centre.
    // What matters here is that it is beyond the narrow window's +-20 kHz reach.
    TEST_ASSERT_TRUE(FrequencyManager::getOffset() > 0.020f);
    TEST_ASSERT_FLOAT_WITHIN(0.011f, 0.060f, FrequencyManager::getOffset());
}

void test_deep_scan_button_searches_the_whole_storable_range(void)
{
    // The Deep Scan button (and the startup scan) passes its own range, so it must
    // reach a meter that the stored offset limit allows but +-150 kHz did not (#233).
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.82f + 0.180f;

    MeterReader reader = makeReader();
    reader.performFrequencyScan(true);
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(0.011f, 0.180f, reader.getFrequencyOffset());
}

void test_auto_scan_on_failure_does_not_escalate_after_a_cancel(void)
{
    // A cancelled sweep would only repeat itself, so only an empty sweep widens.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 1;
    g_config.frequency = 433.82f;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    reader.stopReading();
    drainFrequencyScan(reader);

    // A recovery scan only reports a wide acquisition once its local sweep comes back empty.
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Wide acquisition"));
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
}

void test_auto_scan_on_failure_stays_off_when_disabled(void)
{
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = false;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_FALSE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
}

void test_a_scan_that_stores_a_new_offset_takes_one_confirmation_read(void)
{
    // The sweep only reaches a Found outcome by decoding frames, so the meter is
    // demonstrably awake. Publish that reading instead of waiting out the cooldown
    // on tuning that was just proven to work.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 60000;
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.88f; // Off the configured base, so the scan moves the offset

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
}

void test_stop_cancels_a_queued_confirmation_read(void)
{
    // The confirmation read waits for the publisher. Stop pressed in that gap must
    // cancel it rather than let it fire once the publisher comes back.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 60000;
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.88f;

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    g_publisher.ready = false;
    drainFrequencyScan(reader);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);

    reader.stopReading();
    g_publisher.ready = true;
    reader.loop();

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Reading stopped"));
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
}

void test_a_scan_that_keeps_the_existing_offset_takes_no_extra_read(void)
{
    // The sweep found nothing, so there is no tuning to confirm a reading on.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 1;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    drainFrequencyScan(reader);

    TEST_ASSERT_FALSE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
}

void test_a_recovery_scan_that_keeps_the_offset_still_takes_a_confirmation_read(void)
{
    // A meter that goes quiet and comes back on the frequency already stored leaves
    // the scan with nothing to change. It answered during the sweep all the same, so
    // the read that provoked the scan is still owed rather than held for the cooldown.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 60000;
    g_config.frequency = 433.82f;
    StorageAbstraction::saveFloat("freq_offset", 0.0f, 0xABCD);

    MeterReader reader = makeReader();
    reader.triggerReading(false); // Fails: the meter is not answering yet

    fakeRadio().carrierFrequency = 433.82f; // It returns on the stored tuning
    fakeRadio().carrierWidthMHz = 0.006f;
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, reader.getFrequencyOffset());
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
}

void test_a_manual_scan_that_keeps_the_existing_offset_takes_no_extra_read(void)
{
    // The counterpart bound: a scan the user pressed owes no reading, so re-confirming
    // the stored tuning must not produce one nobody asked for.
    g_config.frequency = 433.82f;
    StorageAbstraction::saveFloat("freq_offset", 0.0f, 0xABCD);
    fakeRadio().carrierFrequency = 433.82f;
    fakeRadio().carrierWidthMHz = 0.006f;

    MeterReader reader = makeReader();
    reader.performFrequencyScan(false);
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, reader.getFrequencyOffset());
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
}

void test_a_failed_confirmation_read_ends_the_streak_without_rescanning(void)
{
    // One attempt only: the retry sequence that provoked the scan has already run,
    // and sweeping again would just repeat what was measured seconds ago.
    g_config.maxRetries = 3;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 60000;
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.88f;

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    // Advance through the retry sequence, then step this reader's own scan to the end.
    // drainFrequencyScan() would take the queued confirmation read as well, and this
    // test needs to control the radio before that happens. The scan state is keyed on
    // the reader rather than on lastScanOutcome(), which outlives a single test.
    int guard = 0;
    while (guard++ < 5000 && !reader.isScanInProgress())
    {
        advanceAndLoop(reader, RETRY_DELAY_MS);
    }
    while (guard++ < 5000 && FrequencyManager::isScanInProgress())
    {
        reader.loop();
    }
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);

    // Take the carrier away so the queued confirmation read misses.
    fakeRadio().carrierFrequency = 0.0f;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    g_publisher.reset();
    reader.loop();

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL_STRING("Failed after max retries", g_publisher.lastStatus().c_str());
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Retry scheduled"));
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
}

void test_a_scan_is_only_stepped_by_the_reader_that_started_it(void)
{
    // FrequencyManager holds the calibration in static state shared by every
    // reader on the radio. A second reader must stand down rather than step
    // someone else's scan with its own radio context and meter identity.
    g_config.frequency = 433.82f;

    MeterReader owner = makeReader();
    MeterReader other = makeReader();

    owner.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    const int before = (int)fakeRadio().calls.size();
    other.loop();
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());

    owner.loop();
    TEST_ASSERT_EQUAL(before + 1, (int)fakeRadio().calls.size());

    drainFrequencyScan(owner);
}

void test_a_running_scan_blocks_reads_and_further_scan_requests(void)
{
    // The scan owns the radio until it finishes. Anything that would retune it
    // mid-sweep has to be turned away rather than queued.
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    reader.performFrequencyScan();
    TEST_ASSERT_TRUE(reader.isScanInProgress());

    const int before = (int)fakeRadio().calls.size();

    reader.performFrequencyScan(); // Second press of the scan button
    reader.triggerReading(false);  // Manual read while the sweep is running

    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    drainFrequencyScan(reader);
}

void test_a_gas_meter_scans_the_same_as_a_water_meter(void)
{
    // Meter type only changes how a reading is reported, never how the radio is
    // calibrated, so a gas-configured reader must drive the sweep identically.
    // This also covers the gas arm of the scan-start diagnostics, which is the
    // only place performFrequencyScan() branches on meter type.
    g_config.meterIsGas = true;
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    reader.performFrequencyScan();

    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_EQUAL_STRING("Frequency Scanning", g_publisher.lastRadioState().c_str());

    drainFrequencyScan(reader);

    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
}

void test_reset_frequency_offset_clears_storage_and_retunes(void)
{
    StorageAbstraction::saveFloat("freq_offset", 0.030f, 0xABCD);
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.85f, fakeRadio().lastInitFrequency());

    reader.resetFrequencyOffset();

    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.82f, fakeRadio().lastInitFrequency());
    // Erased, not overwritten with a zero: loadFloat must fall back to the default.
    TEST_ASSERT_FALSE(StorageAbstraction::hasKey("freq_offset"));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 99.0f, StorageAbstraction::loadFloat("freq_offset", 99.0f, 0xABCD));
    TEST_ASSERT_FALSE(g_publisher.frequencyOffsets.empty());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, g_publisher.frequencyOffsets.back());
}

void test_reset_frequency_offset_rearms_auto_scan(void)
{
    // A stored zero still satisfies hasStored, which suppressed the first-boot
    // auto scan and made a scan candidate compete against a forgotten tuning.
    StorageAbstraction::saveFloat("freq_offset", 0.030f, 0xABCD);
    g_config.frequency = 433.82f;
    g_config.autoScan = true;

    MeterReader reader = makeReader();
    TEST_ASSERT_FALSE(FrequencyManager::shouldPerformAutoScan());

    reader.resetFrequencyOffset();

    TEST_ASSERT_TRUE(FrequencyManager::shouldPerformAutoScan());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, FrequencyManager::getOffset());
}

void test_reset_frequency_offset_reports_storage_failure(void)
{
    // A refused erase must not silently leave the user believing the meter was reset.
    StorageAbstraction::saveFloat("freq_offset", 0.030f, 0xABCD);
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    fakeStorage().failClears = true;

    reader.resetFrequencyOffset();

    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.030f, FrequencyManager::getOffset());
    TEST_ASSERT_TRUE(g_publisher.lastError().find("reset failed") != std::string::npos);
}

void test_small_frequency_errors_do_not_move_the_offset(void)
{
    // 1 LSB is about 1.59 kHz, below the 2 kHz adaptation threshold.
    fakeRadio().responses.push_back(FakeRadio::success(1000, 1));

    MeterReader reader = makeReader();
    for (int i = 0; i < 10; i++)
    {
        reader.triggerReading(false);
    }

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

void test_reset_frequency_offset_reports_radio_failure(void)
{
    // resetFrequencyOffset() re-initialises the radio at the base frequency;
    // if that init fails, isRadioConnected() must reflect it rather than stay
    // stuck on whatever the last successful state was.
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    TEST_ASSERT_TRUE(reader.isRadioConnected());

    fakeRadio().initSucceeds = false;
    reader.resetFrequencyOffset();

    TEST_ASSERT_FALSE(reader.isRadioConnected());
}

void test_history_available_but_all_zero_is_not_treated_as_valid(void)
{
    // history_available can be true while every slot is still zero (meter never
    // reported history); the readable-summary log path must not treat that as
    // real history (it only affects logging, not what gets published).
    tmeter_data zeroHistory = FakeRadio::success();
    zeroHistory.history_available = true;
    for (int i = 0; i < 13; i++)
    {
        zeroHistory.history[i] = 0;
    }
    fakeRadio().responses.push_back(zeroHistory);

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    // Still published as a normal reading; publishHistory() is driven purely by
    // history_available, independent of MeterHistory::isHistoryValid().
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(1, g_publisher.historyPublishes);
}

void test_read_without_history_still_publishes_to_clear_the_sensor(void)
{
    // publishHistory() must run on every successful read, not only when history
    // decoded. Skipping it leaves the previous reading's JSON on the sensor.
    tmeter_data noHistory = FakeRadio::success();
    noHistory.history_available = false;
    fakeRadio().responses.push_back(noHistory);

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, g_publisher.historyPublishes);
    TEST_ASSERT_EQUAL(1, (int)g_publisher.historyAvailableFlags.size());
    TEST_ASSERT_FALSE(g_publisher.historyAvailableFlags[0]);
}

void test_unset_gas_volume_divisor_does_not_fail_the_read(void)
{
    // A gas divisor of 0 means not configured: the units come from the meter's
    // pulse value (or a divisor of 100 without one). The read must still publish.
    g_config.meterIsGas = true;
    g_config.gasVolumeDivisor = 0;
    fakeRadio().responses.push_back(FakeRadio::success(500));

    MeterReader reader = makeReader();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(500, g_publisher.readings[0].data.volume);
}

void test_negative_timezone_offset_wraps_reading_time_to_previous_day(void)
{
    // UTC 00:30 with a UTC-1 offset wraps to 23:30 local on the PREVIOUS day.
    // begin() must apply the same wraparound to m_readHourLocal/m_readMinuteLocal
    // that ScheduleManager's recalculateLocalFromUtc() applies, or the two would
    // disagree about when "local" reading time actually is.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 0;
    g_config.readMinuteUTC = 30;
    g_config.timezoneOffsetMinutes = -60;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();

    // 2025-06-10 00:30 UTC (Tuesday) is 2025-06-09 23:30 local (Monday).
    g_time.setUtc(2025, 6, 10, 0, 30, 0);
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_stop_reading_cancels_a_scan_with_no_read_in_progress(void)
{
    // stopReading()'s "was anything active" check must also catch a running
    // frequency scan on its own, without a read ever having started.
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    reader.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());

    reader.stopReading();

    // The scan itself can only bail at its next step boundary; stopReading()
    // requests that cancellation but the "was anything active" report and the
    // published state must reflect it immediately.
    TEST_ASSERT_EQUAL_STRING("Reading stopped", g_publisher.lastStatus().c_str());

    drainFrequencyScan(reader);
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    // A cancel is not a radio fault, so the scan must not leave "Error" behind.
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
}

void test_boot_scan_runs_once_when_the_meter_has_no_stored_calibration(void)
{
    // An uncalibrated meter with auto-scan enabled sweeps on the first loop()
    // that has both a synced clock and a ready publisher, then never again.
    g_config.autoScan = true;
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_TRUE(reader.isScanInProgress());
    drainFrequencyScan(reader);

    // The boot scan is armed once per boot, so a second pass must not restart it.
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_FALSE(reader.isScanInProgress());
}

void test_boot_scan_is_skipped_when_a_calibration_is_already_stored(void)
{
    StorageAbstraction::saveFloat("freq_offset", 0.012f, 0xABCD);
    g_config.autoScan = true;
    g_config.frequency = 433.82f;

    MeterReader reader = makeReader();
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_FALSE(reader.isScanInProgress());
}

void test_a_recovery_scan_stays_local_and_reports_itself_as_such(void)
{
    // The Scan button asks for the local sweep around the current tuning; the
    // Deep Scan button asks for the full range. Ordinary crystal drift is small,
    // so the local sweep is what recovers it without minutes of sweeping.
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.826f;
    fakeRadio().carrierWidthMHz = 0.003f;

    MeterReader reader = makeReader();
    reader.performFrequencyScan(false);

    TEST_ASSERT_TRUE(reader.isScanInProgress());
    TEST_ASSERT_EQUAL_STRING("Frequency Scanning", g_publisher.lastRadioState().c_str());
    TEST_ASSERT_EQUAL_STRING("Frequency scan running", g_publisher.lastStatus().c_str());
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Wide acquisition"));

    drainFrequencyScan(reader);

    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    // Nothing was tried outside the local window, so the sweep never widened.
    for (const auto &call : fakeRadio().calls)
    {
        TEST_ASSERT_TRUE(call.frequency > 433.79f && call.frequency < 433.85f);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 433.826f, reader.getTunedFrequency());
}

void test_a_radio_fault_fails_the_read_before_the_meter_is_contacted(void)
{
    // cc1101_init() is the last thing between the reader and the air. If it
    // fails the attempt must be recorded as a failure, not silently skipped,
    // and the radio must be reported as disconnected.
    MeterReader reader = makeReader();
    fakeRadio().initSucceeds = false;

    const int before = (int)fakeRadio().calls.size();
    reader.triggerReading(false);

    TEST_ASSERT_FALSE(reader.isRadioConnected());
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Retry scheduled"));
    TEST_ASSERT_EQUAL_STRING("unavailable", g_publisher.lastRadioState().c_str());
}

void test_a_radio_fault_that_starts_a_recovery_scan_shows_the_scan(void)
{
    // The last retry hands over to a recovery scan, whose own state must not be
    // replaced by "unavailable" while it runs.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    MeterReader reader = makeReader();
    fakeRadio().initSucceeds = false;

    reader.triggerReading(false);

    TEST_ASSERT_TRUE(reader.isScanInProgress());
    TEST_ASSERT_EQUAL_STRING("Frequency Scanning", g_publisher.lastRadioState().c_str());

    fakeRadio().initSucceeds = true;
    drainFrequencyScan(reader);
}

void test_a_recovery_scan_that_cannot_retune_reports_the_radio_unavailable(void)
{
    // The radio stays dead through the scan that follows the failed reads. Radio
    // Connected only reads off for "unavailable", so ending on "Error" left it on.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    MeterReader reader = makeReader();
    fakeRadio().initSucceeds = false;

    reader.triggerReading(false);
    drainFrequencyScan(reader);

    TEST_ASSERT_FALSE(reader.isScanInProgress());
    TEST_ASSERT_FALSE(reader.isRadioConnected());
    TEST_ASSERT_EQUAL_STRING("unavailable", g_publisher.lastRadioState().c_str());
}

void test_a_recovery_scan_that_retunes_the_radio_marks_it_connected_again(void)
{
    // The read's own retune failed and the radio came back during the scan. The reader
    // went on reporting it disconnected until the next good read, so a Home Assistant
    // reconnect in between skipped republishing Idle and Ready.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    MeterReader reader = makeReader();
    fakeRadio().initSucceeds = false;

    reader.triggerReading(false);
    TEST_ASSERT_FALSE(reader.isRadioConnected());

    fakeRadio().initSucceeds = true;
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(reader.isRadioConnected());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
}

void test_radio_is_busy_while_any_meter_reads_or_scans(void)
{
    // The ESPHome optional reads refuse while this is true, so it must cover
    // another meter's read sequence and a scan with no read in progress.
    g_config.frequency = 433.82f;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    MeterReader scanOwner = makeReader();

    TEST_ASSERT_FALSE(MeterReader::isRadioBusy());
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(MeterReader::isRadioBusy());
    reader.stopReading();
    TEST_ASSERT_FALSE(MeterReader::isRadioBusy());

    scanOwner.performFrequencyScan(false);
    TEST_ASSERT_FALSE(MeterReader::isAnyReadingInProgress());
    TEST_ASSERT_TRUE(MeterReader::isRadioBusy());
    drainFrequencyScan(scanOwner);
    TEST_ASSERT_FALSE(MeterReader::isRadioBusy());
}

void test_stop_during_another_meters_scan_still_cancels_this_meters_retries(void)
{
    // Only the meter that started a scan can cancel it, but Stop on any other meter
    // must still stop that meter's own retries instead of leaving them to fire once
    // the scan ends.
    g_config.frequency = 433.82f;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    MeterReader scanOwner = makeReader();

    TEST_ASSERT_FALSE(MeterReader::isAnyReadingInProgress());
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isReadingInProgress());
    TEST_ASSERT_FALSE(scanOwner.isReadingInProgress());
    TEST_ASSERT_TRUE(MeterReader::isAnyReadingInProgress());
    scanOwner.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    reader.stopReading();

    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_FALSE(MeterReader::isAnyReadingInProgress());
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_TRUE(g_publisher.lastError().find("Scan belongs to meter") == 0);
    // This meter's own read is reported as stopped.
    TEST_ASSERT_FALSE(g_publisher.activeReadingFlags.back());
    TEST_ASSERT_EQUAL_STRING("Reading stopped", g_publisher.lastStatus().c_str());
    // The scan still owns the radio state.
    TEST_ASSERT_EQUAL_STRING("Frequency Scanning", g_publisher.lastRadioState().c_str());

    FrequencyManager::requestScanCancel();
    drainFrequencyScan(scanOwner);

    const int before = (int)fakeRadio().calls.size();
    advanceAndLoop(reader, RETRY_DELAY_MS * 2);
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());
}

void test_a_confirmation_read_stands_in_for_the_scheduled_read_it_held_up(void)
{
    // The day's read fell due while a recovery scan held the radio. The scan queued a
    // confirmation read. Once that had read the meter the deferred occurrence fired
    // as well: two reads a second apart.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 3600000;
    g_config.frequency = 433.82f;
    g_config.autoAlign = true;
    fakeRadio().carrierFrequency = 433.88f; // Off the configured base, so only the scan reaches it

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 9, 58, 0);
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isScanInProgress());

    // The scheduled minute comes round while the scan holds the radio.
    g_time.setUtc(2025, 6, 10, 10, 0, 10);
    nativeClockAdvance(1000);
    reader.loop();

    drainFrequencyScan(reader);
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    // It counts as the scheduled read, so auto-align moves the read time to the start
    // of the meter's 08:00-18:00 wake window.
    TEST_ASSERT_FALSE(g_publisher.readingTimes.empty());
    TEST_ASSERT_EQUAL_STRING("08:00", g_publisher.readingTimes.back().c_str());

    for (int i = 0; i < 10; i++)
    {
        advanceAndLoop(reader, 1000);
    }
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
}

void test_a_confirmation_read_after_a_manual_scan_is_not_the_scheduled_read(void)
{
    // The day's scheduled read succeeded and aligned the read time. A later Deep
    // Scan that moves the offset takes a confirmation read, which is not the
    // scheduled read and must not align the read time again.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.frequency = 433.82f;
    g_config.autoAlign = true;
    fakeRadio().carrierFrequency = 433.82f;

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readingTimes.size());

    fakeRadio().carrierFrequency = 433.88f; // The meter drifts; the Deep Scan finds it
    g_time.setUtc(2025, 6, 10, 11, 0, 0);
    reader.performFrequencyScan(true);
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(2, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readingTimes.size());
}

void test_a_confirmation_read_after_a_failed_scheduled_read_still_aligns(void)
{
    // The scheduled read failed, so its recovery scan's confirmation read is that
    // scheduled read and aligns the read time when it succeeds.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 3600000;
    g_config.frequency = 433.82f;
    g_config.autoAlign = true;
    fakeRadio().carrierFrequency = 433.88f; // Off the configured base, so only the scan reaches it

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
    TEST_ASSERT_TRUE(reader.isScanInProgress());

    drainFrequencyScan(reader);
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readingTimes.size());
    TEST_ASSERT_EQUAL_STRING("08:00", g_publisher.readingTimes.back().c_str());
}

void test_a_manual_scan_after_a_failed_scheduled_read_does_not_align(void)
{
    // #261: the scheduled read failed and no recovery scan ran, so it never finished.
    // Hours later a Deep Scan moves the offset. Its confirmation read is not the
    // scheduled read and must not align the read time.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = false;
    g_config.retryCooldownMs = 3600000;
    g_config.frequency = 433.82f;
    g_config.autoAlign = true;
    fakeRadio().carrierFrequency = 433.88f; // Off the configured base, so only the scan reaches it

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
    TEST_ASSERT_FALSE(reader.isScanInProgress());

    g_time.setUtc(2025, 6, 10, 13, 0, 0);
    reader.performFrequencyScan(true);
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readingTimes.size());
}

void test_a_manual_scan_after_a_stopped_scheduled_read_does_not_align(void)
{
    // #261: Stop during the scheduled read's retries leaves it unfinished, like a failure.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.maxRetries = 3;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 3600000;
    g_config.frequency = 433.82f;
    g_config.autoAlign = true;
    fakeRadio().carrierFrequency = 433.88f;

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_TRUE(reader.isReadingInProgress());
    reader.stopReading();
    TEST_ASSERT_FALSE(reader.isReadingInProgress());

    g_time.setUtc(2025, 6, 10, 13, 0, 0);
    reader.performFrequencyScan(true);
    drainFrequencyScan(reader);

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readingTimes.size());
}

void test_manual_reads_rearm_the_recovery_scan_when_scheduled_readings_are_off(void)
{
    // Each scheduled reading arms one fresh recovery scan. With scheduled readings
    // disabled there are none, so one empty scan turned recovery off until a read
    // happened to succeed. A manual read arms it instead.
    g_config.scheduledReadingsDisabled = true;
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 1;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
    drainFrequencyScan(reader);

    g_publisher.reset();
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
    drainFrequencyScan(reader);
}

void test_initial_read_waits_while_another_meters_scan_holds_the_radio(void)
{
    // initial_read_on_boot asks for one read once the clock is set. Another meter's
    // scan refuses it, so the request must stay pending until the scan has finished
    // rather than be used up (#209).
    g_config.frequency = 433.82f;
    MeterReader reader = makeReader();
    MeterReader scanOwner = makeReader();
    scanOwner.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    reader.requestInitialRead();
    int before = (int)fakeRadio().calls.size();
    reader.loop();
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());

    FrequencyManager::requestScanCancel();
    drainFrequencyScan(scanOwner);

    fakeRadio().responses.push_back(FakeRadio::success());
    before = (int)fakeRadio().calls.size();
    reader.loop();
    TEST_ASSERT_EQUAL(before + 1, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());

    // One read per request.
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(before + 1, (int)fakeRadio().calls.size());
}

void test_initial_read_waits_for_the_clock(void)
{
    g_time.synced = false;
    fakeRadio().responses.push_back(FakeRadio::success());
    MeterReader reader = makeReader();

    reader.requestInitialRead();
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());

    g_time.synced = true;
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_a_failed_confirmation_after_a_manual_scan_starts_no_recovery_scan(void)
{
    // The confirmation read is a single attempt. Missing it must not start a recovery
    // scan, even though no failure streak has used up this meter's one recovery scan:
    // the scan that queued the read has only just finished.
    g_config.autoScanOnFailure = true;
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.88f;

    MeterReader reader = makeReader();
    reader.performFrequencyScan();
    int guard = 0;
    while (guard++ < 5000 && FrequencyManager::isScanInProgress())
    {
        reader.loop();
    }
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);

    fakeRadio().carrierFrequency = 0.0f;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    g_publisher.reset();
    reader.loop();

    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_FALSE(reader.isScanInProgress());
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Auto frequency scan after failed reads"));

    // No failure streak came before a scan the user asked for, so this miss is the one
    // failed read.
    unsigned long attempts = 0, successes = 0, failures = 0;
    reader.getStatistics(attempts, successes, failures);
    TEST_ASSERT_EQUAL_UINT32(1, failures);
}

void test_a_failed_confirmation_after_a_recovery_scan_counts_one_failed_read(void)
{
    // The confirmation read ends the failure streak that provoked the scan. That
    // streak has already been counted.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 60000;
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.88f;

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    int guard = 0;
    while (guard++ < 5000 && FrequencyManager::isScanInProgress())
    {
        reader.loop();
    }
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);

    fakeRadio().carrierFrequency = 0.0f;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    reader.loop();
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));

    unsigned long attempts = 0, successes = 0, failures = 0;
    reader.getStatistics(attempts, successes, failures);
    TEST_ASSERT_EQUAL_UINT32(1, failures);

    // A later failure streak is a new one and is counted.
    reader.triggerReading(false);
    reader.getStatistics(attempts, successes, failures);
    TEST_ASSERT_EQUAL_UINT32(2, failures);
}

void test_a_failed_confirmation_read_leaves_the_held_up_scheduled_read_owed(void)
{
    // The confirmation read is a single attempt. When it misses, the scheduled read
    // the scan held up must still run once the cooldown is over, with its own retries
    // and recovery scan, rather than be used up by that one attempt.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.maxRetries = 2;
    g_config.autoScanOnFailure = true;
    g_config.retryCooldownMs = 60000;
    g_config.frequency = 433.82f;
    fakeRadio().carrierFrequency = 433.88f; // Off the configured base, so only the scan reaches it

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 9, 58, 0);
    reader.triggerReading(false);
    int guard = 0;
    while (guard++ < 5000 && !reader.isScanInProgress())
    {
        advanceAndLoop(reader, RETRY_DELAY_MS);
    }
    TEST_ASSERT_TRUE(reader.isScanInProgress());

    // The scheduled minute comes round while the scan holds the radio.
    g_time.setUtc(2025, 6, 10, 10, 0, 10);
    nativeClockAdvance(1000);
    reader.loop();
    while (guard++ < 5000 && FrequencyManager::isScanInProgress())
    {
        reader.loop();
    }
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);

    // The meter goes quiet again, so the confirmation read misses.
    fakeRadio().carrierFrequency = 0.0f;
    g_publisher.reset();
    reader.loop();
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Confirming new calibration"));
    TEST_ASSERT_EQUAL_STRING("Failed after max retries", g_publisher.lastStatus().c_str());

    // Still inside the cooldown: nothing yet.
    const int before = (int)fakeRadio().calls.size();
    g_time.setUtc(2025, 6, 10, 10, 1, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());

    // Cooldown over: the owed read runs with its retries, then its recovery scan.
    g_publisher.reset();
    g_time.setUtc(2025, 6, 10, 10, 5, 0);
    nativeClockAdvance(g_config.retryCooldownMs);
    reader.loop();
    TEST_ASSERT_EQUAL(before + 1, (int)fakeRadio().calls.size());
    advanceAndLoop(reader, RETRY_DELAY_MS);
    TEST_ASSERT_EQUAL(before + 2, (int)fakeRadio().calls.size());
    TEST_ASSERT_TRUE(g_publisher.sawStatus("Auto frequency scan after failed reads"));
    drainFrequencyScan(reader);
}

void test_auto_align_east_of_utc_publishes_the_previous_utc_day(void)
{
    // UTC+10: the meter's 08:00 local wake is 22:00 UTC the day before. The UTC
    // minute comes out negative before it wraps, so a missing wrap shows as a
    // read time of "-2:00".
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 22;
    g_config.readMinuteUTC = 0;
    g_config.timezoneOffsetMinutes = 600;
    g_config.autoAlign = true;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 22, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_FALSE(g_publisher.readingTimes.empty());
    TEST_ASSERT_EQUAL_STRING("22:00", g_publisher.readingTimes.back().c_str());
}

void test_auto_align_keeps_the_read_time_when_the_wake_window_is_empty(void)
{
    // A frame whose wake and sleep hours match gives no window to align to.
    // The reading still counts; the configured read time must stay as it is.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.autoAlign = true;
    tmeter_data reply = FakeRadio::success();
    reply.time_start = 9;
    reply.time_end = 9;
    fakeRadio().responses.push_back(reply);

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_TRUE(g_publisher.readingTimes.empty());
    // Equal hours are not the wrong way round (#247): the window is still worked out.
    TEST_ASSERT_EQUAL(1, (int)g_publisher.wakeWindows.size());
}

void test_wake_hours_the_wrong_way_round_are_not_used_for_scheduling(void)
{
    // Opening after closing breaks protocol 6.1 (#247). The reading still counts,
    // but those hours must not move the read time or replace the wake window.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.autoAlign = true;
    fakeRadio().responses.push_back(FakeRadio::success()); // wake hours 8 to 18

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readingTimes.size());
    TEST_ASSERT_EQUAL_STRING("08:00", g_publisher.readingTimes.back().c_str());

    // The next day's read, now at 08:00, gets the hours the wrong way round.
    tmeter_data reply = FakeRadio::success();
    reply.time_start = 18;
    reply.time_end = 6;
    fakeRadio().responses.push_back(reply);
    g_time.setUtc(2025, 6, 11, 8, 0, 0);
    nativeClockAdvance(86400000UL);
    reader.loop();

    TEST_ASSERT_EQUAL(2, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readingTimes.size()); // not aligned again
    // Day 1's window, sent again by the Next Wake refresh and still pointing ahead.
    TEST_ASSERT_EQUAL(2, (int)g_publisher.wakeWindows.size());
    TEST_ASSERT_TRUE(g_publisher.wakeWindows.back().nextWakeUtc > g_time.getCurrentTime());
    TEST_ASSERT_EQUAL(8 * 60, g_publisher.wakeWindows.back().window.wakeLocalMinute);
    TEST_ASSERT_EQUAL(18 * 60, g_publisher.wakeWindows.back().window.sleepLocalMinute);
}

void test_wake_hours_the_wrong_way_round_on_the_first_read_give_no_window(void)
{
    // With no earlier window there is nothing to keep: no window and no alignment.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.autoAlign = true;
    tmeter_data reply = FakeRadio::success();
    reply.time_start = 18;
    reply.time_end = 6;
    fakeRadio().responses.push_back(reply);

    MeterReader reader = makeReader();
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_TRUE(g_publisher.readingTimes.empty());
    TEST_ASSERT_TRUE(g_publisher.wakeWindows.empty());
}

void test_a_scan_requested_while_retries_are_pending_is_ignored(void)
{
    // A scan would retune the radio under the pending retries, so the request
    // is dropped until the read has finished.
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader = makeReader();
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isReadingInProgress());

    const int before = (int)fakeRadio().calls.size();
    reader.performFrequencyScan();

    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_FALSE(reader.isScanInProgress());
    TEST_ASSERT_FALSE(g_publisher.sawStatus("Deep frequency scan running"));
    TEST_ASSERT_EQUAL(before, (int)fakeRadio().calls.size());
}
