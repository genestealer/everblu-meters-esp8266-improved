/**
 * @file meter_code_parser.h
 * @brief Shared parser for the meter METER_CODE identifier string
 *
 * Parses the meter code in the form "YY-SSSSSSS" or "YY-SSSSSSS-NNN" into a
 * 2-digit year and 7-digit serial number. Header-only and dependency-free so
 * it can be reused by both standalone and ESPHome builds.
 */

#ifndef METER_CODE_PARSER_H
#define METER_CODE_PARSER_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace everblu
{
    namespace core
    {

        // Parse METER_CODE in format "YY-SSSSSSS" or "YY-SSSSSSS-NNN".
        // YY = exactly 2-digit year
        // SSSSSSS = exactly 7-digit serial number (leading zeros allowed)
        // NNN = optional 3-digit suffix: check digits, compared by meterCodeCheckDigitsMismatch()
        // Returns true when format and numeric bounds are valid.
        inline bool parseMeterCode(const char *code, uint8_t *out_year, uint32_t *out_serial)
        {
            if (code == nullptr)
            {
                return false;
            }

            const size_t len = strlen(code);
            if (len < 4)
            {
                return false;
            }

            if (code[0] < '0' || code[0] > '9' || code[1] < '0' || code[1] > '9' || code[2] != '-')
            {
                return false;
            }

            const uint8_t year = (uint8_t)((code[0] - '0') * 10 + (code[1] - '0'));
            uint32_t serial = 0;
            size_t serial_digits = 0;
            size_t i = 3;
            while (i < len && code[i] >= '0' && code[i] <= '9')
            {
                serial = serial * 10 + (uint32_t)(code[i] - '0');
                serial_digits++;
                i++;
            }

            if (serial_digits != 7)
            {
                return false;
            }

            if (i < len)
            {
                if (code[i] != '-' || (i + 4) != len)
                {
                    return false;
                }
                for (size_t j = i + 1; j < len; j++)
                {
                    if (code[j] < '0' || code[j] > '9')
                    {
                        return false;
                    }
                }
            }

            if (serial == 0 || serial > 0xFFFFFFUL)
            {
                return false;
            }

            if (out_year != nullptr)
            {
                *out_year = year;
            }
            if (out_serial != nullptr)
            {
                *out_serial = serial;
            }

            return true;
        }

        // Check value of the printed meter code (docs/protocol/RADIAN_READ_PROTOCOL.md 2.1):
        // CRC-8 (polynomial 0x07, initial value 0, no reflection) over the year and the two
        // high bytes of the serial, XORed with the low byte of the serial.
        inline uint8_t meterCodeCheckValue(uint8_t year, uint32_t serial)
        {
            const uint8_t bytes[3] = {year, (uint8_t)(serial >> 16), (uint8_t)(serial >> 8)};
            uint8_t crc = 0;
            for (uint8_t b : bytes)
            {
                crc ^= b;
                for (int bit = 0; bit < 8; bit++)
                {
                    crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
                }
            }
            return crc ^ (uint8_t)serial;
        }

        // True when a valid meter code carries a 3-digit suffix that is not the check
        // value of its year and serial. False without a suffix or for an invalid code.
        inline bool meterCodeCheckDigitsMismatch(const char *code)
        {
            uint8_t year = 0;
            uint32_t serial = 0;
            if (!parseMeterCode(code, &year, &serial) || strlen(code) != 14)
            {
                return false;
            }
            const unsigned suffix = (unsigned)(code[11] - '0') * 100 + (unsigned)(code[12] - '0') * 10 +
                                    (unsigned)(code[13] - '0');
            return suffix != meterCodeCheckValue(year, serial);
        }

    } // namespace core
} // namespace everblu

#endif // METER_CODE_PARSER_H
