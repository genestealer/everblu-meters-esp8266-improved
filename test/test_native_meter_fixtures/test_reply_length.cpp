/**
 * @file test_reply_length.cpp
 * @brief Replies of any length: capture size, length byte, acknowledgement and error replies
 *
 * #198 (Protocol refactor: variable receive length and new reads). The receiver
 * reads a reply's length byte while the reply arrives and captures that frame
 * rather than a fixed 124 bytes. The full 0x40 reply and the acknowledgement
 * must be captured exactly as before. The driver side is tested against the
 * simulated radio in test_native_cc1101_link/test_cc1101_read.cpp.
 */

#include <unity.h>

#include <cstring>
#include <vector>

#include "core/crc_kermit.h"
#include "core/radian_decoder.h"
#include "core/radian_parser.h"
#include "fixture_files.h"

namespace
{
    constexpr uint8_t kYear = 20;
    constexpr uint32_t kSerial = 1234567;

    /// Oversampled stream as the meter sends it, from data bit 0 of the first
    /// byte: 8 data bits (least significant first), 2 stop bits and a quarter-bit
    /// idle, then the next start bit. Mark after the last byte, to the end.
    std::vector<uint8_t> meterStream(const std::vector<uint8_t> &frame, size_t mark_samples = 64)
    {
        std::vector<uint8_t> samples;
        auto level = [&samples](int value, int count) {
            for (int i = 0; i < count; i++)
                samples.push_back((uint8_t)value);
        };
        for (size_t n = 0; n < frame.size(); n++)
        {
            if (n > 0)
                level(0, 4);
            for (int bit = 0; bit < 8; bit++)
                level((frame[n] >> bit) & 1, 4);
            level(1, 9);
        }
        level(1, (int)mark_samples);

        std::vector<uint8_t> out((samples.size() + 7) / 8, 0xFF);
        for (size_t i = 0; i < samples.size(); i++)
        {
            if (!samples[i])
                out[i / 8] = (uint8_t)(out[i / 8] & ~(0x80 >> (i % 8)));
        }
        return out;
    }

    /// A frame from the test meter to our reader, with its length byte and CRC.
    std::vector<uint8_t> frameFrom(uint8_t control, const std::vector<uint8_t> &payload, uint32_t serial = kSerial)
    {
        std::vector<uint8_t> frame = {0, control, 0x00, 0x45, 0x20, 0x0A, 0x50, 0x14,
                                      0x00, 0x45, kYear, (uint8_t)(serial >> 16), (uint8_t)(serial >> 8),
                                      (uint8_t)serial, 0x00, 0x06};
        frame.insert(frame.end(), payload.begin(), payload.end());
        frame[0] = (uint8_t)(frame.size() + 2);
        const uint16_t crc = crc_kermit(frame.data(), frame.size());
        frame.push_back((uint8_t)(crc >> 8));
        frame.push_back((uint8_t)(crc & 0xFF));
        return frame;
    }

    /// The receiver's sizing before #198: 12 bits a byte plus one byte, 4x oversampled.
    uint16_t fixedCapture(unsigned frame_len)
    {
        return (uint16_t)(((frame_len * 12) / 8 + 1) * 4);
    }
}

void test_capture_keeps_the_full_reply_and_the_ack_as_before(void)
{
    TEST_ASSERT_EQUAL_UINT16(748, radian_rx_capture_bytes(124, 124));
    TEST_ASSERT_EQUAL_UINT16(fixedCapture(124), radian_rx_capture_bytes(124, 124));
    // The data frame follows the acknowledgement: no extra listening after it.
    TEST_ASSERT_EQUAL_UINT16(112, radian_rx_capture_bytes(RADIAN_ACK_FRAME_LEN, 124));
    TEST_ASSERT_EQUAL_UINT16(112, radian_rx_capture_bytes(RADIAN_ACK_FRAME_LEN, 139));
}

void test_capture_follows_other_lengths_up_to_the_longest(void)
{
    // An error reply and a 0x40 reply without its tail get 8 bytes more.
    TEST_ASSERT_EQUAL_UINT16(fixedCapture(19 + 8), radian_rx_capture_bytes(19, 124));
    TEST_ASSERT_EQUAL_UINT16(fixedCapture(52 + 8), radian_rx_capture_bytes(52, 124));
    // Never more than the longest frame expected.
    TEST_ASSERT_EQUAL_UINT16(fixedCapture(124), radian_rx_capture_bytes(120, 124));
    TEST_ASSERT_EQUAL_UINT16(fixedCapture(137), radian_rx_capture_bytes(129, 139));
    TEST_ASSERT_EQUAL_UINT16(fixedCapture(139), radian_rx_capture_bytes(135, 139));
    TEST_ASSERT_EQUAL_UINT16(fixedCapture(139), radian_rx_capture_bytes(139, 139));
}

