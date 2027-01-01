/**
 * @file everblu_meter.h
 * @brief ESPHome component for EverBlu Cyble Enhanced meters
 *
 * Main component that integrates the meter reading logic with ESPHome.
 * Uses the adapter pattern to connect ESPHome sensors with the core
 * meter reading functionality.
 */

#pragma once

#include <string>
#include <utility>
#include <vector>

// Editor note: VS Code/IntelliSense may display include errors such as
// "cannot open source file \"esphome/core/component.h\"". These headers are
// provided by the ESPHome/PlatformIO build environment, and paths are resolved
// during compilation. It is safe to ignore such squiggles in the editor for
// esphome/* includes when working within ESPHome.

#include "esphome/core/component.h"
#include "esphome/core/gpio.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/components/button/button.h"
#include "esphome/components/spi/spi.h"

#ifdef USE_API
#include "esphome/components/api/api_server.h"
#endif
#ifdef USE_NETWORK
#include "esphome/components/network/util.h"
#endif

// Include core meter reading components
// These are in src/ subdirectory within the component
#include "services/meter_reader.h"
#include "adapters/implementations/esphome_config_provider.h"
#include "adapters/implementations/esphome_time_provider.h"
#include "adapters/implementations/esphome_data_publisher.h"

#ifdef USE_EVERBLU_EXTRA_READS
#include "services/meter_extra_reads.h"
#endif

namespace esphome {
namespace everblu_meter {

class EverbluMeterComponent;

class EverbluMeterTriggerButton final : public button::Button {
 public:
  void set_parent(EverbluMeterComponent *parent) { this->parent_ = parent; }
  void set_deep_scan(bool is_deep_scan) { this->is_deep_scan_ = is_deep_scan; }
  void set_scan(bool is_scan) { this->is_scan_ = is_scan; }
  void set_reset_frequency(bool is_reset) { this->is_reset_frequency_ = is_reset; }
  void set_stop(bool is_stop) { this->is_stop_ = is_stop; }
  void set_diagnostic(bool is_diagnostic) { this->is_diagnostic_ = is_diagnostic; }

 protected:
  void press_action() override;

 private:
  EverbluMeterComponent *parent_{nullptr};
  bool is_deep_scan_{false};
  bool is_scan_{false};
  bool is_reset_frequency_{false};
  bool is_stop_{false};
  bool is_diagnostic_{false};
};

#ifdef USE_EVERBLU_EXTRA_READS
class EverbluMeterExtraReadButton final : public button::Button {
 public:
  void set_parent(EverbluMeterComponent *parent) { this->parent_ = parent; }
  void set_kind(MeterExtraReads::Kind kind) { this->kind_ = kind; }

 protected:
  void press_action() override;

 private:
  EverbluMeterComponent *parent_{nullptr};
  MeterExtraReads::Kind kind_{MeterExtraReads::Kind::Count};
};
#endif

class EverbluMeterComponent final : public PollingComponent,
                                    public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST, spi::CLOCK_POLARITY_LOW,
                                                          spi::CLOCK_PHASE_LEADING, spi::DATA_RATE_1MHZ> {
 public:
  EverbluMeterComponent() = default;

  // Destructor to clean up dynamically allocated adapters
  ~EverbluMeterComponent() {
    delete this->config_provider_;
    delete this->time_provider_;
    delete this->data_publisher_;
    delete this->meter_reader_;
  }

  // Component lifecycle
  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return esphome::setup_priority::DATA; }

