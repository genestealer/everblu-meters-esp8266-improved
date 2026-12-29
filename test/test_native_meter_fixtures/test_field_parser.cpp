/**
 * @file test_field_parser.cpp
 * @brief The field-table parser gives the same results as the parser it replaced
 *
 * #195 (Protocol refactor: field-level frame parser and send allow-list) moved
 * the 0x40 reply parsing onto the field table in core/radian_parser.h without
 * changing behaviour. The namespace below is a frozen copy of the parsing code
 * as it was before that change (develop at 34345ac): radian_parse_primary_data()
 * and the monthly-history loop of parse_meter_report() in core/cc1101.cpp, with
 * its log lines removed. Every captured frame is parsed by both, at every
 * truncated length and with single bytes changed, and the results must match
 * exactly. #196 (Protocol refactor: semantic fixes) changed some results on
 * purpose. The copy follows it where marked "#196": an index of 0 is a
 * reading. The pulse value (byte 46) is new, so it is checked on its own and
 * left out of the comparison. Everything else must still match the old parser.
 */

#include <unity.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "core/radian_decoder.h"
#include "core/radian_parser.h"
#include "fixture_files.h"

namespace legacy
{
#define RADIAN_MAX_PLAUSIBLE_VOLUME_LITRES 1000000000UL

    bool radian_parse_primary_data(const uint8_t *decoded_buffer, size_t size, struct radian_primary_data *out)
    {
        if (out == NULL)
        {
            return false;
        }

        memset(out, 0, sizeof(*out));

        if (decoded_buffer == NULL || size < 30)
        {
            return false;
        }

        out->volume = ((uint32_t)decoded_buffer[18]) |
                      ((uint32_t)decoded_buffer[19] << 8) |
                      ((uint32_t)decoded_buffer[20] << 16) |
                      ((uint32_t)decoded_buffer[21] << 24);

        // #196: an index of 0 is a reading (a new or reset meter), so only all-ones is refused here.
        if (out->volume == 0xFFFFFFFFUL)
        {
            memset(out, 0, sizeof(*out));
            return false;
        }

        if (out->volume > RADIAN_MAX_PLAUSIBLE_VOLUME_LITRES)
        {
            memset(out, 0, sizeof(*out));
            return false;
        }

        if (size >= 49)
        {
            out->reads_counter = decoded_buffer[48];
            out->battery_left = decoded_buffer[31];
            out->time_start = decoded_buffer[44];
            out->time_end = decoded_buffer[45];

            if (out->time_start > 23 || out->time_end > 23)
            {
                memset(out, 0, sizeof(*out));
                return false;
            }
        }

        if (size >= 31)
        {
            const uint8_t day = decoded_buffer[24];
            const uint8_t month = decoded_buffer[25];
            const uint8_t year = decoded_buffer[26];
            const uint8_t hour = decoded_buffer[28];
            const uint8_t minute = decoded_buffer[29];
            const uint8_t second = decoded_buffer[30];

            if (day >= 1 && day <= 31 && month >= 1 && month <= 12 &&
                hour <= 23 && minute <= 59 && second <= 59)
            {
                out->clock_day = day;
                out->clock_month = month;
                out->clock_year = year;
                out->clock_hour = hour;
                out->clock_minute = minute;
                out->clock_second = second;
                out->clock_valid = true;
            }
        }

        if (size >= 33)
        {
            size_t n = 0;
            const size_t max_chars = sizeof(out->meter_type) - 1;
            for (size_t idx = 32; idx < size && idx <= 42 && n < max_chars; idx++)
            {
                const uint8_t c = decoded_buffer[idx];
                if (c == 0x00)
                {
                    break;
                }
                if (c < 0x20 || c > 0x7E)
                {
                    n = 0;
                    break;
                }
                out->meter_type[n++] = (char)c;
            }
            out->meter_type[n] = '\0';
        }

        out->history_available = size >= 118;
        return true;
    }

#undef RADIAN_MAX_PLAUSIBLE_VOLUME_LITRES

    /// The extraction part of parse_meter_report(): returns the number of
    /// months read, 0 when the history block was skipped.
    int parse_history(const uint8_t *decoded_buffer, uint8_t size, uint32_t history[13])
    {
        memset(history, 0, 13 * sizeof(uint32_t));
        if (size >= 118)
        {
            int available_bytes = size - 70;
            int max_values = available_bytes / 4;
            int num_values = (max_values < 13) ? max_values : 13;

            if (num_values > 0)
            {
                for (int i = 0; i < num_values; i++)
                {
                    int offset = 70 + (i * 4);
                    if (offset + 3 >= size)
                    {
                        break;
                    }
                    history[i] = ((uint32_t)decoded_buffer[offset]) |
                                 ((uint32_t)decoded_buffer[offset + 1] << 8) |
                                 ((uint32_t)decoded_buffer[offset + 2] << 16) |
                                 ((uint32_t)decoded_buffer[offset + 3] << 24);
                }
                for (int i = num_values; i < 13; i++)
                {
                    history[i] = 0;
                }
                return num_values;
            }
        }
        return 0;
    }
}

namespace
{
    struct Frame
    {
        std::string name;
        std::vector<uint8_t> bytes;
    };

