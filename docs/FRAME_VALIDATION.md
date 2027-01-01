# Frame validation

How the firmware checks each RADIAN frame before publishing anything. The same code runs in the standalone MQTT firmware and the ESPHome component. A frame that fails checks 1, 2, 3, 4 or 6 is treated as a failed read attempt and none of it reaches Home Assistant. Check 5 only discards the monthly history and keeps the current reading.

## 1. Serial decoding

The meter sends plain NRZ at 2.4 kbps and frames every byte as 1 start bit, 8 data bits (LSB first) and 2 stop bits plus a short idle. This is an asynchronous serial format, not Manchester, so the CC1101 cannot decode it in hardware. The receiver samples at 9.6 kbps, so each bit arrives as about four equal samples. The decoder counts runs of same-polarity samples, divides by four to recover the bits, tolerates single-sample glitches, strips the start and stop bits and counts framing errors.

Source: `src/core/radian_decoder.cpp`.

## 2. CRC-16/KERMIT

The last two bytes of each frame are a CRC-16/KERMIT checksum (polynomial `0x8408`, initial value `0x0000`). It covers the whole frame up to the trailer, including the length byte at offset 0. The length byte L gives the frame's size, so the CRC is computed over bytes 0 to L - 3 and compared with bytes L - 2 and L - 1. For the 124-byte `0x40` reply that is bytes 0 to 121, compared with bytes 122 and 123.

A frame whose length byte claims more bytes than were received is rejected, because its CRC trailer is missing and it cannot be checked.

Source: `radian_validate_crc()` in `src/core/radian_parser.cpp`.

## 3. Reply envelope and address

A frame with a good CRC must also be a data reply to this reader from the meter that was asked:

- byte 1, the control byte, must be `0x11` (data)
- bytes 2 to 7 must be the reader address the request carried (`00 45 20 0A 50 14`), which the meter echoes
- bytes 10 to 13 must be the year and serial of the configured meter code

Bytes 8 and 9 (`0x00` and the product code) and byte 15, which differs between module generations, are not checked. A frame that fails is reported as "Frame received but meter fields invalid - check meter Year/Serial". See sections 2.1, 2.3 and 4.1 of [protocol/RADIAN_READ_PROTOCOL.md](protocol/RADIAN_READ_PROTOCOL.md).

Source: `radian_reply_is_from_meter()` in `src/core/radian_parser.cpp`, called from `src/core/cc1101.cpp`.

## 4. Field sanity checks

After the CRC passes, the main fields are checked:

- The volume (the meter's index) must not exceed 1,000,000,000. Larger values come from misaligned decoding, not a real meter. An index of `0` is a valid reading, for example from a new or reset meter.
- The wake window hours (Time Start and Time End) must be between 0 and 23. If the opening hour is after the closing hour, the reading is kept but those hours are not used for the wake window or auto-align. The log says so.
- A meter clock with year 0 and weekday 0 was never set. The reading is kept, but the clock is dropped and not used to correct the wake window.
- The battery and read-counter bytes are not checked: valid frames can carry `0xFF` in either. The read counter also wraps through `0`. A battery byte of `0xFF` means the battery has passed its expected life and is published as 0 months.
- The meter type string is dropped if it contains non-printable characters.

Source: `radian_parse_primary_data()` in `src/core/radian_parser.cpp`.

## 5. History checks

The frame carries up to 13 monthly volume snapshots. A snapshot of `0` is a month the meter did not record, for example before the module was fitted. It is skipped here and in the published history. The history block is discarded, while the current reading is kept, if:

- any recorded snapshot is lower than the one before it
- any increase between recorded months exceeds 500,000,000 pulses
- the newest recorded snapshot is more than 1,000,000 pulses above the current volume

## 6. Plausibility against history

Finally, the current reading is compared with the meter's own history. The firmware works out this month's usage so far (current volume minus the newest recorded snapshot) and rejects the **whole reading** if it is more than 100 times the largest monthly usage between recorded months. A corrupted current volume shows up as a jump like that.

The check is skipped, and the reading accepted, when there is not enough to compare against: fewer than two recorded months, a history with no recorded usage or a current volume lower than the newest recorded snapshot. New meters and meters with no consumption are unaffected.

Source: `radian_reading_within_history_bounds()` in `src/core/radian_parser.cpp`, called from `src/core/cc1101.cpp`.

## Related

- [TROUBLESHOOTING.md](TROUBLESHOOTING.md#volume-readings-are-wrong): what to do when values still look wrong.
- [METER_CAPTURE_AND_CI_TESTING.md](METER_CAPTURE_AND_CI_TESTING.md): how real captured frames are used in CI.
