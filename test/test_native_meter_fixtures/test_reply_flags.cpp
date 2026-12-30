/**
 * @file test_reply_flags.cpp
 * @brief Alarms, leak, backflow and meter ID of the 0x40 reply (#197)
 *
 * Each test rests on docs/protocol/RADIAN_READ_PROTOCOL.md: the field layout
 * (6.1), the diagnostic word, meter ID and leak-day encodings (6.4) and the
 * optional tail (6.1).
 */

#include <unity.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/radian_parser.h"
#include "fixture_files.h"

namespace
{
    std::vector<uint8_t> fixture(const char *name)
    {
        for (const Fixture &fx : load_fixtures().fixtures)
        {
            if (fx.name == name)
            {
                return fx.decoded;
            }
        }
        return {};
    }

    void put_meter_id(std::vector<uint8_t> &frame, const uint8_t (&id)[10])
    {
        std::memcpy(frame.data() + 32, id, sizeof(id));
    }

    std::string meter_id_of(const std::vector<uint8_t> &frame)
    {
        radian_reply_status out;
        TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
        return out.meter_id;
    }
}

void test_reply_status_of_a_captured_frame(void)
{
    const std::vector<uint8_t> frame = fixture("home_002");
    TEST_ASSERT_EQUAL_UINT32(124, (uint32_t)frame.size());

    radian_reply_status out;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_HEX16(0x0640, out.diagnostic_word); // bytes 40 06, as on all our meters
    TEST_ASSERT_EQUAL_UINT16(8, out.leak_threshold);      // bytes 08 00
    TEST_ASSERT_EQUAL_STRING("20LA092331", out.meter_id); // stored as "133290AL02"
    TEST_ASSERT_TRUE(out.has_tail);
    TEST_ASSERT_EQUAL_UINT32(0, out.backflow_index);
    TEST_ASSERT_EQUAL_UINT8(0, out.leak_days); // byte 69 is 0x80: no leak days, "stored" bit set

    // The two other meters of the same batch.
    TEST_ASSERT_EQUAL_STRING("20LA092740", meter_id_of(fixture("home_259301")).c_str());
    TEST_ASSERT_EQUAL_STRING("20LA092738", meter_id_of(fixture("home_259298")).c_str());
}

void test_our_meters_raise_no_published_flag(void)
{
    // 40 06 sets byte 0 bit 6 (module state) and byte 1 bits 1 and 2 (option
    // flag, fixed-network capable). None of them is an alarm, leak or backflow.
    const RadianDiagnosticFlag published[] = {
        RadianDiagnosticFlag::RadioWakeupAlarm, RadianDiagnosticFlag::MemoryAlarm,
        RadianDiagnosticFlag::BatteryAlarm,     RadianDiagnosticFlag::StoredRemovalAlarm,
        RadianDiagnosticFlag::DetectionAlarm,   RadianDiagnosticFlag::RemovalAlarm,
        RadianDiagnosticFlag::DailyLeak,        RadianDiagnosticFlag::MagneticTamper,
        RadianDiagnosticFlag::DailyBackflow,
    };
    for (RadianDiagnosticFlag flag : published)
    {
        TEST_ASSERT_FALSE(radian_diagnostic_flag(0x0640, flag));
    }
}

