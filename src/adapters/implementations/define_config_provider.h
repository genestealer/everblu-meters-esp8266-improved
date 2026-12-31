/**
 * @file define_config_provider.h
 * @brief Configuration provider using compile-time defines from private.h
 *
 * This is the implementation for standalone MQTT mode that reads
 * configuration from preprocessor defines in private.h
 */

#ifndef DEFINE_CONFIG_PROVIDER_H
#define DEFINE_CONFIG_PROVIDER_H

#include "../config_provider.h"

// Only build real provider when private.h exists (standalone mode)
#if !defined(USE_ESPHOME) && (__has_include("private.h") || __has_include("../../private.h"))
#include "private.h"
#include "core/meter_code_parser.h"
#if defined(ARDUINO)
#include <Arduino.h>
#endif

#if !defined(METER_CODE)
#error "METER_CODE must be defined in private.h"
#endif

/**
 * @class DefineConfigProvider
 * @brief Configuration provider using #defines from private.h
 *
 * Provides configuration values from compile-time defines.
 * Used in standalone MQTT mode for backward compatibility.
 */
class DefineConfigProvider : public IConfigProvider
{
public:
        DefineConfigProvider() = default;
        ~DefineConfigProvider() override = default;

        // Meter identification - parsed at call time from the METER_CODE string.
        // METER_CODE format: "YY-SSSSSSS" or "YY-SSSSSSS-NNN".
        uint8_t getMeterYear() const override
        {
                ensureMeterCodeParsed();
                return meterCodeValid_ ? parsedYear_ : 0;
        }
        uint32_t getMeterSerial() const override
        {
                ensureMeterCodeParsed();
                return meterCodeValid_ ? parsedSerial_ : 0;
        }
        bool isMeterGas() const override
        {
#ifdef METER_IS_GAS
                return METER_IS_GAS != 0;
#else
                return false;
#endif
        }

        int getGasVolumeDivisor() const override
        {
#ifdef GAS_VOLUME_DIVISOR
                return GAS_VOLUME_DIVISOR;
#else
                return 0; // not set: use the meter's pulse value
#endif
        }

        // RF configuration
        float getFrequency() const override
        {
#ifdef FREQUENCY
                return FREQUENCY;
#else
                return 433.82f;
#endif
        }

        bool isAutoScanEnabled() const override
        {
#ifdef AUTO_SCAN_ENABLED
                return AUTO_SCAN_ENABLED != 0;
#else
                return false; // Default off: matches main.cpp and private.example.h
#endif
        }

        bool isAutoScanOnFailureEnabled() const override
        {
#ifdef AUTO_SCAN_ON_FAILURE_ENABLED
                return AUTO_SCAN_ON_FAILURE_ENABLED != 0;
#else
                return false; // Default off: matches private.example.h documentation
#endif
        }

        // Scheduling configuration
        const char *getReadingSchedule() const override
        {
#ifdef DEFAULT_READING_SCHEDULE
                return DEFAULT_READING_SCHEDULE;
#else
                return "Monday-Friday";
#endif
        }

        int getReadHourUTC() const override
        {
#ifdef DEFAULT_READING_HOUR_UTC
                return DEFAULT_READING_HOUR_UTC;
#else
                return 10;
#endif
        }

        int getReadMinuteUTC() const override
        {
#ifdef DEFAULT_READING_MINUTE_UTC
                return DEFAULT_READING_MINUTE_UTC;
#else
                return 0;
#endif
        }

        int getTimezoneOffsetMinutes() const override
        {
#ifdef TIMEZONE_OFFSET_MINUTES
                return TIMEZONE_OFFSET_MINUTES;
#else
                return 0;
#endif
        }

        bool isAutoAlignReadingTime() const override
        {
#ifdef AUTO_ALIGN_READING_TIME
                return AUTO_ALIGN_READING_TIME != 0;
#else
                return true;
#endif
        }