  // Configuration setters (called from Python code generation)
  void set_meter_year(uint8_t year) { this->meter_year_ = year; }
  void set_meter_serial(uint32_t serial) { this->meter_serial_ = serial; }
  void set_meter_code(const std::string &code) { this->meter_code_ = code; }
  void set_meter_type(bool is_gas) { this->is_gas_ = is_gas; }
  void set_gas_volume_divisor(int divisor) { this->gas_volume_divisor_ = divisor; }
  void set_frequency(float freq) { this->frequency_ = freq; }
  void set_auto_scan(bool enabled) { this->auto_scan_ = enabled; }
  void set_auto_scan_on_failure(bool enabled) { this->auto_scan_on_failure_ = enabled; }
  void set_reading_schedule(const std::string &schedule) { this->reading_schedule_ = schedule; }
  void set_read_hour(int hour) { this->read_hour_ = hour; }
  void set_read_minute(int minute) { this->read_minute_ = minute; }
  void set_timezone_offset(int offset) { this->timezone_offset_ = offset; }
  void set_auto_align_time(bool enabled) { this->auto_align_time_ = enabled; }
  void set_auto_align_midpoint(bool enabled) { this->auto_align_midpoint_ = enabled; }
  void set_disable_scheduled_readings(bool disabled) { this->disable_scheduled_readings_ = disabled; }
  void set_max_retries(int retries) { this->max_retries_ = retries; }
  void set_retry_cooldown(unsigned long ms) { this->retry_cooldown_ms_ = ms; }
  void set_time_component(time::RealTimeClock *time) { this->time_component_ = time; }
  void set_initial_read_on_boot(bool v) { this->initial_read_on_boot_ = v; }
  void set_adaptive_threshold(int threshold) { this->adaptive_threshold_ = threshold; }
  void set_gdo0_pin(InternalGPIOPin *pin) { this->gdo0_pin_ = pin; }
  void set_gdo2_pin(InternalGPIOPin *pin) { this->gdo2_pin_ = pin; }
  void set_rx_attenuation(int db) { this->rx_attenuation_db_ = db; }
  void set_wakeup_duration(uint16_t ms) { this->wakeup_duration_ms_ = ms; }
  void set_tx_stop_bits(uint8_t stop_bits) { this->tx_stop_bits_ = stop_bits; }

  // Sensor setters
  void set_volume_sensor(sensor::Sensor *sensor) { this->volume_sensor_ = sensor; }
  void set_battery_sensor(sensor::Sensor *sensor) { this->battery_sensor_ = sensor; }
  void set_counter_sensor(sensor::Sensor *sensor) { this->counter_sensor_ = sensor; }
  void set_rssi_sensor(sensor::Sensor *sensor) { this->rssi_sensor_ = sensor; }
  void set_rssi_percentage_sensor(sensor::Sensor *sensor) { this->rssi_percentage_sensor_ = sensor; }
  void set_lqi_sensor(sensor::Sensor *sensor) { this->lqi_sensor_ = sensor; }
  void set_lqi_percentage_sensor(sensor::Sensor *sensor) { this->lqi_percentage_sensor_ = sensor; }
  void set_time_start_sensor(text_sensor::TextSensor *sensor) { this->time_start_sensor_ = sensor; }
  void set_time_end_sensor(text_sensor::TextSensor *sensor) { this->time_end_sensor_ = sensor; }
  void set_total_attempts_sensor(sensor::Sensor *sensor) { this->total_attempts_sensor_ = sensor; }
  void set_successful_reads_sensor(sensor::Sensor *sensor) { this->successful_reads_sensor_ = sensor; }
  void set_failed_reads_sensor(sensor::Sensor *sensor) { this->failed_reads_sensor_ = sensor; }
  void set_gdo2_timeouts_sensor(sensor::Sensor *sensor) { this->gdo2_timeouts_sensor_ = sensor; }
  void set_frequency_offset_sensor(sensor::Sensor *sensor) { this->frequency_offset_sensor_ = sensor; }
  void set_tuned_frequency_sensor(sensor::Sensor *sensor) { this->tuned_frequency_sensor_ = sensor; }
  void set_frequency_estimate_sensor(sensor::Sensor *sensor) { this->frequency_estimate_sensor_ = sensor; }

