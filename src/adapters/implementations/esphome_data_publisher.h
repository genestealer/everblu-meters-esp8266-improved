/**
 * @file esphome_data_publisher.h
 * @brief Data publisher using ESPHome sensor components
 *
 * Publishes meter data directly to ESPHome sensor objects instead of MQTT.
 * ESPHome handles Home Assistant integration via its native API.
 */

#ifndef ESPHOME_DATA_PUBLISHER_H
#define ESPHOME_DATA_PUBLISHER_H

#include "../data_publisher.h"

#include <vector>

class IConfigProvider;

// Forward declarations for ESPHome components
// These will be available when compiled in ESPHome environment
#ifdef USE_ESPHOME
namespace esphome
{
    namespace sensor
    {
        class Sensor;
    }
    namespace text_sensor
    {
        class TextSensor;
    }
    namespace binary_sensor
    {
        class BinarySensor;
    }
}
#endif

/**
 * @class ESPHomeDataPublisher
 * @brief ESPHome sensor-based data publisher
 *
 * Publishes all meter data and status to ESPHome sensor components.
 * ESPHome then handles Home Assistant integration via its API.
 *
 * This is much simpler than MQTT since:
 * - No topic management needed
 * - No JSON serialization
 * - No Home Assistant discovery messages
 * - Just update sensor states
 */
class ESPHomeDataPublisher : public IDataPublisher
{
public:
    ESPHomeDataPublisher() = default;
    explicit ESPHomeDataPublisher(const IConfigProvider &config);
    ~ESPHomeDataPublisher() override = default;

#ifdef USE_ESPHOME
    // Sensor registration (called during component setup)
    void set_volume_sensor(esphome::sensor::Sensor *sensor) { volume_sensor_ = sensor; }
    void set_battery_sensor(esphome::sensor::Sensor *sensor) { battery_sensor_ = sensor; }
    void set_counter_sensor(esphome::sensor::Sensor *sensor) { counter_sensor_ = sensor; }
    void set_rssi_sensor(esphome::sensor::Sensor *sensor) { rssi_sensor_ = sensor; }
    void set_rssi_percentage_sensor(esphome::sensor::Sensor *sensor) { rssi_percentage_sensor_ = sensor; }
    void set_lqi_sensor(esphome::sensor::Sensor *sensor) { lqi_sensor_ = sensor; }
    void set_lqi_percentage_sensor(esphome::sensor::Sensor *sensor) { lqi_percentage_sensor_ = sensor; }
    void set_time_start_sensor(esphome::text_sensor::TextSensor *sensor) { time_start_sensor_ = sensor; }
    void set_time_end_sensor(esphome::text_sensor::TextSensor *sensor) { time_end_sensor_ = sensor; }
    void set_frequency_sensor(esphome::sensor::Sensor *sensor) { frequency_sensor_ = sensor; }

    // Statistics sensors
    void set_total_attempts_sensor(esphome::sensor::Sensor *sensor) { total_attempts_sensor_ = sensor; }
    void set_successful_reads_sensor(esphome::sensor::Sensor *sensor) { successful_reads_sensor_ = sensor; }
    void set_failed_reads_sensor(esphome::sensor::Sensor *sensor) { failed_reads_sensor_ = sensor; }
    void set_frequency_offset_sensor(esphome::sensor::Sensor *sensor) { frequency_offset_sensor_ = sensor; }
    void set_tuned_frequency_sensor(esphome::sensor::Sensor *sensor) { tuned_frequency_sensor_ = sensor; }
    void set_frequency_estimate_sensor(esphome::sensor::Sensor *sensor) { frequency_estimate_sensor_ = sensor; }
    void set_uptime_sensor(esphome::sensor::Sensor *sensor) { uptime_sensor_ = sensor; }

