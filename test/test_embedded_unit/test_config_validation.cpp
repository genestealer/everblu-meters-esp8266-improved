/**
 * @file test_config_validation.cpp
 * @brief Unit tests for configuration validation
 *
 * Test registration lives in test_runner.cpp.
 */

#include <unity.h>
#include <string.h>
#include "core/meter_code_parser.h"
#include "core/utils.h"
#include "services/schedule_manager.h"

#define TEST_FREQUENCY 433.82

/**
 * Test: schedule strings accepted by ScheduleManager
 */
void test_valid_reading_schedules(void)
{
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Monday-Friday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Monday-Saturday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Monday-Sunday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Monday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Tuesday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Wednesday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Thursday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Friday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Saturday"));
    TEST_ASSERT_TRUE(ScheduleManager::isValidSchedule("Sunday"));
}

/**
 * Test: schedule strings rejected by ScheduleManager
 */
void test_invalid_reading_schedules(void)
{
    TEST_ASSERT_FALSE(ScheduleManager::isValidSchedule("Daily"));
    TEST_ASSERT_FALSE(ScheduleManager::isValidSchedule("Weekdays"));
    TEST_ASSERT_FALSE(ScheduleManager::isValidSchedule(""));
    TEST_ASSERT_FALSE(ScheduleManager::isValidSchedule(nullptr));
    TEST_ASSERT_FALSE(ScheduleManager::isValidSchedule("Monday-Thursday"));
    TEST_ASSERT_FALSE(ScheduleManager::isValidSchedule("monday-friday")); // case sensitive
}

/**
 * Test: the two schedule validators agree
 *
 * isValidReadingSchedule() in core/utils.cpp is a second copy of the same rule,
 * used by the standalone MQTT build, while ScheduleManager::isValidSchedule()
 * is what the reader and the ESPHome component use. A YAML value accepted by
 * one and rejected by the other would be reported as a configuration error on
 * only one of the two builds, so pin them together.
 */
void test_both_schedule_validators_agree(void)
{
    static const char *const candidates[] = {
        "Monday-Friday", "Monday-Saturday", "Monday-Sunday",
        "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday",
        "Daily", "Weekdays", "Weekend", "", " ", "monday", "MONDAY",
        "Monday-Thursday", "Monday ", " Monday", "Sunday-Monday"};

    for (const char *candidate : candidates)
    {
        TEST_ASSERT_EQUAL_MESSAGE(ScheduleManager::isValidSchedule(candidate),
                                  isValidReadingSchedule(candidate),
                                  candidate);
    }

    // Both must survive a null rather than reaching strcmp with it.
    TEST_ASSERT_FALSE(isValidReadingSchedule(nullptr));
    TEST_ASSERT_FALSE(ScheduleManager::isValidSchedule(nullptr));
}

/**
 * Test: Frequency validation
 */
void test_frequency_validation(void)
{
    // Valid frequency (433 MHz ±1 MHz)
    TEST_ASSERT_FLOAT_WITHIN(1.0, 433.82, TEST_FREQUENCY);
    TEST_ASSERT_TRUE(TEST_FREQUENCY >= 300.0);
    TEST_ASSERT_TRUE(TEST_FREQUENCY <= 500.0);
}

void test_meter_code_parse_valid_dashed_with_suffix(void)
{
    uint8_t year = 0;
    uint32_t serial = 0;
    TEST_ASSERT_TRUE(everblu::core::parseMeterCode("20-0257301-999", &year, &serial));
    TEST_ASSERT_EQUAL_UINT8(20, year);
    TEST_ASSERT_EQUAL_UINT32(257301UL, serial);
}

void test_meter_code_parse_valid_dashed_without_suffix(void)
{
    uint8_t year = 0;
    uint32_t serial = 0;
    TEST_ASSERT_TRUE(everblu::core::parseMeterCode("20-0257301", &year, &serial));
    TEST_ASSERT_EQUAL_UINT8(20, year);
    TEST_ASSERT_EQUAL_UINT32(257301UL, serial);
}

void test_meter_code_parse_rejects_non_digit(void)
{
    TEST_ASSERT_FALSE(everblu::core::parseMeterCode("20-02573A1-999", nullptr, nullptr));
}

void test_meter_code_parse_rejects_missing_dash_format(void)
{
    TEST_ASSERT_FALSE(everblu::core::parseMeterCode("200257301999", nullptr, nullptr));
}

void test_meter_code_parse_rejects_zero_serial(void)
{
    TEST_ASSERT_FALSE(everblu::core::parseMeterCode("20-0000000-000", nullptr, nullptr));
}

void test_meter_code_parse_rejects_serial_over_24bit(void)
{
    // 8 digits is too long - must be exactly 7
    TEST_ASSERT_FALSE(everblu::core::parseMeterCode("20-16777216-000", nullptr, nullptr));
}

void test_meter_code_parse_rejects_short_serial(void)
{
    // Fewer than 7 digits is invalid
    TEST_ASSERT_FALSE(everblu::core::parseMeterCode("21-123456-000", nullptr, nullptr));
}

void test_meter_code_check_value_follows_the_protocol(void)
{
    // RADIAN_READ_PROTOCOL.md 2.1: the CRC-8 of 63 12 D6 is 0x29, XOR 0x87 gives 174.
    TEST_ASSERT_EQUAL_UINT8(174, everblu::core::meterCodeCheckValue(99, 1234567UL));
    // The same section: 16-0039185 gives 117, not the 107 the old docs printed.
    TEST_ASSERT_EQUAL_UINT8(117, everblu::core::meterCodeCheckValue(16, 39185UL));
}

void test_meter_code_check_digits_mismatch(void)
{
    using everblu::core::meterCodeCheckDigitsMismatch;

    TEST_ASSERT_FALSE(meterCodeCheckDigitsMismatch("99-1234567-174"));
    TEST_ASSERT_FALSE(meterCodeCheckDigitsMismatch("16-0039185-117"));

    TEST_ASSERT_TRUE(meterCodeCheckDigitsMismatch("16-0039185-107"));
    TEST_ASSERT_TRUE(meterCodeCheckDigitsMismatch("98-1234567-174")); // year mistyped
    TEST_ASSERT_TRUE(meterCodeCheckDigitsMismatch("99-1234568-174")); // serial mistyped
    TEST_ASSERT_TRUE(meterCodeCheckDigitsMismatch("99-1234567-430")); // 174 + 256: the suffix is decimal, not a byte
    TEST_ASSERT_TRUE(meterCodeCheckDigitsMismatch("99-1234567-999"));

    // Nothing to check without a suffix, and an invalid code is reported by the parser.
    TEST_ASSERT_FALSE(meterCodeCheckDigitsMismatch("99-1234567"));
    TEST_ASSERT_FALSE(meterCodeCheckDigitsMismatch("99-123456-174"));
    TEST_ASSERT_FALSE(meterCodeCheckDigitsMismatch(nullptr));
}
