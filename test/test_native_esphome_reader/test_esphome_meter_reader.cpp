/**
 * @file test_esphome_meter_reader.cpp
 * @brief Host tests for the ESPHome-only behaviour of MeterReader
 *
 * MeterReader compiles differently for the two deployment targets. The
 * test_native_meter_reader suite covers the MQTT build; the branches guarded by
 * USE_ESPHOME were compiled here but never executed by any test, which is most
 * of what kept meter_reader.cpp off full coverage.
 *
 * Two differences matter to users:
 *
 *  - On boot the ESPHome build deliberately does not publish idle/zero states.
 *    ESPHome restores sensor values from Home Assistant, and publishing a fresh
 *    zero would overwrite the restored reading and put a false drop in the
 *    history graph. A radio failure is still reported immediately, because that
 *    is the one state the user needs to see straight away.
 *  - Scheduled reads are held until the Home Assistant API connects, so the
 *    first reading of the day is not lost to a publish that goes nowhere.
 */

#include <unity.h>

#include <cstring>

#include <Arduino.h>

#include "native_fakes.h"
#include "services/meter_reader.h"
// frequency_manager.h skips this include in ESPHome builds, but the fake
// storage backend is still what the calibration is read from here.
#include "services/storage_abstraction.h"

namespace
{
    FakeConfig g_config;
    FakeTime g_time;
    RecordingPublisher g_publisher;

    /// Step a scan to completion, including a narrow scan's escalation to a full sweep.
    void drainFrequencyScan(MeterReader &reader)
    {
        int guard = 0;
        do
        {
            while (FrequencyManager::isScanInProgress() && guard++ < 5000)
            {
                reader.loop();
            }
            reader.loop();
        } while (FrequencyManager::isScanInProgress() && guard < 5000);
    }
}

void esphomeReaderSetUp()
{
    resetAllFakes();
    g_config = FakeConfig();
    g_time = FakeTime();
    g_publisher.reset();
}

void test_esphome_calibration_is_per_meter_and_scan_is_exclusive()
{
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    otherConfig.frequency = 433.84f;
    RecordingPublisher otherPublisher;
    StorageAbstraction::saveFloat("freq_21_0123456", 0.060f, 0xABCD);
    StorageAbstraction::saveFloat("freq_21_0654321", -0.020f, 0xABCD);
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    fakeRadio().responses.push_back(FakeRadio::success());
    first.triggerReading(false);
    second.triggerReading(false);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.88f, fakeRadio().calls[0].frequency);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.82f, fakeRadio().calls[1].frequency);
    TEST_ASSERT_EQUAL(123456, fakeRadio().calls[0].serial);
    TEST_ASSERT_EQUAL(654321, fakeRadio().calls[1].serial);
    nativeClockAdvance(300000);
    first.loop();
    second.loop();
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.88f, g_publisher.tunedFrequencies.back());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.82f, otherPublisher.tunedFrequencies.back());
    fakeRadio().responses.clear();
    first.performFrequencyScan();
    second.stopReading();
    // Meter 2 cannot cancel meter 1's scan, so it must say which button does.
    TEST_ASSERT_TRUE(otherPublisher.lastError().find("123456") != std::string::npos);
    second.resetFrequencyOffset();
    second.performFrequencyScan();
    first.loop();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_EQUAL(123456, fakeRadio().calls.back().serial);
    first.stopReading();
    first.loop();
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.88f, fakeRadio().lastInitFrequency());
    second.resetFrequencyOffset();
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.060f, first.getFrequencyOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, second.getFrequencyOffset());
}

// ---------------------------------------------------------------------------
// Boot behaviour
// ---------------------------------------------------------------------------

void test_esphome_begin_does_not_publish_idle_states(void)
{
    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();

    TEST_ASSERT_TRUE(reader.isRadioConnected());

    // None of these may be published on a healthy boot: ESPHome restores them
    // from Home Assistant and a fresh value would overwrite the restored one.
    TEST_ASSERT_EQUAL(0, (int)g_publisher.radioStates.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.statuses.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.errors.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.activeReadingFlags.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.statistics.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.readings.size());
}