  void set_status_sensor(text_sensor::TextSensor *sensor) { this->status_sensor_ = sensor; }
  void set_error_sensor(text_sensor::TextSensor *sensor) { this->error_sensor_ = sensor; }
  void set_radio_state_sensor(text_sensor::TextSensor *sensor) { this->radio_state_sensor_ = sensor; }
  void set_timestamp_sensor(text_sensor::TextSensor *sensor) { this->timestamp_sensor_ = sensor; }
  void set_history_sensor(text_sensor::TextSensor *sensor) { this->history_sensor_ = sensor; }
  void set_version_sensor(text_sensor::TextSensor *sensor) { this->version_sensor_ = sensor; }
  void set_meter_serial_sensor(text_sensor::TextSensor *sensor) { this->meter_serial_sensor_ = sensor; }
  void set_meter_year_sensor(text_sensor::TextSensor *sensor) { this->meter_year_sensor_ = sensor; }
  void set_meter_clock_sensor(text_sensor::TextSensor *sensor) { this->meter_clock_sensor_ = sensor; }
  void set_meter_model_sensor(text_sensor::TextSensor *sensor) { this->meter_model_sensor_ = sensor; }
  void set_wake_time_local_sensor(text_sensor::TextSensor *sensor) { this->wake_time_local_sensor_ = sensor; }
  void set_sleep_time_local_sensor(text_sensor::TextSensor *sensor) { this->sleep_time_local_sensor_ = sensor; }
  void set_next_wake_time_sensor(text_sensor::TextSensor *sensor) { this->next_wake_time_sensor_ = sensor; }
  void set_next_sleep_time_sensor(text_sensor::TextSensor *sensor) { this->next_sleep_time_sensor_ = sensor; }
  void set_meter_clock_offset_sensor(sensor::Sensor *sensor) { this->meter_clock_offset_sensor_ = sensor; }
  void set_reading_schedule_sensor(text_sensor::TextSensor *sensor) { this->reading_schedule_sensor_ = sensor; }
  void set_reading_time_utc_sensor(text_sensor::TextSensor *sensor) { this->reading_time_utc_sensor_ = sensor; }
#ifdef USE_EVERBLU_REPLY_SENSORS
  void set_pulse_value_sensor(sensor::Sensor *sensor) { this->pulse_value_sensor_ = sensor; }
  void set_leak_threshold_sensor(sensor::Sensor *sensor) { this->leak_threshold_sensor_ = sensor; }
  void set_leak_days_sensor(sensor::Sensor *sensor) { this->leak_days_sensor_ = sensor; }
  void set_backflow_volume_sensor(sensor::Sensor *sensor) { this->backflow_volume_sensor_ = sensor; }
  void set_battery_past_life_sensor(binary_sensor::BinarySensor *sensor) { this->battery_past_life_sensor_ = sensor; }
  // bit: the bit of the meter's diagnostic word the sensor shows (RadianDiagnosticFlag)
  void add_diagnostic_flag_sensor(uint8_t bit, binary_sensor::BinarySensor *sensor) {
    this->diagnostic_flag_sensors_.push_back({bit, sensor});
  }
#endif

  void set_active_reading_sensor(binary_sensor::BinarySensor *sensor) { this->active_reading_sensor_ = sensor; }
  void set_radio_connected_sensor(binary_sensor::BinarySensor *sensor) { this->radio_connected_sensor_ = sensor; }

  // External actions. Those that use the radio run on the next loop pass (see
  // everblu_meter.cpp); Stop Reading runs at once.
  void request_manual_read();
  void request_deep_scan();
  void request_scan();
  void request_reset_frequency();
  void request_stop_reading();
  void request_diagnostic_report();

#ifdef USE_EVERBLU_EXTRA_READS
  void set_extra_read_sensor(MeterExtraReads::Kind kind, text_sensor::TextSensor *sensor) {
    this->extra_read_sensors_[static_cast<size_t>(kind)] = sensor;
  }
  void set_fdr_archive_metadata_sensor(text_sensor::TextSensor *sensor) { this->fdr_archive_metadata_sensor_ = sensor; }
  void set_extra_read_status_sensor(text_sensor::TextSensor *sensor) { this->extra_read_status_sensor_ = sensor; }
  void request_extra_read(MeterExtraReads::Kind kind);
#endif

 protected:
  // Configuration
  std::string meter_code_{};
  uint8_t meter_year_{0};
  uint32_t meter_serial_{0};
  bool is_gas_{false};
  int gas_volume_divisor_{0};  // 0: not set in YAML, use the meter's pulse value
  float frequency_{433.82f};
  bool auto_scan_{true};
  bool auto_scan_on_failure_{true};
  std::string reading_schedule_{"Monday-Friday"};
  int read_hour_{10};
  int read_minute_{0};
  int timezone_offset_{0};
  bool auto_align_time_{true};
  bool auto_align_midpoint_{true};
  bool disable_scheduled_readings_{false};
  int max_retries_{5};
  unsigned long retry_cooldown_ms_{3600000};
  int adaptive_threshold_{1};
  int rx_attenuation_db_{0};
  uint16_t wakeup_duration_ms_{2000};
  uint8_t tx_stop_bits_{3};

  // Internal state tracking
  void publish_boot_states();
  void republish_initial_states();
  void apply_radio_context();
  void initialize_meter_reader_();
  bool gdo0_error_logged_{false};  // One-shot flag to prevent log flooding

  // Bodies of the radio requests above, run from defer() on the next loop pass.
  void run_manual_read_();
  void run_deep_scan_();
  void run_scan_();
  void run_reset_frequency_();
  void run_diagnostic_report_();

#ifdef USE_EVERBLU_EXTRA_READS
  void perform_extra_read_(MeterExtraReads::Kind kind);
  void publish_extra_read_status_(MeterExtraReads::Kind kind, const char *detail, bool success);
  text_sensor::TextSensor *extra_read_sensors_[static_cast<size_t>(MeterExtraReads::Kind::Count)]{};
  text_sensor::TextSensor *fdr_archive_metadata_sensor_{nullptr};
  text_sensor::TextSensor *extra_read_status_sensor_{nullptr};
#endif

