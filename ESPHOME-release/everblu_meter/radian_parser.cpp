/**
 * @file radian_parser.cpp
 * @brief Implementation of RADIAN protocol frame parsing and CRC validation
 *
 * Validates the CRC-16/KERMIT trailer of RADIAN frames and decodes the
 * primary meter reading fields from the decoded payload buffer.
 */

#include "radian_parser.h"
#include "crc_kermit.h"

#include <string.h>

// Upper bound on a plausible meter reading. 1 billion litres (1 million m³) is
// far beyond any meter this protocol is used with, so anything above it
// indicates corrupted decode alignment rather than real data.
#define RADIAN_MAX_PLAUSIBLE_VOLUME_LITRES 1000000000UL

uint16_t radian_crc_kermit(const uint8_t *input_ptr, size_t num_bytes)
{
    return crc_kermit(input_ptr, num_bytes);
}

bool radian_validate_crc(const uint8_t *decoded_buffer, size_t size)
{
    if (decoded_buffer == NULL || size < 4)
    {
        return false;
    }

    const uint8_t length_field = decoded_buffer[0];
    size_t expected_len = length_field ? length_field : size;

    if (expected_len > size)
    {
        // The length byte claims more bytes than were decoded, so the CRC
        // trailer is not in the buffer and the frame cannot be verified at all.
        // In practice this means a truncated or misaligned capture. Reject it:
        // accepting it unchecked let corrupt frames through the one integrity
        // gate the radio path has.
        return false;
    }

    if (expected_len < 4)
    {
        return false;
    }

    const size_t crc_offset = expected_len - 2;
    const uint16_t received_crc = ((uint16_t)decoded_buffer[crc_offset] << 8) |
                                  (uint16_t)decoded_buffer[crc_offset + 1];
    // CRC-16/KERMIT covers the whole frame up to the trailer, INCLUDING the
    // length byte [0] (proven against known-good captures: crc over [0..L-3]
    // matches the [L-2],[L-1] trailer). expected_len - 2 = bytes [0 .. L-3].
    const uint16_t computed_crc = radian_crc_kermit(&decoded_buffer[0], expected_len - 2);
    return computed_crc == received_crc;
}

