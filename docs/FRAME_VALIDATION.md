# Frame validation

How the firmware checks each RADIAN frame before publishing anything. The same code runs in the standalone MQTT firmware and the ESPHome component. A frame that fails checks 1, 2, 3 or 5 is treated as a failed read attempt and none of it reaches Home Assistant. Check 4 only discards the monthly history and keeps the current reading.

## 1. Serial decoding

The meter sends each data bit four times (logical 1 is `0xF0` on air, logical 0 is `0x0F`), and frames every byte as 1 start bit, 8 data bits (LSB first) and 3 stop bits. This is a custom serial format, not Manchester, so the CC1101 cannot decode it in hardware. The decoder counts runs of same-polarity samples, divides by four to recover the bits, tolerates single-sample glitches, strips the start and stop bits and counts framing errors.

Source: `src/core/radian_decoder.cpp`.

## 2. CRC-16/KERMIT

The last two bytes of each frame are a CRC-16/KERMIT checksum (polynomial `0x8408`, initial value `0x0000`). It covers the whole frame up to the trailer, including the length byte at offset 0. A full data frame is 124 bytes, so the CRC is computed over bytes 0 to 121 and compared with bytes 122 and 123.

A frame whose length byte claims more bytes than were received is rejected, because its CRC trailer is missing and it cannot be checked.

Source: `radian_validate_crc()` in `src/core/radian_parser.cpp`.

## 3. Field sanity checks

After the CRC passes, the main fields are checked:

- The volume must not be `0` or `0xFFFFFFFF`, and must not exceed 1,000,000,000 litres. Larger values come from misaligned decoding, not a real meter.
- The wake window hours (Time Start and Time End) must be between 0 and 23.
- The battery and read-counter bytes are not checked: valid frames can carry `0xFF` in either. The read counter also wraps through `0`.
- The meter type string is dropped if it contains non-printable characters.

Source: `radian_parse_primary_data()` in `src/core/radian_parser.cpp`.

## 4. History checks

The frame carries up to 13 monthly volume snapshots. The history block is discarded, while the current reading is kept, if:

- any snapshot is lower than the one before it
- any month-to-month increase exceeds 500,000,000 litres
- the newest snapshot is more than 1,000,000 units above the current volume

## 5. Plausibility against history

Finally, the current reading is compared with the meter's own history. The firmware works out this month's usage so far (current volume minus the newest snapshot) and rejects the **whole reading** if it is more than 100 times the largest monthly usage in the history. A corrupted current volume shows up as a jump like that.

The check is skipped, and the reading accepted, when there is not enough to compare against: fewer than two months of history, a history with no recorded usage, or a current volume lower than the newest snapshot. New meters and meters with no consumption are unaffected.

Source: `radian_reading_within_history_bounds()` in `src/core/radian_parser.cpp`, called from `src/core/cc1101.cpp`.

## Related

- [TROUBLESHOOTING_CORRUPTED_READINGS.md](TROUBLESHOOTING_CORRUPTED_READINGS.md): what to do when values still look wrong.
- [PAYLOAD_ANALYSIS.md](PAYLOAD_ANALYSIS.md): byte offsets in the decoded frame.
- [METER_CAPTURE_AND_CI_TESTING.md](METER_CAPTURE_AND_CI_TESTING.md): how real captured frames are used in CI.
