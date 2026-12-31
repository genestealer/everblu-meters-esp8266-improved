/**
 * @file radian_send_guard.cpp
 * @brief Allow-list for every frame the firmware transmits
 *
 * See radian_send_guard.h. The tables live in flash (PROGMEM) so the guard
 * costs no RAM on the ESP8266.
 */

#include "radian_send_guard.h"
#include "crc_kermit.h"

#include <Arduino.h>

// The host test shim has no flash attributes.
#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(addr) (*(const uint8_t *)(addr))
#endif
#ifndef pgm_read_word
#define pgm_read_word(addr) (*(const uint16_t *)(addr))
#endif

namespace
{
    // A template byte that may take any value: the meter address.
    constexpr uint16_t ANY = 0x100;

    // One allowed request. Bytes 0 to length - 3 must match the template; the
    // last two bytes must be the frame's CRC (section 4.2).
    struct AllowedRequest
    {
        uint8_t length;
        uint16_t bytes[RADIAN_SEND_GUARD_MAX_FRAME_LEN - 2];
    };

    // Sections 4.3, 5.2 and 5.4 of docs/protocol/RADIAN_READ_PROTOCOL.md. Every
    // row starts with the length, request, meter address (year and serial),
    // reader address and bytes 14 and 15. In 0x70 and 0x6A rows the seven
    // time bytes and the two access bytes are zero: a non-zero time byte would
    // set the meter's clock. 0x70 frame 0 carries a credential and is never
    // listed.
#define ENVELOPE(len) (len), 0x10, 0x00, 0x45, ANY, ANY, ANY, ANY, 0x00, 0x45, 0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A
#define TIME_AND_ACCESS 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    const AllowedRequest ALLOWED_REQUESTS[] PROGMEM = {
        {19, {ENVELOPE(0x13), 0x40}},                        // bare 0x40 read
        {29, {ENVELOPE(0x1D), 0x70, TIME_AND_ACCESS, 0x01}}, // 0x70 frame 1
        {29, {ENVELOPE(0x1D), 0x70, TIME_AND_ACCESS, 0x07}}, // 0x70 frame 7
        {29, {ENVELOPE(0x1D), 0x70, TIME_AND_ACCESS, 0x08}}, // 0x70 frame 8
        {30, {ENVELOPE(0x1E), 0x6A, TIME_AND_ACCESS, 0x01, 0x03}}, // 0x6A, one block: 3
        {30, {ENVELOPE(0x1E), 0x6A, TIME_AND_ACCESS, 0x01, 0x24}}, // 0x6A, one block: 36
    };
#undef ENVELOPE
#undef TIME_AND_ACCESS

    // Make_Radian_Request() sends this before the line-coded frame.
    const uint8_t SYNC_PATTERN[] PROGMEM = {0x50, 0x00, 0x00, 0x00, 0x03, 0xFF, 0xFF, 0xFF, 0xFF};

    bool matches(const AllowedRequest *request, const uint8_t *frame, size_t len)
    {
        if (pgm_read_byte(&request->length) != len)
        {
            return false;
        }
        for (size_t i = 0; i < len - 2; i++)
        {
            const uint16_t expected = pgm_read_word(&request->bytes[i]);
            if (expected != ANY && expected != frame[i])
            {
                return false;
            }
        }
        // Same byte order as Make_Radian_Request() and radian_validate_crc().
        const uint16_t crc = crc_kermit(frame, len - 2);
        return frame[len - 2] == (uint8_t)(crc >> 8) && frame[len - 1] == (uint8_t)(crc & 0xFF);
    }

    // Bits leave the radio most significant first.
    bool bit_at(const uint8_t *buffer, size_t bit)
    {
        return (buffer[bit / 8] >> (7 - bit % 8)) & 1;
    }
}

bool radian_send_allowed(const uint8_t *frame, size_t len)
{
    if (frame == NULL || len < 3 || len > RADIAN_SEND_GUARD_MAX_FRAME_LEN)
    {
        return false;
    }
    for (size_t i = 0; i < sizeof(ALLOWED_REQUESTS) / sizeof(ALLOWED_REQUESTS[0]); i++)
    {
        if (matches(&ALLOWED_REQUESTS[i], frame, len))
        {
            return true;
        }
    }
    return false;
}

bool radian_send_allowed_encoded(const uint8_t *encoded, size_t len, uint8_t stop_bits)
{
    if (encoded == NULL || (stop_bits != 2 && stop_bits != 3) || len < sizeof(SYNC_PATTERN))
    {
        return false;
    }
    for (size_t i = 0; i < sizeof(SYNC_PATTERN); i++)
    {
        if (encoded[i] != pgm_read_byte(&SYNC_PATTERN[i]))
        {
            return false;
        }
    }

    const uint8_t *line = encoded + sizeof(SYNC_PATTERN);
    const size_t line_bits = (len - sizeof(SYNC_PATTERN)) * 8;
    uint8_t frame[RADIAN_SEND_GUARD_MAX_FRAME_LEN];
    size_t frame_len = 1; // until the length byte has been read
    size_t bit = 0;

    for (size_t n = 0; n < frame_len; n++)
    {
        const size_t needed = (n > 0 ? stop_bits : 0) + 1 + 8;
        if (line_bits - bit < needed)
        {
            return false;
        }
        if (n > 0)
        {
            for (uint8_t s = 0; s < stop_bits; s++)
            {
                if (!bit_at(line, bit++))
                {
                    return false;
                }
            }
        }
        if (bit_at(line, bit++)) // start bit
        {
            return false;
        }
        uint8_t value = 0;
        for (uint8_t d = 0; d < 8; d++) // least significant bit first
        {
            if (bit_at(line, bit++))
            {
                value |= (uint8_t)(1 << d);
            }
        }
        if (n == 0)
        {
            if (value < 3 || value > RADIAN_SEND_GUARD_MAX_FRAME_LEN)
            {
                return false;
            }
            frame_len = value;
        }
        frame[n] = value;
    }

    // After the last byte: mark to the end of that byte, then one 0xFF byte.
    if (line_bits != (bit + 7) / 8 * 8 + 8)
    {
        return false;
    }
    for (; bit < line_bits; bit++)
    {
        if (!bit_at(line, bit))
        {
            return false;
        }
    }

    return radian_send_allowed(frame, frame_len);
}
