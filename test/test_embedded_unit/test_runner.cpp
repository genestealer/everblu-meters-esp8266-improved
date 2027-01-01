/**
 * @file test_runner.cpp
 * @brief Single Unity entry point for the test_embedded_unit suite
 *
 * The suite is split across several translation units (config validation,
 * schedule manager, utils). Unity requires exactly one `setUp`/`tearDown` pair
 * and one `main`, so both live here and every test case is registered below.
 *
 * This suite runs on the host via `pio test -e native`.
 */

#include <unity.h>

// --- test_config_validation.cpp ---
void test_valid_reading_schedules(void);
void test_invalid_reading_schedules(void);
void test_both_schedule_validators_agree(void);
void test_frequency_validation(void);
void test_meter_code_parse_valid_dashed_with_suffix(void);
void test_meter_code_parse_valid_dashed_without_suffix(void);
void test_meter_code_parse_rejects_non_digit(void);
void test_meter_code_parse_rejects_missing_dash_format(void);
void test_meter_code_parse_rejects_zero_serial(void);
void test_meter_code_parse_rejects_serial_over_24bit(void);
void test_meter_code_parse_rejects_short_serial(void);
void test_meter_code_check_value_follows_the_protocol(void);
void test_meter_code_check_digits_mismatch(void);

// --- test_schedule_manager.cpp ---
void test_schedule_monday_friday(void);
void test_schedule_monday_saturday(void);
void test_schedule_monday_sunday_includes_sunday(void);
void test_schedule_monday_only(void);
void test_schedule_tuesday_only(void);
void test_schedule_wednesday_only(void);
void test_schedule_thursday_only(void);
void test_schedule_friday_only(void);
void test_schedule_saturday_only(void);
void test_schedule_sunday_only(void);
void test_schedule_invalid(void);
void test_schedule_empty(void);
void test_schedule_null(void);
void test_all_schedules_all_days(void);
void test_schedule_null_tm_is_not_a_reading_day(void);
void test_matches_reading_day_defaults_a_null_schedule_to_weekdays(void);
void test_matches_reading_day_warns_about_an_unknown_schedule(void);
void test_date_key_is_year_aware(void);
void test_reading_time_utc_to_local_positive_offset(void);
void test_reading_time_utc_to_local_negative_offset(void);
void test_reading_time_local_to_utc_roundtrip(void);
void test_reading_time_local_to_utc_wraps_to_previous_day(void);
void test_get_schedule_reports_the_active_schedule(void);
void test_set_timezone_offset_updates_local_reading_time(void);
void test_reading_time_is_clamped(void);
void test_auto_align_uses_window_midpoint(void);
void test_auto_align_rejects_zero_length_window(void);
void test_schedule_log_lines_reach_the_wifi_serial_monitor_once(void);

// --- test_meter_clock.cpp ---
void test_meter_clock_behind_shifts_window_later(void);
void test_meter_clock_drift_is_rounded_to_the_nearest_minute(void);
void test_meter_clock_correction_wraps_past_midnight(void);
void test_meter_clock_wrong_date_keeps_the_time_of_day(void);
void test_meter_clock_invalid_meter_clock_falls_back_to_raw_hours(void);
void test_meter_clock_unset_esp_time_falls_back_to_raw_hours(void);
void test_meter_clock_next_occurrence_today_or_tomorrow(void);
void test_meter_clock_next_occurrence_honours_the_timezone(void);
void test_meter_clock_formatting(void);
void test_aligned_read_minute_uses_the_corrected_window(void);

// --- test_utils.cpp ---
void test_crc_known_data(void);
void test_crc_empty_data(void);
void test_crc_different_data(void);
void test_crc_deterministic(void);
void test_crc_detects_single_bit_flip(void);
void test_crc_is_order_sensitive(void);
void test_meter_summary_ignores_a_null_reading(void);
void test_meter_summary_falls_back_to_the_default_gas_divisor(void);
void test_meter_summary_reports_litres_for_a_water_meter(void);
void test_meter_summary_clamps_an_out_of_range_time_window(void);
void test_water_volume_follows_the_pulse_value(void);
void test_gas_volume_follows_the_pulse_value_unless_a_divisor_is_set(void);
void test_a_configured_gas_divisor_is_flagged_when_the_meter_disagrees(void);
void test_meter_summary_uses_the_pulse_value(void);
void test_echo_debug_is_silent_when_the_caller_disables_it(void);
void test_echo_debug_is_silent_inside_a_quiet_guard(void);
void test_echo_debug_colourises_a_recognised_tag(void);
void test_echo_debug_leaves_an_unrecognised_line_uncoloured(void);
void test_print_time_emits_a_formatted_timestamp(void);

