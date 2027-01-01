/**
 * @file test_reply_frames.cpp
 * @brief Parsers for the 0x70 and 0x6A replies (#198)
 *
 * One water meter answered each of these reads on 1 January 2027, but those
 * replies are not stored as fixtures, so each reply here is built
 * field by field from docs/protocol/RADIAN_READ_PROTOCOL.md (sections 5.4,
 * 6.2 and 6.4), every field with its own value, and parsed back. The PR #165
 * frames are synthetic too and are used only as a consistency check with that
 * independent work.
 */

#include <unity.h>

#include <cstring>
#include <vector>

#include "core/crc_kermit.h"
#include "core/radian_parser.h"
#include "fixtures/full_fdr/pr165_synthetic.h"

namespace
{
    /// A reply of @p len bytes with byte 16 (status) and the rest zero, for
    /// the fields to be written into. Envelope as section 4.1; CRC set later.
    std::vector<uint8_t> blank_reply(size_t len)
    {
        std::vector<uint8_t> frame(len, 0);
        const uint8_t envelope[16] = {0, 0x11, 0x00, 0x45, 0x20, 0x0A, 0x50, 0x14,
                                      0x00, 0x45, 0x63, 0x12, 0xD6, 0x87, 0x00, 0x01};
        std::memcpy(frame.data(), envelope, sizeof(envelope));
        frame[0] = (uint8_t)len;
        return frame;
    }

    void seal(std::vector<uint8_t> &frame)
    {
        const size_t len = frame.size();
        const uint16_t crc = crc_kermit(frame.data(), len - 2);
        frame[len - 2] = (uint8_t)(crc >> 8);
        frame[len - 1] = (uint8_t)(crc & 0xFF);
    }

    void put_le(std::vector<uint8_t> &frame, size_t offset, uint32_t value, size_t n)
    {
        for (size_t i = 0; i < n; i++)
        {
            frame[offset + i] = (uint8_t)(value >> (8 * i));
        }
    }

    /// 15/06/2026 10:20:30, a Monday, in the packed form (6.4), with the unused
    /// bits 29 to 31 set.
    void put_packed_clock(std::vector<uint8_t> &frame, size_t offset)
    {
        const uint32_t word = 30u | (20u << 6) | (10u << 12) | (15u << 17) | (1u << 22) | (6u << 25) | (7u << 29);
        put_le(frame, offset, word, 4);
        frame[offset + 4] = 26;
    }

    void assert_packed_clock(const radian_packed_clock &clock)
    {
        TEST_ASSERT_EQUAL_UINT8(30, clock.second);
        TEST_ASSERT_EQUAL_UINT8(20, clock.minute);
        TEST_ASSERT_EQUAL_UINT8(10, clock.hour);
        TEST_ASSERT_EQUAL_UINT8(15, clock.day);
        TEST_ASSERT_EQUAL_UINT8(1, clock.weekday);
        TEST_ASSERT_EQUAL_UINT8(6, clock.month);
        TEST_ASSERT_EQUAL_UINT8(26, clock.year);
    }

    /// FDR settings: start hour 5, start day 15, daily, turn factor x100,
    /// resolution 3 (uint8 values), with the unused bit 7 of byte 1 set.
    void put_fdr_settings(std::vector<uint8_t> &frame, size_t offset)
    {
        frame[offset] = 5;
        frame[offset + 1] = (uint8_t)(15 | (2 << 5) | 0x80);
        frame[offset + 2] = (uint8_t)(2 | (3 << 4));
    }

    void assert_fdr_settings(const radian_fdr_settings &settings)
    {
        TEST_ASSERT_EQUAL_UINT8(5, settings.start_hour);
        TEST_ASSERT_EQUAL_UINT8(15, settings.start_day);
        TEST_ASSERT_EQUAL_UINT8(2, settings.period);
        TEST_ASSERT_EQUAL_UINT8(2, settings.turn_factor);
        TEST_ASSERT_EQUAL_UINT8(3, settings.resolution);
    }

    /// "ABCDEFGHIJKL" stored reversed, as meters store IDs (6.4).
    void put_meter_id(std::vector<uint8_t> &frame, size_t offset)
    {
        const char *id = "ABCDEFGHIJKL";
        for (size_t i = 0; i < 12; i++)
        {
            frame[offset + 11 - i] = (uint8_t)id[i];
        }
    }

    void fill(std::vector<uint8_t> &frame, size_t offset, size_t n, uint8_t first)
    {
        for (size_t i = 0; i < n; i++)
        {
            frame[offset + i] = (uint8_t)(first + i);
        }
    }

    void assert_counts_up(const uint8_t *bytes, size_t n, uint8_t first)
    {
        for (size_t i = 0; i < n; i++)
        {
            TEST_ASSERT_EQUAL_HEX8((uint8_t)(first + i), bytes[i]);
        }
    }
}