void test_esphome_begin_publishes_settings_and_calibration(void)
{
    // The stored calibration is published at boot so it is visible in Home
    // Assistant immediately, confirming it survived the reboot.
    StorageAbstraction::saveFloat("freq_21_0123456", 0.0125f, 0xABCD);
    g_config.frequency = 433.82f;

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();

    TEST_ASSERT_EQUAL(1, g_publisher.settingsPublishes);
    TEST_ASSERT_EQUAL(1, (int)g_publisher.frequencyOffsets.size());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0125f, g_publisher.frequencyOffsets.back());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.tunedFrequencies.size());
    // Loose tolerance: 433.8325 is at the edge of what a 32-bit float resolves.
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.8325f, g_publisher.tunedFrequencies.back());
}

void test_esphome_begin_reports_a_radio_failure_immediately(void)
{
    fakeRadio().initSucceeds = false;

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();

    TEST_ASSERT_FALSE(reader.isRadioConnected());
    TEST_ASSERT_EQUAL_STRING("unavailable", g_publisher.lastRadioState().c_str());
    TEST_ASSERT_EQUAL_STRING("Error", g_publisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING("CC1101 radio not responding - check SPI wiring",
                             g_publisher.lastError().c_str());
}

void test_esphome_begin_without_a_publisher_is_safe(void)
{
    MeterReader reader(&g_config, &g_time, nullptr);
    reader.begin();

    TEST_ASSERT_TRUE(reader.isRadioConnected());
}

// ---------------------------------------------------------------------------
// Home Assistant connection gating
// ---------------------------------------------------------------------------

void test_esphome_scheduled_read_waits_for_home_assistant(void)
{
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    // 2025-06-10 is a Tuesday. The schedule matches, but Home Assistant has not
    // connected yet, so the read must not start.
    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());

    reader.setHAConnected(true);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_esphome_losing_home_assistant_stops_scheduled_reads(void)
{
    g_config.schedule = "Monday-Friday";
    fakeRadio().responses.push_back(FakeRadio::success());

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    reader.setHAConnected(true);
    g_publisher.reset();

    g_time.setUtc(2025, 6, 10, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());

    reader.setHAConnected(false);
    g_time.setUtc(2025, 6, 11, 10, 0, 0);
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

void test_esphome_manual_read_does_not_wait_for_home_assistant(void)
{
    // The gate applies to the schedule only: a button press must still work, so
    // a user can diagnose the device before Home Assistant is up.
    fakeRadio().responses.push_back(FakeRadio::success(4242));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL(4242, g_publisher.readings[0].data.volume);
}

// ---------------------------------------------------------------------------
// Reading behaviour, ESPHome build
// ---------------------------------------------------------------------------

void test_esphome_successful_read_publishes_the_same_sequence(void)
{
    fakeRadio().responses.push_back(FakeRadio::success(56789));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
    TEST_ASSERT_EQUAL_STRING("Reading successful", g_publisher.lastStatus().c_str());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_FALSE(g_publisher.activeReadingFlags.back());
}

void test_esphome_failed_read_reaches_the_cooldown(void)
{
    g_config.maxRetries = 1;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::CrcFailed));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    reader.triggerReading(false);

    TEST_ASSERT_EQUAL_STRING("Failed after max retries", g_publisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::CrcFailed, false),
                             g_publisher.lastError().c_str());

    unsigned long attempts = 0, successes = 0, failures = 0;
    reader.getStatistics(attempts, successes, failures);
    TEST_ASSERT_EQUAL_UINT32(1, attempts);
    TEST_ASSERT_EQUAL_UINT32(1, failures);
}

void test_esphome_send_refused_publishes_the_send_guard_text(void)
{
    g_config.maxRetries = 3;
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::SendRefused));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    reader.triggerReading(false);

    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::SendRefused, false),
                             g_publisher.lastError().c_str());
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::SendRefused, false),
                             g_publisher.lastStatus().c_str());
    TEST_ASSERT_NOT_NULL(strstr(g_publisher.lastError().c_str(), "send guard"));
}

void test_esphome_stop_reading_returns_to_idle(void)
{
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isReadingInProgress());

    reader.stopReading();

    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_EQUAL_STRING("Reading stopped", g_publisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
}

void test_esphome_reset_frequency_offset_retunes_and_publishes(void)
{
    StorageAbstraction::saveFloat("freq_21_0123456", 0.030f, 0xABCD);
    g_config.frequency = 433.82f;

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    reader.resetFrequencyOffset();

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 433.82f, fakeRadio().lastInitFrequency());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, g_publisher.frequencyOffsets.back());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 433.82f, g_publisher.tunedFrequencies.back());
}

