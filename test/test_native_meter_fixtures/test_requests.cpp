/**
 * @file test_requests.cpp
 * @brief The read requests are built byte for byte as the protocol describes
 *
 * #198 (Protocol refactor: variable receive length and new reads) adds 0x70
 * frames 1, 7 and 8 and 0x6A blocks 3 and 36 to the bare 0x40 read
 * (docs/protocol/RADIAN_READ_PROTOCOL.md sections 4.1, 5.2 and 5.4). The
 * expected bytes below were written out from those sections, with the CRC
 * worked out separately (a CRC-16/KERMIT written for the purpose, which gives
 * the documented 0x40 example's 48 E6). Frames 7 and 8 for 21-0123456 also
 * match the requests in PR #165's synthetic fixture byte for byte.
 */

#include <unity.h>

#include <cstdio>
#include <cstring>

#include "core/radian_request.h"
#include "core/radian_send_guard.h"
#include "core/utils.h"

namespace
{
    void assert_request(RadianRequest request, uint8_t year, uint32_t serial, const uint8_t *expected, size_t len)
    {
        uint8_t frame[RADIAN_REQUEST_MAX_LEN + 8];
        std::memset(frame, 0xAA, sizeof(frame));
        TEST_ASSERT_EQUAL_UINT32((uint32_t)len, (uint32_t)radian_build_request(frame, request, year, serial));
        TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame, len);
        TEST_ASSERT_EQUAL_HEX8(0xAA, frame[len]); // nothing written past the frame
    }

    const RadianRequest kAllRequests[] = {RadianRequest::Read40, RadianRequest::Frame1, RadianRequest::Frame7,
                                          RadianRequest::Frame8, RadianRequest::WakeProfile,
                                          RadianRequest::CurrentFlow};
}

void test_requests_match_the_protocol_byte_for_byte(void)
{
    // Section 4.3: the 0x40 worked example for the made-up 99-1234567.
    const uint8_t read40[] = {0x13, 0x10, 0x00, 0x45, 0x63, 0x12, 0xD6, 0x87, 0x00, 0x45,
                              0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A, 0x40, 0x48, 0xE6};
    assert_request(RadianRequest::Read40, 99, 1234567, read40, sizeof(read40));

    // Section 5.2: 0x70, seven zero time bytes, a zero access field, the frame.
    const uint8_t frame1[] = {0x1D, 0x10, 0x00, 0x45, 0x63, 0x12, 0xD6, 0x87, 0x00, 0x45,
                              0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A, 0x70, 0x00, 0x00, 0x00,
                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x45, 0xAC};
    assert_request(RadianRequest::Frame1, 99, 1234567, frame1, sizeof(frame1));

    // The same layout for frames 7 and 8, here for PR #165's invented meter.
    const uint8_t frame7[] = {0x1D, 0x10, 0x00, 0x45, 0x15, 0x01, 0xE2, 0x40, 0x00, 0x45,
                              0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A, 0x70, 0x00, 0x00, 0x00,
                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x4F, 0x1E};
    assert_request(RadianRequest::Frame7, 21, 123456, frame7, sizeof(frame7));
    const uint8_t frame8[] = {0x1D, 0x10, 0x00, 0x45, 0x15, 0x01, 0xE2, 0x40, 0x00, 0x45,
                              0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A, 0x70, 0x00, 0x00, 0x00,
                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0xB8, 0xE6};
    assert_request(RadianRequest::Frame8, 21, 123456, frame8, sizeof(frame8));

    // 0x6A, the zero time and access fields, one block, its ID (section 5.4).
    const uint8_t block3[] = {0x1E, 0x10, 0x00, 0x45, 0x63, 0x12, 0xD6, 0x87, 0x00, 0x45,
                              0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A, 0x6A, 0x00, 0x00, 0x00,
                              0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x03, 0x22, 0x60};
    assert_request(RadianRequest::WakeProfile, 99, 1234567, block3, sizeof(block3));
    const uint8_t block36[] = {0x1E, 0x10, 0x00, 0x45, 0x63, 0x12, 0xD6, 0x87, 0x00, 0x45,
                               0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A, 0x6A, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x24, 0x9F, 0x35};
    assert_request(RadianRequest::CurrentFlow, 99, 1234567, block36, sizeof(block36));
}