void test_wake_profile_reply_fields(void)
{
    // 0x6A block 3: status, opening hour, closing hour, weekday mask (5.4, 6.4).
    std::vector<uint8_t> frame = blank_reply(22);
    frame[16] = 0;
    frame[17] = 6;
    frame[18] = 18;
    frame[19] = 0x9F; // Monday to Friday, and the unused bit 7
    seal(frame);

    radian_wake_profile_reply reply;
    TEST_ASSERT_TRUE(radian_parse_wake_profile_reply(frame.data(), frame.size(), &reply));
    TEST_ASSERT_EQUAL_UINT8(0, reply.status);
    TEST_ASSERT_EQUAL_UINT8(6, reply.wake.opening_hour);
    TEST_ASSERT_EQUAL_UINT8(18, reply.wake.closing_hour);
    TEST_ASSERT_EQUAL_HEX8(0x1F, reply.wake.weekday_mask);
}

void test_current_flow_reply_fields(void)
{
    // 0x6A block 36: status, then a 4-byte little-endian value (section 9).
    std::vector<uint8_t> frame = blank_reply(23);
    frame[16] = 0x05;
    put_le(frame, 17, 0x12345678, 4);
    seal(frame);

    radian_current_flow_reply reply;
    TEST_ASSERT_TRUE(radian_parse_current_flow_reply(frame.data(), frame.size(), &reply));
    TEST_ASSERT_EQUAL_UINT8(0x05, reply.status); // passed on, not judged
    TEST_ASSERT_EQUAL_HEX32(0x12345678, reply.current_flow);
}