bool radian_parse_primary_data(const uint8_t *decoded_buffer, size_t size, struct radian_primary_data *out)
{
    constexpr RadianField INDEX = radian_40_field(Radian40Field::Index);
    constexpr RadianField DAY = radian_40_field(Radian40Field::ClockDay);
    constexpr RadianField MONTH = radian_40_field(Radian40Field::ClockMonth);
    constexpr RadianField YEAR = radian_40_field(Radian40Field::ClockYear);
    constexpr RadianField WEEKDAY = radian_40_field(Radian40Field::ClockWeekday);
    constexpr RadianField HOUR = radian_40_field(Radian40Field::ClockHour);
    constexpr RadianField MINUTE = radian_40_field(Radian40Field::ClockMinute);
    constexpr RadianField SECOND = radian_40_field(Radian40Field::ClockSecond);
    constexpr RadianField BATTERY = radian_40_field(Radian40Field::BatteryLifetime);
    constexpr RadianField METER_ID = radian_40_field(Radian40Field::MeterId);
    constexpr RadianField WATCHDOG = radian_40_field(Radian40Field::WatchdogCounter);
    constexpr RadianField OPENING = radian_40_field(Radian40Field::OpeningHour);
    constexpr RadianField CLOSING = radian_40_field(Radian40Field::ClosingHour);
    constexpr RadianField PULSE = radian_40_field(Radian40Field::PulseValue);
    constexpr RadianField COUNTER = radian_40_field(Radian40Field::InterrogationCounter);
    static_assert(radian_field_end(PULSE) <= radian_field_end(COUNTER), "pulse value read with the counter");

    if (out == NULL)
    {
        return false;
    }

    memset(out, 0, sizeof(*out));

    if (decoded_buffer == NULL || size < RADIAN_40_PRIMARY_MIN_SIZE)
    {
        return false;
    }

    out->volume = radian_read_uint(decoded_buffer, INDEX);

    // An index of 0 is a reading (a new or reset meter, protocol section 10).
    if (out->volume == 0xFFFFFFFFUL)
    {
        memset(out, 0, sizeof(*out));
        return false;
    }

    // Reject physically impossible volumes (see RADIAN_MAX_PLAUSIBLE_VOLUME_LITRES):
    // values above this threshold indicate corrupted decode alignment, not real data.
    if (out->volume > RADIAN_MAX_PLAUSIBLE_VOLUME_LITRES)
    {
        memset(out, 0, sizeof(*out));
        return false;
    }

    // Battery, wake hours, pulse value and read counter only when all of them were decoded.
    if (size >= radian_field_end(COUNTER))
    {
        out->reads_counter = (uint8_t)radian_read_uint(decoded_buffer, COUNTER);
        out->battery_left = (uint8_t)radian_read_uint(decoded_buffer, BATTERY);
        out->time_start = (uint8_t)radian_read_uint(decoded_buffer, OPENING);
        out->time_end = (uint8_t)radian_read_uint(decoded_buffer, CLOSING);
        out->pulse_value = (uint8_t)radian_read_uint(decoded_buffer, PULSE);
        out->has_pulse_value = true;

        if (out->time_start > 23 || out->time_end > 23)
        {
            memset(out, 0, sizeof(*out));
            return false;
        }
    }

    // Meter clock and identifier string. Both are best-effort extras: a meter
    // with an unset clock or a blank identifier must not cause an otherwise
    // valid reading to be discarded, so failures only leave clock_valid false
    // and meter_type empty.
    if (size >= radian_field_end(SECOND))
    {
        const uint8_t day = (uint8_t)radian_read_uint(decoded_buffer, DAY);
        const uint8_t month = (uint8_t)radian_read_uint(decoded_buffer, MONTH);
        const uint8_t year = (uint8_t)radian_read_uint(decoded_buffer, YEAR);
        const uint8_t weekday = (uint8_t)radian_read_uint(decoded_buffer, WEEKDAY);
        const uint8_t hour = (uint8_t)radian_read_uint(decoded_buffer, HOUR);
        const uint8_t minute = (uint8_t)radian_read_uint(decoded_buffer, MINUTE);
        const uint8_t second = (uint8_t)radian_read_uint(decoded_buffer, SECOND);

        // Year 0 with weekday 0: the clock was never set (section 6.4, #247).
        out->clock_unset = year == 0 && weekday == 0;

        if (!out->clock_unset && day >= 1 && day <= 31 && month >= 1 && month <= 12 &&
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

    // meter_type reads the meter ID forwards and runs on into the watchdog
    // byte, as the firmware always has. radian_parse_reply_status() reads the
    // ID the right way round (#197).
    if (size > METER_ID.offset)
    {
        size_t n = 0;
        const size_t max_chars = sizeof(out->meter_type) - 1;
        for (size_t idx = METER_ID.offset; idx < size && idx < radian_field_end(WATCHDOG) && n < max_chars; idx++)
        {
            const uint8_t c = decoded_buffer[idx];
            if (c == 0x00)
            {
                break; // NUL terminates the string
            }
            if (c < 0x20 || c > 0x7E)
            {
                // Non-printable byte: not a real identifier, discard partial.
                n = 0;
                break;
            }
            out->meter_type[n++] = (char)c;
        }
        out->meter_type[n] = '\0';
    }

    out->history_available = size >= RADIAN_40_HISTORY_MIN_SIZE;
    return true;
}

int radian_parse_monthly_history(const uint8_t *decoded_buffer, size_t size,
                                 uint32_t history[RADIAN_40_HISTORY_MONTHS])
{
    constexpr RadianField MONTHLY = radian_40_field(Radian40Field::MonthlyIndexes);

    memset(history, 0, RADIAN_40_HISTORY_MONTHS * sizeof(history[0]));
    if (decoded_buffer == NULL || size < RADIAN_40_HISTORY_MIN_SIZE)
    {
        return 0;
    }

    size_t months = (size - MONTHLY.offset) / MONTHLY.size;
    if (months > MONTHLY.count)
    {
        months = MONTHLY.count;
    }
    for (size_t i = 0; i < months; i++)
    {
        history[i] = radian_read_uint(decoded_buffer, MONTHLY, (uint8_t)i);
    }
    return (int)months;
}

bool radian_reply_is_from_meter(const uint8_t *decoded_buffer, size_t size,
                                uint8_t meter_year, uint32_t meter_serial)
{
    constexpr RadianField CONTROL = radian_40_field(Radian40Field::Control);

    return radian_frame_is_from_meter(decoded_buffer, size, meter_year, meter_serial) &&
           decoded_buffer[CONTROL.offset] == RADIAN_CONTROL_DATA;
}

bool radian_frame_is_from_meter(const uint8_t *decoded_buffer, size_t size,
                                uint8_t meter_year, uint32_t meter_serial)
{
    constexpr RadianField READER = radian_40_field(Radian40Field::ReaderAddress);
    constexpr RadianField METER = radian_40_field(Radian40Field::MeterAddress);

    if (decoded_buffer == NULL || size < radian_field_end(METER))
    {
        return false;
    }

    // The meter echoes the reader address our request carries (section 2.3).
    const uint8_t *reader = decoded_buffer + READER.offset;
    if (reader[0] != 0x00 || reader[1] != 0x45 || reader[2] != 0x20 ||
        reader[3] != 0x0A || reader[4] != 0x50 || reader[5] != 0x14)
    {
        return false;
    }

    // Year, then the serial big-endian (section 2.1).
    const uint8_t *meter = decoded_buffer + METER.offset;
    return meter[2] == meter_year &&
           meter[3] == (uint8_t)(meter_serial >> 16) &&
           meter[4] == (uint8_t)(meter_serial >> 8) &&
           meter[5] == (uint8_t)meter_serial;
}

RadianReplyKind radian_reply_kind(const uint8_t *decoded_buffer, size_t size)
{
    constexpr RadianField CONTROL = radian_40_field(Radian40Field::Control);

    if (decoded_buffer == NULL || size < RADIAN_PAYLOAD_OFFSET + 2)
    {
        return RadianReplyKind::Invalid;
    }
    const size_t length = decoded_buffer[0];
    const uint8_t control = decoded_buffer[CONTROL.offset];
    if (length > size)
    {
        return RadianReplyKind::Invalid;
    }
    if (control == RADIAN_CONTROL_ACK && length == RADIAN_PAYLOAD_OFFSET + 2)
    {
        return RadianReplyKind::Ack;
    }
    if (control == RADIAN_CONTROL_DATA && length == RADIAN_PAYLOAD_OFFSET + 3)
    {
        return RadianReplyKind::Error;
    }
    if (control == RADIAN_CONTROL_DATA && length > RADIAN_PAYLOAD_OFFSET + 3)
    {
        return RadianReplyKind::Data;
    }
    return RadianReplyKind::Invalid;
}

bool radian_pulse_weight_exponent(uint8_t code, int8_t *exponent)
{
    if (code <= 7)
    {
        *exponent = (int8_t)code - 4;
        return true;
    }
    if (code >= 11 && code <= 18)
    {
        *exponent = (int8_t)code - 15;
        return true;
    }
    return false;
}

int radian_recorded_months(const uint32_t *history, int months,
                           uint32_t recorded[RADIAN_40_HISTORY_MONTHS])
{
    memset(recorded, 0, RADIAN_40_HISTORY_MONTHS * sizeof(recorded[0]));
    if (history == NULL)
    {
        return 0;
    }
    if (months > (int)RADIAN_40_HISTORY_MONTHS)
    {
        months = (int)RADIAN_40_HISTORY_MONTHS;
    }

    int count = 0;
    for (int i = 0; i < months; i++)
    {
        if (history[i] != 0)
        {
            recorded[count++] = history[i];
        }
    }
    return count;
}

bool radian_reading_within_history_bounds(uint32_t volume, const uint32_t *history,
                                          int num_months, uint32_t spike_factor)
{
    // Insufficient data to judge: accept the reading.
    if (history == NULL || spike_factor == 0)
    {
        return true;
    }

    // Months recorded as 0 were not recorded: a step up from them is not usage.
    uint32_t recorded[RADIAN_40_HISTORY_MONTHS];
    num_months = radian_recorded_months(history, num_months, recorded);
    history = recorded;
    if (num_months < 2)
    {
        return true;
    }

    // Largest historical monthly usage (max delta between consecutive months).
    uint32_t max_monthly_usage = 0;
    for (int i = 1; i < num_months; i++)
    {
        if (history[i] >= history[i - 1])
        {
            uint32_t usage = history[i] - history[i - 1];
            if (usage > max_monthly_usage)
            {
                max_monthly_usage = usage;
            }
        }
    }

    const uint32_t newest = history[num_months - 1];

    // No consumption baseline, or the current volume predates the newest
    // snapshot: nothing sensible to compare against, so accept.
    if (max_monthly_usage == 0 || volume < newest)
    {
        return true;
    }

    const uint32_t current_month_usage = volume - newest;

    // 64-bit math avoids overflow when scaling the usage by the factor.
    if ((uint64_t)current_month_usage > (uint64_t)max_monthly_usage * (uint64_t)spike_factor)
    {
        return false; // implausible spike -> reject
    }

    return true;
}

// Meter ID (6.4): reverse the @p n bytes, read NUL as a space and trim. A byte
// above 0x7F makes it invalid; so does 0x7F or a control character other than
// NUL, which a text entity cannot show. @p out holds n + 1 bytes and is left
// empty when the ID is invalid.
static void decode_meter_id(const uint8_t *id_bytes, size_t n, char *out)
{
    char id[17]; // the extended meter ID (block 2) is the longest
    out[0] = '\0';
    if (n > sizeof(id))
    {
        return;
    }
    for (size_t i = 0; i < n; i++)
    {
        const uint8_t c = id_bytes[n - 1 - i];
        if (c == 0x00)
        {
            id[i] = ' ';
        }
        else if (c < 0x20 || c > 0x7E)
        {
            return;
        }
        else
        {
            id[i] = (char)c;
        }
    }
    size_t first = 0;
    size_t end = n;
    while (first < end && id[first] == ' ')
    {
        first++;
    }
    while (end > first && id[end - 1] == ' ')
    {
        end--;
    }
    memcpy(out, id + first, end - first);
    out[end - first] = '\0';
}

bool radian_parse_reply_status(const uint8_t *decoded_buffer, size_t size, struct radian_reply_status *out)
{
    constexpr RadianField LEAK_THRESHOLD = radian_40_field(Radian40Field::LeakThreshold);
    constexpr RadianField DIAGNOSTIC = radian_40_field(Radian40Field::DiagnosticWord);
    constexpr RadianField METER_ID = radian_40_field(Radian40Field::MeterId);
    constexpr RadianField BACKFLOW = radian_40_field(Radian40Field::BackflowIndex);
    constexpr RadianField LEAK_DAYS = radian_40_field(Radian40Field::LeakDays);
    static_assert(radian_field_end(DIAGNOSTIC) <= RADIAN_40_PRIMARY_MIN_SIZE, "flags read with the primary fields");
    static_assert(METER_ID.size == sizeof(out->meter_id) - 1, "room for the whole ID");

    if (out == NULL)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (decoded_buffer == NULL || size == 0)
    {
        return false;
    }

    // A capture runs on past the frame, so a shorter reply (L = 52, no tail) is
    // followed by its CRC and then by whatever came after it. Read
    // only up to the CRC that the length byte places (4.1, 6.1).
    const uint8_t length = decoded_buffer[0];
    if (length != 0)
    {
        const size_t before_crc = length > 2 ? (size_t)length - 2 : 0;
        if (before_crc < size)
        {
            size = before_crc;
        }
    }
    if (size < RADIAN_40_PRIMARY_MIN_SIZE)
    {
        return false;
    }

    out->leak_threshold = (uint16_t)radian_read_uint(decoded_buffer, LEAK_THRESHOLD);
    out->diagnostic_word = (uint16_t)radian_read_uint(decoded_buffer, DIAGNOSTIC);

    if (size >= radian_field_end(METER_ID))
    {
        decode_meter_id(decoded_buffer + METER_ID.offset, METER_ID.size, out->meter_id);
    }

    // Optional tail (6.1): only the current month's leak days (the last of the
    // 14 bytes) are read. Bit 7 of it is "stored", which the apps ignore for
    // the current month (6.4).
    if (size >= radian_field_end(LEAK_DAYS))
    {
        out->has_tail = true;
        out->backflow_index = radian_read_uint(decoded_buffer, BACKFLOW);
        out->leak_days = (uint8_t)(radian_read_uint(decoded_buffer, LEAK_DAYS, LEAK_DAYS.count - 1) & 0x7F);
    }
    return true;
}

// ---------------------------------------------------------------------------
// 0x70 and 0x6A replies (#198)
// ---------------------------------------------------------------------------

namespace
{
    // A reply of exactly @p length bytes, all of it decoded.
    bool reply_of_length(const uint8_t *frame, size_t size, size_t length)
    {
        return frame != NULL && size >= length && frame[0] == length;
    }

    uint32_t le(const uint8_t *p, size_t n)
    {
        uint32_t value = 0;
        for (size_t i = n; i > 0; i--)
        {
            value = (value << 8) | p[i - 1];
        }
        return value;
    }

    void wake_profile(const uint8_t *p, struct radian_wake_profile *out)
    {
        out->opening_hour = p[0];
        out->closing_hour = p[1];
        out->weekday_mask = (uint8_t)(p[2] & 0x7F); // bit 7 unused
    }
}

void radian_decode_packed_clock(const uint8_t *p, struct radian_packed_clock *out)
{
    const uint32_t word = le(p, 4);
    out->second = (uint8_t)(word & 0x3F);
    out->minute = (uint8_t)((word >> 6) & 0x3F);
    out->hour = (uint8_t)((word >> 12) & 0x1F);
    out->day = (uint8_t)((word >> 17) & 0x1F);
    out->weekday = (uint8_t)((word >> 22) & 0x07);
    out->month = (uint8_t)((word >> 25) & 0x0F);
    out->year = p[4];
}

void radian_decode_fdr_settings(const uint8_t *p, struct radian_fdr_settings *out)
{
    out->start_hour = p[0];
    out->start_day = (uint8_t)(p[1] & 0x1F);
    out->period = (uint8_t)((p[1] >> 5) & 0x03);
    out->turn_factor = (uint8_t)(p[2] & 0x0F);
    out->resolution = (uint8_t)(p[2] >> 4);
}

bool radian_parse_wake_profile_reply(const uint8_t *frame, size_t size, struct radian_wake_profile_reply *out)
{
    if (out == NULL)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!reply_of_length(frame, size, RADIAN_WAKE_PROFILE_REPLY_LEN))
    {
        return false;
    }
    out->status = frame[RADIAN_PAYLOAD_OFFSET];
    wake_profile(frame + 17, &out->wake);
    return true;
}

bool radian_parse_current_flow_reply(const uint8_t *frame, size_t size, struct radian_current_flow_reply *out)
{
    if (out == NULL)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!reply_of_length(frame, size, RADIAN_CURRENT_FLOW_REPLY_LEN))
    {
        return false;
    }
    out->status = frame[RADIAN_PAYLOAD_OFFSET];
    out->current_flow = le(frame + 17, 4);
    return true;
}

