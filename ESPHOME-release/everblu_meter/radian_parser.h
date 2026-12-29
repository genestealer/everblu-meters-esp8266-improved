/**
 * @file radian_parser.h
 * @brief Parsing and CRC validation for RADIAN protocol meter frames
 *
 * Decodes and validates RADIAN protocol payloads received from Everblu Cyble
 * water/gas meters, extracting the primary reading (volume, read counter,
 * battery, daily wake window) and history availability.
 *
 * IMPORTANT LICENSING NOTICE:
 * The RADIAN protocol implementation shall not be distributed nor used for
 * commercial products. It is exposed only to demonstrate CC1101 capability to
 * read water meter indexes. There is no warranty on this software.
 */

#ifndef RADIAN_PARSER_H
#define RADIAN_PARSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Field table of the 0x40 reply
// ---------------------------------------------------------------------------
// One row per field of the full 124-byte reply to the bare 0x40 read, taken from
// docs/protocol/RADIAN_READ_PROTOCOL.md (envelope 4.1, reply layout 6.1, field
// types 6.4). Offsets count from the length byte. Rows run in frame order and
// together cover every byte once; the static_asserts below check that. Fields
// that nothing reads yet (pulse value, meter address, meter ID and others) are
// listed so later changes can use them by name.

/// Byte order of a field.
enum class RadianOrder : uint8_t
{
    Bytes,    // raw bytes, or a single byte
    LE,       // unsigned integer, least significant byte first
    Reversed, // ASCII text stored last character first
};

/// Fields of the 0x40 reply, in frame order. Comments give the meaning.
enum class Radian40Field : uint8_t
{
    Length,               // frame length L, including this byte and the CRC
    Control,              // 0x11 for a data frame
    ReaderAddress,        // reader address echoed from the request
    MeterAddress,         // 0x00, product code, year, serial (24 bits, big-endian)
    EnvelopeByte14,       // 0x00
    EnvelopeByte15,       // varies by module generation; meaning unconfirmed
    LeakThreshold,        // pulses per hour; 0 turns leak detection off
    Index,                // meter index in pulses
    DiagnosticWord,       // 16 alarm and status flags
    ClockDay,             // meter clock: day of month
    ClockMonth,           // meter clock: month
    ClockYear,            // meter clock: year - 2000
    ClockWeekday,         // meter clock: 0 open every day, else 1 Monday to 7 Sunday
    ClockHour,            // meter clock: hour
    ClockMinute,          // meter clock: minute
    ClockSecond,          // meter clock: second
    BatteryLifetime,      // months of battery life left
    MeterId,              // ASCII meter ID, stored reversed, NUL padded
    WatchdogCounter,      // expected 0
    Group,                // group number
    OpeningHour,          // daily listening window opens (0 to 23, meter time)
    ClosingHour,          // daily listening window closes (0 to 23, meter time)
    PulseValue,           // pulse weight code: volume = index x pulse weight
    ProductGeneration,    // expected 1
    InterrogationCounter, // radio reads, wraps at 255
    ConfigurationCounter, // radio configurations
    BackflowIndex,        // optional tail from here: backflow index in pulses
    BackflowFlags,        // 14 monthly backflow flags
    LeakDays,             // one byte per month: 13 down to 1 months ago, then this month
    MonthlyIndexes,       // index at the end of each month, 13 down to 1 months ago
    Crc,                  // CRC-16/KERMIT (section 4.2)
    Count
};

/// One field: where it starts, how big each element is, how many elements
/// and their byte order.
struct RadianField
{
    Radian40Field id;
    uint8_t offset;
    uint8_t size;  // bytes per element
    uint8_t count; // elements
    RadianOrder order;
};

