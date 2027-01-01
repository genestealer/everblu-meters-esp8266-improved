#include "meter_extra_reads.h"

#include <stdio.h>
#include <string.h>

namespace MeterExtraReads
{
namespace
{

Result checkTransport(const radian_read_result &result)
{
    if (result.error_reply)
        return {ReadFailure::ParseRejected, ReplyIssue::ShortReply, result.error_code};
    return {result.failure};
}

Result checkPayload(bool parsed, uint8_t status)
{
    if (!parsed)
        return {ReadFailure::ParseRejected, ReplyIssue::UnexpectedLayout};
    // The meaning of a non-zero status in a full reply is not verified. It
    // must not be interpreted as a one-byte error code or published as data.
    if (status != 0)
        return {ReadFailure::ParseRejected, ReplyIssue::UnexpectedStatus, status};
    return {ReadFailure::None};
}

template<RadianRequest Request, size_t Size, typename Reply>
Result readReply(uint8_t year, uint32_t serial, Reply &reply,
                 bool (*parse)(const uint8_t *, size_t, Reply *))
{
    uint8_t frame[Size];
    const auto result = cc1101_read_request(year, serial, Request, frame, sizeof(frame));
    const auto transport = checkTransport(result);
    if (!transport.ok())
        return transport;
    const bool parsed = parse(frame, result.length, &reply);
    return checkPayload(parsed, parsed ? reply.status : 0);
}

const char *shortReplyMeaning(uint8_t code)
{
    switch (code)
    {
    case 0: return "no data returned";
    case 1: return "wrong request length";
    case 2: return "unsupported block";
    case 3: return "unspecified error";
    case 4: return "unsupported frame";
    case 5: return "unsupported product";
    case 6: return "wrong meter state";
    case 7: return "access field missing";
    case 8: return "access field wrong";
    case 9: return "nothing to return";
    default: return "unknown error";
    }
}

void formatFdr(const FdrArchive &archive, FormattedReading &out)
{
    constexpr char BASE64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static_assert(sizeof(archive.samples) % 3 == 0, "no Base64 padding needed");
    static_assert(sizeof(out.value) == sizeof(archive.samples) / 3 * 4 + 1, "complete Base64 state");
    char *encoded = out.value;
    for (size_t i = 0; i < sizeof(archive.samples); i += 3)
    {
        const uint32_t triple = ((uint32_t)archive.samples[i] << 16) |
                                ((uint32_t)archive.samples[i + 1] << 8) | archive.samples[i + 2];
        *encoded++ = BASE64[triple >> 18];
        *encoded++ = BASE64[(triple >> 12) & 63];
        *encoded++ = BASE64[(triple >> 6) & 63];
        *encoded++ = BASE64[triple & 63];
    }
    *encoded = '\0';

    constexpr char HEX_DIGITS[] = "0123456789abcdef";
    char stored[2 * sizeof(archive.leak_days) + 1];
    for (size_t i = 0; i < sizeof(archive.leak_days); i++)
    {
        stored[2 * i] = HEX_DIGITS[archive.leak_days[i] >> 4];
        stored[2 * i + 1] = HEX_DIGITS[archive.leak_days[i] & 15];
    }
    stored[sizeof(stored) - 1] = '\0';
    snprintf(out.metadata, sizeof(out.metadata),
             "{\"global_index_pulses\":%lu,\"pulse_value\":%u,\"period\":%u,\"start_day\":%u,"
             "\"start_hour\":%u,\"turn_factor_code\":%u,\"resolution\":%u,\"leak_days_hex\":\"%s\"}",
             (unsigned long)archive.global_index, (unsigned)archive.pulse_value,
             (unsigned)archive.settings.period, (unsigned)archive.settings.start_day,
             (unsigned)archive.settings.start_hour, (unsigned)archive.settings.turn_factor,
             (unsigned)archive.settings.resolution, stored);
}

void formatWeekdays(uint8_t mask, char (&out)[28])
{
    constexpr char DAYS[] = "MonTueWedThuFriSatSun";
    size_t len = 0;
    for (uint8_t i = 0; i < 7; i++)
    {
        if (!(mask & (1u << i)))
            continue;
        if (len != 0)
            out[len++] = ' ';
        memcpy(out + len, DAYS + 3 * i, 3);
        len += 3;
    }
    if (len == 0)
        memcpy(out, "None", 5);
    else
        out[len] = '\0';
}

} // namespace

Result readWakeProfile(uint8_t year, uint32_t serial, radian_wake_profile &out)
{
    radian_wake_profile_reply reply;
    const auto result = readReply<RadianRequest::WakeProfile, RADIAN_WAKE_PROFILE_REPLY_LEN>(
        year, serial, reply, radian_parse_wake_profile_reply);
    if (!result.ok())
        return result;
    if (reply.wake.closing_hour > 23 || reply.wake.opening_hour > reply.wake.closing_hour)
        return {ReadFailure::ParseRejected, ReplyIssue::InvalidWakeHours};
    out = reply.wake;
    return result;
}

Result readCurrentFlow(uint8_t year, uint32_t serial, uint32_t &out)
{
    radian_current_flow_reply reply;
    const auto result = readReply<RadianRequest::CurrentFlow, RADIAN_CURRENT_FLOW_REPLY_LEN>(
        year, serial, reply, radian_parse_current_flow_reply);
    if (result.ok())
        out = reply.current_flow;
    return result;
}

Result readFullFdr(uint8_t year, uint32_t serial, FdrArchive &out)
{
    radian_frame7 newer;
    auto result = readReply<RadianRequest::Frame7, RADIAN_FRAME7_LEN_REPORTED>(
        year, serial, newer, radian_parse_frame7);
    if (!result.ok())
        return result;

    radian_frame8 older;
    result = readReply<RadianRequest::Frame8, RADIAN_FRAME8_LEN>(year, serial, older, radian_parse_frame8);
    if (!result.ok())
        return result;

    // The reply order is newest part first. Storage order is the opposite
    // (RADIAN_READ_PROTOCOL.md section 8.3; confirmed by mnbf9rca in PR #165).
    static_assert(sizeof(older.fdr) + sizeof(newer.fdr) == sizeof(out.samples), "complete FDR archive");
    memcpy(out.samples, older.fdr, sizeof(older.fdr));
    memcpy(out.samples + sizeof(older.fdr), newer.fdr, sizeof(newer.fdr));
    memcpy(out.leak_days, older.leak_days, sizeof(out.leak_days));
    out.settings = newer.fdr_settings;
    out.global_index = newer.fdr_global_index;
    out.pulse_value = newer.pulse_value;
    return result;
}

Result tryFrame1(uint8_t year, uint32_t serial, radian_frame1 &out)
{
    radian_frame1 reply;
    const auto result = readReply<RadianRequest::Frame1, RADIAN_FRAME1_LEN>(year, serial, reply, radian_parse_frame1);
    if (result.ok())
        out = reply;
    return result;
}

Result readAndFormat(Kind kind, uint8_t year, uint32_t serial, FormattedReading &out)
{
    switch (kind)
    {
    case Kind::WakeProfile:
    {
        radian_wake_profile profile;
        const auto result = readWakeProfile(year, serial, profile);
        if (result.ok())
        {
            char weekdays[28];
            formatWeekdays(profile.weekday_mask, weekdays);
            snprintf(out.value, sizeof(out.value),
                     "{\"opening_hour\":%u,\"closing_hour\":%u,\"weekday_mask\":%u,\"weekdays\":\"%s\"}",
                     (unsigned)profile.opening_hour, (unsigned)profile.closing_hour,
                     (unsigned)profile.weekday_mask, weekdays);
        }
        return result;
    }
    case Kind::CurrentFlow:
    {
        uint32_t raw;
        const auto result = readCurrentFlow(year, serial, raw);
        if (result.ok())
            snprintf(out.value, sizeof(out.value), "%lu", (unsigned long)raw);
        return result;
    }
    case Kind::FullFdr:
    {
        FdrArchive archive;
        const auto result = readFullFdr(year, serial, archive);
        if (result.ok())
            formatFdr(archive, out);
        return result;
    }
    case Kind::Frame1:
    {
        radian_frame1 frame;
        const auto result = tryFrame1(year, serial, frame);
        if (result.ok())
            snprintf(out.value, sizeof(out.value),
                     "{\"index_pulses\":%lu,\"reads_counter\":%u,\"battery_code\":%u,\"pulse_value\":%u}",
                     (unsigned long)frame.index, (unsigned)frame.reads_counter,
                     (unsigned)frame.battery_left, (unsigned)frame.pulse_value);
        return result;
    }
    case Kind::Count:
        break;
    }
    return {ReadFailure::NotAttempted, ReplyIssue::InvalidReadKind};
}

bool formatFdrMqttPayload(const FormattedReading &reading, char *out, size_t size)
{
    const int len = snprintf(out, size, "{\"samples\":\"%s\",\"metadata\":%s}", reading.value, reading.metadata);
    return len >= 0 && static_cast<size_t>(len) < size;
}

const char *label(Kind kind)
{
    switch (kind)
    {
    case Kind::WakeProfile: return "Wake profile";
    case Kind::CurrentFlow: return "Current flow";
    case Kind::FullFdr: return "Full FDR";
    case Kind::Frame1: return "Frame 1";
    case Kind::Count: break;
    }
    return "Unknown optional read";
}

void formatResult(const Result &result, char *out, size_t size)
{
    switch (result.issue)
    {
    case ReplyIssue::ShortReply:
        snprintf(out, size, "Meter %s (code %u: %s)", result.code == 0 ? "sent no data" : "refused the read",
                 (unsigned)result.code, shortReplyMeaning(result.code));
        return;
    case ReplyIssue::UnexpectedStatus:
        snprintf(out, size, "Unexpected data status %u", (unsigned)result.code);
        return;
    case ReplyIssue::UnexpectedLayout:
        snprintf(out, size, "Unexpected reply length or layout");
        return;
    case ReplyIssue::InvalidWakeHours:
        snprintf(out, size, "Invalid meter wake hours");
        return;
    case ReplyIssue::InvalidReadKind:
        snprintf(out, size, "Unknown optional read");
        return;
    case ReplyIssue::None:
        break;
    }
    // Use the single-attempt wording, not the messages about exhausting retries.
    snprintf(out, size, "%s", result.ok() ? "OK" : read_failure_message(result.failure, true));
}

} // namespace MeterExtraReads
