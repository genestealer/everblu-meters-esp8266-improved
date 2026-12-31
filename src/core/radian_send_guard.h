/**
 * @file radian_send_guard.h
 * @brief Allow-list for every frame the firmware transmits
 *
 * This project only reads meters. Other RADIAN command codes can set a meter's
 * clock, overwrite its index or settings, erase its history or reprogram it
 * (docs/protocol/RADIAN_READ_PROTOCOL.md, section 5.7). The read command 0x40
 * is one bit away from 0x41, 0x42, 0x44 and 0x48 and two bits from 0x4A, so the
 * guard allows exact request bytes and exact lengths, never a range of codes.
 *
 * The allowed requests are the bare 0x40 read (19 bytes), 0x70 frames 1, 7 and
 * 8 (29 bytes) and 0x6A blocks 3 and 36, one block per request (30 bytes),
 * exactly as radian_build_request() makes them. In each, only the meter address
 * may vary; the time and access fields of 0x70 and 0x6A must be zero.
 */

#ifndef RADIAN_SEND_GUARD_H
#define RADIAN_SEND_GUARD_H

#include <stddef.h>
#include <stdint.h>

/// Longest request on the allow-list (0x6A with one block).
#define RADIAN_SEND_GUARD_MAX_FRAME_LEN 30

/**
 * @brief Check an unencoded request frame against the allow-list.
 *
 * @param frame Frame bytes, length byte first and CRC last (section 4.1).
 * @param len   Number of bytes in @p frame.
 * @return true only when the frame is exactly an allowed read request: the
 *         same length, the same bytes outside the meter address and a CRC
 *         that matches.
 */
bool radian_send_allowed(const uint8_t *frame, size_t len);

/**
 * @brief Check the line-coded buffer that goes to the radio.
 *
 * Takes the output of Make_Radian_Request() as it is written to the CC1101
 * TX FIFO: the sync pattern, then each frame byte as a start bit, 8 data bits
 * least significant first and @p stop_bits stop bits, then mark to the end.
 * The buffer is decoded strictly (any framing error or extra byte refuses it)
 * and the frame it carries is checked with radian_send_allowed().
 *
 * @param encoded   Buffer as written to the TX FIFO.
 * @param len       Number of bytes in @p encoded.
 * @param stop_bits Stop bits between frame bytes: 2 or 3.
 * @return true only when the buffer carries an allowed read request.
 */
bool radian_send_allowed_encoded(const uint8_t *encoded, size_t len, uint8_t stop_bits);

#endif // RADIAN_SEND_GUARD_H