void test_frame1_fields(void)
{
    std::vector<uint8_t> frame = blank_reply(129);
    frame[16] = 0x31; // status: passed on, not judged
    put_le(frame, 17, 874954, 4);
    put_packed_clock(frame, 21);
    frame[26] = 7;
    frame[27] = 19;
    frame[28] = 0x3F; // Monday to Saturday
    frame[29] = 2;    // group
    frame[30] = 7;    // water
    frame[31] = 4;    // 1 L per pulse
    frame[32] = 87;   // battery
    put_le(frame, 33, 0x1234, 2);
    put_fdr_settings(frame, 35);
    put_le(frame, 38, 0xA5C30F, 3);
    put_meter_id(frame, 41);
    frame[53] = 177;
    frame[54] = 3;
    put_le(frame, 55, 4321, 4);
    put_le(frame, 59, 0x2001, 2);
    fill(frame, 61, 14, 0x80);
    put_le(frame, 75, 870000, 4);
    fill(frame, 79, 48, 0x10);
    seal(frame);

    radian_frame1 out;
    TEST_ASSERT_TRUE(radian_parse_frame1(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_HEX8(0x31, out.status);
    TEST_ASSERT_EQUAL_UINT32(874954, out.index);
    assert_packed_clock(out.clock);
    TEST_ASSERT_EQUAL_UINT8(7, out.wake.opening_hour);
    TEST_ASSERT_EQUAL_UINT8(19, out.wake.closing_hour);
    TEST_ASSERT_EQUAL_HEX8(0x3F, out.wake.weekday_mask);
    TEST_ASSERT_EQUAL_UINT8(2, out.group);
    TEST_ASSERT_EQUAL_UINT8(7, out.medium);
    TEST_ASSERT_EQUAL_UINT8(4, out.pulse_value);
    TEST_ASSERT_EQUAL_UINT8(87, out.battery_left);
    TEST_ASSERT_EQUAL_HEX16(0x1234, out.leak_threshold);
    assert_fdr_settings(out.fdr_settings);
    TEST_ASSERT_EQUAL_HEX32(0xA5C30F, out.alarms);
    TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJKL", out.meter_id);
    TEST_ASSERT_EQUAL_UINT8(177, out.reads_counter);
    TEST_ASSERT_EQUAL_UINT8(3, out.config_counter);
    TEST_ASSERT_EQUAL_UINT32(4321, out.backflow_index);
    TEST_ASSERT_EQUAL_HEX16(0x2001, out.backflow_flags);
    assert_counts_up(out.leak_days, 14, 0x80);
    TEST_ASSERT_EQUAL_UINT32(870000, out.fdr_global_index);
    assert_counts_up(out.fdr, 48, 0x10);
}

void test_frame7_fields_at_both_lengths(void)
{
    // 135 bytes in the apps, 137 in the PR #165 author's report and our 1 January 2027 capture (6.2).
    for (size_t len : {(size_t)135, (size_t)137})
    {
        std::vector<uint8_t> frame = blank_reply(len);
        frame[16] = 0x32;
        put_le(frame, 17, 123456, 4);
        frame[21] = 22; // cold water
        frame[22] = 5;  // 10 L per pulse
        put_fdr_settings(frame, 23);
        put_le(frame, 26, 0x010203, 3);
        put_le(frame, 29, 77, 4);
        put_le(frame, 33, 0x3FFF, 2);
        put_le(frame, 35, 120000, 4);
        fill(frame, 39, 88, 0x20);
        fill(frame, 127, 6, 0xF0);
        seal(frame);

        radian_frame7 out;
        TEST_ASSERT_TRUE(radian_parse_frame7(frame.data(), frame.size(), &out));
        TEST_ASSERT_EQUAL_UINT8((uint8_t)len, out.length);
        TEST_ASSERT_EQUAL_HEX8(0x32, out.status);
        TEST_ASSERT_EQUAL_UINT32(123456, out.index);
        TEST_ASSERT_EQUAL_UINT8(22, out.medium);
        TEST_ASSERT_EQUAL_UINT8(5, out.pulse_value);
        assert_fdr_settings(out.fdr_settings);
        TEST_ASSERT_EQUAL_HEX32(0x010203, out.alarms);
        TEST_ASSERT_EQUAL_UINT32(77, out.backflow_index);
        TEST_ASSERT_EQUAL_HEX16(0x3FFF, out.backflow_flags);
        TEST_ASSERT_EQUAL_UINT32(120000, out.fdr_global_index);
        assert_counts_up(out.fdr, 88, 0x20);
        assert_counts_up(out.water_flags, 6, 0xF0);
    }
}

void test_frame8_fields(void)
{
    std::vector<uint8_t> frame = blank_reply(139);
    frame[16] = 0x33;
    frame[17] = 3;
    frame[18] = 84;
    put_le(frame, 19, 0x1234, 2);
    frame[21] = 9;
    frame[22] = 2;
    fill(frame, 23, 14, 0x81);
    fill(frame, 37, 92, 0x01);
    put_le(frame, 129, 110000, 4);
    put_le(frame, 133, 115000, 4);
    seal(frame);

    radian_frame8 out;
    TEST_ASSERT_TRUE(radian_parse_frame8(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_HEX8(0x33, out.status);
    TEST_ASSERT_EQUAL_UINT8(3, out.group);
    TEST_ASSERT_EQUAL_UINT8(84, out.battery_left);
    TEST_ASSERT_EQUAL_HEX16(0x1234, out.leak_threshold);
    TEST_ASSERT_EQUAL_UINT8(9, out.reads_counter);
    TEST_ASSERT_EQUAL_UINT8(2, out.config_counter);
    assert_counts_up(out.leak_days, 14, 0x81);
    assert_counts_up(out.fdr, 92, 0x01);
    TEST_ASSERT_EQUAL_UINT32(110000, out.time_of_use_index);
    TEST_ASSERT_EQUAL_UINT32(115000, out.billing_index);
}

void test_reply_parsers_need_the_exact_length(void)
{
    // A one-byte error reply, the wrong frame or a frame cut short is not parsed,
    // and neither is a valid frame with no result to fill.
    struct Case
    {
        size_t len;
        bool (*parse)(const uint8_t *, size_t);
        bool (*parse_without_result)(const uint8_t *, size_t);
    };
    static const Case cases[] = {
        {22, [](const uint8_t *f, size_t n) { radian_wake_profile_reply r; return radian_parse_wake_profile_reply(f, n, &r); },
         [](const uint8_t *f, size_t n) { return radian_parse_wake_profile_reply(f, n, nullptr); }},
        {23, [](const uint8_t *f, size_t n) { radian_current_flow_reply r; return radian_parse_current_flow_reply(f, n, &r); },
         [](const uint8_t *f, size_t n) { return radian_parse_current_flow_reply(f, n, nullptr); }},
        {129, [](const uint8_t *f, size_t n) { radian_frame1 r; return radian_parse_frame1(f, n, &r); },
         [](const uint8_t *f, size_t n) { return radian_parse_frame1(f, n, nullptr); }},
        {135, [](const uint8_t *f, size_t n) { radian_frame7 r; return radian_parse_frame7(f, n, &r); },
         [](const uint8_t *f, size_t n) { return radian_parse_frame7(f, n, nullptr); }},
        {139, [](const uint8_t *f, size_t n) { radian_frame8 r; return radian_parse_frame8(f, n, &r); },
         [](const uint8_t *f, size_t n) { return radian_parse_frame8(f, n, nullptr); }},
    };
    for (const Case &c : cases)
    {
        std::vector<uint8_t> frame = blank_reply(c.len + 4);
        frame[0] = (uint8_t)c.len;
        TEST_ASSERT_TRUE(c.parse(frame.data(), frame.size()));
        TEST_ASSERT_TRUE(c.parse(frame.data(), c.len));
        TEST_ASSERT_FALSE(c.parse_without_result(frame.data(), frame.size()));
        TEST_ASSERT_FALSE(c.parse(frame.data(), c.len - 1)); // not all decoded
        TEST_ASSERT_FALSE(c.parse(nullptr, frame.size()));
        for (uint8_t other : {(uint8_t)19, (uint8_t)(c.len - 1), (uint8_t)(c.len + 1)})
        {
            frame[0] = other;
            TEST_ASSERT_FALSE(c.parse(frame.data(), frame.size()));
        }
    }

    // A rejected frame leaves nothing behind in the result.
    std::vector<uint8_t> frame = blank_reply(22);
    frame[17] = 6;
    frame[0] = 21;
    radian_wake_profile_reply reply;
    std::memset(&reply, 0xAA, sizeof(reply));
    TEST_ASSERT_FALSE(radian_parse_wake_profile_reply(frame.data(), frame.size(), &reply));
    TEST_ASSERT_EQUAL_UINT8(0, reply.wake.opening_hour);
}

void test_frame1_meter_id_follows_the_meter_id_rules(void)
{
    // As the 0x40 meter ID: NUL padding trimmed, a control byte empties it.
    std::vector<uint8_t> frame = blank_reply(129);
    const char *id = "  CYBLE";
    for (size_t i = 0; i < 7; i++)
    {
        frame[41 + 11 - i] = (uint8_t)id[i];
    }
    radian_frame1 out;
    TEST_ASSERT_TRUE(radian_parse_frame1(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_STRING("CYBLE", out.meter_id);

    frame[45] = 0x07;
    TEST_ASSERT_TRUE(radian_parse_frame1(frame.data(), frame.size(), &out));
    TEST_ASSERT_EQUAL_STRING("", out.meter_id);
}

void test_pr165_synthetic_frames_parse_as_their_readme_says(void)
{
    // Consistency check only: these frames are synthetic (pr165_synthetic.h).
    TEST_ASSERT_TRUE(radian_validate_crc(kPr165Frame7, sizeof(kPr165Frame7)));
    TEST_ASSERT_TRUE(radian_validate_crc(kPr165Frame8, sizeof(kPr165Frame8)));
    TEST_ASSERT_TRUE(radian_reply_kind(kPr165Frame7, sizeof(kPr165Frame7)) == RadianReplyKind::Data);
    TEST_ASSERT_TRUE(radian_reply_kind(kPr165Frame8, sizeof(kPr165Frame8)) == RadianReplyKind::Data);
    TEST_ASSERT_TRUE(radian_reply_is_from_meter(kPr165Frame7, sizeof(kPr165Frame7), kPr165MeterYear, kPr165MeterSerial));
    TEST_ASSERT_TRUE(radian_reply_is_from_meter(kPr165Frame8, sizeof(kPr165Frame8), kPr165MeterYear, kPr165MeterSerial));

    radian_frame7 f7;
    TEST_ASSERT_TRUE(radian_parse_frame7(kPr165Frame7, sizeof(kPr165Frame7), &f7));
    TEST_ASSERT_EQUAL_UINT8(137, f7.length);
    TEST_ASSERT_EQUAL_UINT8(0, f7.status);
    TEST_ASSERT_EQUAL_UINT32(123456, f7.index);
    TEST_ASSERT_EQUAL_HEX8(0x16, f7.medium);
    TEST_ASSERT_EQUAL_UINT8(4, f7.pulse_value);
    TEST_ASSERT_EQUAL_UINT8(0, f7.fdr_settings.start_hour);
    TEST_ASSERT_EQUAL_UINT8(1, f7.fdr_settings.start_day);
    TEST_ASSERT_EQUAL_UINT8(0, f7.fdr_settings.period);
    TEST_ASSERT_EQUAL_UINT8(0, f7.fdr_settings.turn_factor);
    TEST_ASSERT_EQUAL_UINT8(0, f7.fdr_settings.resolution);
    TEST_ASSERT_EQUAL_UINT32(120000, f7.fdr_global_index);

    radian_frame8 f8;
    TEST_ASSERT_TRUE(radian_parse_frame8(kPr165Frame8, sizeof(kPr165Frame8), &f8));
    TEST_ASSERT_EQUAL_UINT8(0, f8.status);
    TEST_ASSERT_EQUAL_UINT8(3, f8.group);
    TEST_ASSERT_EQUAL_UINT8(84, f8.battery_left);
    TEST_ASSERT_EQUAL_UINT32(110000, f8.time_of_use_index);
    TEST_ASSERT_EQUAL_UINT32(115000, f8.billing_index);
}
