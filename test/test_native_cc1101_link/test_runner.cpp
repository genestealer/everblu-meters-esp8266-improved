/**
 * @file test_runner.cpp
 * @brief Unity entry point for the CC1101 SPI link host suite
 */

#include <unity.h>

#include "native_cc1101_device.h"
#include "core/cc1101.h"

void test_cc1101_init_succeeds_on_a_healthy_bus(void);
void test_cc1101_init_rejects_miso_stuck_at_0x0f(void);
void test_cc1101_init_rejects_miso_stuck_at_any_constant(void);
void test_cc1101_init_rejects_a_stuck_value_that_looks_like_a_real_version(void);
void test_cc1101_init_rejects_an_absent_radio(void);
void test_cc1101_init_accepts_an_unknown_silicon_revision(void);
void test_cc1101_init_tolerates_an_unstable_bus(void);
void test_cc1101_init_probes_both_bit_polarities(void);
void test_cc1101_init_re_runs_the_self_test_on_every_call(void);
void test_probe_reports_the_radio_identity_on_a_healthy_bus(void);
void test_probe_rejects_a_stuck_bus_and_reports_what_it_saw(void);
void test_probe_accepts_null_outputs(void);
void test_diagnostics_capture_the_configured_radio_state(void);
void test_diagnostics_flag_an_untrustworthy_bus(void);
void test_diagnostics_tolerate_a_null_destination(void);
void test_diagnostics_leave_the_sync_word_intact(void);
void test_marcstate_names_cover_the_states_that_get_reported(void);
void test_marcstate_names_cover_every_datasheet_state(void);
void test_marcstate_name_masks_off_the_unused_upper_bits(void);
void test_freq_registers_decode_to_the_tuned_carrier(void);
void test_diagnostics_report_where_the_radio_is_actually_tuned(void);
void test_gdo0_self_test_is_reported_as_not_run_before_the_first_init(void);
void test_gdo0_self_test_passes_when_the_line_is_wired(void);
void test_gdo0_self_test_detects_a_pin_pointed_at_nothing(void);
void test_gdo0_verdict_clears_once_the_line_is_fixed(void);
void test_diagnostics_park_the_radio_and_put_it_back_in_rx(void);
void test_diagnostics_leave_an_idle_radio_idle(void);
void test_report_states_the_configuration_it_was_given(void);
void test_report_distinguishes_a_gas_meter_and_an_uninitialised_reader(void);
void test_report_handles_a_missing_last_scan_in_a_supplied_context(void);
void test_report_falls_back_to_the_pins_the_driver_is_using(void);
void test_report_works_without_any_context(void);
void test_cc1101_cs_overrides_the_esp32_chip_select(void);
void test_report_says_the_register_values_are_meaningless_on_a_stuck_bus(void);
void test_report_calls_out_a_gdo0_line_that_is_not_wired(void);
void test_report_is_truncated_rather_than_overrunning_its_buffer(void);
void test_rssi_convert2dbm_matches_the_datasheet(void);
void test_rssi_convert2dbm_does_not_wrap_below_int8_min(void);

