/**
 * @file radian_decoder.h
 * @brief Standalone 4-bit-per-bit serial decoder for the RADIAN RF protocol.
 *
 * Extracted from cc1101.cpp so it can be compiled and tested on a native
 * host without any Arduino / ESP8266 hardware dependencies.
 *
 * IMPORTANT LICENSING NOTICE:
 * The RADIAN protocol implementation shall not be distributed nor used for
 * commercial products. It is exposed only to demonstrate CC1101 capability
 * to read water meter indexes. There is no warranty on this software.
 */

#ifndef RADIAN_DECODER_H
#define RADIAN_DECODER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Decode a RADIAN 4-bit-per-bit oversampled bitstream into raw bytes.
 *
 * The CC1101 is configured to receive at 9.6 kbps so that every logical bit
 * transmitted at 2.4 kbps (plain NRZ) is represented by four consecutive
 * equal samples. Each byte in the stream is framed with 1 start bit (0),
 * 8 data bits LSB-first and stop bits (1): the meter sends 2 plus a short idle.
 *
 * @param rx_buf      Raw bytes read from the CC1101 RX FIFO (oversampled stream).
 * @param rx_len      Number of bytes in rx_buf.
 * @param decoded     Caller-supplied output buffer.  Must be at least
 *                    rx_len / 4 bytes; 200 bytes is always sufficient.
 * @param decoded_max Size of decoded buffer.
 * @return Number of decoded bytes written, or 0 if the frame quality is too
 *         low (too many framing errors relative to decoded byte count).
 */
uint8_t radian_decode_4bitpbit(const uint8_t *rx_buf, int rx_len,
                                uint8_t *decoded, int decoded_max);

/**
 * @brief As radian_decode_4bitpbit(), and also count a last byte that runs to
 *        the end of the buffer.
 *
 * radian_decode_4bitpbit() counts a byte once the start bit of the next one
 * arrives. A sender that holds its carrier at mark after a frame (the meter
 * does after its acknowledgement) leaves the last byte uncounted. Here a final
 * run of mark completes that byte when its data bits and both stop bits are in
 * the buffer.
 */
uint8_t radian_decode_4bitpbit_to_end(const uint8_t *rx_buf, int rx_len,
                                       uint8_t *decoded, int decoded_max);

/**
 * @brief Read the length byte from the start of a capture still arriving.
 *
 * @param length Set to the first decoded byte. It is the byte a full decode of
 *               the same stream gives first, as the decoder never looks back.
 * @return 1 once the first byte is complete in @p rx_buf, else 0.
 */
int radian_peek_frame_length(const uint8_t *rx_buf, int rx_len, uint8_t *length);

/// Length of the meter's acknowledgement (RADIAN_READ_PROTOCOL.md section 3).
#define RADIAN_ACK_FRAME_LEN 18

/// Bytes the receiver keeps listening for after a frame, so that noise after
/// it closes the last byte.
#define RADIAN_RX_EXTRA_BYTES 8

/**
 * @brief Oversampled bytes to capture for a frame of @p frame_len bytes.
 *
 * Sized for 12 bits a byte, as the receiver always has: the meter sends about
 * 11.2. An acknowledgement gets exactly that, as the data frame follows it.
 * Any other frame gets RADIAN_RX_EXTRA_BYTES more, up to @p longest_len, so
 * the full 124-byte 0x40 reply (longest 124) is captured as it always was.
 */
uint16_t radian_rx_capture_bytes(uint8_t frame_len, uint8_t longest_len);

#ifdef __cplusplus
}
#endif

#endif /* RADIAN_DECODER_H */
