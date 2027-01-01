/**
 * @file radian_request.cpp
 * @brief The read requests this firmware can build
 *
 * See radian_request.h. Layouts from docs/protocol/RADIAN_READ_PROTOCOL.md:
 * envelope 4.1, request payloads 5.2, block IDs 5.4.
 */

#include "radian_request.h"
#include "crc_kermit.h"

namespace
{
    constexpr uint8_t CONTROL_REQUEST = 0x10;
    constexpr uint8_t PRODUCT_CYBLE = 0x45;
    constexpr uint8_t COMMAND_READ = 0x40;
    constexpr uint8_t COMMAND_FRAME = 0x70;
    constexpr uint8_t COMMAND_BLOCKS = 0x6A;
    constexpr size_t TIME_FIELD_LEN = 7;   // all zero: never set the clock
    constexpr size_t ACCESS_FIELD_LEN = 2; // zero

    size_t zeros(uint8_t *frame, size_t n, size_t count)
    {
        for (size_t i = 0; i < count; i++)
        {
            frame[n++] = 0x00;
        }
        return n;
    }

    // 0x70 and 0x6A: the command, then the time and access fields.
    size_t time_and_access(uint8_t *frame, size_t n, uint8_t command)
    {
        frame[n++] = command;
        return zeros(frame, n, TIME_FIELD_LEN + ACCESS_FIELD_LEN);
    }
}

size_t radian_build_request(uint8_t *frame, RadianRequest request, uint8_t year, uint32_t serial)
{
    if (frame == nullptr)
    {
        return 0;
    }

    size_t n = 0;
    frame[n++] = 0; // length, set below
    frame[n++] = CONTROL_REQUEST;
    // Meter address: 0x00, product code, year, serial big-endian (section 2.1).
    frame[n++] = 0x00;
    frame[n++] = PRODUCT_CYBLE;
    frame[n++] = year;
    frame[n++] = (uint8_t)(serial >> 16);
    frame[n++] = (uint8_t)(serial >> 8);
    frame[n++] = (uint8_t)serial;
    // Reader address our firmware has always sent (section 2.3).
    frame[n++] = 0x00;
    frame[n++] = PRODUCT_CYBLE;
    frame[n++] = 0x20;
    frame[n++] = 0x0A;
    frame[n++] = 0x50;
    frame[n++] = 0x14;
    frame[n++] = 0x00; // bytes 14 and 15 of a request
    frame[n++] = 0x0A;

    switch (request)
    {
    case RadianRequest::Read40:
        frame[n++] = COMMAND_READ;
        break;
    case RadianRequest::Frame1:
    case RadianRequest::Frame7:
    case RadianRequest::Frame8:
        n = time_and_access(frame, n, COMMAND_FRAME);
        frame[n++] = request == RadianRequest::Frame1 ? 1 : request == RadianRequest::Frame7 ? 7 : 8;
        break;
    case RadianRequest::WakeProfile:
    case RadianRequest::CurrentFlow:
        n = time_and_access(frame, n, COMMAND_BLOCKS);
        frame[n++] = 1; // one block
        frame[n++] = request == RadianRequest::WakeProfile ? 3 : 36;
        break;
    default:
        return 0;
    }

    frame[0] = (uint8_t)(n + 2);
    // Same byte order as radian_validate_crc() and the send guard.
    const uint16_t crc = crc_kermit(frame, n);
    frame[n++] = (uint8_t)(crc >> 8);
    frame[n++] = (uint8_t)(crc & 0xFF);
    return n;
}

uint8_t radian_request_longest_reply(RadianRequest request)
{
    switch (request)
    {
    case RadianRequest::Read40:
        return 124;
    case RadianRequest::Frame1:
        return 129;
    case RadianRequest::Frame7:
        return 137;
    case RadianRequest::Frame8:
        return 139;
    case RadianRequest::WakeProfile:
        return 18 + 1 + 3; // envelope and CRC, status byte, block 3
    case RadianRequest::CurrentFlow:
        return 18 + 1 + 4; // envelope and CRC, status byte, block 36
    default:
        return 0;
    }
}