// test_cc1101_read.cpp
void test_read_decodes_a_captured_reply_into_a_reading(void);
void test_read_reports_the_link_quality_it_measured(void);
void test_read_transmits_the_wake_up_burst_then_the_interrogation(void);
void test_wake_up_block_counts_match_each_duration(void);
void test_tx_loop_limit_outlasts_a_three_second_wake_up(void);
void test_read_sends_the_default_wake_up_and_request_unchanged(void);
void test_read_sends_a_three_second_wake_up_with_two_stop_bits(void);
void test_read_sends_a_two_and_a_half_second_wake_up(void);
void test_unsupported_tx_options_are_refused(void);
void test_read_reports_no_reply_when_the_meter_stays_silent(void);
void test_read_reports_a_corrupted_frame_rather_than_a_reading(void);
void test_read_blames_near_field_saturation_when_the_signal_is_too_strong(void);
void test_read_gives_up_when_the_reply_stops_part_way_through(void);
void test_read_times_out_when_the_frame_start_never_arrives(void);
void test_get_meter_data_resolves_the_configured_meter_code(void);
void test_every_recorded_capture_replays_through_the_radio(void);
void test_read_keeps_the_frequency_estimate_from_frame_sync(void);
void test_read_never_transmits_a_request_the_allow_list_refuses(void);
void test_read_rejects_a_reply_from_another_meter(void);
void test_parse_meter_report_reads_battery_0xff_as_past_its_life(void);
void test_parse_meter_report_keeps_an_index_of_zero(void);
void test_parse_meter_report_passes_on_the_pulse_value(void);
void test_parse_meter_report_drops_an_unset_meter_clock(void);
void test_parse_meter_report_handles_short_frames(void);
void test_parse_meter_report_drops_a_history_that_goes_down(void);
void test_parse_meter_report_rejects_a_reading_far_above_its_history(void);
void test_parse_meter_report_keeps_a_history_with_unrecorded_months(void);
void test_parse_meter_report_judges_a_spike_on_recorded_months_only(void);
void test_parse_meter_report_checks_history_against_an_index_of_zero(void);
void test_parse_meter_report_compares_the_newest_recorded_month(void);
void test_parse_meter_report_passes_on_the_reply_status(void);
void test_parse_meter_report_flags_a_battery_past_its_life(void);
void test_parse_meter_report_without_the_tail(void);
void test_parse_meter_report_meter_type_is_empty_for_an_unprintable_id(void);
void test_receive_recovers_a_radio_that_ignores_the_first_rx_strobe(void);
void test_receive_gives_up_on_a_radio_that_never_enters_rx(void);
void test_read_captures_a_full_reply_as_before(void);
void test_read_stops_a_short_reply_at_its_length_byte(void);
void test_read_parses_only_up_to_the_length_byte(void);
void test_read_keeps_the_full_capture_for_a_length_byte_below_an_acknowledgement(void);
void test_read_reports_a_one_byte_reply_as_no_reading(void);
void test_read_takes_the_acknowledgement_then_the_data_frame(void);
void test_read_listens_again_after_an_acknowledgement_in_the_data_window(void);
void test_read_does_not_listen_again_for_a_damaged_acknowledgement(void);
void test_read_does_not_listen_again_for_another_meters_acknowledgement(void);
void test_read_listens_again_only_once(void);
void test_read_follows_the_length_byte_when_the_reply_arrives_a_few_bytes_at_a_time(void);
void test_read_keeps_looking_for_a_length_byte_behind_samples_that_do_not_decode(void);
void test_read_keeps_the_full_capture_when_no_length_byte_decodes_in_64_bytes(void);
void test_read_reports_a_capture_that_decodes_to_nothing_as_corrupted(void);
void test_read_keeps_the_full_capture_for_a_length_byte_above_the_longest_reply(void);
void test_read_keeps_the_raw_bytes_already_read_when_the_length_byte_comes_late(void);
void test_read_rejects_a_one_byte_reply_from_another_meter(void);
void test_read_sends_no_request_when_the_transmit_fifo_stops_draining(void);
void test_read_request_sends_each_request_whole(void);
void test_read_request_stops_when_the_fifo_runs_dry_between_the_parts(void);
void test_read_request_gives_up_on_the_rest_when_the_fifo_stops_draining(void);
void test_read_request_takes_a_139_byte_reply(void);
void test_read_request_takes_the_pr165_synthetic_frames(void);
void test_read_request_captures_a_block_reply_to_its_length(void);
void test_read_request_reports_the_meters_error_code(void);
void test_read_request_rejects_a_reply_from_another_meter(void);
void test_read_request_rejects_an_acknowledgement_or_a_frame_too_long_for_the_buffer(void);
void test_read_request_of_an_unknown_kind_sends_nothing(void);
void test_read_request_reports_the_link_quality(void);
void test_extra_read_wake_profile_keeps_meter_hours_and_weekdays(void);
void test_extra_read_wake_profile_rejects_unknown_hours(void);
void test_extra_read_wake_profile_rejects_opening_after_closing(void);
void test_extra_read_labels_name_every_kind(void);
void test_extra_read_wake_profile_can_report_no_listening_days(void);
void test_extra_read_preserves_the_raw_flow_uint32(void);
void test_extra_read_rejects_another_blocks_layout(void);
void test_extra_read_reports_short_status_codes_without_returning_data(void);
void test_extra_read_keeps_short_refusal_distinct_from_unknown_data_status(void);
void test_extra_read_full_fdr_joins_both_frames_in_storage_order(void);
void test_extra_read_full_fdr_does_not_send_frame8_after_refusal(void);
void test_extra_read_full_fdr_formats_nothing_when_the_meter_is_silent(void);
void test_extra_read_full_fdr_does_not_replace_an_archive_with_one_part(void);
void test_extra_read_frame1_is_one_attempt_without_a_0x40_read(void);
void test_extra_read_frame1_has_no_fallback_when_the_meter_is_silent(void);
void test_extra_read_rejects_unknown_kind_without_transmitting(void);

