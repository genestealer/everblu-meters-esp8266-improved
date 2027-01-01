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
// that nothing reads yet are listed so later changes can use them by name.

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

/// Control byte of a meter's data reply (section 4.1).
static constexpr uint8_t RADIAN_CONTROL_DATA = 0x11;

/// Battery lifetime byte sent once the battery has passed its expected life
/// (section 10). It does not mean "not reported".
static constexpr uint8_t RADIAN_BATTERY_PAST_LIFE = 0xFF;

struct radian_primary_data
{
    uint32_t volume; // the index, in pulses
    uint8_t reads_counter;
    uint8_t battery_left;
    uint8_t time_start;
    uint8_t time_end;
    uint8_t pulse_value;  // pulse weight code (byte 46); see radian_pulse_weight_exponent()
    bool has_pulse_value; // false when the frame was too short to hold it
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
    bool clock_unset; // year 0 with weekday 0: never set (section 6.4); clock_valid is then false

    // Bytes [32..42] of the frame read forwards, as the firmware read the meter
    // ID before #197. Nothing in the firmware publishes or logs it now; the
    // meter ID comes from radian_parse_reply_status(). Empty when not printable.
    char meter_type[12]; // up to 11 printable chars + NUL
};

uint16_t radian_crc_kermit(const uint8_t *input_ptr, size_t num_bytes);
bool radian_validate_crc(const uint8_t *decoded_buffer, size_t size);
bool radian_parse_primary_data(const uint8_t *decoded_buffer, size_t size, struct radian_primary_data *out);

/**
 * @brief Check that a reply is a data frame from the meter that was asked.
 *
 * The control byte must be 0x11 (data), the first address must be the reader
 * address our request carries and address bytes 2 to 5 of the second must be the
 * meter's year and serial (sections 2.1, 2.3 and 4.1). Address bytes 0 and 1
 * (0x00 and the product code) are not compared, as the Itron apps do not compare
 * them either. Byte 15 is not checked: it differs between module generations.
 */
bool radian_reply_is_from_meter(const uint8_t *decoded_buffer, size_t size,
                                uint8_t meter_year, uint32_t meter_serial);

/**
 * @brief Check only the addresses of a frame from a meter.
 *
 * As radian_reply_is_from_meter() without the control byte, so it applies to
 * the meter's acknowledgement too: the reader address our request carries
 * first, then the meter's year and serial in address bytes 2 to 5.
 */
bool radian_frame_is_from_meter(const uint8_t *decoded_buffer, size_t size,
                                uint8_t meter_year, uint32_t meter_serial);

/// Control byte of an acknowledgement (section 3).
static constexpr uint8_t RADIAN_CONTROL_ACK = 0x06;

/// First payload byte, after the 16-byte envelope (section 4.1).
static constexpr size_t RADIAN_PAYLOAD_OFFSET = 16;

/// What a frame from a meter is, from its length byte and control byte.
enum class RadianReplyKind : uint8_t
{
    Invalid, // shorter than its length byte, or no known length and control
    Ack,     // the 18-byte acknowledgement: control 0x06, no payload
    Error,   // a one-byte payload: an error code for 0x70 and 0x6A (5.5), a failed read for 0x40
    Data,    // control 0x11 with a payload of two bytes or more
};

/**
 * @brief Classify a decoded frame whose CRC has been checked.
 *
 * Uses the length byte, not @p size: the bytes after the frame are noise.
 * @p size must cover the whole frame.
 */
RadianReplyKind radian_reply_kind(const uint8_t *decoded_buffer, size_t size);

/**
 * @brief Litres per pulse for a pulse value code (byte 46), as a power of ten.
 *
 * Codes 0 to 7 and 11 to 18 are defined; each run means 0.0001, 0.001, 0.01,
 * 0.1, 1, 10, 100 and 1000 L per pulse in turn (section 6.4). Sets @p exponent
 * so that one pulse is 10^exponent litres.
 *
 * @return false for any other code, which must not be used to scale a reading
 *         (section 10). @p exponent is left unchanged.
 */
bool radian_pulse_weight_exponent(uint8_t code, int8_t *exponent);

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
 * @brief The recorded months of a monthly history, oldest first.
 *
 * On a 0x40 read a monthly index of 0 means the month was not recorded, for
 * example before the module was fitted (6.4, section 10). Copies the non-zero
 * entries of the first @p months entries of @p history to @p recorded, in order,
 * and zero-fills the rest of @p recorded.
 *
 * @return Number of recorded months.
 */
