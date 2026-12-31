/**
 * @file test_semantics.cpp
 * @brief How decoded 0x40 fields are interpreted (#196, Protocol refactor: semantic fixes)
 *
 * Each test rests on a row of docs/protocol/RADIAN_READ_PROTOCOL.md: the reply
 * envelope and addresses (2.1, 2.3, 4.1), the pulse value (6.4, section 10) and
 * monthly indexes of 0 as months that were not recorded (6.4, section 10).
 */

#include <unity.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/radian_decoder.h"
#include "core/radian_parser.h"
#include "fixture_files.h"

namespace
{
    constexpr uint8_t kYear = 20; // every captured meter has a 2020 serial

    /// The meter each decoded fixture came from (named in fixtures.lst).
    uint32_t fixture_serial(const std::string &name)
    {
        if (name == "home_003" || name.find("259301") != std::string::npos)
        {
            return 259301;
        }
        if (name.find("259298") != std::string::npos)
        {
            return 259298;
        }
        return 257750; // home_001, home_002 and raw_257750_*
    }

    struct Frame
    {
        std::string name;
        std::vector<uint8_t> bytes;
    };

    /// Every frame with a valid CRC: decoded fixtures and raw captures decoded
    /// as the firmware does (200-byte limit).
    std::vector<Frame> crc_valid_frames()
    {
        std::vector<Frame> frames;
        for (const Fixture &fx : load_fixtures().fixtures)
        {
            if (radian_validate_crc(fx.decoded.data(), fx.decoded.size()))
            {
                frames.push_back({fx.name, fx.decoded});
            }
        }
        for (const RawFixture &fx : load_raw_fixtures().fixtures)
        {
            uint8_t decoded[200];
            const uint8_t len = radian_decode_4bitpbit(fx.raw.data(), (int)fx.raw.size(), decoded, sizeof(decoded));
            if (radian_validate_crc(decoded, len))
            {
                frames.push_back({fx.name, std::vector<uint8_t>(decoded, decoded + len)});
            }
        }
        return frames;
    }

    std::vector<uint8_t> home_002()
    {
        for (const Fixture &fx : load_fixtures().fixtures)
        {
            if (fx.name == "home_002")
            {
                return fx.decoded;
            }
        }
        return {};
    }
}

// ---------------------------------------------------------------------------
// Reply envelope and addresses
// ---------------------------------------------------------------------------

void test_every_valid_capture_is_a_reply_from_its_own_meter(void)
{
    const std::vector<Frame> frames = crc_valid_frames();
    TEST_ASSERT_TRUE_MESSAGE(frames.size() >= 10, "fixtures not found");

    for (const Frame &frame : frames)
    {
        const uint32_t serial = fixture_serial(frame.name);
        TEST_ASSERT_TRUE_MESSAGE(radian_reply_is_from_meter(frame.bytes.data(), frame.bytes.size(), kYear, serial),
                                 frame.name.c_str());
        // Another of the captured meters, or the right serial in another year, is refused.
        TEST_ASSERT_FALSE_MESSAGE(radian_reply_is_from_meter(frame.bytes.data(), frame.bytes.size(), kYear,
                                                             serial == 257750 ? 259301 : 257750),
                                  frame.name.c_str());
        TEST_ASSERT_FALSE_MESSAGE(radian_reply_is_from_meter(frame.bytes.data(), frame.bytes.size(), kYear + 1, serial),
                                  frame.name.c_str());
    }
}