void test_peek_reads_the_length_byte_of_every_capture(void)
{
    // The driver peeks once 16 raw bytes are in. That must already give the
    // first byte a full decode gives, for every capture, damaged ones included.
    const RawFixtureLoadResult loaded = load_raw_fixtures();
    TEST_ASSERT_TRUE_MESSAGE(loaded.fixtures.size() >= 10, "raw fixtures not found");

    for (const RawFixture &fx : loaded.fixtures)
    {
        uint8_t decoded[200];
        TEST_ASSERT_TRUE(radian_decode_4bitpbit(fx.raw.data(), (int)fx.raw.size(), decoded, sizeof(decoded)) > 0);
        for (int prefix = 16; prefix <= 64; prefix++)
        {
            uint8_t length = 0;
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, radian_peek_frame_length(fx.raw.data(), prefix, &length), fx.name.c_str());
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(decoded[0], length, fx.name.c_str());
        }
    }
}

void test_peek_waits_for_a_whole_first_byte(void)
{
    const std::vector<uint8_t> stream = meterStream(frameFrom(0x11, {0x00, 0x01, 0x02}));
    uint8_t length = 0xAA;

    // 4 raw bytes are 8 bits: not yet the length byte and its stop bits.
    TEST_ASSERT_EQUAL_INT(0, radian_peek_frame_length(stream.data(), 4, &length));
    TEST_ASSERT_EQUAL_HEX8(0xAA, length);
    TEST_ASSERT_EQUAL_INT(0, radian_peek_frame_length(stream.data(), (int)stream.size(), nullptr));
    TEST_ASSERT_EQUAL_INT(0, radian_peek_frame_length(nullptr, 16, &length));

    TEST_ASSERT_EQUAL_INT(1, radian_peek_frame_length(stream.data(), 16, &length));
    TEST_ASSERT_EQUAL_UINT8(21, length);
}

void test_decode_to_end_counts_a_last_byte_held_at_mark(void)
{
    // The meter holds mark after its acknowledgement, so no start bit closes
    // the last byte. Every value of that byte, whatever its top bits.
    for (unsigned value = 0; value < 256; value++)
    {
        const std::vector<uint8_t> frame = {0x55, 0xAA, (uint8_t)value};
        const std::vector<uint8_t> stream = meterStream(frame);
        uint8_t plain[8];
        uint8_t to_end[8];

        TEST_ASSERT_EQUAL_UINT8(2, radian_decode_4bitpbit(stream.data(), (int)stream.size(), plain, sizeof(plain)));
        TEST_ASSERT_EQUAL_UINT8(3, radian_decode_4bitpbit_to_end(stream.data(), (int)stream.size(), to_end, sizeof(to_end)));
        TEST_ASSERT_EQUAL_HEX8_ARRAY(frame.data(), to_end, frame.size());
    }
}

void test_decode_to_end_needs_both_stop_bits(void)
{
    // 0x55 and 0xAA take 86 samples, 0xFF's start bit 4 more. Its data bits end
    // at sample 122: a capture cut at 120 samples has no stop bits for it.
    const std::vector<uint8_t> frame = {0x55, 0xAA, 0xFF};
    const std::vector<uint8_t> stream = meterStream(frame, 0);
    uint8_t decoded[8];

    TEST_ASSERT_EQUAL_UINT8(2, radian_decode_4bitpbit_to_end(stream.data(), 120 / 8, decoded, sizeof(decoded)));
    TEST_ASSERT_EQUAL_UINT8(3, radian_decode_4bitpbit_to_end(stream.data(), (int)stream.size(), decoded, sizeof(decoded)));

    // Five bytes: the last one's data bits start at sample 180. Cut at 216
    // samples it has 8 data bits and one stop bit: still not a whole byte.
    const std::vector<uint8_t> five = meterStream({0x55, 0xAA, 0x55, 0xAA, 0xFF}, 0);
    TEST_ASSERT_EQUAL_UINT8(4, radian_decode_4bitpbit_to_end(five.data(), 216 / 8, decoded, sizeof(decoded)));
    TEST_ASSERT_EQUAL_UINT8(5, radian_decode_4bitpbit_to_end(five.data(), (int)five.size(), decoded, sizeof(decoded)));
}

void test_decode_to_end_closes_only_a_run_of_mark(void)
{
    // The capture ends in the start bit and zero data bits of a second byte:
    // nothing is added to what the plain decoder gives.
    const std::vector<uint8_t> stream = meterStream({0x55, 0x00}, 0);
    uint8_t plain[8];
    uint8_t to_end[8];

    TEST_ASSERT_EQUAL_UINT8(radian_decode_4bitpbit(stream.data(), 72 / 8, plain, sizeof(plain)),
                            radian_decode_4bitpbit_to_end(stream.data(), 72 / 8, to_end, sizeof(to_end)));
}