bool radian_parse_frame1(const uint8_t *frame, size_t size, struct radian_frame1 *out)
{
    if (out == NULL)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!reply_of_length(frame, size, RADIAN_FRAME1_LEN))
    {
        return false;
    }
    out->status = frame[RADIAN_PAYLOAD_OFFSET];
    out->index = le(frame + 17, 4);
    radian_decode_packed_clock(frame + 21, &out->clock);
    wake_profile(frame + 26, &out->wake);
    out->group = frame[29];
    out->medium = frame[30];
    out->pulse_value = frame[31];
    out->battery_left = frame[32];
    out->leak_threshold = (uint16_t)le(frame + 33, 2);
    radian_decode_fdr_settings(frame + 35, &out->fdr_settings);
    out->alarms = le(frame + 38, 3);
    decode_meter_id(frame + 41, RADIAN_FRAME_METER_ID_LEN, out->meter_id);
    out->reads_counter = frame[53];
    out->config_counter = frame[54];
    out->backflow_index = le(frame + 55, 4);
    out->backflow_flags = (uint16_t)le(frame + 59, 2);
    memcpy(out->leak_days, frame + 61, sizeof(out->leak_days));
    out->fdr_global_index = le(frame + 75, 4);
    memcpy(out->fdr, frame + 79, sizeof(out->fdr));
    return true;
}