void test_esphome_frequency_scan_publishes_the_new_offset(void)
{
    g_config.frequency = 433.82f;

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    // A carrier 20 kHz above the base frequency, within the narrow scan range.
    fakeRadio().carrierFrequency = 433.84f;
    fakeRadio().carrierWidthMHz = 0.006f;

    reader.performFrequencyScan();

    // The scan is stepped from loop() so the component stays responsive; drive
    // it to completion and let the reader publish the resulting tuning.
    int guard = 0;
    while (reader.isScanInProgress() && guard++ < 5000)
    {
        reader.loop();
    }

    TEST_ASSERT_FALSE(g_publisher.frequencyOffsets.empty());
    TEST_ASSERT_TRUE(FrequencyManager::getOffset() > 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, FrequencyManager::getOffset(),
                             g_publisher.frequencyOffsets.back());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, FrequencyManager::getTunedFrequency(),
                             g_publisher.tunedFrequencies.back());
}

void test_esphome_statistics_are_republished_periodically(void)
{
    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    reader.setHAConnected(true);
    g_publisher.reset();

    reader.loop();
    const int baseline = (int)g_publisher.statistics.size();

    nativeClockAdvance(300000);
    reader.loop();

    TEST_ASSERT_EQUAL(baseline + 1, (int)g_publisher.statistics.size());
}

// ---------------------------------------------------------------------------
// Home Assistant reconnect
// ---------------------------------------------------------------------------

void test_esphome_a_radio_one_meter_found_dead_is_dead_for_every_meter(void)
{
    // One CC1101 serves every meter. Meter A's recovery scan found it dead, but meter B
    // kept its own "connected" flag, so a Home Assistant reconnect let B republish Idle
    // to the shared radio-state sensor and Radio Connected came back on.
    g_config.maxRetries = 1;
    g_config.autoScanOnFailure = true;
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    RecordingPublisher otherPublisher;
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    TEST_ASSERT_TRUE(second.isRadioConnected());

    fakeRadio().initSucceeds = false;
    first.triggerReading(false);
    drainFrequencyScan(first);

    TEST_ASSERT_FALSE(first.isRadioConnected());
    TEST_ASSERT_FALSE(second.isRadioConnected());

    otherPublisher.reset();
    second.publishReconnectState();
    TEST_ASSERT_EQUAL(0, (int)otherPublisher.radioStates.size());
    TEST_ASSERT_EQUAL(0, (int)otherPublisher.statuses.size());
}

void test_esphome_reconnect_when_idle_reports_ready(void)
{
    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();

    reader.publishReconnectState();

    TEST_ASSERT_EQUAL_STRING("Idle", g_publisher.lastRadioState().c_str());
    TEST_ASSERT_EQUAL_STRING("Ready", g_publisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING("None", g_publisher.lastError().c_str());
    TEST_ASSERT_FALSE(g_publisher.activeReadingFlags.back());
}

void test_esphome_reconnect_during_a_scan_reports_the_scan(void)
{
    // Ready and None would tell Home Assistant the radio is free while the scan holds
    // it, both on the meter running the scan and on every other meter.
    g_config.frequency = 433.82f;
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    RecordingPublisher otherPublisher;
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    first.performFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());
    g_publisher.reset();
    otherPublisher.reset();

    first.publishReconnectState();
    second.publishReconnectState();

    RecordingPublisher *publishers[] = {&g_publisher, &otherPublisher};
    for (RecordingPublisher *publisher : publishers)
    {
        TEST_ASSERT_EQUAL_STRING("Frequency Scanning", publisher->lastRadioState().c_str());
        TEST_ASSERT_EQUAL(0, (int)publisher->statuses.size());
        TEST_ASSERT_EQUAL(0, (int)publisher->errors.size());
        TEST_ASSERT_FALSE(publisher->activeReadingFlags.back());
    }

    FrequencyManager::requestScanCancel();
    drainFrequencyScan(first);
}