static constexpr RadianField RADIAN_40_FIELDS[] = {
    {Radian40Field::Length, 0, 1, 1, RadianOrder::Bytes},
    {Radian40Field::Control, 1, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ReaderAddress, 2, 6, 1, RadianOrder::Bytes},
    {Radian40Field::MeterAddress, 8, 6, 1, RadianOrder::Bytes},
    {Radian40Field::EnvelopeByte14, 14, 1, 1, RadianOrder::Bytes},
    {Radian40Field::EnvelopeByte15, 15, 1, 1, RadianOrder::Bytes},
    {Radian40Field::LeakThreshold, 16, 2, 1, RadianOrder::LE},
    {Radian40Field::Index, 18, 4, 1, RadianOrder::LE},
    {Radian40Field::DiagnosticWord, 22, 2, 1, RadianOrder::LE},
    {Radian40Field::ClockDay, 24, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ClockMonth, 25, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ClockYear, 26, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ClockWeekday, 27, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ClockHour, 28, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ClockMinute, 29, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ClockSecond, 30, 1, 1, RadianOrder::Bytes},
    {Radian40Field::BatteryLifetime, 31, 1, 1, RadianOrder::Bytes},
    {Radian40Field::MeterId, 32, 10, 1, RadianOrder::Reversed},
    {Radian40Field::WatchdogCounter, 42, 1, 1, RadianOrder::Bytes},
    {Radian40Field::Group, 43, 1, 1, RadianOrder::Bytes},
    {Radian40Field::OpeningHour, 44, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ClosingHour, 45, 1, 1, RadianOrder::Bytes},
    {Radian40Field::PulseValue, 46, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ProductGeneration, 47, 1, 1, RadianOrder::Bytes},
    {Radian40Field::InterrogationCounter, 48, 1, 1, RadianOrder::Bytes},
    {Radian40Field::ConfigurationCounter, 49, 1, 1, RadianOrder::Bytes},
    {Radian40Field::BackflowIndex, 50, 4, 1, RadianOrder::LE},
    {Radian40Field::BackflowFlags, 54, 2, 1, RadianOrder::LE},
    {Radian40Field::LeakDays, 56, 1, 14, RadianOrder::Bytes},
    {Radian40Field::MonthlyIndexes, 70, 4, 13, RadianOrder::LE},
    {Radian40Field::Crc, 122, 2, 1, RadianOrder::LE},
};

/// Length of the full 0x40 reply, tail included (sections 4.1 and 6.1).
static constexpr size_t RADIAN_40_REPLY_LEN = 124;

/// Field @p id of the 0x40 reply. Use with a constant id so it is resolved at
/// compile time and the table never reaches the device's RAM.
static constexpr RadianField radian_40_field(Radian40Field id)
{
    return RADIAN_40_FIELDS[(size_t)id];
}

/// First byte after the field.
static constexpr size_t radian_field_end(RadianField field)
{
    return (size_t)field.offset + (size_t)field.size * field.count;
}

static constexpr bool radian_40_fields_are_contiguous(size_t i = 0)
{
    return i == (size_t)Radian40Field::Count
               ? true
               : RADIAN_40_FIELDS[i].id == (Radian40Field)i &&
                     RADIAN_40_FIELDS[i].offset == (i == 0 ? 0 : radian_field_end(RADIAN_40_FIELDS[i - 1])) &&
                     radian_40_fields_are_contiguous(i + 1);
}

static_assert(sizeof(RADIAN_40_FIELDS) / sizeof(RADIAN_40_FIELDS[0]) == (size_t)Radian40Field::Count,
              "one row per field");
static_assert(radian_40_fields_are_contiguous(), "rows in id order, each starting where the last ended");
static_assert(radian_field_end(radian_40_field(Radian40Field::Crc)) == RADIAN_40_REPLY_LEN,
              "the fields cover the whole 124-byte reply");

/**
 * @brief Read element @p element of an integer field (up to 4 bytes).
 *
 * The caller must already know the frame holds the field.
 */
static inline uint32_t radian_read_uint(const uint8_t *frame, RadianField field, uint8_t element = 0)
{
    const uint8_t *p = frame + field.offset + (size_t)element * field.size;
    uint32_t value = 0;
    for (uint8_t i = field.size; i > 0; i--)
    {
        value = (value << 8) | p[i - 1];
    }
    return value;
}

