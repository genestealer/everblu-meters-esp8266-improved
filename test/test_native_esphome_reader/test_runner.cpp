/**
 * @file test_runner.cpp
 * @brief Unity entry point for the ESPHome-mode MeterReader host suite
 */

#include <unity.h>

void esphomeReaderSetUp();
void test_esphome_calibration_is_per_meter_and_scan_is_exclusive();

void test_esphome_begin_does_not_publish_idle_states(void);
void test_esphome_begin_publishes_settings_and_calibration(void);
void test_esphome_begin_reports_a_radio_failure_immediately(void);
void test_esphome_begin_without_a_publisher_is_safe(void);
void test_esphome_scheduled_read_waits_for_home_assistant(void);
void test_esphome_losing_home_assistant_stops_scheduled_reads(void);
void test_esphome_manual_read_does_not_wait_for_home_assistant(void);
void test_esphome_successful_read_publishes_the_same_sequence(void);
void test_esphome_failed_read_reaches_the_cooldown(void);
void test_esphome_send_refused_publishes_the_send_guard_text(void);
void test_esphome_stop_reading_returns_to_idle(void);
void test_esphome_reset_frequency_offset_retunes_and_publishes(void);
void test_esphome_frequency_scan_publishes_the_new_offset(void);
void test_esphome_statistics_are_republished_periodically(void);
void test_esphome_read_publishes_the_corrected_wake_window(void);
void test_esphome_read_without_esp_time_publishes_raw_window_only(void);
void test_esphome_next_wake_and_sleep_roll_forward_once_passed(void);
void test_esphome_scheduled_read_auto_aligns_to_the_corrected_window(void);
void test_esphome_a_radio_one_meter_found_dead_is_dead_for_every_meter(void);
void test_esphome_reconnect_when_idle_reports_ready(void);
void test_esphome_reconnect_during_a_scan_reports_the_scan(void);
void test_esphome_reconnect_during_retries_reports_the_read(void);
void test_esphome_reconnect_during_another_meters_retries_reports_the_read(void);
void test_esphome_radio_calls_nested_in_an_exchange_are_refused(void);
void test_esphome_radio_calls_nested_in_a_frequency_reset_are_refused(void);
void test_esphome_radio_use_scope_refuses_reads_scans_and_resets(void);
void test_esphome_radio_calls_pressed_as_a_read_starts_are_refused(void);
void test_esphome_a_read_chained_from_a_reading_publishes_its_own_tuning(void);

void setUp(void) { esphomeReaderSetUp(); }

void tearDown(void) {}

int main(int, char **)
{
    UNITY_BEGIN();

    RUN_TEST(test_esphome_begin_does_not_publish_idle_states);
    RUN_TEST(test_esphome_begin_publishes_settings_and_calibration);
    RUN_TEST(test_esphome_begin_reports_a_radio_failure_immediately);
    RUN_TEST(test_esphome_begin_without_a_publisher_is_safe);

    RUN_TEST(test_esphome_scheduled_read_waits_for_home_assistant);
    RUN_TEST(test_esphome_losing_home_assistant_stops_scheduled_reads);
    RUN_TEST(test_esphome_manual_read_does_not_wait_for_home_assistant);

    RUN_TEST(test_esphome_successful_read_publishes_the_same_sequence);
    RUN_TEST(test_esphome_failed_read_reaches_the_cooldown);
    RUN_TEST(test_esphome_send_refused_publishes_the_send_guard_text);
    RUN_TEST(test_esphome_stop_reading_returns_to_idle);
    RUN_TEST(test_esphome_reset_frequency_offset_retunes_and_publishes);
    RUN_TEST(test_esphome_frequency_scan_publishes_the_new_offset);
    RUN_TEST(test_esphome_statistics_are_republished_periodically);
    RUN_TEST(test_esphome_calibration_is_per_meter_and_scan_is_exclusive);

    RUN_TEST(test_esphome_a_radio_one_meter_found_dead_is_dead_for_every_meter);
    RUN_TEST(test_esphome_reconnect_when_idle_reports_ready);
    RUN_TEST(test_esphome_reconnect_during_a_scan_reports_the_scan);
    RUN_TEST(test_esphome_reconnect_during_retries_reports_the_read);
    RUN_TEST(test_esphome_reconnect_during_another_meters_retries_reports_the_read);

    RUN_TEST(test_esphome_radio_calls_nested_in_an_exchange_are_refused);
    RUN_TEST(test_esphome_radio_calls_nested_in_a_frequency_reset_are_refused);
    RUN_TEST(test_esphome_radio_use_scope_refuses_reads_scans_and_resets);
    RUN_TEST(test_esphome_radio_calls_pressed_as_a_read_starts_are_refused);
    RUN_TEST(test_esphome_a_read_chained_from_a_reading_publishes_its_own_tuning);

    RUN_TEST(test_esphome_read_publishes_the_corrected_wake_window);
    RUN_TEST(test_esphome_read_without_esp_time_publishes_raw_window_only);
    RUN_TEST(test_esphome_next_wake_and_sleep_roll_forward_once_passed);
    RUN_TEST(test_esphome_scheduled_read_auto_aligns_to_the_corrected_window);

    return UNITY_END();
}
