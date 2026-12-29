/**
 * @file test_send_guard.cpp
 * @brief The send allow-list must pass the 0x40 read request and nothing else
 *
 * Other RADIAN command codes change a meter (clock, index, settings, history,
 * firmware), and 0x40 is one bit away from several of them
 * (docs/protocol/RADIAN_READ_PROTOCOL.md, section 5.7). These tests try every
 * command code, every other length and every change to a fixed field, both on
 * the plain frame and on the line-coded buffer the radio is given.
 */

#include <unity.h>

#include <cstdio>
#include <cstring>

#include "core/crc_kermit.h"
#include "core/radian_send_guard.h"
#include "core/utils.h"

namespace
{
    constexpr size_t READ_LEN = 19;
    constexpr size_t COMMAND_BYTE = 16;

    // Meter address bytes 4 to 7: year, then the serial big-endian (section 2.1).
    bool is_address_byte(size_t pos)
    {
        return pos >= 4 && pos <= 7;
    }

    void set_crc(uint8_t *frame, size_t len)
    {
        const uint16_t crc = crc_kermit(frame, len - 2);
        frame[len - 2] = (uint8_t)(crc >> 8);
        frame[len - 1] = (uint8_t)(crc & 0xFF);
    }

    /// The bare 0x40 request for meter 16-0039185, built field by field from
    /// the protocol description (sections 4.1 and 4.3), with any command code.
    void make_request(uint8_t *frame, uint8_t command)
    {
        static const uint8_t request[READ_LEN] = {
            0x13, 0x10,                         // length, request
            0x00, 0x45, 16, 0x00, 0x99, 0x11,   // meter address: 16-0039185
            0x00, 0x45, 0x20, 0x0A, 0x50, 0x14, // reader address
            0x00, 0x0A,                         // bytes 14 and 15
            0x40,                               // command
            0x00, 0x00};                        // CRC
        std::memcpy(frame, request, READ_LEN);
        frame[COMMAND_BYTE] = command;
        set_crc(frame, READ_LEN);
    }

    /// Line-code a frame the way Make_Radian_Master_req() does.
    int encode(const uint8_t *frame, size_t len, uint8_t stop_bits, uint8_t *out)
    {
        static const uint8_t sync[9] = {0x50, 0x00, 0x00, 0x00, 0x03, 0xFF, 0xFF, 0xFF, 0xFF};
        std::memcpy(out, sync, sizeof(sync));
        uint8_t copy[64];
        std::memcpy(copy, frame, len);
        return (int)sizeof(sync) + encode2serial_1_3(copy, (int)len, out + sizeof(sync), stop_bits);
    }

    bool allowed_on_air(const uint8_t *frame, size_t len, uint8_t stop_bits)
    {
        uint8_t encoded[128] = {0};
        const int encoded_len = encode(frame, len, stop_bits, encoded);
        return radian_send_allowed_encoded(encoded, (size_t)encoded_len, stop_bits);
    }
}

void test_send_guard_allows_only_command_0x40(void)
{
    int allowed = 0;
    for (int command = 0; command < 256; command++)
    {
        uint8_t frame[READ_LEN];
        make_request(frame, (uint8_t)command);

        const bool expected = command == 0x40;
        char message[48];
        snprintf(message, sizeof(message), "command 0x%02X", command);
        TEST_ASSERT_EQUAL_MESSAGE(expected, radian_send_allowed(frame, READ_LEN), message);
        TEST_ASSERT_EQUAL_MESSAGE(expected, allowed_on_air(frame, READ_LEN, 3), message);
        TEST_ASSERT_EQUAL_MESSAGE(expected, allowed_on_air(frame, READ_LEN, 2), message);
        if (radian_send_allowed(frame, READ_LEN))
        {
            allowed++;
        }
    }
    TEST_ASSERT_EQUAL_INT(1, allowed);
}

void test_send_guard_refuses_a_0x40_request_of_any_other_length(void)
{
    // Grow or shrink the request, with the length byte and CRC kept consistent,
    // so only the length is wrong. 26 bytes is the 0x40 form with the 7-byte
    // time field (section 5.2), which the firmware does not send.
    for (size_t len = 3; len <= 40; len++)
    {
        if (len == READ_LEN)
        {
            continue;
        }
        uint8_t frame[64] = {0};
        make_request(frame, 0x40);
        frame[0] = (uint8_t)len;
        set_crc(frame, len);

        char message[32];
        snprintf(message, sizeof(message), "length %u", (unsigned)len);
        TEST_ASSERT_FALSE_MESSAGE(radian_send_allowed(frame, len), message);
        TEST_ASSERT_FALSE_MESSAGE(allowed_on_air(frame, len, 3), message);
    }

    // The right number of bytes with a length byte that says otherwise.
    uint8_t frame[READ_LEN];
    make_request(frame, 0x40);
    frame[0] = 0x14;
    set_crc(frame, READ_LEN);
    TEST_ASSERT_FALSE(radian_send_allowed(frame, READ_LEN));
    TEST_ASSERT_FALSE(allowed_on_air(frame, READ_LEN, 3));

    // A correct frame passed with the wrong length.
    make_request(frame, 0x40);
    TEST_ASSERT_FALSE(radian_send_allowed(frame, READ_LEN - 1));
    TEST_ASSERT_FALSE(radian_send_allowed(frame, 0));
    TEST_ASSERT_FALSE(radian_send_allowed(nullptr, READ_LEN));
}