    // Text sensors
    void set_status_sensor(esphome::text_sensor::TextSensor *sensor) { status_sensor_ = sensor; }
    void set_error_sensor(esphome::text_sensor::TextSensor *sensor) { error_sensor_ = sensor; }
    // CC1101 State reflects the single shared radio - register once (first non-null wins).
    void set_radio_state_sensor(esphome::text_sensor::TextSensor *sensor)
    {
        if (sensor != nullptr && radio_state_sensor_ == nullptr)
            radio_state_sensor_ = sensor;
    }
    void set_timestamp_sensor(esphome::text_sensor::TextSensor *sensor) { timestamp_sensor_ = sensor; }
    void set_history_sensor(esphome::text_sensor::TextSensor *sensor) { history_sensor_ = sensor; }
    // Firmware Version is device-level - register once (first non-null wins).
    void set_version_sensor(esphome::text_sensor::TextSensor *sensor)
    {
        if (sensor != nullptr && version_sensor_ == nullptr)
            version_sensor_ = sensor;
    }
    void set_meter_serial_sensor(esphome::text_sensor::TextSensor *sensor) { meter_serial_sensor_ = sensor; }
    void set_meter_year_sensor(esphome::text_sensor::TextSensor *sensor) { meter_year_sensor_ = sensor; }
    void set_meter_clock_sensor(esphome::text_sensor::TextSensor *sensor) { meter_clock_sensor_ = sensor; }
    void set_meter_model_sensor(esphome::text_sensor::TextSensor *sensor) { meter_model_sensor_ = sensor; }
    void set_wake_time_local_sensor(esphome::text_sensor::TextSensor *sensor) { wake_time_local_sensor_ = sensor; }
    void set_sleep_time_local_sensor(esphome::text_sensor::TextSensor *sensor) { sleep_time_local_sensor_ = sensor; }
    void set_next_wake_time_sensor(esphome::text_sensor::TextSensor *sensor) { next_wake_time_sensor_ = sensor; }
    void set_next_sleep_time_sensor(esphome::text_sensor::TextSensor *sensor) { next_sleep_time_sensor_ = sensor; }
    void set_meter_clock_offset_sensor(esphome::sensor::Sensor *sensor) { meter_clock_offset_sensor_ = sensor; }
    void set_reading_schedule_sensor(esphome::text_sensor::TextSensor *sensor) { reading_schedule_sensor_ = sensor; }
    void set_reading_time_utc_sensor(esphome::text_sensor::TextSensor *sensor) { reading_time_utc_sensor_ = sensor; }

    // Alarms, leak, backflow, meter ID and pulse value from the 0x40 reply (#197).
    // Compiled in only when the YAML configures one of them, so other configs keep their RAM.
#ifdef USE_EVERBLU_REPLY_SENSORS
    void set_meter_id_sensor(esphome::text_sensor::TextSensor *sensor) { meter_id_sensor_ = sensor; }
    void set_pulse_value_sensor(esphome::sensor::Sensor *sensor) { pulse_value_sensor_ = sensor; }
    void set_leak_threshold_sensor(esphome::sensor::Sensor *sensor) { leak_threshold_sensor_ = sensor; }
    void set_leak_days_sensor(esphome::sensor::Sensor *sensor) { leak_days_sensor_ = sensor; }
    void set_backflow_volume_sensor(esphome::sensor::Sensor *sensor) { backflow_volume_sensor_ = sensor; }
    void set_battery_past_life_sensor(esphome::binary_sensor::BinarySensor *sensor) { battery_past_life_sensor_ = sensor; }
    /// @p bit is a RadianDiagnosticFlag: the bit of the diagnostic word the sensor shows.
    void add_diagnostic_flag_sensor(uint8_t bit, esphome::binary_sensor::BinarySensor *sensor)
    {
        diagnostic_flag_sensors_.push_back({bit, sensor});
    }
#endif

    // Binary sensors
    void set_active_reading_sensor(esphome::binary_sensor::BinarySensor *sensor) { active_reading_sensor_ = sensor; }
    // CC1101 Connected reflects the single shared radio - register once (first non-null wins).
    void set_radio_connected_sensor(esphome::binary_sensor::BinarySensor *sensor)
    {
        if (sensor != nullptr && radio_connected_sensor_ == nullptr)
            radio_connected_sensor_ = sensor;
    }
#endif

    // IDataPublisher interface implementation
    void publishMeterReading(const tmeter_data &data, const char *timestamp) override;
    void publishHistory(const uint32_t *history, bool historyAvailable) override;
    void publishWakeWindow(const MeterWakeWindow &window, time_t nextWakeUtc, time_t nextSleepUtc) override;
    void publishWiFiDetails(const char *ip, int rssi, int signalPercent,
                            const char *mac, const char *ssid, const char *bssid) override;
    void publishMeterSettings(int meterYear, unsigned long meterSerial,
                              const char *schedule, const char *readingTime,
                              float frequency) override;
    void publishStatusMessage(const char *message) override;
    void publishRadioState(const char *state) override;
    void publishActiveReading(bool active) override;
    void publishError(const char *error) override;
    void publishStatistics(unsigned long totalAttempts, unsigned long successfulReads,
                           unsigned long failedReads) override;
    void publishFrequencyOffset(float offsetMHz) override;
    void publishTunedFrequency(float frequencyMHz) override;
    void publishFrequencyEstimate(int8_t freqestValue) override;
    void publishUptime(unsigned long uptimeSeconds, const char *uptimeISO) override;
    void publishFirmwareVersion(const char *version) override;
    void publishDiscovery() override;
    bool isReady() const override;

private:
#ifdef USE_ESPHOME
    // Numeric sensors
    esphome::sensor::Sensor *volume_sensor_{nullptr};
    esphome::sensor::Sensor *battery_sensor_{nullptr};
    esphome::sensor::Sensor *counter_sensor_{nullptr};
    esphome::sensor::Sensor *rssi_sensor_{nullptr};
    esphome::sensor::Sensor *rssi_percentage_sensor_{nullptr};
    esphome::sensor::Sensor *lqi_sensor_{nullptr};
    esphome::sensor::Sensor *lqi_percentage_sensor_{nullptr};
    esphome::text_sensor::TextSensor *time_start_sensor_{nullptr};
    esphome::text_sensor::TextSensor *time_end_sensor_{nullptr};
    esphome::sensor::Sensor *frequency_sensor_{nullptr};