void test_requests_know_their_longest_reply(void)
{
    // Section 6.3, and 18 + status + block for 0x6A (5.4). Frame 7 takes the
    // longer of the apps' 135 and PR #165's reported 137.
    TEST_ASSERT_EQUAL_UINT8(124, radian_request_longest_reply(RadianRequest::Read40));
    TEST_ASSERT_EQUAL_UINT8(129, radian_request_longest_reply(RadianRequest::Frame1));
    TEST_ASSERT_EQUAL_UINT8(137, radian_request_longest_reply(RadianRequest::Frame7));
    TEST_ASSERT_EQUAL_UINT8(139, radian_request_longest_reply(RadianRequest::Frame8));
    TEST_ASSERT_EQUAL_UINT8(22, radian_request_longest_reply(RadianRequest::WakeProfile));
    TEST_ASSERT_EQUAL_UINT8(23, radian_request_longest_reply(RadianRequest::CurrentFlow));
    TEST_ASSERT_EQUAL_UINT8(0, radian_request_longest_reply((RadianRequest)200));
}

void test_unknown_request_builds_nothing(void)
{
    uint8_t frame[RADIAN_REQUEST_MAX_LEN];
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)radian_build_request(frame, (RadianRequest)6, 99, 1234567));
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)radian_build_request(frame, (RadianRequest)255, 99, 1234567));
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)radian_build_request(nullptr, RadianRequest::Read40, 99, 1234567));

    uint8_t encoded[100];
    TEST_ASSERT_EQUAL_INT(0, Make_Radian_Request(encoded, (RadianRequest)6, 99, 1234567, 3));
}

void test_every_request_line_codes_to_an_allowed_buffer(void)
{
    struct Identity
    {
        uint8_t year;
        uint32_t serial;
    };
    static const Identity identities[] = {{0, 0}, {16, 39185}, {99, 9999999}, {255, 0xFFFFFF}};

    for (RadianRequest request : kAllRequests)
    {
        for (const Identity &id : identities)
        {
            for (uint8_t stop_bits = 2; stop_bits <= 3; stop_bits++)
            {
                uint8_t encoded[100];
                std::memset(encoded, 0, sizeof(encoded));
                const int len = Make_Radian_Request(encoded, request, id.year, id.serial, stop_bits);
                char message[64];
                snprintf(message, sizeof(message), "request %u, %u stop bits", (unsigned)request, (unsigned)stop_bits);
                // The whole request must fit in the 64-byte TX FIFO.
                TEST_ASSERT_TRUE_MESSAGE(len > 0 && len <= 64, message);
                TEST_ASSERT_TRUE_MESSAGE(radian_send_allowed_encoded(encoded, (size_t)len, stop_bits), message);
            }
        }
    }
}

void test_master_request_is_the_read40_request(void)
{
    for (uint8_t stop_bits = 2; stop_bits <= 3; stop_bits++)
    {
        uint8_t a[100] = {0};
        uint8_t b[100] = {0};
        const int la = Make_Radian_Master_req(a, 16, 39185, stop_bits);
        const int lb = Make_Radian_Request(b, RadianRequest::Read40, 16, 39185, stop_bits);
        TEST_ASSERT_EQUAL_INT(la, lb);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(a, b, sizeof(a));
    }
}

void test_longer_requests_need_more_than_the_room_left_for_0x40(void)
{
    // The transmit loop has room for 39 bytes when it writes a request: all of
    // a 0x40 request, but not of a 0x70 or 0x6A one.
    uint8_t encoded[100];
    TEST_ASSERT_EQUAL_INT(39, Make_Radian_Request(encoded, RadianRequest::Read40, 99, 1234567, 3));
    TEST_ASSERT_EQUAL_INT(36, Make_Radian_Request(encoded, RadianRequest::Read40, 99, 1234567, 2));
    // 9 sync bytes, then 9 bits a byte and the stop bits between bytes, then a 0xFF.
    TEST_ASSERT_EQUAL_INT(50, Make_Radian_Request(encoded, RadianRequest::Frame1, 99, 1234567, 2));
    TEST_ASSERT_EQUAL_INT(54, Make_Radian_Request(encoded, RadianRequest::Frame8, 99, 1234567, 3));
    TEST_ASSERT_EQUAL_INT(51, Make_Radian_Request(encoded, RadianRequest::CurrentFlow, 99, 1234567, 2));
    TEST_ASSERT_EQUAL_INT(55, Make_Radian_Request(encoded, RadianRequest::WakeProfile, 99, 1234567, 3));
}