void test_esphome_reconnect_during_retries_reports_the_read(void)
{
    // Between retries no attempt is on air, but the sequence still holds the radio
    // and its last error is the one the user needs to see.
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    reader.triggerReading(false);
    TEST_ASSERT_TRUE(reader.isReadingInProgress());
    g_publisher.reset();

    reader.publishReconnectState();

    TEST_ASSERT_EQUAL_STRING("Reading", g_publisher.lastRadioState().c_str());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.statuses.size());
    TEST_ASSERT_EQUAL(0, (int)g_publisher.errors.size());
    TEST_ASSERT_TRUE(g_publisher.activeReadingFlags.back());
}

void test_esphome_reconnect_during_another_meters_retries_reports_the_read(void)
{
    // The radio-state sensor is shared. An idle meter republishing after the one between
    // retries put Idle on it while the radio was still held. Its own status, error and
    // Active Reading still describe that meter.
    fakeRadio().responses.push_back(FakeRadio::failure(ReadFailure::NoReply));
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    RecordingPublisher otherPublisher;
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    first.triggerReading(false);
    TEST_ASSERT_TRUE(first.isReadingInProgress());
    otherPublisher.reset();

    second.publishReconnectState();

    TEST_ASSERT_EQUAL_STRING("Reading", otherPublisher.lastRadioState().c_str());
    TEST_ASSERT_EQUAL_STRING("Ready", otherPublisher.lastStatus().c_str());
    TEST_ASSERT_EQUAL_STRING("None", otherPublisher.lastError().c_str());
    TEST_ASSERT_FALSE(otherPublisher.activeReadingFlags.back());

    // Once the sequence is stopped the radio is free again.
    first.stopReading();
    otherPublisher.reset();
    second.publishReconnectState();
    TEST_ASSERT_EQUAL_STRING("Idle", otherPublisher.lastRadioState().c_str());
}

// ---------------------------------------------------------------------------
// Nested radio calls
//
// ESPHome runs a logger.on_message automation synchronously while the driver
// logs, so a button press can arrive in the middle of another meter's exchange.
// ---------------------------------------------------------------------------

namespace
{
    MeterReader *g_nestedReader = nullptr;
    int g_nestedInitCalls = 0;

    void pressEveryRadioButtonOnce(float)
    {
        if (g_nestedInitCalls++ > 0) return;
        g_nestedReader->triggerReading(false);
        g_nestedReader->performFrequencyScan();
        g_nestedReader->resetFrequencyOffset();
    }
}

void test_esphome_radio_calls_nested_in_an_exchange_are_refused(void)
{
    fakeRadio().responses.push_back(FakeRadio::success());
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    RecordingPublisher otherPublisher;
    StorageAbstraction::saveFloat("freq_21_0654321", -0.020f, 0xABCD);
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    const size_t initsAfterBegin = fakeRadio().initFrequencies.size();
    g_nestedReader = &second;
    g_nestedInitCalls = 0;
    fakeRadio().onInit = pressEveryRadioButtonOnce;

    first.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(123456, fakeRadio().calls[0].serial);
    TEST_ASSERT_EQUAL(initsAfterBegin + 1, fakeRadio().initFrequencies.size());
    TEST_ASSERT_FALSE(second.isReadingInProgress());
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.020f, second.getFrequencyOffset());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());

    // Once the exchange has returned, the other meter can use the radio again.
    fakeRadio().onInit = nullptr;
    second.triggerReading(false);
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(654321, fakeRadio().calls[1].serial);
}

void test_esphome_radio_calls_nested_in_a_frequency_reset_are_refused(void)
{
    fakeRadio().responses.push_back(FakeRadio::success());
    StorageAbstraction::saveFloat("freq_21_0123456", 0.030f, 0xABCD);
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    RecordingPublisher otherPublisher;
    StorageAbstraction::saveFloat("freq_21_0654321", -0.020f, 0xABCD);
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    const size_t initsAfterBegin = fakeRadio().initFrequencies.size();
    g_nestedReader = &second;
    g_nestedInitCalls = 0;
    fakeRadio().onInit = pressEveryRadioButtonOnce;

    first.resetFrequencyOffset();

    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(initsAfterBegin + 1, fakeRadio().initFrequencies.size());
    TEST_ASSERT_FALSE(second.isReadingInProgress());
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.020f, second.getFrequencyOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, first.getFrequencyOffset());
}