    // Statistics sensors
    esphome::sensor::Sensor *total_attempts_sensor_{nullptr};
    esphome::sensor::Sensor *successful_reads_sensor_{nullptr};
    esphome::sensor::Sensor *failed_reads_sensor_{nullptr};
    esphome::sensor::Sensor *frequency_offset_sensor_{nullptr};
    esphome::sensor::Sensor *tuned_frequency_sensor_{nullptr};
    // Per-meter: FREQEST comes from this meter's own frame.
    esphome::sensor::Sensor *frequency_estimate_sensor_{nullptr};
    esphome::sensor::Sensor *uptime_sensor_{nullptr};

    // Text sensors
    esphome::text_sensor::TextSensor *status_sensor_{nullptr};
    esphome::text_sensor::TextSensor *error_sensor_{nullptr};
    // Device-level (shared radio) - static so all meter instances share one entity.
    static esphome::text_sensor::TextSensor *radio_state_sensor_;
    esphome::text_sensor::TextSensor *timestamp_sensor_{nullptr};
    esphome::text_sensor::TextSensor *history_sensor_{nullptr};
    // Device-level (one firmware) - shared across all meter instances.
    static esphome::text_sensor::TextSensor *version_sensor_;
    esphome::text_sensor::TextSensor *meter_serial_sensor_{nullptr};
    esphome::text_sensor::TextSensor *meter_year_sensor_{nullptr};
    // Per-read meter-reported fields (clock and type/identifier from the frame).
    esphome::text_sensor::TextSensor *meter_clock_sensor_{nullptr};
    esphome::text_sensor::TextSensor *meter_model_sensor_{nullptr};
    // Wake window corrected for the meter's clock error (see MeterClock).
    esphome::text_sensor::TextSensor *wake_time_local_sensor_{nullptr};
    esphome::text_sensor::TextSensor *sleep_time_local_sensor_{nullptr};
    esphome::text_sensor::TextSensor *next_wake_time_sensor_{nullptr};
    esphome::text_sensor::TextSensor *next_sleep_time_sensor_{nullptr};
    esphome::sensor::Sensor *meter_clock_offset_sensor_{nullptr};
    esphome::text_sensor::TextSensor *reading_schedule_sensor_{nullptr};
    esphome::text_sensor::TextSensor *reading_time_utc_sensor_{nullptr};

    // Alarms, leak, backflow, meter ID and pulse value (#197)
#ifdef USE_EVERBLU_REPLY_SENSORS
    esphome::text_sensor::TextSensor *meter_id_sensor_{nullptr};
    esphome::sensor::Sensor *pulse_value_sensor_{nullptr};
    esphome::sensor::Sensor *leak_threshold_sensor_{nullptr};
    esphome::sensor::Sensor *leak_days_sensor_{nullptr};
    esphome::sensor::Sensor *backflow_volume_sensor_{nullptr};
    esphome::binary_sensor::BinarySensor *battery_past_life_sensor_{nullptr};
    struct DiagnosticFlagSensor
    {
        uint8_t bit;
        esphome::binary_sensor::BinarySensor *sensor;
    };
    std::vector<DiagnosticFlagSensor> diagnostic_flag_sensors_;
#endif

    // Binary sensors
    esphome::binary_sensor::BinarySensor *active_reading_sensor_{nullptr};
    // Device-level (shared radio) - static so all meter instances share one entity.
    static esphome::binary_sensor::BinarySensor *radio_connected_sensor_;
#endif

    // Helper methods
    int calculateRssiPercentage(int rssi_dbm) const;
    int calculateLqiPercentage(int lqi) const;

    // Volume units: gas meter flag and the configured gas divisor (0 = use the meter's pulse value)
    bool is_gas_{false};
    int gas_volume_divisor_{0};

    // Cache last volume so history JSON can include current month usage
    uint32_t last_volume_{0};
    bool have_last_volume_{false};
};

#endif // ESPHOME_DATA_PUBLISHER_H