void test_diagnostic_flags_follow_the_protocol_bits(void)
{
    struct Case
    {
        uint8_t byte22;
        uint8_t byte23;
        RadianDiagnosticFlag flag;
    };
    // Byte 0 (frame byte 22) and byte 1 (frame byte 23) of section 6.4.
    const Case cases[] = {
        {0x01, 0x00, RadianDiagnosticFlag::RadioWakeupAlarm},
        {0x02, 0x00, RadianDiagnosticFlag::MemoryAlarm},
        {0x04, 0x00, RadianDiagnosticFlag::BatteryAlarm},
        {0x08, 0x00, RadianDiagnosticFlag::StoredRemovalAlarm},
        {0x10, 0x00, RadianDiagnosticFlag::DetectionAlarm},
        {0x20, 0x00, RadianDiagnosticFlag::RemovalAlarm},
        {0x80, 0x00, RadianDiagnosticFlag::DailyLeak},
        {0x00, 0x01, RadianDiagnosticFlag::MagneticTamper},
        {0x00, 0x80, RadianDiagnosticFlag::DailyBackflow},
    };

    std::vector<uint8_t> frame = fixture("home_002");
    for (const Case &c : cases)
    {
        frame[22] = c.byte22;
        frame[23] = c.byte23;
        radian_reply_status out;
        TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
        for (const Case &other : cases)
        {
            TEST_ASSERT_EQUAL(other.flag == c.flag, radian_diagnostic_flag(out.diagnostic_word, other.flag));
        }
    }
}

void test_meter_id_is_reversed_and_trimmed(void)
{
    std::vector<uint8_t> frame = fixture("home_002");

    // NUL padding reads as spaces, which are trimmed from both ends.
    const uint8_t padded[10] = {'C', 'B', 'A', 0, 0, 0, 0, 0, 0, 0};
    put_meter_id(frame, padded);
    TEST_ASSERT_EQUAL_STRING("ABC", meter_id_of(frame).c_str());

    const uint8_t leading[10] = {0, 0, '2', '1', 0, 0, 'Z', 0, 0, 0};
    put_meter_id(frame, leading);
    TEST_ASSERT_EQUAL_STRING("Z  12", meter_id_of(frame).c_str());

    const uint8_t blank[10] = {};
    put_meter_id(frame, blank);
    TEST_ASSERT_EQUAL_STRING("", meter_id_of(frame).c_str());

    // All ten bytes are used, and byte 42 (the watchdog counter) is not.
    const uint8_t full[10] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9'};
    put_meter_id(frame, full);
    frame[42] = 'X';
    TEST_ASSERT_EQUAL_STRING("9876543210", meter_id_of(frame).c_str());
}

void test_meter_id_with_a_byte_that_is_not_printable_is_empty(void)
{
    std::vector<uint8_t> frame = fixture("home_002");

    // Above 0x7F makes the field invalid (6.4). Control characters cannot be
    // shown in a text entity either.
    const uint8_t bad[] = {0x80, 0xFF, 0x7F, 0x01, 0x1F, '\n'};
    for (uint8_t b : bad)
    {
        uint8_t id[10] = {'1', '3', '3', '2', '9', '0', 'A', 'L', '0', '2'};
        id[4] = b;
        put_meter_id(frame, id);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", meter_id_of(frame).c_str(), std::to_string(b).c_str());
    }
}

void test_backflow_and_leak_days_come_from_the_tail(void)
{
    std::vector<uint8_t> frame = fixture("home_002");
    frame[50] = 0x39; // backflow index 12345, little-endian
    frame[51] = 0x30;
    frame[52] = 0x00;
    frame[53] = 0x00;
    frame[69] = 0x83; // 3 leak days this month; bit 7 ("stored") is not a day
    frame[68] = 0x05; // last month: not read

    radian_reply_status out;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_TRUE(out.has_tail);
    TEST_ASSERT_EQUAL_UINT32(12345, out.backflow_index);
    TEST_ASSERT_EQUAL_UINT8(3, out.leak_days);

    frame[69] = 0x7F;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_UINT8(127, out.leak_days);

    // A reply without the tail (L = 52) has neither.
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), 69, &out));
    TEST_ASSERT_FALSE(out.has_tail);
    TEST_ASSERT_EQUAL_UINT32(0, out.backflow_index);
    TEST_ASSERT_EQUAL_UINT8(0, out.leak_days);
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), 70, &out));
    TEST_ASSERT_TRUE(out.has_tail);
}