void test_reply_check_needs_a_data_frame_to_our_reader(void)
{
    const std::vector<uint8_t> original = home_002();
    TEST_ASSERT_EQUAL_UINT32(124, (uint32_t)original.size());
    TEST_ASSERT_TRUE(radian_reply_is_from_meter(original.data(), original.size(), kYear, 257750));

    std::vector<uint8_t> frame = original;
    frame[1] = 0x06; // an acknowledgement, not data
    TEST_ASSERT_FALSE(radian_reply_is_from_meter(frame.data(), frame.size(), kYear, 257750));

    // Every byte of the echoed reader address (bytes 2 to 7) counts.
    for (size_t i = 2; i <= 7; i++)
    {
        frame = original;
        frame[i] ^= 0x01;
        TEST_ASSERT_FALSE_MESSAGE(radian_reply_is_from_meter(frame.data(), frame.size(), kYear, 257750),
                                  std::to_string(i).c_str());
    }

    // Each byte of the meter's year and serial (bytes 10 to 13) counts.
    for (size_t i = 10; i <= 13; i++)
    {
        frame = original;
        frame[i] ^= 0x01;
        TEST_ASSERT_FALSE_MESSAGE(radian_reply_is_from_meter(frame.data(), frame.size(), kYear, 257750),
                                  std::to_string(i).c_str());
    }

    // Address bytes 0 and 1 (frame bytes 8 and 9) are not compared, as in the
    // Itron apps. Bytes 14 and 15 are not checked: 15 differs between module generations.
    const size_t ignored[] = {8, 9, 14, 15};
    for (size_t i : ignored)
    {
        frame = original;
        frame[i] ^= 0xFF;
        TEST_ASSERT_TRUE_MESSAGE(radian_reply_is_from_meter(frame.data(), frame.size(), kYear, 257750),
                                 std::to_string(i).c_str());
    }

    // Too short to hold both addresses, or no buffer at all.
    TEST_ASSERT_FALSE(radian_reply_is_from_meter(original.data(), 13, kYear, 257750));
    TEST_ASSERT_TRUE(radian_reply_is_from_meter(original.data(), 14, kYear, 257750));
    TEST_ASSERT_FALSE(radian_reply_is_from_meter(nullptr, 124, kYear, 257750));
}

// ---------------------------------------------------------------------------
// Pulse value
// ---------------------------------------------------------------------------

void test_pulse_value_codes_follow_the_protocol_table(void)
{
    for (int code = 0; code < 256; code++)
    {
        int8_t exponent = 99;
        const bool known = radian_pulse_weight_exponent((uint8_t)code, &exponent);
        char where[16];
        snprintf(where, sizeof(where), "code %d", code);
        if (code <= 7)
        {
            TEST_ASSERT_TRUE_MESSAGE(known, where);
            TEST_ASSERT_EQUAL_INT8_MESSAGE(code - 4, exponent, where); // 0.0001 L up to 1000 L
        }
        else if (code >= 11 && code <= 18)
        {
            TEST_ASSERT_TRUE_MESSAGE(known, where);
            TEST_ASSERT_EQUAL_INT8_MESSAGE(code - 15, exponent, where); // 4 and 15 both mean 1 L
        }
        else
        {
            TEST_ASSERT_FALSE_MESSAGE(known, where);
            TEST_ASSERT_EQUAL_INT8_MESSAGE(99, exponent, where);
        }
    }
}

void test_pulse_value_is_read_from_byte_46(void)
{
    // Every captured water meter is at 1 L per pulse (code 4).
    for (const Fixture &fx : load_fixtures().fixtures)
    {
        radian_primary_data out;
        TEST_ASSERT_TRUE_MESSAGE(radian_parse_primary_data(fx.decoded.data(), fx.decoded.size(), &out),
                                 fx.name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(out.has_pulse_value, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(4, out.pulse_value, fx.name.c_str());
    }

    std::vector<uint8_t> frame = home_002();
    frame[46] = 5;
    radian_primary_data out;
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_UINT8(5, out.pulse_value);

    // Not decoded unless the frame reaches the read counter, like the battery.
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), 48, &out));
    TEST_ASSERT_FALSE(out.has_pulse_value);
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), 49, &out));
    TEST_ASSERT_TRUE(out.has_pulse_value);
}

// ---------------------------------------------------------------------------
// Index 0
// ---------------------------------------------------------------------------

void test_an_index_of_zero_is_a_reading(void)
{
    std::vector<uint8_t> frame = home_002();
    frame[18] = frame[19] = frame[20] = frame[21] = 0;

    radian_primary_data out;
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_UINT32(0, out.volume);
    TEST_ASSERT_EQUAL_UINT8(92, out.battery_left);
    TEST_ASSERT_TRUE(out.history_available);
}

