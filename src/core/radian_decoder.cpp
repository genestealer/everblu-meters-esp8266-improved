/**
 * @file radian_decoder.cpp
 * @brief Standalone 4-bit-per-bit serial decoder for the RADIAN RF protocol.
 *
 * This is a platform-neutral extraction of the decode_4bitpbit_serial()
 * function from cc1101.cpp.  It deliberately has no Arduino / ESP8266
 * dependencies so it can be compiled and tested on a native host.
 *
 * Algorithm summary
 * -----------------
 * The meter sends plain NRZ at 2.4 kbps. The CC1101 receives at 9.6 kbps, so
 * each bit on air arrives as about four equal samples (4x oversampling is a
 * receiver technique, not a property of the signal).
 * Each byte is framed: 1 start bit (0) + 8 data bits (LSB first) + stop bits
 * (1). The meter sends 2 stop bits plus a short idle; we send 3. The decoder
 * counts consecutive same-polarity samples, divides by four to recover the
 * original bit count, strips start/stop bits and reconstructs bytes
 * MSB-first. It does not check the first stop position, counts a 0 in the
 * second as a framing error and takes a 0 from the third on as the next start
 * bit.
 */

#include "radian_decoder.h"

#include <string.h>
#include <stdint.h>

static uint8_t decode_4bitpbit(const uint8_t *rx_buf, int rx_len,
                               uint8_t *decoded, int decoded_max, int close_last)
{
    if (!rx_buf || rx_len <= 0 || !decoded || decoded_max <= 0)
        return 0;

    memset(decoded, 0, (size_t)decoded_max);

    uint16_t i, j, k;
    uint8_t  bit_cnt        = 0;
    int8_t   bit_cnt_flush  = 0;
    uint8_t  bit_pol        = (rx_buf[0] & 0x80);
    uint8_t  dest_bit_cnt   = 0;
    uint8_t  dest_byte_cnt  = 0;
    uint8_t  framing_errors = 0;
    uint8_t  cur_byte;

    for (i = 0; i < (uint16_t)rx_len; i++)
    {
        cur_byte = rx_buf[i];

        for (j = 0; j < 8; j++)
        {
            if ((cur_byte & 0x80) == bit_pol)
            {
                /* Same polarity as previous sample — extend run */
                bit_cnt++;
            }
            else if (bit_cnt == 1)
            {
                /* Single-sample glitch — polarity hasn't really changed;
                 * restore correct polarity and adjust counts */
                bit_pol     = cur_byte & 0x80;
                bit_cnt     = (uint8_t)(bit_cnt_flush + 1);
            }
            else
            {
                /* Genuine polarity transition — decode accumulated run */
                bit_cnt_flush = (int8_t)bit_cnt;
                bit_cnt       = (uint8_t)((bit_cnt + 2) / 4);   /* round to nearest */
                bit_cnt_flush = (int8_t)(bit_cnt_flush - (int8_t)(bit_cnt * 4));

                for (k = 0; k < (uint16_t)bit_cnt; k++)
                {
                    if (dest_bit_cnt < 8)
                    {
                        /* Data bit: shift in from MSB */
                        if (dest_byte_cnt >= decoded_max)
                            return dest_byte_cnt;

                        decoded[dest_byte_cnt] >>= 1;
                        decoded[dest_byte_cnt] |= bit_pol; /* MSB ← polarity */
                    }

                    dest_bit_cnt++;

                    /* Bit 10 (0-indexed from start bit) should be a stop bit
                     * (polarity 1).  If it's 0, a framing error occurred. */
                    if (dest_bit_cnt == 10 && !bit_pol)
                    {
                        if (framing_errors < 255)
                            framing_errors++;
                        dest_bit_cnt = 0;
                        dest_byte_cnt++;
                        if (dest_byte_cnt >= decoded_max)
                            return dest_byte_cnt;
                        continue;
                    }

                    /* Bits 11+ with polarity 0 mark the start of the next byte */
                    if (dest_bit_cnt >= 11 && !bit_pol)
                    {
                        dest_bit_cnt = 0;
                        dest_byte_cnt++;
                        if (dest_byte_cnt >= decoded_max)
                            return dest_byte_cnt;
                    }
                }

                bit_pol = cur_byte & 0x80;
                bit_cnt = 1;
            }

            cur_byte <<= 1;
        }
    }

    /* A last run of mark ends the buffer without a transition, so its bits are
     * never flushed above. When asked, take them: a byte whose data and both
     * stop bits arrived is complete although no start bit followed it. */
    if (close_last && bit_pol && dest_byte_cnt < decoded_max)
    {
        const uint8_t run = (uint8_t)((bit_cnt + 2) / 4);
        for (k = 0; k < (uint16_t)run && dest_bit_cnt < 10; k++)
        {
            if (dest_bit_cnt < 8)
            {
                decoded[dest_byte_cnt] >>= 1;
                decoded[dest_byte_cnt] |= 0x80;
            }
            dest_bit_cnt++;
        }
        if (dest_bit_cnt >= 10)
            dest_byte_cnt++;
    }

    /* Reject frames with too many framing errors (> half decoded byte count) */
    if (dest_byte_cnt > 0 && framing_errors > (dest_byte_cnt / 2))
        return 0;

    return dest_byte_cnt;
}

uint8_t radian_decode_4bitpbit(const uint8_t *rx_buf, int rx_len,
                                uint8_t *decoded, int decoded_max)
{
    return decode_4bitpbit(rx_buf, rx_len, decoded, decoded_max, 0);
}

uint8_t radian_decode_4bitpbit_to_end(const uint8_t *rx_buf, int rx_len,
                                       uint8_t *decoded, int decoded_max)
{
    return decode_4bitpbit(rx_buf, rx_len, decoded, decoded_max, 1);
}

int radian_peek_frame_length(const uint8_t *rx_buf, int rx_len, uint8_t *length)
{
    uint8_t first = 0;
    if (length == NULL || decode_4bitpbit(rx_buf, rx_len, &first, 1, 0) != 1)
        return 0;
    *length = first;
    return 1;
}

uint16_t radian_rx_capture_bytes(uint8_t frame_len, uint8_t longest_len)
{
    uint16_t bytes = frame_len;
    if (frame_len != RADIAN_ACK_FRAME_LEN)
    {
        bytes = (uint16_t)(bytes + RADIAN_RX_EXTRA_BYTES);
        if (bytes > longest_len)
            bytes = longest_len;
    }
    return (uint16_t)(((bytes * 12u) / 8u + 1u) * 4u);
}