// --- test_meter_history.cpp ---
void test_history_count_valid_months(void);
void test_history_is_valid(void);
void test_history_stats_typical(void);
void test_history_stats_empty(void);
void test_history_stats_handles_meter_reset(void);
void test_history_stats_current_below_history(void);
void test_history_json_exact_payload(void);
void test_history_json_single_month(void);
void test_history_json_full_thirteen_months(void);
void test_history_json_empty_history(void);
void test_history_json_rejects_undersized_buffer(void);
void test_history_json_null_buffer(void);
void test_history_month_labels(void);
void test_history_print_to_serial_is_safe(void);
void test_history_json_compact_typical(void);
void test_history_json_compact_empty_is_valid(void);
void test_history_json_compact_full_thirteen_under_255(void);
void test_history_json_compact_single_month(void);
void test_history_json_compact_null_buffer(void);
void test_history_json_compact_rejects_undersized_buffer(void);
void test_history_skips_months_that_were_not_recorded(void);

// --- test_hex_dump.cpp ---
void test_hex_dump_handles_a_full_radian_frame(void);
void test_hex_dump_handles_an_oversized_buffer(void);
void test_hex_dump_handles_empty_and_null(void);
void test_hex_dump_handles_exact_line_boundaries(void);
void test_binary_dump_handles_a_full_radian_frame(void);

// --- test_delayed_calls.cpp ---
void test_delayed_call_fires_after_the_delay_not_before(void);
void test_delayed_call_across_the_wrap_waits_for_the_delay(void);
void test_delayed_call_due_before_the_wrap_fires_after_a_stall_across_it(void);
void test_delayed_call_can_queue_itself_again(void);
void test_delayed_calls_run_in_queue_order_and_once_each(void);
void test_delayed_calls_report_a_full_queue(void);

// --- test_read_outcome.cpp ---
void test_read_outcome_send_refused_ends_after_one_attempt(void);
void test_read_outcome_crc_failure_retries_up_to_max_retries(void);
void test_read_outcome_recovery_scan_only_ends_an_enabled_streak_once(void);
void test_read_outcome_recovery_confirmation_is_not_counted_again(void);
void test_read_outcome_start_clears_both_confirmation_flags_together(void);
void test_read_outcome_status_text_for_each_outcome(void);
void test_read_outcome_final_error_keeps_the_most_informative_failure(void);
void test_read_outcome_scheduled_read_due_and_deferrals(void);
void test_read_outcome_cooldown_holds_for_its_length_across_the_wrap(void);
void test_read_outcome_post_scan_read_owed(void);
void test_read_outcome_manual_read_after_a_failed_scheduled_read_is_not_scheduled(void);
void test_read_outcome_read_sequence_start_resets_the_retry_count(void);
void test_read_outcome_read_sequence_start_arms_one_recovery_scan(void);
void test_read_outcome_failed_sequence_enters_cooldown(void);
void test_read_outcome_success_resets_the_sequence(void);
void test_read_outcome_scheduled_read_clears_an_expired_cooldown(void);
void test_read_outcome_confirmation_read_after_a_recovery_scan(void);
void test_read_outcome_confirmation_read_after_a_manual_scan(void);
void test_read_outcome_manual_scan_after_a_failed_scheduled_read_is_not_scheduled(void);
void test_read_outcome_stale_pending_date_key_is_dropped(void);
void test_read_outcome_busy_commands_are_refused_with_a_reason(void);
void test_read_outcome_reconnect_states(void);

// --- test_ha_discovery.cpp ---
void test_ha_discovery_sensor_gets_default_entity_id_with_its_domain(void);
void test_ha_discovery_compact_button_gets_default_entity_id_with_its_domain(void);
void test_ha_discovery_unprefixed_binary_sensor_keeps_the_bare_id(void);
void test_ha_discovery_payload_without_unique_id_is_unchanged(void);

void setUp(void) {}

