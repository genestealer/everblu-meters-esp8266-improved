/**
 * @file test_reply_fields.cpp
 * @brief parse_meter_report() passes on the alarm, leak, backflow and meter ID
 *        fields of the 0x40 reply (#197)
 */

#include <unity.h>

#include <cstring>

#include "core/cc1101.h"
#include "core/radian_parser.h"

// Defined in cc1101.cpp; not part of the public header.
struct tmeter_data parse_meter_report(uint8_t *decoded_buffer, uint8_t size);

namespace
{
    /// A full 0x40 reply with valid wake hours.
    void make_reply(uint8_t *frame)
    {
        std::memset(frame, 0, 124);
        frame[18] = 0x10; // volume 10000, little-endian
        frame[19] = 0x27;
        frame[31] = 100;
        frame[44] = 6;
        frame[45] = 18;
        frame[46] = 4;
    }
}

void test_parse_meter_report_passes_on_the_reply_status(void)
{
    uint8_t frame[124];
    make_reply(frame);
    frame[16] = 0x08; // leak threshold 8 pulses per hour
    frame[22] = 0x84; // daily leak and battery alarm
    frame[23] = 0x81; // daily backflow and magnetic tamper
    std::memcpy(frame + 32, "654321XX99", 10);
    frame[50] = 0x39; // backflow index 12345
    frame[51] = 0x30;
    frame[69] = 0x82; // 2 leak days this month

    const tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_HEX16(0x8184, data.diagnostic_word);
    TEST_ASSERT_EQUAL_UINT16(8, data.leak_threshold);
    // The existing meter type entity carries the meter ID, read the right way round.
    TEST_ASSERT_EQUAL_STRING("99XX123456", data.meter_type);
    TEST_ASSERT_TRUE(data.has_tail);
    TEST_ASSERT_EQUAL_UINT32(12345, data.backflow_index);
    TEST_ASSERT_EQUAL_UINT8(2, data.leak_days);
    TEST_ASSERT_FALSE(data.battery_past_life);
}

void test_parse_meter_report_flags_a_battery_past_its_life(void)
{
    uint8_t frame[124];
    make_reply(frame);
    frame[31] = 0xFF;

    tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.battery_past_life);
    TEST_ASSERT_EQUAL(0, data.battery_left);

    frame[31] = 0;
    data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_FALSE(data.battery_past_life); // 0 months left is a number, not the flag
    TEST_ASSERT_EQUAL(0, data.battery_left);
}

void test_parse_meter_report_without_the_tail(void)
{
    uint8_t frame[124];
    make_reply(frame);
    frame[22] = 0x80;
    frame[69] = 0x85;
    std::memcpy(frame + 32, "654321XX99", 10);
    frame[42] = 'X'; // the watchdog byte is not part of the ID

    const tmeter_data data = parse_meter_report(frame, 52); // L = 52: no tail
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_HEX16(0x0080, data.diagnostic_word);
    TEST_ASSERT_FALSE(data.has_tail);
    TEST_ASSERT_EQUAL_UINT8(0, data.leak_days);
    TEST_ASSERT_EQUAL_STRING("99XX123456", data.meter_type);
}

void test_parse_meter_report_meter_type_is_empty_for_an_unprintable_id(void)
{
    uint8_t frame[124];
    make_reply(frame);
    std::memcpy(frame + 32, "6543\x01" "1XX99", 10);

    const tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_STRING("", data.meter_type);
}