    /// Every decoded fixture, and every raw capture decoded as the firmware does
    /// (200-byte limit, so some run past the 124-byte reply into noise).
    std::vector<Frame> load_all_frames()
    {
        std::vector<Frame> frames;
        for (const Fixture &fx : load_fixtures().fixtures)
        {
            frames.push_back({fx.name, fx.decoded});
        }
        for (const RawFixture &fx : load_raw_fixtures().fixtures)
        {
            uint8_t decoded[200];
            const uint8_t len = radian_decode_4bitpbit(fx.raw.data(), (int)fx.raw.size(), decoded, sizeof(decoded));
            frames.push_back({fx.name, std::vector<uint8_t>(decoded, decoded + len)});
        }
        return frames;
    }

    /// Parse @p size bytes with both parsers; false (with @p why set) on any difference.
    bool same_results(const uint8_t *buffer, size_t size, char *why, size_t why_len)
    {
        struct radian_primary_data before;
        struct radian_primary_data after;
        const bool ok_before = legacy::radian_parse_primary_data(buffer, size, &before);
        const bool ok_after = ::radian_parse_primary_data(buffer, size, &after);

        // #196: the pulse value is new. It is read exactly when the battery is.
        const bool expect_pulse = ok_after && size >= 49;
        if (after.has_pulse_value != expect_pulse || after.pulse_value != (expect_pulse ? buffer[46] : 0))
        {
            snprintf(why, why_len, "pulse value wrong at size %u", (unsigned)size);
            return false;
        }
        after.has_pulse_value = false;
        after.pulse_value = 0;

        if (ok_before != ok_after || std::memcmp(&before, &after, sizeof(before)) != 0)
        {
            snprintf(why, why_len, "primary data differs at size %u", (unsigned)size);
            return false;
        }

        uint32_t history_before[13];
        uint32_t history_after[13];
        const int months_before = legacy::parse_history(buffer, (uint8_t)size, history_before);
        const int months_after = radian_parse_monthly_history(buffer, size, history_after);
        if (months_before != months_after ||
            std::memcmp(history_before, history_after, sizeof(history_before)) != 0)
        {
            snprintf(why, why_len, "history differs at size %u", (unsigned)size);
            return false;
        }
        return true;
    }
}

void test_field_parser_matches_the_old_parser_on_every_fixture(void)
{
    const std::vector<Frame> frames = load_all_frames();
    TEST_ASSERT_TRUE_MESSAGE(frames.size() >= 10, "fixtures not found");

    size_t compared = 0;
    for (const Frame &frame : frames)
    {
        // Every truncated length, as a short or cut-off capture would give.
        for (size_t size = 0; size <= frame.bytes.size(); size++)
        {
            char why[64];
            const bool same = same_results(frame.bytes.data(), size, why, sizeof(why));
            if (!same)
            {
                TEST_FAIL_MESSAGE((frame.name + ": " + why).c_str());
            }
            compared++;
        }
    }
    TEST_ASSERT_TRUE(compared > 1000);
}

void test_field_parser_matches_the_old_parser_with_changed_bytes(void)
{
    // Values that cross the parser's limits: zero, the hour and month limits,
    // printable and non-printable text and all-ones.
    static const uint8_t values[] = {0x00, 0x01, 0x0C, 0x0D, 0x17, 0x18, 0x1F, 0x20,
                                     0x3B, 0x3C, 0x7E, 0x7F, 0x80, 0xFF};

    const std::vector<Frame> frames = load_all_frames();
    TEST_ASSERT_TRUE_MESSAGE(frames.size() >= 10, "fixtures not found");

    for (const Frame &frame : frames)
    {
        std::vector<uint8_t> bytes = frame.bytes;
        const size_t limit = bytes.size() < RADIAN_40_REPLY_LEN ? bytes.size() : RADIAN_40_REPLY_LEN;
        for (size_t pos = 0; pos < limit; pos++)
        {
            const uint8_t original = bytes[pos];
            for (uint8_t value : values)
            {
                bytes[pos] = value;
                char why[64];
                if (!same_results(bytes.data(), bytes.size(), why, sizeof(why)))
                {
                    char where[32];
                    snprintf(where, sizeof(where), " (byte %u = 0x%02X)", (unsigned)pos, value);
                    TEST_FAIL_MESSAGE((frame.name + ": " + why + where).c_str());
                }
            }
            bytes[pos] = original;
        }
    }
}

void test_field_parser_matches_the_old_parser_on_null_input(void)
{
    struct radian_primary_data before;
    struct radian_primary_data after;
    uint8_t buffer[RADIAN_40_REPLY_LEN] = {0};

    TEST_ASSERT_EQUAL(legacy::radian_parse_primary_data(nullptr, sizeof(buffer), &before),
                      ::radian_parse_primary_data(nullptr, sizeof(buffer), &after));
    TEST_ASSERT_EQUAL_MEMORY(&before, &after, sizeof(before));
    TEST_ASSERT_FALSE(::radian_parse_primary_data(buffer, sizeof(buffer), nullptr));

    uint32_t history[13];
    TEST_ASSERT_EQUAL_INT(0, radian_parse_monthly_history(nullptr, sizeof(buffer), history));
}