// ---------------------------------------------------------------------------
// Monthly indexes of 0
// ---------------------------------------------------------------------------

void test_recorded_months_skip_months_that_were_not_recorded(void)
{
    uint32_t recorded[13];

    // A module fitted four months ago: the oldest nine months are 0.
    const uint32_t fitted[13] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 500, 510, 525, 530};
    TEST_ASSERT_EQUAL_INT(4, radian_recorded_months(fitted, 13, recorded));
    const uint32_t fitted_expected[13] = {500, 510, 525, 530};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(fitted_expected, recorded, 13);

    // A month missing in the middle is skipped; the later months still count.
    const uint32_t gap[13] = {100, 150, 0, 400, 500};
    TEST_ASSERT_EQUAL_INT(4, radian_recorded_months(gap, 13, recorded));
    const uint32_t gap_expected[13] = {100, 150, 400, 500};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(gap_expected, recorded, 13);

    // Only the first @p months entries are looked at.
    TEST_ASSERT_EQUAL_INT(2, radian_recorded_months(gap, 3, recorded));

    const uint32_t none[13] = {};
    TEST_ASSERT_EQUAL_INT(0, radian_recorded_months(none, 13, recorded));
}

void test_reading_bounds_ignore_months_that_were_not_recorded(void)
{
    // Three recorded months, 10 a month. The step up from the unrecorded 0 is
    // not usage, so 5000 in the current month is still a 500-fold spike.
    const uint32_t fitted[13] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 500100, 500110, 500120};
    TEST_ASSERT_FALSE(radian_reading_within_history_bounds(500120 + 5000, fitted, 13, 100));
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(500120 + 1000, fitted, 13, 100));

    // One recorded month is not enough to judge.
    const uint32_t one[13] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 500120};
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(900000000, one, 13, 100));
}

// ---------------------------------------------------------------------------
// Unset meter clock and wake hours (#247)
// ---------------------------------------------------------------------------

void test_year_0_with_weekday_0_is_an_unset_clock(void)
{
    // 6.4: year 0 with weekday 0 means the clock was never set. The reading stays.
    std::vector<uint8_t> frame = home_002();
    frame[26] = 0;
    frame[27] = 0;

    radian_primary_data out;
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_UINT32(799640, out.volume);
    TEST_ASSERT_FALSE(out.clock_valid);
    TEST_ASSERT_TRUE(out.clock_unset);

    // Also when the rest of the clock is zero, as a never-set clock may read.
    std::memset(&frame[24], 0, 7);
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), frame.size(), &out));
    TEST_ASSERT_FALSE(out.clock_valid);
    TEST_ASSERT_TRUE(out.clock_unset);

    // Year 0 on a working weekday, or weekday 0 (open every day) in a real year, is a set clock.
    frame = home_002();
    frame[26] = 0;
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), frame.size(), &out));
    TEST_ASSERT_TRUE(out.clock_valid);
    TEST_ASSERT_FALSE(out.clock_unset);

    frame = home_002();
    frame[27] = 0;
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), frame.size(), &out));
    TEST_ASSERT_TRUE(out.clock_valid);
    TEST_ASSERT_FALSE(out.clock_unset);

    // A frame too short to hold the clock says nothing about it.
    frame[26] = 0;
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame.data(), 30, &out));
    TEST_ASSERT_FALSE(out.clock_unset);
}

void test_no_capture_has_an_unset_clock_or_wake_hours_the_wrong_way_round(void)
{
    // Neither #247 check may touch a reply that is valid today.
    const std::vector<Frame> frames = crc_valid_frames();
    TEST_ASSERT_TRUE_MESSAGE(frames.size() >= 10, "fixtures not found");

    for (const Frame &frame : frames)
    {
        radian_primary_data out;
        TEST_ASSERT_TRUE_MESSAGE(radian_parse_primary_data(frame.bytes.data(), frame.bytes.size(), &out),
                                 frame.name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(out.clock_valid, frame.name.c_str());
        TEST_ASSERT_FALSE_MESSAGE(out.clock_unset, frame.name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(out.time_start <= out.time_end, frame.name.c_str());
    }
}