int radian_recorded_months(const uint32_t *history, int months,
                           uint32_t recorded[RADIAN_40_HISTORY_MONTHS]);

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
 * Months whose index is 0 were not recorded and are skipped, so usage is only
 * taken between recorded months.
 *
 * The check is intentionally skipped (returns true = accept) when there is
 * insufficient history to judge: @p history is NULL, fewer than 2 recorded
 * months, a @p spike_factor of 0, a largest monthly usage of 0, or a @p volume
 * that predates the newest recorded month.
 *
 * @param volume        Current cumulative meter reading.
 * @param history       Array of monthly cumulative snapshots (oldest first).
 * @param num_months    Number of entries of @p history to look at.
 * @param spike_factor  Multiplier applied to the largest monthly usage (e.g. 100).
 * @return true to accept the reading, false to reject it as an implausible spike.
 */
bool radian_reading_within_history_bounds(uint32_t volume, const uint32_t *history,
                                          int num_months, uint32_t spike_factor);

// ---------------------------------------------------------------------------
// Alarms, leak, backflow and meter ID (#197)
// ---------------------------------------------------------------------------

/// Bits of the diagnostic word (bytes 22 and 23, read little-endian) that are
/// published, from section 6.4. Byte 0 bit n is bit n; byte 1 bit n is bit 8 + n.
/// The meanings come from the Itron apps only. The other bits (module state,
/// option, fixed network, daylight saving and the two medium flags) are not listed.
enum class RadianDiagnosticFlag : uint8_t
{
    RadioWakeupAlarm = 0,
    MemoryAlarm = 1,
    BatteryAlarm = 2,
    StoredRemovalAlarm = 3,
    DetectionAlarm = 4,
    RemovalAlarm = 5, // "current removal alarm"
    DailyLeak = 7,
    MagneticTamper = 8,
    DailyBackflow = 15,
};

static inline bool radian_diagnostic_flag(uint16_t diagnostic_word, RadianDiagnosticFlag flag)
{
    return ((diagnostic_word >> (uint8_t)flag) & 1u) != 0;
}

/// Bytes of a meter ID (section 6.1).
static constexpr size_t RADIAN_METER_ID_LEN = radian_40_field(Radian40Field::MeterId).size;

struct radian_reply_status
{
    uint16_t diagnostic_word; // alarm and status flags; see RadianDiagnosticFlag
    uint16_t leak_threshold;  // pulses per hour; 0 turns leak detection off
    // Meter ID read the right way round, NUL padding read as spaces and trimmed.
    // Empty when the frame is too short or the ID holds a byte above 0x7E or
    // a control character other than NUL.
    char meter_id[RADIAN_METER_ID_LEN + 1];
    bool has_tail;           // the backflow index and leak days below were decoded
    uint32_t backflow_index; // pulses
    uint8_t leak_days;       // days with a leak in the current month (byte 69, bits 0 to 6)
};

/**
 * @brief Read the alarm, leak, backflow and meter ID fields of a 0x40 reply.
 *
 * Needs the RADIAN_40_PRIMARY_MIN_SIZE bytes radian_parse_primary_data() needs;
 * the meter ID needs bytes 32 to 41 and the backflow index and leak days need
 * the optional tail up to byte 69. Bytes from the CRC on are never read: when
 * the length byte is set, @p size is cut to the bytes before the CRC it places,
 * so a reply without the tail has no tail even when the capture runs on. Only
 * the meter ID is checked (no bytes above 0x7E and no control characters other
 * than NUL padding); the other values are not range-checked.
 *
 * @return false, with @p out zeroed, when the buffer is NULL or too short,
 *         or its length byte puts the CRC before byte 30.
 */
bool radian_parse_reply_status(const uint8_t *decoded_buffer, size_t size, struct radian_reply_status *out);

// ---------------------------------------------------------------------------
// 0x70 and 0x6A replies (#198)
// ---------------------------------------------------------------------------
// Layouts from docs/protocol/RADIAN_READ_PROTOCOL.md sections 5.4, 6.2 and 6.4,
// taken from the Itron apps. One water meter returned each reply parsed here on
// 1 January 2027 with these lengths (sections 5.2, 5.4 and 6.2); those replies are
// not stored as fixtures.
// Each parser takes a frame whose CRC and sender have been checked
// (cc1101_read_request()) and needs its length byte to be the exact length of
// that reply. Integers are little-endian. Byte 16 of every reply is a status
// byte, passed on unchecked: the apps store it without checking it (5.5).

/// Reply lengths (sections 5.4 and 6.3).
static constexpr size_t RADIAN_WAKE_PROFILE_REPLY_LEN = 22; // 0x6A block 3
static constexpr size_t RADIAN_CURRENT_FLOW_REPLY_LEN = 23; // 0x6A block 36
static constexpr size_t RADIAN_FRAME1_LEN = 129;
static constexpr size_t RADIAN_FRAME7_LEN = 135;          // as the apps define it
static constexpr size_t RADIAN_FRAME7_LEN_REPORTED = 137; // as the PR #165 author reports it and our capture returned
static constexpr size_t RADIAN_FRAME8_LEN = 139;