  // Boot-time SPI link probe result, captured in setup() and reported by dump_config()
  // so a dead or mis-wired bus is visible in the config block every user copies, without
  // waiting for a Home Assistant connection or a button press.
  bool spi_probe_ran_{false};
  bool spi_link_ok_{false};
  uint8_t spi_partnum_{0};
  uint8_t spi_version_{0};

  // GDO0 pin (required) and GDO2 pin (optional TX FIFO threshold)
  InternalGPIOPin *gdo0_pin_{nullptr};
  InternalGPIOPin *gdo2_pin_{nullptr};

  // ESPHome components
  time::RealTimeClock *time_component_{nullptr};

  // Sensors
  sensor::Sensor *volume_sensor_{nullptr};
  sensor::Sensor *battery_sensor_{nullptr};
  sensor::Sensor *counter_sensor_{nullptr};
  sensor::Sensor *rssi_sensor_{nullptr};
  sensor::Sensor *rssi_percentage_sensor_{nullptr};
  sensor::Sensor *lqi_sensor_{nullptr};
  sensor::Sensor *lqi_percentage_sensor_{nullptr};
  text_sensor::TextSensor *time_start_sensor_{nullptr};
  text_sensor::TextSensor *time_end_sensor_{nullptr};
  sensor::Sensor *total_attempts_sensor_{nullptr};
  sensor::Sensor *successful_reads_sensor_{nullptr};
  sensor::Sensor *failed_reads_sensor_{nullptr};
  sensor::Sensor *gdo2_timeouts_sensor_{nullptr};
  uint32_t last_gdo2_timeouts_published_{0xFFFFFFFFu};  // sentinel: force first publish
  sensor::Sensor *frequency_offset_sensor_{nullptr};
  sensor::Sensor *tuned_frequency_sensor_{nullptr};
  sensor::Sensor *frequency_estimate_sensor_{nullptr};

  text_sensor::TextSensor *status_sensor_{nullptr};
  text_sensor::TextSensor *error_sensor_{nullptr};
  text_sensor::TextSensor *radio_state_sensor_{nullptr};
  text_sensor::TextSensor *timestamp_sensor_{nullptr};
  text_sensor::TextSensor *history_sensor_{nullptr};
  text_sensor::TextSensor *version_sensor_{nullptr};
  text_sensor::TextSensor *meter_serial_sensor_{nullptr};
  text_sensor::TextSensor *meter_year_sensor_{nullptr};
  text_sensor::TextSensor *meter_clock_sensor_{nullptr};
  text_sensor::TextSensor *meter_model_sensor_{nullptr};
  text_sensor::TextSensor *wake_time_local_sensor_{nullptr};
  text_sensor::TextSensor *sleep_time_local_sensor_{nullptr};
  text_sensor::TextSensor *next_wake_time_sensor_{nullptr};
  text_sensor::TextSensor *next_sleep_time_sensor_{nullptr};
  sensor::Sensor *meter_clock_offset_sensor_{nullptr};
  text_sensor::TextSensor *reading_schedule_sensor_{nullptr};
  text_sensor::TextSensor *reading_time_utc_sensor_{nullptr};
#ifdef USE_EVERBLU_REPLY_SENSORS
  sensor::Sensor *pulse_value_sensor_{nullptr};
  sensor::Sensor *leak_threshold_sensor_{nullptr};
  sensor::Sensor *leak_days_sensor_{nullptr};
  sensor::Sensor *backflow_volume_sensor_{nullptr};
  binary_sensor::BinarySensor *battery_past_life_sensor_{nullptr};
  std::vector<std::pair<uint8_t, binary_sensor::BinarySensor *>> diagnostic_flag_sensors_;
#endif

  binary_sensor::BinarySensor *active_reading_sensor_{nullptr};
  binary_sensor::BinarySensor *radio_connected_sensor_{nullptr};

  // Core meter reading components (adapters + orchestrator)
  ESPHomeConfigProvider *config_provider_{nullptr};
  ESPHomeTimeProvider *time_provider_{nullptr};
  ESPHomeDataPublisher *data_publisher_{nullptr};
  MeterReader *meter_reader_{nullptr};
  bool initial_read_triggered_{false};
  bool initial_read_on_boot_{false};
  bool meter_initialized_{false};
  bool last_api_client_count_{false};
  uint32_t wifi_ready_at_{0};
};

}  // namespace everblu_meter
}  // namespace esphome