void test_decode_to_end_matches_the_plain_decode_on_every_capture(void)
{
    const RawFixtureLoadResult loaded = load_raw_fixtures();
    TEST_ASSERT_TRUE_MESSAGE(loaded.fixtures.size() >= 10, "raw fixtures not found");

    for (const RawFixture &fx : loaded.fixtures)
    {
        uint8_t plain[200];
        uint8_t to_end[200];
        const uint8_t n_plain = radian_decode_4bitpbit(fx.raw.data(), (int)fx.raw.size(), plain, sizeof(plain));
        const uint8_t n_to_end = radian_decode_4bitpbit_to_end(fx.raw.data(), (int)fx.raw.size(), to_end, sizeof(to_end));

        TEST_ASSERT_TRUE_MESSAGE(n_to_end == n_plain || n_to_end == n_plain + 1, fx.name.c_str());
        TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(plain, to_end, n_plain, fx.name.c_str());
    }
}

void test_reply_kind_follows_length_and_control(void)
{
    const std::vector<uint8_t> ack = frameFrom(RADIAN_CONTROL_ACK, {});
    const std::vector<uint8_t> error = frameFrom(RADIAN_CONTROL_DATA, {0x04});
    const std::vector<uint8_t> data = frameFrom(RADIAN_CONTROL_DATA, {0x01, 0x02});

    TEST_ASSERT_EQUAL_UINT8(18, ack[0]);
    TEST_ASSERT_TRUE(radian_reply_kind(ack.data(), ack.size()) == RadianReplyKind::Ack);
    TEST_ASSERT_TRUE(radian_reply_kind(error.data(), error.size()) == RadianReplyKind::Error);
    TEST_ASSERT_TRUE(radian_reply_kind(data.data(), data.size()) == RadianReplyKind::Data);

    // Bytes after the frame do not change it; a frame cut short is not a frame.
    std::vector<uint8_t> padded = error;
    padded.resize(124, 0x5A);
    TEST_ASSERT_TRUE(radian_reply_kind(padded.data(), padded.size()) == RadianReplyKind::Error);
    TEST_ASSERT_TRUE(radian_reply_kind(data.data(), data.size() - 1) == RadianReplyKind::Invalid);

    // A control byte that does not go with the length.
    std::vector<uint8_t> frame = frameFrom(RADIAN_CONTROL_ACK, {0x04});
    TEST_ASSERT_TRUE(radian_reply_kind(frame.data(), frame.size()) == RadianReplyKind::Invalid);
    frame = frameFrom(RADIAN_CONTROL_DATA, {});
    TEST_ASSERT_TRUE(radian_reply_kind(frame.data(), frame.size()) == RadianReplyKind::Invalid);
    frame = frameFrom(0x10, {0x40});
    TEST_ASSERT_TRUE(radian_reply_kind(frame.data(), frame.size()) == RadianReplyKind::Invalid);

    // No length byte, too short or nothing at all.
    frame = frameFrom(RADIAN_CONTROL_DATA, {0x01, 0x02});
    frame[0] = 0;
    TEST_ASSERT_TRUE(radian_reply_kind(frame.data(), frame.size()) == RadianReplyKind::Invalid);
    TEST_ASSERT_TRUE(radian_reply_kind(ack.data(), 17) == RadianReplyKind::Invalid);
    TEST_ASSERT_TRUE(radian_reply_kind(nullptr, 124) == RadianReplyKind::Invalid);
}

void test_reply_kind_of_every_valid_capture_is_data(void)
{
    const FixtureLoadResult loaded = load_fixtures();
    TEST_ASSERT_TRUE_MESSAGE(loaded.fixture_file_found, "fixtures not found");

    int checked = 0;
    for (const Fixture &fx : loaded.fixtures)
    {
        if (!fx.expected_crc_valid)
            continue;
        TEST_ASSERT_TRUE_MESSAGE(radian_reply_kind(fx.decoded.data(), fx.decoded.size()) == RadianReplyKind::Data,
                                 fx.name.c_str());
        checked++;
    }
    TEST_ASSERT_GREATER_THAN_INT(0, checked);
}

void test_ack_addresses_are_checked_like_a_reply(void)
{
    const std::vector<uint8_t> ack = frameFrom(RADIAN_CONTROL_ACK, {});

    TEST_ASSERT_TRUE(radian_frame_is_from_meter(ack.data(), ack.size(), kYear, kSerial));
    TEST_ASSERT_FALSE(radian_frame_is_from_meter(ack.data(), ack.size(), kYear, kSerial + 1));
    TEST_ASSERT_FALSE(radian_frame_is_from_meter(ack.data(), ack.size(), kYear + 1, kSerial));
    // Not a data frame, so never taken for a reading.
    TEST_ASSERT_FALSE(radian_reply_is_from_meter(ack.data(), ack.size(), kYear, kSerial));

    std::vector<uint8_t> other_reader = ack;
    other_reader[5] = 0x0B;
    TEST_ASSERT_FALSE(radian_frame_is_from_meter(other_reader.data(), other_reader.size(), kYear, kSerial));
    TEST_ASSERT_FALSE(radian_frame_is_from_meter(ack.data(), 13, kYear, kSerial));
}