/// Meter ID in 0x70 frames (6.2): 12 bytes, stored reversed.
static constexpr size_t RADIAN_FRAME_METER_ID_LEN = 12;

/// Wake-up profile (6.4): daily window and the days it is open.
struct radian_wake_profile
{
    uint8_t opening_hour;
    uint8_t closing_hour;
    uint8_t weekday_mask; // bit 0 Monday to bit 6 Sunday: the window opens that day
};

/// Meter clock in the packed 5-byte form (6.4).
struct radian_packed_clock
{
    uint8_t second;
    uint8_t minute;
    uint8_t hour;
    uint8_t day;
    uint8_t weekday;
    uint8_t month;
    uint8_t year; // add 2000
};

/// FDR settings (6.4): how the stored consumption history is kept.
struct radian_fdr_settings
{
    uint8_t start_hour;
    uint8_t start_day;   // 1 to 31; for weekly, 1 Monday to 7 Sunday
    uint8_t period;      // 0 monthly, 1 weekly, 2 daily, 3 hourly
    uint8_t turn_factor; // 0 to 4: x1 to x10000
    uint8_t resolution;  // value width (8.1)
};

struct radian_wake_profile_reply
{
    uint8_t status;
    struct radian_wake_profile wake;
};

struct radian_current_flow_reply
{
    uint8_t status;
    uint32_t current_flow; // raw value; unit not known (section 9)
};

/// 0x70 frame 1, reading with FDR (6.2).
struct radian_frame1
{
    uint8_t status;
    uint32_t index; // pulses
    struct radian_packed_clock clock;
    struct radian_wake_profile wake;
    uint8_t group;
    uint8_t medium;
    uint8_t pulse_value;
    uint8_t battery_left;
    uint16_t leak_threshold;
    struct radian_fdr_settings fdr_settings;
    uint32_t alarms;                        // enhanced alarms, 24 flags (6.4)
    char meter_id[RADIAN_FRAME_METER_ID_LEN + 1]; // as radian_reply_status::meter_id
    uint8_t reads_counter;
    uint8_t config_counter;
    uint32_t backflow_index;
    uint16_t backflow_flags; // 14 monthly flags
    uint8_t leak_days[14];   // current month first; bit 7 "stored"
    uint32_t fdr_global_index;
    uint8_t fdr[48]; // newest 48 FDR bytes, as sent
};

/// 0x70 frame 7, full FDR first part (6.2).
struct radian_frame7
{
    uint8_t length; // 135 or 137
    uint8_t status;
    uint32_t index;
    uint8_t medium;
    uint8_t pulse_value;
    struct radian_fdr_settings fdr_settings;
    uint32_t alarms;
    uint32_t backflow_index;
    uint16_t backflow_flags;
    uint32_t fdr_global_index;
    uint8_t fdr[88];         // newest 88 FDR bytes, as sent
    uint8_t water_flags[6];  // water-intelligence flags
};

/// 0x70 frame 8, full FDR second part (6.2).
struct radian_frame8
{
    uint8_t status;
    uint8_t group;
    uint8_t battery_left;
    uint16_t leak_threshold;
    uint8_t reads_counter;
    uint8_t config_counter;
    uint8_t leak_days[14]; // current month first; bit 7 "stored"
    uint8_t fdr[92];       // older 92 FDR bytes, as sent
    uint32_t time_of_use_index;
    uint32_t billing_index;
};

void radian_decode_packed_clock(const uint8_t *packed, struct radian_packed_clock *out);
void radian_decode_fdr_settings(const uint8_t *settings, struct radian_fdr_settings *out);

/// The parsers return false, with @p out zeroed, unless the frame is exactly
/// the reply's length and all of it was decoded.
bool radian_parse_wake_profile_reply(const uint8_t *frame, size_t size, struct radian_wake_profile_reply *out);
bool radian_parse_current_flow_reply(const uint8_t *frame, size_t size, struct radian_current_flow_reply *out);
bool radian_parse_frame1(const uint8_t *frame, size_t size, struct radian_frame1 *out);
/// Accepts 135 bytes (apps) or 137 (PR #165 report); the 2 extra bytes are not read.
bool radian_parse_frame7(const uint8_t *frame, size_t size, struct radian_frame7 *out);
bool radian_parse_frame8(const uint8_t *frame, size_t size, struct radian_frame8 *out);

#endif // RADIAN_PARSER_H