void test_send_guard_refuses_any_change_to_a_fixed_field(void)
{
    // Every byte outside the meter address and CRC is fixed: length, control,
    // product code, reader address, bytes 14 and 15 and the command.
    for (size_t pos = 0; pos < READ_LEN - 2; pos++)
    {
        if (is_address_byte(pos))
        {
            continue;
        }
        for (int value = 0; value < 256; value++)
        {
            uint8_t frame[READ_LEN];
            make_request(frame, 0x40);
            if (frame[pos] == value)
            {
                continue;
            }
            frame[pos] = (uint8_t)value;
            set_crc(frame, READ_LEN);

            char message[40];
            snprintf(message, sizeof(message), "byte %u = 0x%02X", (unsigned)pos, value);
            TEST_ASSERT_FALSE_MESSAGE(radian_send_allowed(frame, READ_LEN), message);
            TEST_ASSERT_FALSE_MESSAGE(allowed_on_air(frame, READ_LEN, 3), message);
        }
    }
}

void test_send_guard_lets_only_the_meter_address_vary(void)
{
    for (size_t pos = 4; pos <= 7; pos++)
    {
        for (int value = 0; value < 256; value++)
        {
            uint8_t frame[READ_LEN];
            make_request(frame, 0x40);
            frame[pos] = (uint8_t)value;
            set_crc(frame, READ_LEN);

            char message[40];
            snprintf(message, sizeof(message), "byte %u = 0x%02X", (unsigned)pos, value);
            TEST_ASSERT_TRUE_MESSAGE(radian_send_allowed(frame, READ_LEN), message);
        }
    }
}

void test_send_guard_refuses_a_wrong_crc(void)
{
    for (size_t bit = 0; bit < 16; bit++)
    {
        uint8_t frame[READ_LEN];
        make_request(frame, 0x40);
        frame[READ_LEN - 2 + bit / 8] ^= (uint8_t)(1 << (bit % 8));
        TEST_ASSERT_FALSE(radian_send_allowed(frame, READ_LEN));
        TEST_ASSERT_FALSE(allowed_on_air(frame, READ_LEN, 3));
    }
}

void test_send_guard_allows_every_request_the_builder_makes(void)
{
    struct Identity
    {
        uint8_t year;
        uint32_t serial;
    };
    static const Identity identities[] = {
        {0, 0}, {16, 39185}, {21, 123456}, {99, 9999999}, {99, 0xFFFFFF}, {255, 0xFFFFFF}};

    for (const Identity &id : identities)
    {
        for (uint8_t stop_bits = 2; stop_bits <= 3; stop_bits++)
        {
            uint8_t encoded[128] = {0};
            const int len = Make_Radian_Master_req(encoded, id.year, id.serial, stop_bits);
            TEST_ASSERT_TRUE(radian_send_allowed_encoded(encoded, (size_t)len, stop_bits));

            // Told the wrong stop-bit count, the guard cannot read the frame.
            TEST_ASSERT_FALSE(radian_send_allowed_encoded(encoded, (size_t)len, (uint8_t)(5 - stop_bits)));
        }
    }
}

void test_send_guard_refuses_any_bit_flip_on_air(void)
{
    // Sync pattern, start and stop bits, data, CRC and trailing mark: a single
    // flipped bit anywhere either breaks the framing or changes the frame.
    for (uint8_t stop_bits = 2; stop_bits <= 3; stop_bits++)
    {
        uint8_t reference[128] = {0};
        const int len = Make_Radian_Master_req(reference, 16, 39185, stop_bits);
        for (int bit = 0; bit < len * 8; bit++)
        {
            uint8_t encoded[128];
            std::memcpy(encoded, reference, sizeof(encoded));
            encoded[bit / 8] ^= (uint8_t)(0x80 >> (bit % 8));

            char message[40];
            snprintf(message, sizeof(message), "%u stop bits, bit %d", (unsigned)stop_bits, bit);
            TEST_ASSERT_FALSE_MESSAGE(radian_send_allowed_encoded(encoded, (size_t)len, stop_bits), message);
        }
    }
}

void test_send_guard_refuses_a_short_or_padded_buffer(void)
{
    uint8_t encoded[128];
    std::memset(encoded, 0xFF, sizeof(encoded));
    const int len = Make_Radian_Master_req(encoded, 16, 39185, 3);

    TEST_ASSERT_TRUE(radian_send_allowed_encoded(encoded, (size_t)len, 3));
    for (int cut = 0; cut < len; cut++)
    {
        char message[24];
        snprintf(message, sizeof(message), "cut to %d bytes", cut);
        TEST_ASSERT_FALSE_MESSAGE(radian_send_allowed_encoded(encoded, (size_t)cut, 3), message);
    }
    TEST_ASSERT_FALSE(radian_send_allowed_encoded(encoded, (size_t)len + 1, 3)); // an extra 0xFF
    TEST_ASSERT_FALSE(radian_send_allowed_encoded(nullptr, (size_t)len, 3));

    // Only 2 or 3 stop bits are allowed, even for an otherwise correct request
    // encoded with the stop-bit count the guard is given.
    for (uint8_t stop_bits = 0; stop_bits <= 8; stop_bits++)
    {
        if (stop_bits == 2 || stop_bits == 3)
        {
            continue;
        }
        uint8_t frame[READ_LEN];
        make_request(frame, 0x40);
        char message[24];
        snprintf(message, sizeof(message), "%u stop bits", (unsigned)stop_bits);
        TEST_ASSERT_FALSE_MESSAGE(allowed_on_air(frame, READ_LEN, stop_bits), message);
    }
}