void tearDown(void) {}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    UNITY_BEGIN();

    RUN_TEST(test_valid_reading_schedules);
    RUN_TEST(test_invalid_reading_schedules);
    RUN_TEST(test_both_schedule_validators_agree);
    RUN_TEST(test_frequency_validation);
    RUN_TEST(test_meter_code_parse_valid_dashed_with_suffix);
    RUN_TEST(test_meter_code_parse_valid_dashed_without_suffix);
    RUN_TEST(test_meter_code_parse_rejects_non_digit);
    RUN_TEST(test_meter_code_parse_rejects_missing_dash_format);
    RUN_TEST(test_meter_code_parse_rejects_zero_serial);
    RUN_TEST(test_meter_code_parse_rejects_serial_over_24bit);
    RUN_TEST(test_meter_code_parse_rejects_short_serial);
    RUN_TEST(test_meter_code_check_value_follows_the_protocol);
    RUN_TEST(test_meter_code_check_digits_mismatch);

    RUN_TEST(test_schedule_monday_friday);
    RUN_TEST(test_schedule_monday_saturday);
    RUN_TEST(test_schedule_monday_sunday_includes_sunday);
    RUN_TEST(test_schedule_monday_only);
    RUN_TEST(test_schedule_tuesday_only);
    RUN_TEST(test_schedule_wednesday_only);
    RUN_TEST(test_schedule_thursday_only);
    RUN_TEST(test_schedule_friday_only);
    RUN_TEST(test_schedule_saturday_only);
    RUN_TEST(test_schedule_sunday_only);
    RUN_TEST(test_schedule_invalid);
    RUN_TEST(test_schedule_empty);
    RUN_TEST(test_schedule_null);
    RUN_TEST(test_all_schedules_all_days);
    RUN_TEST(test_schedule_null_tm_is_not_a_reading_day);
    RUN_TEST(test_matches_reading_day_defaults_a_null_schedule_to_weekdays);
    RUN_TEST(test_matches_reading_day_warns_about_an_unknown_schedule);
    RUN_TEST(test_date_key_is_year_aware);
    RUN_TEST(test_reading_time_utc_to_local_positive_offset);
    RUN_TEST(test_reading_time_utc_to_local_negative_offset);
    RUN_TEST(test_reading_time_local_to_utc_roundtrip);
    RUN_TEST(test_reading_time_local_to_utc_wraps_to_previous_day);
    RUN_TEST(test_get_schedule_reports_the_active_schedule);
    RUN_TEST(test_set_timezone_offset_updates_local_reading_time);
    RUN_TEST(test_reading_time_is_clamped);
    RUN_TEST(test_auto_align_uses_window_midpoint);
    RUN_TEST(test_auto_align_rejects_zero_length_window);
    RUN_TEST(test_schedule_log_lines_reach_the_wifi_serial_monitor_once);

    RUN_TEST(test_meter_clock_behind_shifts_window_later);
    RUN_TEST(test_meter_clock_drift_is_rounded_to_the_nearest_minute);
    RUN_TEST(test_meter_clock_correction_wraps_past_midnight);
    RUN_TEST(test_meter_clock_wrong_date_keeps_the_time_of_day);
    RUN_TEST(test_meter_clock_invalid_meter_clock_falls_back_to_raw_hours);
    RUN_TEST(test_meter_clock_unset_esp_time_falls_back_to_raw_hours);
    RUN_TEST(test_meter_clock_next_occurrence_today_or_tomorrow);
    RUN_TEST(test_meter_clock_next_occurrence_honours_the_timezone);
    RUN_TEST(test_meter_clock_formatting);
    RUN_TEST(test_aligned_read_minute_uses_the_corrected_window);

    RUN_TEST(test_crc_known_data);
    RUN_TEST(test_crc_empty_data);
    RUN_TEST(test_crc_different_data);
    RUN_TEST(test_crc_deterministic);
    RUN_TEST(test_crc_detects_single_bit_flip);
    RUN_TEST(test_crc_is_order_sensitive);
    RUN_TEST(test_meter_summary_ignores_a_null_reading);
    RUN_TEST(test_meter_summary_falls_back_to_the_default_gas_divisor);
    RUN_TEST(test_meter_summary_reports_litres_for_a_water_meter);
    RUN_TEST(test_meter_summary_clamps_an_out_of_range_time_window);
    RUN_TEST(test_water_volume_follows_the_pulse_value);
    RUN_TEST(test_gas_volume_follows_the_pulse_value_unless_a_divisor_is_set);
    RUN_TEST(test_a_configured_gas_divisor_is_flagged_when_the_meter_disagrees);
    RUN_TEST(test_meter_summary_uses_the_pulse_value);
    RUN_TEST(test_echo_debug_is_silent_when_the_caller_disables_it);
    RUN_TEST(test_echo_debug_is_silent_inside_a_quiet_guard);
    RUN_TEST(test_echo_debug_colourises_a_recognised_tag);
    RUN_TEST(test_echo_debug_leaves_an_unrecognised_line_uncoloured);
    RUN_TEST(test_print_time_emits_a_formatted_timestamp);

    RUN_TEST(test_history_count_valid_months);
    RUN_TEST(test_history_is_valid);
    RUN_TEST(test_history_stats_typical);
    RUN_TEST(test_history_stats_empty);
    RUN_TEST(test_history_stats_handles_meter_reset);
    RUN_TEST(test_history_stats_current_below_history);
    RUN_TEST(test_history_json_exact_payload);
    RUN_TEST(test_history_json_single_month);
    RUN_TEST(test_history_json_full_thirteen_months);
    RUN_TEST(test_history_json_empty_history);
    RUN_TEST(test_history_json_rejects_undersized_buffer);
    RUN_TEST(test_history_json_null_buffer);
    RUN_TEST(test_history_month_labels);
    RUN_TEST(test_history_print_to_serial_is_safe);
    RUN_TEST(test_history_json_compact_typical);
    RUN_TEST(test_history_json_compact_empty_is_valid);
    RUN_TEST(test_history_json_compact_full_thirteen_under_255);
    RUN_TEST(test_history_json_compact_single_month);
    RUN_TEST(test_history_json_compact_null_buffer);
    RUN_TEST(test_history_json_compact_rejects_undersized_buffer);
    RUN_TEST(test_history_skips_months_that_were_not_recorded);

    RUN_TEST(test_hex_dump_handles_a_full_radian_frame);
    RUN_TEST(test_hex_dump_handles_an_oversized_buffer);
    RUN_TEST(test_hex_dump_handles_empty_and_null);
    RUN_TEST(test_hex_dump_handles_exact_line_boundaries);
    RUN_TEST(test_binary_dump_handles_a_full_radian_frame);

    RUN_TEST(test_delayed_call_fires_after_the_delay_not_before);
    RUN_TEST(test_delayed_call_across_the_wrap_waits_for_the_delay);
    RUN_TEST(test_delayed_call_due_before_the_wrap_fires_after_a_stall_across_it);
    RUN_TEST(test_delayed_call_can_queue_itself_again);
    RUN_TEST(test_delayed_calls_run_in_queue_order_and_once_each);
    RUN_TEST(test_delayed_calls_report_a_full_queue);

    RUN_TEST(test_read_outcome_send_refused_ends_after_one_attempt);
    RUN_TEST(test_read_outcome_crc_failure_retries_up_to_max_retries);
    RUN_TEST(test_read_outcome_recovery_scan_only_ends_an_enabled_streak_once);
    RUN_TEST(test_read_outcome_recovery_confirmation_is_not_counted_again);
    RUN_TEST(test_read_outcome_start_clears_both_confirmation_flags_together);
    RUN_TEST(test_read_outcome_status_text_for_each_outcome);
    RUN_TEST(test_read_outcome_final_error_keeps_the_most_informative_failure);
    RUN_TEST(test_read_outcome_scheduled_read_due_and_deferrals);
    RUN_TEST(test_read_outcome_cooldown_holds_for_its_length_across_the_wrap);
    RUN_TEST(test_read_outcome_post_scan_read_owed);
    RUN_TEST(test_read_outcome_manual_read_after_a_failed_scheduled_read_is_not_scheduled);
    RUN_TEST(test_read_outcome_read_sequence_start_resets_the_retry_count);
    RUN_TEST(test_read_outcome_read_sequence_start_arms_one_recovery_scan);
    RUN_TEST(test_read_outcome_failed_sequence_enters_cooldown);
    RUN_TEST(test_read_outcome_success_resets_the_sequence);
    RUN_TEST(test_read_outcome_scheduled_read_clears_an_expired_cooldown);
    RUN_TEST(test_read_outcome_confirmation_read_after_a_recovery_scan);
    RUN_TEST(test_read_outcome_confirmation_read_after_a_manual_scan);
    RUN_TEST(test_read_outcome_manual_scan_after_a_failed_scheduled_read_is_not_scheduled);
    RUN_TEST(test_read_outcome_stale_pending_date_key_is_dropped);
    RUN_TEST(test_read_outcome_busy_commands_are_refused_with_a_reason);
    RUN_TEST(test_read_outcome_reconnect_states);

    RUN_TEST(test_ha_discovery_sensor_gets_default_entity_id_with_its_domain);
    RUN_TEST(test_ha_discovery_compact_button_gets_default_entity_id_with_its_domain);
    RUN_TEST(test_ha_discovery_unprefixed_binary_sensor_keeps_the_bare_id);
    RUN_TEST(test_ha_discovery_payload_without_unique_id_is_unchanged);

    return UNITY_END();
}