void test_esphome_radio_use_scope_refuses_reads_scans_and_resets(void)
{
    // The component holds this scope around optional reads and the diagnostic
    // report, which drive the radio without going through MeterReader.
    fakeRadio().responses.push_back(FakeRadio::success());
    StorageAbstraction::saveFloat("freq_21_0123456", 0.030f, 0xABCD);
    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    const size_t initsAfterBegin = fakeRadio().initFrequencies.size();
    {
        MeterReader::RadioUse radioUse;
        TEST_ASSERT_TRUE(MeterReader::isRadioInUse());
        reader.triggerReading(false);
        reader.performFrequencyScan();
        reader.resetFrequencyOffset();
    }
    TEST_ASSERT_FALSE(MeterReader::isRadioInUse());
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(initsAfterBegin, fakeRadio().initFrequencies.size());
    TEST_ASSERT_FALSE(reader.isReadingInProgress());
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.030f, reader.getFrequencyOffset());

    reader.triggerReading(false);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
}

namespace
{
    void pressEveryRadioButtonOnReading(const char *state)
    {
        if (std::strcmp(state, "Reading") != 0 || g_nestedInitCalls++ > 0) return;
        g_nestedReader->triggerReading(false);
        g_nestedReader->performFrequencyScan();
        g_nestedReader->resetFrequencyOffset();
    }

    void readTheOtherMeter() { g_nestedReader->triggerReading(false); }
}

void test_esphome_radio_calls_pressed_as_a_read_starts_are_refused(void)
{
    // "Reading" is published after the reader switches to this meter's tuning and
    // before the exchange. A read on another meter from there would leave the
    // radio, the active reader and the calibration set to that meter.
    fakeRadio().responses.push_back(FakeRadio::success());
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    RecordingPublisher otherPublisher;
    StorageAbstraction::saveFloat("freq_21_0654321", -0.020f, 0xABCD);
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    g_nestedReader = &second;
    g_nestedInitCalls = 0;
    g_publisher.onRadioState = pressEveryRadioButtonOnReading;

    first.triggerReading(false);

    TEST_ASSERT_EQUAL(1, g_nestedInitCalls);
    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(123456, fakeRadio().calls[0].serial);
    TEST_ASSERT_FALSE(second.isReadingInProgress());
    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.020f, second.getFrequencyOffset());
    TEST_ASSERT_EQUAL(1, (int)g_publisher.readings.size());
}

void test_esphome_a_read_chained_from_a_reading_publishes_its_own_tuning(void)
{
    // An on_value automation may still read another meter once this meter's
    // reading is out, but this meter must then publish its own offset.
    fakeRadio().responses.push_back(FakeRadio::success());
    g_config.frequency = 433.82f;
    StorageAbstraction::saveFloat("freq_21_0123456", 0.060f, 0xABCD);
    FakeConfig otherConfig = g_config;
    otherConfig.meterSerial = 654321;
    RecordingPublisher otherPublisher;
    StorageAbstraction::saveFloat("freq_21_0654321", -0.020f, 0xABCD);
    MeterReader first(&g_config, &g_time, &g_publisher);
    MeterReader second(&otherConfig, &g_time, &otherPublisher);
    first.begin();
    second.begin();
    g_nestedReader = &second;
    g_publisher.onMeterReading = readTheOtherMeter;

    first.triggerReading(false);

    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(654321, fakeRadio().calls[1].serial);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.060f, g_publisher.frequencyOffsets.back());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 433.88f, g_publisher.tunedFrequencies.back());
}

// ---------------------------------------------------------------------------
// Wake window corrected for the meter clock
// ---------------------------------------------------------------------------

namespace
{
    const time_t NOON_UTC = 1749988800; // 2025-06-15 12:00:00 UTC

    tmeter_data readingWithClock(const char *meterTime)
    {
        tmeter_data data = FakeRadio::success(); // wake window 08:00-18:00 on the meter clock
        snprintf(data.meter_time, sizeof(data.meter_time), "%s", meterTime);
        return data;
    }
}