void test_reply_status_stops_at_the_length_byte(void)
{
    // The receiver always captures 124 bytes. A reply without the tail (L = 52)
    // is followed by its CRC and then whatever was received after it, which must
    // not be read as backflow or leak days (6.1).
    std::vector<uint8_t> frame = fixture("home_002");
    frame[50] = 0x39; // would be backflow 12345
    frame[51] = 0x30;
    frame[69] = 0x83; // would be 3 leak days

    frame[0] = 52;
    radian_reply_status out;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_FALSE(out.has_tail);
    TEST_ASSERT_EQUAL_UINT32(0, out.backflow_index);
    TEST_ASSERT_EQUAL_UINT8(0, out.leak_days);
    TEST_ASSERT_EQUAL_STRING("20LA092331", out.meter_id); // bytes 32 to 41 are inside the frame
    TEST_ASSERT_EQUAL_HEX16(0x0640, out.diagnostic_word);

    // The tail ends at byte 69, before the 2 CRC bytes: L = 72 holds it, L = 71 does not.
    frame[0] = 72;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_TRUE(out.has_tail);
    TEST_ASSERT_EQUAL_UINT8(3, out.leak_days);
    frame[0] = 71;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_FALSE(out.has_tail);

    // The meter ID likewise needs the frame to reach byte 41 before its CRC.
    frame[0] = 43;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_STRING("", out.meter_id);
    frame[0] = 44;
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_STRING("20LA092331", out.meter_id);

    // Too short to hold the primary fields before its CRC.
    frame[0] = 31;
    TEST_ASSERT_FALSE(radian_parse_reply_status(frame.data(), frame.size(), &out));
}

void test_reply_status_of_short_frames(void)
{
    const std::vector<uint8_t> frame = fixture("home_002");
    radian_reply_status out;

    // The same minimum as the primary fields.
    TEST_ASSERT_FALSE(radian_parse_reply_status(frame.data(), RADIAN_40_PRIMARY_MIN_SIZE - 1, &out));
    TEST_ASSERT_EQUAL_HEX16(0, out.diagnostic_word);
    TEST_ASSERT_FALSE(radian_parse_reply_status(nullptr, frame.size(), &out));
    TEST_ASSERT_FALSE(radian_parse_reply_status(frame.data(), frame.size(), nullptr));

    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), RADIAN_40_PRIMARY_MIN_SIZE, &out));
    TEST_ASSERT_EQUAL_HEX16(0x0640, out.diagnostic_word);
    TEST_ASSERT_EQUAL_UINT16(8, out.leak_threshold);
    TEST_ASSERT_EQUAL_STRING("", out.meter_id);
    TEST_ASSERT_FALSE(out.has_tail);

    // The meter ID needs all ten of its bytes.
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), 41, &out));
    TEST_ASSERT_EQUAL_STRING("", out.meter_id);
    TEST_ASSERT_TRUE(radian_parse_reply_status(frame.data(), 42, &out));
    TEST_ASSERT_EQUAL_STRING("20LA092331", out.meter_id);
}

void test_reply_status_of_noise_stays_in_range(void)
{
    // Seeded noise of every length: the meter ID is always terminated and printable.
    std::srand(197);
    for (int round = 0; round < 2000; round++)
    {
        uint8_t buffer[124];
        for (uint8_t &b : buffer)
        {
            b = (uint8_t)(std::rand() & 0xFF);
        }
        const size_t size = (size_t)(std::rand() % (int)(sizeof(buffer) + 1));
        radian_reply_status out;
        if (!radian_parse_reply_status(buffer, size, &out))
        {
            continue;
        }
        const size_t len = strnlen(out.meter_id, sizeof(out.meter_id));
        TEST_ASSERT_TRUE(len < sizeof(out.meter_id));
        for (size_t i = 0; i < len; i++)
        {
            TEST_ASSERT_TRUE(out.meter_id[i] >= 0x20 && out.meter_id[i] <= 0x7E);
        }
        if (len > 0)
        {
            TEST_ASSERT_TRUE(out.meter_id[0] != ' ' && out.meter_id[len - 1] != ' ');
        }
        TEST_ASSERT_TRUE(out.leak_days <= 127);
    }
}