bool radian_parse_frame7(const uint8_t *frame, size_t size, struct radian_frame7 *out)
{
    if (out == NULL)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!reply_of_length(frame, size, RADIAN_FRAME7_LEN) && !reply_of_length(frame, size, RADIAN_FRAME7_LEN_REPORTED))
    {
        return false;
    }
    out->length = frame[0];
    out->status = frame[RADIAN_PAYLOAD_OFFSET];
    out->index = le(frame + 17, 4);
    out->medium = frame[21];
    out->pulse_value = frame[22];
    radian_decode_fdr_settings(frame + 23, &out->fdr_settings);
    out->alarms = le(frame + 26, 3);
    out->backflow_index = le(frame + 29, 4);
    out->backflow_flags = (uint16_t)le(frame + 33, 2);
    out->fdr_global_index = le(frame + 35, 4);
    memcpy(out->fdr, frame + 39, sizeof(out->fdr));
    memcpy(out->water_flags, frame + 127, sizeof(out->water_flags));
    return true;
}

bool radian_parse_frame8(const uint8_t *frame, size_t size, struct radian_frame8 *out)
{
    if (out == NULL)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!reply_of_length(frame, size, RADIAN_FRAME8_LEN))
    {
        return false;
    }
    out->status = frame[RADIAN_PAYLOAD_OFFSET];
    out->group = frame[17];
    out->battery_left = frame[18];
    out->leak_threshold = (uint16_t)le(frame + 19, 2);
    out->reads_counter = frame[21];
    out->config_counter = frame[22];
    memcpy(out->leak_days, frame + 23, sizeof(out->leak_days));
    memcpy(out->fdr, frame + 37, sizeof(out->fdr));
    out->time_of_use_index = le(frame + 129, 4);
    out->billing_index = le(frame + 133, 4);
    return true;
}