void setUp(void)
{
    nativePinReset();
    nativeCC1101Install();
    // The transmit options are process-wide driver state; put back the defaults.
    cc1101_set_wakeup_duration_ms(2000);
    cc1101_set_tx_stop_bits(3);
}

void tearDown(void)
{
    // A test that captured the log and then failed an assertion never got to detach it.
    NativeSerial::capture() = nullptr;
}

int main(int, char **)
{
    UNITY_BEGIN();

    // MUST STAY FIRST: the GDO0 self-test verdict is process-wide state, so this is the
    // only point at which "no init has run yet" can still be observed.
    RUN_TEST(test_gdo0_self_test_is_reported_as_not_run_before_the_first_init);
    RUN_TEST(test_cc1101_init_succeeds_on_a_healthy_bus);
    RUN_TEST(test_cc1101_init_rejects_miso_stuck_at_0x0f);
    RUN_TEST(test_cc1101_init_rejects_miso_stuck_at_any_constant);
    RUN_TEST(test_cc1101_init_rejects_a_stuck_value_that_looks_like_a_real_version);
    RUN_TEST(test_cc1101_init_rejects_an_absent_radio);
    RUN_TEST(test_cc1101_init_accepts_an_unknown_silicon_revision);
    RUN_TEST(test_cc1101_init_tolerates_an_unstable_bus);
    RUN_TEST(test_cc1101_init_probes_both_bit_polarities);
    RUN_TEST(test_cc1101_init_re_runs_the_self_test_on_every_call);
    RUN_TEST(test_probe_reports_the_radio_identity_on_a_healthy_bus);
    RUN_TEST(test_probe_rejects_a_stuck_bus_and_reports_what_it_saw);
    RUN_TEST(test_probe_accepts_null_outputs);
    RUN_TEST(test_diagnostics_capture_the_configured_radio_state);
    RUN_TEST(test_diagnostics_flag_an_untrustworthy_bus);
    RUN_TEST(test_diagnostics_tolerate_a_null_destination);
    RUN_TEST(test_diagnostics_leave_the_sync_word_intact);
    RUN_TEST(test_marcstate_names_cover_the_states_that_get_reported);
    RUN_TEST(test_marcstate_names_cover_every_datasheet_state);
    RUN_TEST(test_marcstate_name_masks_off_the_unused_upper_bits);
    RUN_TEST(test_freq_registers_decode_to_the_tuned_carrier);
    RUN_TEST(test_diagnostics_report_where_the_radio_is_actually_tuned);
    RUN_TEST(test_gdo0_self_test_passes_when_the_line_is_wired);
    RUN_TEST(test_gdo0_self_test_detects_a_pin_pointed_at_nothing);
    RUN_TEST(test_gdo0_verdict_clears_once_the_line_is_fixed);
    RUN_TEST(test_diagnostics_park_the_radio_and_put_it_back_in_rx);
    RUN_TEST(test_diagnostics_leave_an_idle_radio_idle);
    RUN_TEST(test_report_states_the_configuration_it_was_given);
    RUN_TEST(test_report_distinguishes_a_gas_meter_and_an_uninitialised_reader);
    RUN_TEST(test_report_handles_a_missing_last_scan_in_a_supplied_context);
    RUN_TEST(test_report_falls_back_to_the_pins_the_driver_is_using);
    RUN_TEST(test_report_works_without_any_context);
    RUN_TEST(test_cc1101_cs_overrides_the_esp32_chip_select);
    RUN_TEST(test_report_says_the_register_values_are_meaningless_on_a_stuck_bus);
    RUN_TEST(test_report_calls_out_a_gdo0_line_that_is_not_wired);
    RUN_TEST(test_report_is_truncated_rather_than_overrunning_its_buffer);
    RUN_TEST(test_rssi_convert2dbm_matches_the_datasheet);
    RUN_TEST(test_rssi_convert2dbm_does_not_wrap_below_int8_min);

    RUN_TEST(test_read_decodes_a_captured_reply_into_a_reading);
    RUN_TEST(test_read_reports_the_link_quality_it_measured);
    RUN_TEST(test_read_transmits_the_wake_up_burst_then_the_interrogation);
    RUN_TEST(test_wake_up_block_counts_match_each_duration);
    RUN_TEST(test_tx_loop_limit_outlasts_a_three_second_wake_up);
    RUN_TEST(test_read_sends_the_default_wake_up_and_request_unchanged);
    RUN_TEST(test_read_sends_a_three_second_wake_up_with_two_stop_bits);
    RUN_TEST(test_read_sends_a_two_and_a_half_second_wake_up);
    RUN_TEST(test_unsupported_tx_options_are_refused);
    RUN_TEST(test_read_reports_no_reply_when_the_meter_stays_silent);
    RUN_TEST(test_read_reports_a_corrupted_frame_rather_than_a_reading);
    RUN_TEST(test_read_blames_near_field_saturation_when_the_signal_is_too_strong);
    RUN_TEST(test_read_gives_up_when_the_reply_stops_part_way_through);
    RUN_TEST(test_read_times_out_when_the_frame_start_never_arrives);
    RUN_TEST(test_get_meter_data_resolves_the_configured_meter_code);
    RUN_TEST(test_every_recorded_capture_replays_through_the_radio);
    RUN_TEST(test_read_keeps_the_frequency_estimate_from_frame_sync);
    RUN_TEST(test_read_never_transmits_a_request_the_allow_list_refuses);
    RUN_TEST(test_read_rejects_a_reply_from_another_meter);
    RUN_TEST(test_parse_meter_report_reads_battery_0xff_as_past_its_life);
    RUN_TEST(test_parse_meter_report_keeps_an_index_of_zero);
    RUN_TEST(test_parse_meter_report_passes_on_the_pulse_value);
    RUN_TEST(test_parse_meter_report_drops_an_unset_meter_clock);
    RUN_TEST(test_parse_meter_report_handles_short_frames);
    RUN_TEST(test_parse_meter_report_drops_a_history_that_goes_down);
    RUN_TEST(test_parse_meter_report_rejects_a_reading_far_above_its_history);
    RUN_TEST(test_parse_meter_report_keeps_a_history_with_unrecorded_months);
    RUN_TEST(test_parse_meter_report_judges_a_spike_on_recorded_months_only);
    RUN_TEST(test_parse_meter_report_checks_history_against_an_index_of_zero);
    RUN_TEST(test_parse_meter_report_compares_the_newest_recorded_month);
    RUN_TEST(test_parse_meter_report_passes_on_the_reply_status);
    RUN_TEST(test_parse_meter_report_flags_a_battery_past_its_life);
    RUN_TEST(test_parse_meter_report_without_the_tail);
    RUN_TEST(test_parse_meter_report_meter_type_is_empty_for_an_unprintable_id);
    RUN_TEST(test_receive_recovers_a_radio_that_ignores_the_first_rx_strobe);
    RUN_TEST(test_receive_gives_up_on_a_radio_that_never_enters_rx);
    RUN_TEST(test_read_captures_a_full_reply_as_before);
    RUN_TEST(test_read_stops_a_short_reply_at_its_length_byte);
    RUN_TEST(test_read_parses_only_up_to_the_length_byte);
    RUN_TEST(test_read_keeps_the_full_capture_for_a_length_byte_below_an_acknowledgement);
    RUN_TEST(test_read_reports_a_one_byte_reply_as_no_reading);
    RUN_TEST(test_read_takes_the_acknowledgement_then_the_data_frame);
    RUN_TEST(test_read_listens_again_after_an_acknowledgement_in_the_data_window);
    RUN_TEST(test_read_does_not_listen_again_for_a_damaged_acknowledgement);
    RUN_TEST(test_read_does_not_listen_again_for_another_meters_acknowledgement);
    RUN_TEST(test_read_listens_again_only_once);
    RUN_TEST(test_read_follows_the_length_byte_when_the_reply_arrives_a_few_bytes_at_a_time);
    RUN_TEST(test_read_keeps_looking_for_a_length_byte_behind_samples_that_do_not_decode);
    RUN_TEST(test_read_keeps_the_full_capture_when_no_length_byte_decodes_in_64_bytes);
    RUN_TEST(test_read_reports_a_capture_that_decodes_to_nothing_as_corrupted);
    RUN_TEST(test_read_keeps_the_full_capture_for_a_length_byte_above_the_longest_reply);
    RUN_TEST(test_read_keeps_the_raw_bytes_already_read_when_the_length_byte_comes_late);
    RUN_TEST(test_read_rejects_a_one_byte_reply_from_another_meter);
    RUN_TEST(test_read_sends_no_request_when_the_transmit_fifo_stops_draining);
    RUN_TEST(test_read_request_sends_each_request_whole);
    RUN_TEST(test_read_request_stops_when_the_fifo_runs_dry_between_the_parts);
    RUN_TEST(test_read_request_gives_up_on_the_rest_when_the_fifo_stops_draining);
    RUN_TEST(test_read_request_takes_a_139_byte_reply);
    RUN_TEST(test_read_request_takes_the_pr165_synthetic_frames);
    RUN_TEST(test_read_request_captures_a_block_reply_to_its_length);
    RUN_TEST(test_read_request_reports_the_meters_error_code);
    RUN_TEST(test_read_request_rejects_a_reply_from_another_meter);
    RUN_TEST(test_read_request_rejects_an_acknowledgement_or_a_frame_too_long_for_the_buffer);
    RUN_TEST(test_read_request_of_an_unknown_kind_sends_nothing);
    RUN_TEST(test_read_request_reports_the_link_quality);
    RUN_TEST(test_extra_read_wake_profile_keeps_meter_hours_and_weekdays);
    RUN_TEST(test_extra_read_wake_profile_rejects_unknown_hours);
    RUN_TEST(test_extra_read_wake_profile_rejects_opening_after_closing);
    RUN_TEST(test_extra_read_labels_name_every_kind);
    RUN_TEST(test_extra_read_wake_profile_can_report_no_listening_days);
    RUN_TEST(test_extra_read_preserves_the_raw_flow_uint32);
    RUN_TEST(test_extra_read_rejects_another_blocks_layout);
    RUN_TEST(test_extra_read_reports_short_status_codes_without_returning_data);
    RUN_TEST(test_extra_read_keeps_short_refusal_distinct_from_unknown_data_status);
    RUN_TEST(test_extra_read_full_fdr_joins_both_frames_in_storage_order);
    RUN_TEST(test_extra_read_full_fdr_does_not_send_frame8_after_refusal);
    RUN_TEST(test_extra_read_full_fdr_formats_nothing_when_the_meter_is_silent);
    RUN_TEST(test_extra_read_full_fdr_does_not_replace_an_archive_with_one_part);
    RUN_TEST(test_extra_read_frame1_is_one_attempt_without_a_0x40_read);
    RUN_TEST(test_extra_read_frame1_has_no_fallback_when_the_meter_is_silent);
    RUN_TEST(test_extra_read_rejects_unknown_kind_without_transmitting);

    return UNITY_END();
}