void test_esphome_read_publishes_the_corrected_wake_window(void)
{
    // UTC+1 with the meter clock left on UTC: it runs an hour behind local time.
    g_config.timezoneOffsetMinutes = 60;
    g_time.nowUtc = NOON_UTC;
    fakeRadio().responses.push_back(readingWithClock("2025-06-15 12:00:00"));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)g_publisher.wakeWindows.size());
    const RecordingPublisher::WakeWindowPublish &p = g_publisher.wakeWindows[0];
    TEST_ASSERT_TRUE(p.window.offsetKnown());
    TEST_ASSERT_EQUAL_INT32(-60, p.window.clockOffsetMinutes);
    TEST_ASSERT_EQUAL(9 * 60, p.window.wakeLocalMinute);
    TEST_ASSERT_EQUAL(19 * 60, p.window.sleepLocalMinute);
    // Local time is 13:00: the 09:00 wake is tomorrow, the 19:00 sleep is today.
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 20 * 3600), (long)p.nextWakeUtc);
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 6 * 3600), (long)p.nextSleepUtc);

    // A manual read never moves the schedule.
    TEST_ASSERT_EQUAL(0, g_publisher.settingsPublishes);
}

void test_esphome_read_without_esp_time_publishes_raw_window_only(void)
{
    g_time.synced = false;
    fakeRadio().responses.push_back(readingWithClock("2025-06-15 12:00:00"));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();
    reader.triggerReading(false);

    TEST_ASSERT_EQUAL(1, (int)g_publisher.wakeWindows.size());
    const RecordingPublisher::WakeWindowPublish &p = g_publisher.wakeWindows[0];
    TEST_ASSERT_FALSE(p.window.espTimeValid);
    TEST_ASSERT_FALSE(p.window.offsetKnown());
    TEST_ASSERT_EQUAL(8 * 60, p.window.wakeLocalMinute);
    TEST_ASSERT_EQUAL(18 * 60, p.window.sleepLocalMinute);
    TEST_ASSERT_EQUAL(0, (long)p.nextWakeUtc);
    TEST_ASSERT_EQUAL(0, (long)p.nextSleepUtc);

    // Nothing to roll forward later, even once the clock is set.
    g_time.synced = true;
    g_time.nowUtc = NOON_UTC + 2 * 86400;
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)g_publisher.wakeWindows.size());
}

void test_esphome_next_wake_and_sleep_roll_forward_once_passed(void)
{
    g_time.nowUtc = NOON_UTC;
    fakeRadio().responses.push_back(readingWithClock("2025-06-15 12:00:00"));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    g_publisher.reset();
    reader.triggerReading(false);
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 6 * 3600), (long)g_publisher.wakeWindows.back().nextSleepUtc);

    // Before the sleep time nothing is republished
    g_time.nowUtc = NOON_UTC + 3600;
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(1, (int)g_publisher.wakeWindows.size());

    // Once 18:00 has passed, Next Sleep moves to tomorrow
    g_time.nowUtc = NOON_UTC + 6 * 3600 + 1;
    nativeClockAdvance(1000);
    reader.loop();
    TEST_ASSERT_EQUAL(2, (int)g_publisher.wakeWindows.size());
    TEST_ASSERT_EQUAL((long)(NOON_UTC + 30 * 3600), (long)g_publisher.wakeWindows.back().nextSleepUtc);
}

void test_esphome_scheduled_read_auto_aligns_to_the_corrected_window(void)
{
    // Read at 10:00 UTC = 11:00 local (UTC+1); meter clock an hour behind, so
    // its 08:00-18:00 window is 09:00-19:00 local with a 14:00 midpoint.
    g_config.schedule = "Monday-Friday";
    g_config.readHourUTC = 10;
    g_config.readMinuteUTC = 0;
    g_config.timezoneOffsetMinutes = 60;
    g_config.autoAlign = true;
    g_config.autoAlignMidpoint = true;
    fakeRadio().responses.push_back(readingWithClock("2025-06-10 10:00:00"));

    MeterReader reader(&g_config, &g_time, &g_publisher);
    reader.begin();
    reader.setHAConnected(true);
    g_publisher.reset();

    g_time.setUtc(2025, 6, 10, 10, 0, 0); // Tuesday
    nativeClockAdvance(1000);
    reader.loop();

    TEST_ASSERT_EQUAL(1, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL_STRING("13:00", g_publisher.readingTimes.back().c_str());

    int hour = -1, minute = -1;
    reader.getReadingTimeUtc(hour, minute);
    TEST_ASSERT_EQUAL(13, hour);
    TEST_ASSERT_EQUAL(0, minute);
}