        bool useAutoAlignMidpoint() const override
        {
#ifdef AUTO_ALIGN_USE_MIDPOINT
                return AUTO_ALIGN_USE_MIDPOINT != 0;
#else
                return true;
#endif
        }

        bool areScheduledReadingsDisabled() const override
        {
#ifdef DISABLE_SCHEDULED_READINGS
                return DISABLE_SCHEDULED_READINGS != 0;
#else
                return false;
#endif
        }

        // Retry configuration
        int getMaxRetries() const override
        {
#ifdef MAX_RETRIES
                return MAX_RETRIES;
#else
                return 5;
#endif
        }

        unsigned long getRetryCooldownMs() const override
        {
                return 3600000; // 1 hour
        }

        // Network configuration (for standalone mode)
        const char *getWiFiSSID() const override { return SECRET_WIFI_SSID; }
        const char *getWiFiPassword() const override { return SECRET_WIFI_PASSWORD; }
        const char *getMqttServer() const override { return SECRET_MQTT_SERVER; }
        const char *getMqttUsername() const override { return SECRET_MQTT_USERNAME; }
        const char *getMqttPassword() const override { return SECRET_MQTT_PASSWORD; }
        const char *getMqttClientId() const override { return SECRET_MQTT_CLIENT_ID; }
        const char *getNtpServer() const override { return SECRET_NTP_SERVER; }

private:
        void ensureMeterCodeParsed() const
        {
                if (meterCodeParsed_)
                {
                        return;
                }

                meterCodeParsed_ = true;
                meterCodeValid_ = everblu::core::parseMeterCode(METER_CODE, &parsedYear_, &parsedSerial_);

                if (!meterCodeValid_)
                {
#if defined(ARDUINO)
                        if (!meterCodeErrorLogged_)
                        {
                                Serial.println("[ERROR] Invalid METER_CODE in private.h; DefineConfigProvider meter identity unavailable");
                                meterCodeErrorLogged_ = true;
                        }
#endif
                        parsedYear_ = 0;
                        parsedSerial_ = 0;
                }
        }

        mutable bool meterCodeParsed_{false};
        mutable bool meterCodeValid_{false};
#if defined(ARDUINO)
        mutable bool meterCodeErrorLogged_{false};
#endif
        mutable uint8_t parsedYear_{0};
        mutable uint32_t parsedSerial_{0};
};

#else

// Stub implementation for ESPHome (config provided via YAML, not defines)
class DefineConfigProvider : public IConfigProvider
{
public:
        DefineConfigProvider() = default;
        ~DefineConfigProvider() override = default;

        uint8_t getMeterYear() const override { return 0; }
        uint32_t getMeterSerial() const override { return 0; }
        bool isMeterGas() const override { return false; }
        int getGasVolumeDivisor() const override { return 0; }
        float getFrequency() const override { return 433.82f; }
        bool isAutoScanEnabled() const override { return true; }
        bool isAutoScanOnFailureEnabled() const override { return true; }
        const char *getReadingSchedule() const override { return "Monday-Friday"; }
        int getReadHourUTC() const override { return 10; }
        int getReadMinuteUTC() const override { return 0; }
        int getTimezoneOffsetMinutes() const override { return 0; }
        bool isAutoAlignReadingTime() const override { return true; }
        bool useAutoAlignMidpoint() const override { return true; }
        bool areScheduledReadingsDisabled() const override { return false; }
        int getMaxRetries() const override { return 5; }
        unsigned long getRetryCooldownMs() const override { return 3600000; }
        const char *getWiFiSSID() const override { return ""; }
        const char *getWiFiPassword() const override { return ""; }
        const char *getMqttServer() const override { return ""; }
        const char *getMqttUsername() const override { return ""; }
        const char *getMqttPassword() const override { return ""; }
        const char *getMqttClientId() const override { return ""; }
        const char *getNtpServer() const override { return ""; }
};

#endif // real vs stub

#endif // DEFINE_CONFIG_PROVIDER_H
