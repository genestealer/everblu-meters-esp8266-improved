/**
 * @file radian_request.h
 * @brief The read requests this firmware can build
 *
 * Every request is a read from docs/protocol/RADIAN_READ_PROTOCOL.md: the bare
 * 0x40 read, 0x70 frames 1, 7 and 8 and 0x6A blocks 3 and 36 (sections 5.2 and
 * 5.4). The 0x70 and 0x6A forms always carry a time field of seven zero bytes
 * (a non-zero byte would set the meter's clock) and an access field of zero.
 * 0x70 frame 0 is never built: it carries a credential. The send allow-list in
 * radian_send_guard.cpp checks every frame again, independently, before it is
 * transmitted.
 */

#ifndef RADIAN_REQUEST_H
#define RADIAN_REQUEST_H

#include <stddef.h>
#include <stdint.h>

/// A read request. Each value builds one exact frame.
enum class RadianRequest : uint8_t
{
    Read40,      // bare 0x40 read: the full reading (19 bytes)
    Frame1,      // 0x70 frame 1: reading with the newest FDR values (29 bytes)
    Frame7,      // 0x70 frame 7: full FDR, first part (29 bytes)
    Frame8,      // 0x70 frame 8: full FDR, second part (29 bytes)
    WakeProfile, // 0x6A block 3: opening hour, closing hour, weekday mask (30 bytes)
    CurrentFlow, // 0x6A block 36: current flow (30 bytes)
};

/// Longest request frame (0x6A with one block).
static constexpr size_t RADIAN_REQUEST_MAX_LEN = 30;

/**
 * @brief Build the frame for @p request to meter @p year / @p serial.
 *
 * @param frame At least RADIAN_REQUEST_MAX_LEN bytes. Gets the frame with its
 *              length byte first and its CRC last (section 4.1).
 * @return Length of the frame, or 0 for an unknown request.
 */
size_t radian_build_request(uint8_t *frame, RadianRequest request, uint8_t year, uint32_t serial);

/**
 * @brief Length of the longest reply to @p request (sections 5.4 and 6.3).
 *
 * The receiver listens for up to this many bytes. Frame 7 is 135 bytes in the
 * apps and 137 in the PR #165 author's report, so 137 is used. 0 for an
 * unknown request.
 */
uint8_t radian_request_longest_reply(RadianRequest request);

#endif // RADIAN_REQUEST_H
