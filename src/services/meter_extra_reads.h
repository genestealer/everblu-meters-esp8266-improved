#ifndef METER_EXTRA_READS_H
#define METER_EXTRA_READS_H

#include "../core/cc1101.h"
#include "../core/radian_parser.h"

namespace MeterExtraReads
{

enum class Kind : uint8_t
{
    WakeProfile,
    CurrentFlow,
    FullFdr,
    Frame1,
    Count,
};

enum class ReplyIssue : uint8_t
{
    None,
    ShortReply,
    UnexpectedStatus,
    UnexpectedLayout,
    InvalidWakeHours,
    InvalidReadKind,
};

struct Result
{
    constexpr Result(ReadFailure failure, ReplyIssue issue = ReplyIssue::None, uint8_t code = 0)
        : failure(failure), issue(issue), code(code) {}

    ReadFailure failure;
    ReplyIssue issue;
    uint8_t code;

    bool ok() const { return failure == ReadFailure::None; }
};

struct FdrArchive
{
    uint8_t samples[180]; // Frame 8 (older), then frame 7 (newer)
    uint8_t leak_days[14]; // Current month first; high bit is the stored flag
    radian_fdr_settings settings;
    uint32_t global_index; // Pulses at the end of the newest interval
    uint8_t pulse_value;
};

struct FormattedReading
{
    char value[241];     // At most 240 characters, enough for 180 Base64-encoded FDR bytes
    char metadata[192];  // Used only for FullFdr
};

// The caller owns the radio and has tuned it for the addressed meter. These
// reads never retry and only update the output on success.
Result readWakeProfile(uint8_t year, uint32_t serial, radian_wake_profile &out);
Result readCurrentFlow(uint8_t year, uint32_t serial, uint32_t &out);
Result readFullFdr(uint8_t year, uint32_t serial, FdrArchive &out);
Result tryFrame1(uint8_t year, uint32_t serial, radian_frame1 &out);
Result readAndFormat(Kind kind, uint8_t year, uint32_t serial, FormattedReading &out);
bool formatFdrMqttPayload(const FormattedReading &reading, char *out, size_t size);
const char *label(Kind kind);

void formatResult(const Result &result, char *out, size_t size);

} // namespace MeterExtraReads

#endif