struct radian_primary_data
{
    uint32_t volume;
    uint8_t reads_counter;
    uint8_t battery_left;
    uint8_t time_start;
    uint8_t time_end;
    bool history_available;

    // Meter real-time clock, decoded from the frame per the RADIAN reference
    // implementation (display_meter_report in the radianprotocol.com sources):
    //   byte [24]=day  [25]=month  [26]=year (add 2000)  [28]=hour  [29]=minute  [30]=second
    // clock_valid is false when the bytes are out of range (e.g. an unset
    // clock); an invalid clock never causes the whole reading to be discarded.
    uint8_t clock_day;
    uint8_t clock_month;
    uint8_t clock_year; // two-digit year, full year = 2000 + clock_year
    uint8_t clock_hour;
    uint8_t clock_minute;
    uint8_t clock_second;
    bool clock_valid;

    // ASCII meter type / identifier string, bytes [32..42] of the frame
    // (NUL-terminated in the reference). Empty when the bytes are not printable.
    char meter_type[12]; // up to 11 printable chars + NUL
};

uint16_t radian_crc_kermit(const uint8_t *input_ptr, size_t num_bytes);
bool radian_validate_crc(const uint8_t *decoded_buffer, size_t size);
bool radian_parse_primary_data(const uint8_t *decoded_buffer, size_t size, struct radian_primary_data *out);

/// Shortest buffer radian_parse_primary_data() accepts. The index ends at byte
/// 22, but the parser has always asked for 30 bytes; kept so results do not change.
static constexpr size_t RADIAN_40_PRIMARY_MIN_SIZE = 30;

/// Number of 0x40 monthly indexes (13 months).
static constexpr size_t RADIAN_40_HISTORY_MONTHS = radian_40_field(Radian40Field::MonthlyIndexes).count;

/// History is read once 12 monthly indexes have been decoded (byte 118), as
/// the firmware always has. A full reply carries all 13.
static constexpr size_t RADIAN_40_HISTORY_MIN_SIZE =
    radian_40_field(Radian40Field::MonthlyIndexes).offset +
    (RADIAN_40_HISTORY_MONTHS - 1) * radian_40_field(Radian40Field::MonthlyIndexes).size;

/**
 * @brief Read the monthly indexes of a 0x40 reply.
 *
 * Reads every monthly index the decoded bytes hold in full, oldest first, and
 * zero-fills the rest of @p history. Reads nothing when fewer than
 * RADIAN_40_HISTORY_MIN_SIZE bytes were decoded. No checks are made on the
 * values.
 *
 * @return Number of months read (0, 12 or 13).
 */
int radian_parse_monthly_history(const uint8_t *decoded_buffer, size_t size,
                                 uint32_t history[RADIAN_40_HISTORY_MONTHS]);

/**
 * @brief Plausibility check of a reading against its own monthly history.
 *
 * Computes the implied current-month usage (@p volume minus the newest history
 * snapshot) and the largest historical monthly usage (max delta between
 * consecutive months), then rejects the reading when the current-month usage
 * exceeds @p spike_factor times the largest historical monthly usage. A
 * corrupted current volume shows up as an absurd jump versus the meter's own
 * history, so such frames are discarded rather than published.
 *
 * The check is intentionally skipped (returns true = accept) when there is
 * insufficient history to judge: @p history is NULL, fewer than 2 valid
 * months, a @p spike_factor of 0, a largest monthly usage of 0, or a @p volume
 * that predates the newest snapshot.
 *
 * @param volume        Current cumulative meter reading.
 * @param history       Array of monthly cumulative snapshots (oldest first).
 * @param num_months    Number of valid entries in @p history.
 * @param spike_factor  Multiplier applied to the largest monthly usage (e.g. 100).
 * @return true to accept the reading, false to reject it as an implausible spike.
 */
bool radian_reading_within_history_bounds(uint32_t volume, const uint32_t *history,
                                          int num_months, uint32_t spike_factor);

#endif // RADIAN_PARSER_H
