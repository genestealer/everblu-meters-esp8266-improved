#include <unity.h>

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "core/radian_parser.h"
#include "core/radian_decoder.h"
#include "core/cc1101.h" // ReadFailure classification helpers
#include "fixture_files.h"

static std::string trim(const std::string &s)
{
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
    {
        start++;
    }

    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
    {
        end--;
    }

    return s.substr(start, end - start);
}

static std::vector<std::string> split(const std::string &s, char delim)
{
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string part;
    while (std::getline(ss, part, delim))
    {
        out.push_back(part);
    }
    return out;
}

static bool parse_hex_bytes(const std::string &hex_string, std::vector<uint8_t> &out)
{
    out.clear();
    std::stringstream ss(hex_string);
    std::string tok;

    while (ss >> tok)
    {
        if (tok.size() != 2)
        {
            return false;
        }
        char *end = nullptr;
        long value = std::strtol(tok.c_str(), &end, 16);
        if (!(end && *end == '\0' && value >= 0 && value <= 255))
        {
            return false;
        }
        out.push_back(static_cast<uint8_t>(value));
    }

    return !out.empty();
}

static bool parse_u32_field(const std::string &input, uint32_t &out)
{
    const std::string cleaned = trim(input);
    if (cleaned.empty())
    {
        return false;
    }

    errno = 0;
    char *end = nullptr;
    unsigned long value = std::strtoul(cleaned.c_str(), &end, 10);
    if (errno != 0 || end == nullptr || *end != '\0' ||
        value > static_cast<unsigned long>(std::numeric_limits<uint32_t>::max()))
    {
        return false;
    }
    out = static_cast<uint32_t>(value);
    return true;
}

static std::ifstream open_fixture_list()
{
    const char *candidates[] = {
        "test/fixtures/meter_frames/fixtures.lst",
        "../test/fixtures/meter_frames/fixtures.lst",
        "../../test/fixtures/meter_frames/fixtures.lst",
        "../../../test/fixtures/meter_frames/fixtures.lst",
    };

    for (const char *path : candidates)
    {
        std::ifstream file(path);
        if (file.good())
        {
            return file;
        }
    }

    return std::ifstream();
}

FixtureLoadResult load_fixtures()
{
    FixtureLoadResult result{};
    std::ifstream in = open_fixture_list();
    if (!in.good())
    {
        result.fixture_file_found = false;
        return result;
    }
    result.fixture_file_found = true;

    std::string line;
    size_t line_number = 0;
    while (std::getline(in, line))
    {
        line_number++;
        line = trim(line);
        if (line.empty() || line[0] == '#')
        {
            continue;
        }
        result.data_line_count++;

        std::vector<std::string> parts = split(line, '|');
        if (parts.size() != 9)
        {
            result.parse_error_count++;
            continue;
        }

        Fixture fx;
        fx.name = trim(parts[0]);
        uint32_t history_u32 = 0;
        uint32_t crc_u32 = 0;
        bool ok = true;
        ok = ok && parse_hex_bytes(parts[1], fx.decoded);
        ok = ok && parse_u32_field(parts[2], fx.expected_volume);
        ok = ok && parse_u32_field(parts[3], fx.expected_battery);
        ok = ok && parse_u32_field(parts[4], fx.expected_counter);
        ok = ok && parse_u32_field(parts[5], fx.expected_time_start);
        ok = ok && parse_u32_field(parts[6], fx.expected_time_end);
        ok = ok && parse_u32_field(parts[7], history_u32);
        ok = ok && parse_u32_field(parts[8], crc_u32);

        if (!ok)
        {
            (void)line_number;
            result.parse_error_count++;
            continue;
        }

        fx.expected_history_available = history_u32 != 0;
        fx.expected_crc_valid = crc_u32 != 0;
        result.fixtures.push_back(fx);
    }

    return result;
}

// ---------------------------------------------------------------------------
// Raw (pre-decode) fixtures: the oversampled CC1101 RX buffer captured BEFORE
// software decode. Replaying these through radian_decode_4bitpbit() exercises
// the decoder itself against real RF, then CRC + parse, all offline.
// ---------------------------------------------------------------------------
static std::ifstream open_raw_fixture_list()
{
    const char *candidates[] = {
        "test/fixtures/meter_frames/raw_frames.lst",
        "../test/fixtures/meter_frames/raw_frames.lst",
        "../../test/fixtures/meter_frames/raw_frames.lst",
        "../../../test/fixtures/meter_frames/raw_frames.lst",
    };

    for (const char *path : candidates)
    {
        std::ifstream file(path);
        if (file.good())
        {
            return file;
        }
    }

    return std::ifstream();
}

RawFixtureLoadResult load_raw_fixtures()
{
    RawFixtureLoadResult result{};
    std::ifstream in = open_raw_fixture_list();
    if (!in.good())
    {
        result.fixture_file_found = false;
        return result;
    }
    result.fixture_file_found = true;

    std::string line;
    while (std::getline(in, line))
    {
        line = trim(line);
        if (line.empty() || line[0] == '#')
        {
            continue;
        }
        result.data_line_count++;

        std::vector<std::string> parts = split(line, '|');
        if (parts.size() != 9)
        {
            result.parse_error_count++;
            continue;
        }

        RawFixture fx;
        fx.name = trim(parts[0]);
        uint32_t history_u32 = 0;
        uint32_t crc_u32 = 0;
        bool ok = true;
        ok = ok && parse_hex_bytes(parts[1], fx.raw);
        ok = ok && parse_u32_field(parts[2], fx.expected_volume);
        ok = ok && parse_u32_field(parts[3], fx.expected_battery);
        ok = ok && parse_u32_field(parts[4], fx.expected_counter);
        ok = ok && parse_u32_field(parts[5], fx.expected_time_start);
        ok = ok && parse_u32_field(parts[6], fx.expected_time_end);
        ok = ok && parse_u32_field(parts[7], history_u32);
        ok = ok && parse_u32_field(parts[8], crc_u32);

        if (!ok)
        {
            result.parse_error_count++;
            continue;
        }

        fx.expected_history_available = history_u32 != 0;
        fx.expected_crc_valid = crc_u32 != 0;
        result.fixtures.push_back(fx);
    }

    return result;
}

void setUp(void) {}

void tearDown(void) {}

// ---------------------------------------------------------------------------
// Helpers for inline validation tests (no fixture file required)
// ---------------------------------------------------------------------------

static void make_test_buf(uint8_t *buf, size_t size, uint32_t volume,
                          uint8_t time_start, uint8_t time_end)
{
    memset(buf, 0, size);
    buf[18] = volume & 0xFFU;
    buf[19] = (volume >> 8) & 0xFFU;
    buf[20] = (volume >> 16) & 0xFFU;
    buf[21] = (volume >> 24) & 0xFFU;
    buf[31] = 10; // battery_left: valid (not 0xFF)
    buf[44] = time_start;
    buf[45] = time_end;
    buf[48] = 5; // reads_counter: valid (not 0xFF)
}

void test_radian_parse_primary_volume_rejection(void)
{
    uint8_t buf[120];
    struct radian_primary_data out;

    // volume == 0 is a reading: a new or reset meter (#196)
    make_test_buf(buf, sizeof(buf), 0UL, 6, 18);
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
    TEST_ASSERT_EQUAL_UINT32(0, out.volume);

    // volume == 0xFFFFFFFF must fail
    make_test_buf(buf, sizeof(buf), 0xFFFFFFFFUL, 6, 18);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), &out));

    // volume > 1,000,000,000 must fail (physically impossible)
    make_test_buf(buf, sizeof(buf), 1000000001UL, 6, 18);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), &out));

    // volume exactly at the 1B limit must pass
    make_test_buf(buf, sizeof(buf), 1000000000UL, 6, 18);
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
    TEST_ASSERT_EQUAL_UINT32(1000000000UL, out.volume);

    // normal volume must pass
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
    TEST_ASSERT_EQUAL_UINT32(774431UL, out.volume);
}

void test_radian_parse_primary_time_rejection(void)
{
    uint8_t buf[120];
    struct radian_primary_data out;

    // time_start out of range: frame must be rejected
    make_test_buf(buf, sizeof(buf), 774431UL, 128, 6);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), &out));

    // time_end out of range: frame must be rejected
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 255);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), &out));

    // both out of range: frame must be rejected
    make_test_buf(buf, sizeof(buf), 774431UL, 200, 200);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), &out));

    // The boundary: hour 24 does not exist, hour 23 does.
    make_test_buf(buf, sizeof(buf), 774431UL, 24, 18);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), &out));
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 24);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), &out));
    make_test_buf(buf, sizeof(buf), 774431UL, 23, 23);
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));

    // valid time values: frame accepted and values passed through unchanged
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
    TEST_ASSERT_EQUAL_UINT32(6, out.time_start);
    TEST_ASSERT_EQUAL_UINT32(18, out.time_end);
}

void test_radian_parse_primary_data_edge_cases(void)
{
    uint8_t buf[120];
    struct radian_primary_data out;

    // out == NULL must fail regardless of buffer contents.
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, sizeof(buf), nullptr));

    // decoded_buffer == NULL must fail.
    TEST_ASSERT_FALSE(radian_parse_primary_data(nullptr, sizeof(buf), &out));

    // size < 30 must fail (not enough bytes for the volume field).
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    TEST_ASSERT_FALSE(radian_parse_primary_data(buf, 20, &out));

    // battery_left == 0xFF: the battery has passed its expected life (#170). The
    // frame is still valid; parse_meter_report() publishes it as 0 months.
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    buf[31] = 0xFF;
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
    TEST_ASSERT_EQUAL_UINT32(0xFF, out.battery_left);

    // reads_counter == 0xFF is an ordinary value: the counter wraps 255 -> 0.
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    buf[48] = 0xFF;
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
    TEST_ASSERT_EQUAL_UINT32(0xFF, out.reads_counter);

    // 30 <= size < 49: volume is parsed but the extended fields (battery,
    // counter, wake window) and history are skipped and remain zero.
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, 40, &out));
    TEST_ASSERT_EQUAL_UINT32(774431UL, out.volume);
    TEST_ASSERT_EQUAL_UINT32(0, out.battery_left);
    TEST_ASSERT_EQUAL_UINT32(0, out.reads_counter);
    TEST_ASSERT_EQUAL_UINT32(0, out.time_start);
    TEST_ASSERT_EQUAL_UINT32(0, out.time_end);
    TEST_ASSERT_FALSE(out.history_available);

    // size >= 118 sets history_available.
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
    TEST_ASSERT_TRUE(out.history_available);
}

// ---------------------------------------------------------------------------
// CRC validation coverage (radian_validate_crc)
//
// Exercised end-to-end elsewhere only through captured fixtures, which may be
// absent in CI. These direct tests keep the function covered unconditionally.
// ---------------------------------------------------------------------------
void test_radian_validate_crc(void)
{
    // Build a well-formed frame: buf[0] = length, buf[len-2..len-1] =
    // CRC-16/KERMIT (big-endian) over bytes [0 .. len-3] (INCLUDING the length
    // byte, per the RADIAN reference and known-good captures).
    uint8_t buf[8] = {8, 0x11, 0x22, 0x33, 0x44, 0x55, 0, 0};
    const uint16_t crc = radian_crc_kermit(&buf[0], 6);
    buf[6] = static_cast<uint8_t>(crc >> 8);
    buf[7] = static_cast<uint8_t>(crc & 0xFF);
    TEST_ASSERT_TRUE(radian_validate_crc(buf, sizeof(buf)));

    // A corrupted payload byte must fail the CRC check.
    uint8_t bad[8];
    memcpy(bad, buf, sizeof(buf));
    bad[3] ^= 0xFF;
    TEST_ASSERT_FALSE(radian_validate_crc(bad, sizeof(bad)));

    // NULL buffer and undersized buffers are rejected.
    TEST_ASSERT_FALSE(radian_validate_crc(nullptr, sizeof(buf)));
    uint8_t tiny[3] = {3, 0, 0};
    TEST_ASSERT_FALSE(radian_validate_crc(tiny, sizeof(tiny)));

    // length_field advertising fewer than 4 bytes is rejected.
    uint8_t short_len[8] = {3, 0, 0, 0, 0, 0, 0, 0};
    TEST_ASSERT_FALSE(radian_validate_crc(short_len, sizeof(short_len)));

    // length_field larger than the buffer means the CRC trailer was never
    // decoded, so the frame is unverifiable and must be rejected.
    uint8_t long_len[8] = {200, 0, 0, 0, 0, 0, 0, 0};
    TEST_ASSERT_FALSE(radian_validate_crc(long_len, sizeof(long_len)));

    // length_field == 0 falls back to the actual buffer size.
    uint8_t implicit[8] = {0, 0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0, 0};
    const uint16_t crc2 = radian_crc_kermit(&implicit[0], sizeof(implicit) - 2);
    implicit[6] = static_cast<uint8_t>(crc2 >> 8);
    implicit[7] = static_cast<uint8_t>(crc2 & 0xFF);
    TEST_ASSERT_TRUE(radian_validate_crc(implicit, sizeof(implicit)));
}

// A real, CRC-valid 124-byte EverBlu response captured on device (meter 257750,
// clock 09/07/2026 13:03:04). Locks in the include-byte-0 CRC convention: the
// CRC-16/KERMIT over bytes [0..121] equals the trailer at [122..123] = 0x7A60.
void test_radian_validate_crc_real_frame(void)
{
    static const uint8_t frame[] = {
        0x7C, 0x11, 0x00, 0x45, 0x20, 0x0A, 0x50, 0x14, 0x00, 0x45, 0x14, 0x03,
        0xEE, 0xD6, 0x00, 0x01, 0x08, 0x00, 0x98, 0x33, 0x0C, 0x00, 0x40, 0x06,
        0x09, 0x07, 0x1A, 0x04, 0x0D, 0x03, 0x04, 0x5C, 0x31, 0x33, 0x33, 0x32,
        0x39, 0x30, 0x41, 0x4C, 0x30, 0x32, 0x00, 0x00, 0x06, 0x12, 0x04, 0x01,
        0xA4, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x80, 0x80, 0x80,
        0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x84, 0x80, 0x80, 0x80, 0x31, 0x2F,
        0x0A, 0x00, 0xB6, 0x70, 0x0A, 0x00, 0xF5, 0xB1, 0x0A, 0x00, 0x10, 0xE0,
        0x0A, 0x00, 0x8D, 0x02, 0x0B, 0x00, 0x04, 0x1F, 0x0B, 0x00, 0xBD, 0x3E,
        0x0B, 0x00, 0xFF, 0x5D, 0x0B, 0x00, 0x9A, 0x79, 0x0B, 0x00, 0x07, 0x97,
        0x0B, 0x00, 0x75, 0xC0, 0x0B, 0x00, 0x0D, 0xE6, 0x0B, 0x00, 0x2C, 0x17,
        0x0C, 0x00, 0x7A, 0x60};

    // Full 124-byte frame validates.
    TEST_ASSERT_TRUE(radian_validate_crc(frame, sizeof(frame)));

    // Real decodes carry trailing decoder noise past the frame; validation must
    // still pass because it uses the length byte to locate the CRC at [122-123].
    uint8_t padded[160];
    memset(padded, 0xAA, sizeof(padded));
    memcpy(padded, frame, sizeof(frame));
    TEST_ASSERT_TRUE(radian_validate_crc(padded, sizeof(padded)));

    // A single corrupted payload byte must fail.
    uint8_t bad[sizeof(frame)];
    memcpy(bad, frame, sizeof(frame));
    bad[18] ^= 0x01; // flip a volume bit
    TEST_ASSERT_FALSE(radian_validate_crc(bad, sizeof(bad)));
}

// ---------------------------------------------------------------------------
// Extended field decode: meter real-time clock and identifier string.
//
// Byte offsets confirmed against the RADIAN reference implementation
// (display_meter_report in the radianprotocol.com sources) and verified
// against the captured home_001 fixture:
//   [24]=day [25]=month [26]=year(20xx) [28]=hour [29]=minute [30]=second
//   [32..42]=ASCII meter type/identifier
// ---------------------------------------------------------------------------
void test_radian_parse_extended_fields_home001(void)
{
    // Captured EverBlu Cyble response (test/fixtures/meter_frames/fixtures.lst,
    // fixture "home_001"). This is the real 120-byte decoded frame.
    static const uint8_t frame[] = {
        0x7C, 0x11, 0x00, 0x45, 0x20, 0x0A, 0x50, 0x14, 0x00, 0x45, 0x14, 0x03,
        0xEE, 0xD6, 0x00, 0x01, 0x08, 0x00, 0x45, 0xBB, 0x0B, 0x00, 0x40, 0x06,
        0x1B, 0x04, 0x1A, 0x01, 0x09, 0x3B, 0x31, 0x5F, 0x31, 0x33, 0x33, 0x32,
        0x39, 0x30, 0x41, 0x4C, 0x30, 0x32, 0x00, 0x00, 0x06, 0x12, 0x04, 0x01,
        0xD7, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x80, 0x80, 0x80,
        0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x84, 0xCB, 0x9D,
        0x09, 0x00, 0x36, 0xC4, 0x09, 0x00, 0xF5, 0xF5, 0x09, 0x00, 0x31, 0x2F,
        0x0A, 0x00, 0xB6, 0x70, 0x0A, 0x00, 0xF5, 0xB1, 0x0A, 0x00, 0x10, 0xE0,
        0x0A, 0x00, 0x8D, 0x02, 0x0B, 0x00, 0x04, 0x1F, 0x0B, 0x00, 0xBD, 0x3E,
        0x0B, 0x00, 0xFF, 0x5D, 0x0B, 0x00, 0x9A, 0x79, 0x0B, 0x00, 0x07, 0x97};

    struct radian_primary_data out;
    TEST_ASSERT_TRUE(radian_parse_primary_data(frame, sizeof(frame), &out));

    // Sanity: the already-supported fields still decode as expected.
    TEST_ASSERT_EQUAL_UINT32(768837UL, out.volume);
    TEST_ASSERT_EQUAL_UINT8(6, out.time_start);
    TEST_ASSERT_EQUAL_UINT8(18, out.time_end);

    // Meter real-time clock: 27/04/2026 09:59:49.
    TEST_ASSERT_TRUE(out.clock_valid);
    TEST_ASSERT_EQUAL_UINT8(27, out.clock_day);
    TEST_ASSERT_EQUAL_UINT8(4, out.clock_month);
    TEST_ASSERT_EQUAL_UINT8(26, out.clock_year); // 2000 + 26 = 2026
    TEST_ASSERT_EQUAL_UINT8(9, out.clock_hour);
    TEST_ASSERT_EQUAL_UINT8(59, out.clock_minute);
    TEST_ASSERT_EQUAL_UINT8(49, out.clock_second);

    // ASCII meter type / identifier string (bytes [32..42]).
    TEST_ASSERT_EQUAL_STRING("133290AL02", out.meter_type);
}

// A frame large enough for the primary fields but too short to reach the
// clock/identifier bytes must decode cleanly with those extras left blank.
void test_radian_parse_extended_fields_absent_when_short(void)
{
    // Full-size backing buffer (make_test_buf writes up to index 48), but the
    // reading is parsed with a logical size of 30 so the clock/type bytes are
    // out of range.
    uint8_t buf[120];
    make_test_buf(buf, sizeof(buf), 774431UL, 6, 18);
    struct radian_primary_data out;
    TEST_ASSERT_TRUE(radian_parse_primary_data(buf, 30, &out));
    TEST_ASSERT_FALSE(out.clock_valid);
    TEST_ASSERT_EQUAL_STRING("", out.meter_type);
}

void test_replay_meter_fixtures(void)
{
    FixtureLoadResult loaded = load_fixtures();

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(
        0,
        static_cast<uint32_t>(loaded.parse_error_count),
        "Malformed fixture line(s) found in fixtures.lst");

    std::vector<Fixture> fixtures = loaded.fixtures;

    if (!loaded.fixture_file_found || fixtures.empty())
    {
        TEST_PASS_MESSAGE("No meter fixtures present yet. Capture frames and append fixtures.lst.");
        return;
    }

    for (const Fixture &fx : fixtures)
    {
        TEST_ASSERT_TRUE_MESSAGE(!fx.decoded.empty(), fx.name.c_str());

        bool crc_ok = radian_validate_crc(fx.decoded.data(), fx.decoded.size());
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            fx.expected_crc_valid ? 1 : 0,
            crc_ok ? 1 : 0,
            fx.name.c_str());

        if (!crc_ok)
        {
            continue;
        }

        struct radian_primary_data parsed;
        bool parsed_ok = radian_parse_primary_data(fx.decoded.data(), fx.decoded.size(), &parsed);
        TEST_ASSERT_TRUE_MESSAGE(parsed_ok, fx.name.c_str());

        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_volume, parsed.volume, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_battery, parsed.battery_left, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_counter, parsed.reads_counter, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_time_start, parsed.time_start, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_time_end, parsed.time_end, fx.name.c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            fx.expected_history_available ? 1 : 0,
            parsed.history_available ? 1 : 0,
            fx.name.c_str());
    }
}

// Replay raw pre-decode RF captures through the full offline pipeline:
//   raw oversampled buffer -> radian_decode_4bitpbit() -> CRC -> parse.
// Unlike test_replay_meter_fixtures (which starts from already-decoded bytes),
// this exercises the decoder against real on-air captures, so the decode path
// can be refactored with confidence while the meter is asleep.
void test_replay_raw_meter_fixtures(void)
{
    RawFixtureLoadResult loaded = load_raw_fixtures();

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(
        0,
        static_cast<uint32_t>(loaded.parse_error_count),
        "Malformed fixture line(s) found in raw_frames.lst");

    if (!loaded.fixture_file_found || loaded.fixtures.empty())
    {
        TEST_PASS_MESSAGE("No raw meter captures present yet. Capture with debug_cc1101 and append raw_frames.lst.");
        return;
    }

    for (const RawFixture &fx : loaded.fixtures)
    {
        TEST_ASSERT_TRUE_MESSAGE(!fx.raw.empty(), fx.name.c_str());

        // Decode the oversampled buffer exactly as the firmware does, including
        // decode_4bitpbit_serial()'s 200-byte limit: a long noisy tail fills it
        // and is returned, where a bigger buffer would decode on into the noise
        // and reject the whole frame for framing errors.
        uint8_t decoded[200];
        uint8_t decoded_len = radian_decode_4bitpbit(
            fx.raw.data(), static_cast<int>(fx.raw.size()), decoded, sizeof(decoded));
        TEST_ASSERT_TRUE_MESSAGE(decoded_len > 0, fx.name.c_str());

        bool crc_ok = radian_validate_crc(decoded, decoded_len);
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            fx.expected_crc_valid ? 1 : 0,
            crc_ok ? 1 : 0,
            fx.name.c_str());

        if (!crc_ok)
        {
            continue;
        }

        struct radian_primary_data parsed;
        bool parsed_ok = radian_parse_primary_data(decoded, decoded_len, &parsed);
        TEST_ASSERT_TRUE_MESSAGE(parsed_ok, fx.name.c_str());

        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_volume, parsed.volume, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_battery, parsed.battery_left, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_counter, parsed.reads_counter, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_time_start, parsed.time_start, fx.name.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(fx.expected_time_end, parsed.time_end, fx.name.c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            fx.expected_history_available ? 1 : 0,
            parsed.history_available ? 1 : 0,
            fx.name.c_str());
    }
}

// ---------------------------------------------------------------------------
// 4-bit-per-bit decoder coverage (issue #118)
//
// radian_decode_4bitpbit() is the single, shared implementation of the RADIAN
// 4x-oversampled bit-recovery algorithm; the firmware wrapper
// decode_4bitpbit_serial() in cc1101.cpp now delegates to it. This encoder is
// an *independent* implementation of the on-air framing, so a clean round-trip
// (encode -> decode == original) validates the shared decode path against a
// known-good oversampled bitstream.
//
// On-air framing per byte: 8 data bits (LSB first) + 3 stop bits (1), with a
// single start/separator bit (0) between bytes. Each logical bit is
// transmitted as four identical samples; samples are packed MSB-first into the
// RX buffer bytes exactly as the CC1101 delivers them.
// ---------------------------------------------------------------------------
static void encode_4x_oversampled(const std::vector<uint8_t> &msg,
                                  std::vector<uint8_t> &out)
{
    std::vector<uint8_t> bits; // logical bits in transmission order

    for (uint8_t value : msg)
    {
        for (int i = 0; i < 8; i++) // 8 data bits, LSB first
        {
            bits.push_back(static_cast<uint8_t>((value >> i) & 1U));
        }
        bits.push_back(1); // 3 stop bits
        bits.push_back(1);
        bits.push_back(1);
        bits.push_back(0); // start/separator bit terminating this byte
    }

    // Trailing high run so the decoder flushes (and therefore counts) the final
    // separator bit; the decoder only emits a run when the polarity changes.
    for (int i = 0; i < 8; i++)
    {
        bits.push_back(1);
    }

    // Each logical bit -> four identical samples.
    std::vector<uint8_t> samples;
    samples.reserve(bits.size() * 4);
    for (uint8_t b : bits)
    {
        for (int s = 0; s < 4; s++)
        {
            samples.push_back(b);
        }
    }

    // The framing yields 12 logical bits per byte plus an 8-bit trailing run,
    // so the sample count (4 * (12*N + 8)) is always a multiple of 8 - no
    // padding is required before packing.

    // Pack MSB-first, matching how the CC1101 FIFO bytes are consumed.
    out.clear();
    out.reserve(samples.size() / 8);
    for (size_t i = 0; i < samples.size(); i += 8)
    {
        uint8_t v = 0;
        for (int b = 0; b < 8; b++)
        {
            v = static_cast<uint8_t>((v << 1) | (samples[i + b] & 1U));
        }
        out.push_back(v);
    }
}

static void assert_decode_roundtrip(const std::vector<uint8_t> &message)
{
    std::vector<uint8_t> oversampled;
    encode_4x_oversampled(message, oversampled);

    uint8_t decoded[256];
    uint8_t count = radian_decode_4bitpbit(
        oversampled.data(), static_cast<int>(oversampled.size()),
        decoded, static_cast<int>(sizeof(decoded)));

    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(message.size()),
                             static_cast<uint32_t>(count));
    for (size_t i = 0; i < message.size(); i++)
    {
        TEST_ASSERT_EQUAL_HEX8(message[i], decoded[i]);
    }
}

void test_radian_decode_roundtrip(void)
{
    // Bit patterns chosen to exercise all-zero, all-one, alternating and
    // sequential bytes through the run-length recovery.
    assert_decode_roundtrip({0xA5});
    assert_decode_roundtrip({0x00, 0xFF, 0xA5, 0x5A, 0x01, 0x80, 0x7F, 0xFE});

    std::vector<uint8_t> sequential;
    for (int i = 0; i < 32; i++)
    {
        sequential.push_back(static_cast<uint8_t>(i * 7 + 1));
    }
    assert_decode_roundtrip(sequential);
}

void test_radian_decode_rejects_empty_and_null(void)
{
    uint8_t decoded[16];
    // A full 4-byte buffer so rx_len=4 never implies an out-of-bounds read,
    // even if a future change reordered the guard checks.
    uint8_t sample[4] = {0xF0, 0xF0, 0xF0, 0xF0};

    TEST_ASSERT_EQUAL_UINT32(0, radian_decode_4bitpbit(nullptr, 4, decoded, sizeof(decoded)));
    TEST_ASSERT_EQUAL_UINT32(0, radian_decode_4bitpbit(sample, 0, decoded, sizeof(decoded)));
    TEST_ASSERT_EQUAL_UINT32(0, radian_decode_4bitpbit(sample, 4, nullptr, sizeof(decoded)));
    TEST_ASSERT_EQUAL_UINT32(0, radian_decode_4bitpbit(sample, 4, decoded, 0));
}

// ---------------------------------------------------------------------------
// Sample-level helpers: expose the oversampled bitstream so tests can inject
// glitches / corruption that the byte-level encode helper cannot express.
// Framing matches encode_4x_oversampled(): per byte, 8 data bits (LSB first)
// + 3 stop bits (1) + 1 separator (0), each logical bit repeated 4x, plus a
// trailing 8-bit high run so the decoder flushes the final separator.
// ---------------------------------------------------------------------------
static void oversample_bits(const std::vector<uint8_t> &msg,
                            std::vector<uint8_t> &samples)
{
    std::vector<uint8_t> bits;
    for (uint8_t value : msg)
    {
        for (int i = 0; i < 8; i++)
            bits.push_back(static_cast<uint8_t>((value >> i) & 1U));
        bits.push_back(1);
        bits.push_back(1);
        bits.push_back(1);
        bits.push_back(0);
    }
    for (int i = 0; i < 8; i++)
        bits.push_back(1);

    samples.clear();
    samples.reserve(bits.size() * 4);
    for (uint8_t b : bits)
        for (int s = 0; s < 4; s++)
            samples.push_back(static_cast<uint8_t>(b & 1U));
}

// Pack a flat sample vector (0/1) MSB-first into bytes, zero-padding the tail.
static void pack_samples(const std::vector<uint8_t> &samples,
                         std::vector<uint8_t> &out)
{
    out.clear();
    out.reserve((samples.size() + 7) / 8);
    for (size_t i = 0; i < samples.size(); i += 8)
    {
        uint8_t v = 0;
        for (int b = 0; b < 8; b++)
        {
            uint8_t s = (i + b < samples.size())
                            ? static_cast<uint8_t>(samples[i + b] & 1U)
                            : 0;
            v = static_cast<uint8_t>((v << 1) | s);
        }
        out.push_back(v);
    }
}

// A single-sample polarity flip inside an isolated bit run must be tolerated
// (the decoder's glitch-recovery path, `bit_cnt == 1`) and still decode to the
// original bytes. An alternating message (0x55 / 0xAA) makes each data bit its
// own 4-sample run, so flipping one interior sample produces a lone 1-sample
// run at the transition that the decoder absorbs.
void test_radian_decode_tolerates_single_sample_glitch(void)
{
    const std::vector<uint8_t> message = {0x55, 0xAA};

    std::vector<uint8_t> samples;
    oversample_bits(message, samples);

    // Index 5 sits inside the second data bit's run (an isolated run of four),
    // exercising the single-sample glitch branch without desyncing the frame.
    samples[5] ^= 1U;

    std::vector<uint8_t> rx;
    pack_samples(samples, rx);

    uint8_t decoded[64];
    uint8_t count = radian_decode_4bitpbit(
        rx.data(), static_cast<int>(rx.size()), decoded, sizeof(decoded));

    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(message.size()), count);
    TEST_ASSERT_EQUAL_HEX8(message[0], decoded[0]);
    TEST_ASSERT_EQUAL_HEX8(message[1], decoded[1]);
}

// When the destination buffer fills before the frame ends, the decoder must
// stop and return the number of bytes written (exercises the
// `dest_byte_cnt >= decoded_max` early-return guards).
void test_radian_decode_truncates_on_full_buffer(void)
{
    std::vector<uint8_t> message;
    for (int i = 0; i < 8; i++)
        message.push_back(static_cast<uint8_t>(0x11 * (i + 1)));

    std::vector<uint8_t> oversampled;
    encode_4x_oversampled(message, oversampled);

    uint8_t decoded[3];
    uint8_t count = radian_decode_4bitpbit(
        oversampled.data(), static_cast<int>(oversampled.size()),
        decoded, static_cast<int>(sizeof(decoded)));

    // Never writes past the buffer, and the bytes it did emit are correct.
    TEST_ASSERT_TRUE(count <= sizeof(decoded));
    TEST_ASSERT_EQUAL_HEX8(message[0], decoded[0]);
    TEST_ASSERT_EQUAL_HEX8(message[1], decoded[1]);
}

// A frame whose stop bits are corrupted to 0 accumulates framing errors; once
// they exceed half the decoded byte count the decoder rejects the frame
// (returns 0). Corrupting every byte's stop region guarantees rejection.
void test_radian_decode_rejects_framing_errors(void)
{
    const std::vector<uint8_t> message = {0x00, 0x00, 0x00, 0x00};

    std::vector<uint8_t> samples;
    oversample_bits(message, samples);

    // Each byte occupies 12 logical bits (48 samples): data[0..31] then
    // stop/separator[32..47]. Force the three stop bits of every byte low so
    // the stop-bit check at dest_bit_cnt == 10 flags a framing error.
    const size_t bits_per_byte = 12;
    for (size_t b = 0; b < message.size(); b++)
    {
        size_t base = b * bits_per_byte * 4;
        for (size_t s = base + 32; s < base + 44 && s < samples.size(); s++)
            samples[s] = 0;
    }

    std::vector<uint8_t> rx;
    pack_samples(samples, rx);

    uint8_t decoded[64];
    uint8_t count = radian_decode_4bitpbit(
        rx.data(), static_cast<int>(rx.size()), decoded, sizeof(decoded));

    TEST_ASSERT_EQUAL_UINT32(0, count);
}

// A buffer with no polarity transitions (all samples identical) never flushes
// a run, so no bytes are decoded: the decoder returns 0 via the
// `dest_byte_cnt == 0` path at the end.
void test_radian_decode_returns_zero_without_transitions(void)
{
    uint8_t all_high[16];
    memset(all_high, 0xFF, sizeof(all_high));
    uint8_t decoded[16];
    TEST_ASSERT_EQUAL_UINT32(
        0, radian_decode_4bitpbit(all_high, sizeof(all_high), decoded, sizeof(decoded)));

    uint8_t all_low[16];
    memset(all_low, 0x00, sizeof(all_low));
    TEST_ASSERT_EQUAL_UINT32(
        0, radian_decode_4bitpbit(all_low, sizeof(all_low), decoded, sizeof(decoded)));
}

// A framing error that fills the destination buffer must stop immediately and
// return the bytes written so far (the framing-error branch's buffer-full
// guard), rather than running on to the end-of-frame rejection.
void test_radian_decode_framing_error_truncates(void)
{
    const std::vector<uint8_t> message = {0x00, 0x00, 0x00, 0x00};

    std::vector<uint8_t> samples;
    oversample_bits(message, samples);

    const size_t bits_per_byte = 12;
    for (size_t b = 0; b < message.size(); b++)
    {
        size_t base = b * bits_per_byte * 4;
        for (size_t s = base + 32; s < base + 44 && s < samples.size(); s++)
            samples[s] = 0;
    }

    std::vector<uint8_t> rx;
    pack_samples(samples, rx);

    // decoded_max = 2 fills after the second framing-error byte, forcing the
    // early return from inside the framing-error path.
    uint8_t decoded[2];
    uint8_t count = radian_decode_4bitpbit(
        rx.data(), static_cast<int>(rx.size()), decoded, sizeof(decoded));

    TEST_ASSERT_EQUAL_UINT32(2, count);
}

// ---------------------------------------------------------------------------
// Reading-vs-history plausibility guard
//
// radian_reading_within_history_bounds() rejects a reading whose implied
// current-month usage exceeds 100x the largest historical monthly usage. The
// check is skipped (accepts) when history is insufficient to judge.
// ---------------------------------------------------------------------------
void test_radian_reading_within_history_bounds(void)
{
    // Steady ~1000 L/month history; largest monthly usage = 1000 L.
    const uint32_t history[] = {10000, 11000, 12000, 13000, 14000};
    const int months = 5;

    // Normal current-month usage (~1000 L) is well within bounds -> accept.
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(15000, history, months, 100UL));

    // Exactly 100x the largest monthly usage (100000 L) is the boundary and
    // must still be accepted (only a strictly greater jump is rejected).
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(14000 + 100000, history, months, 100UL));

    // One litre beyond 100x is an implausible spike -> reject.
    TEST_ASSERT_FALSE(radian_reading_within_history_bounds(14000 + 100001, history, months, 100UL));

    // A grossly corrupted reading -> reject.
    TEST_ASSERT_FALSE(radian_reading_within_history_bounds(500000000UL, history, months, 100UL));

    // A decreasing month (meter reset/rollover) is skipped when computing the
    // largest usage; the remaining rising months (all 1000 L) still bound the
    // check. Newest = 2500.
    const uint32_t with_reset[] = {10000, 11000, 500, 1500, 2500};
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(2500 + 1000, with_reset, 5, 100UL));
    TEST_ASSERT_FALSE(radian_reading_within_history_bounds(2500 + 100001, with_reset, 5, 100UL));
}

void test_radian_reading_within_history_bounds_skips_when_insufficient(void)
{
    const uint32_t history[] = {10000, 11000, 12000};

    // NULL history -> accept (skip).
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(999999999UL, nullptr, 3, 100UL));

    // Fewer than 2 months -> accept (skip).
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(999999999UL, history, 1, 100UL));

    // spike_factor 0 -> accept (skip).
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(999999999UL, history, 3, 0UL));

    // Flat history (largest monthly usage == 0) -> accept (skip), no baseline.
    const uint32_t flat[] = {5000, 5000, 5000};
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(999999999UL, flat, 3, 100UL));

    // Current volume predates the newest snapshot -> accept (skip).
    TEST_ASSERT_TRUE(radian_reading_within_history_bounds(11500, history, 3, 100UL));
}

// ---------------------------------------------------------------------------
// Read failure classification: a silent meter, a corrupted frame, a frame with
// invalid fields and a read the radio never attempted must each produce
// distinct, non-empty guidance so users are not told to "check distance" when
// the real problem is RF quality or an unusable METER_CODE.
// ---------------------------------------------------------------------------
void test_read_failure_messages_are_distinct(void)
{
    const ReadFailure reasons[] = {ReadFailure::None, ReadFailure::NotAttempted,
                                   ReadFailure::NoReply, ReadFailure::CrcFailed,
                                   ReadFailure::ParseRejected};

    for (ReadFailure reason : reasons)
    {
        TEST_ASSERT_NOT_NULL(read_failure_message(reason, true));
        TEST_ASSERT_NOT_NULL(read_failure_message(reason, false));
        TEST_ASSERT_TRUE(strlen(read_failure_message(reason, true)) > 0);
        TEST_ASSERT_TRUE(strlen(read_failure_message(reason, false)) > 0);
        TEST_ASSERT_NOT_NULL(read_failure_log_suffix(reason));
    }

    // A corrupted frame must not be reported as "no meter response".
    TEST_ASSERT_NOT_EQUAL(0, strcmp(read_failure_message(ReadFailure::CrcFailed, true),
                                    read_failure_message(ReadFailure::NoReply, true)));
    TEST_ASSERT_NOT_EQUAL(0, strcmp(read_failure_message(ReadFailure::ParseRejected, true),
                                    read_failure_message(ReadFailure::NoReply, true)));
    TEST_ASSERT_NOT_EQUAL(0, strcmp(read_failure_message(ReadFailure::CrcFailed, true),
                                    read_failure_message(ReadFailure::ParseRejected, true)));

    // A read the radio never attempted must not be reported as a radio symptom.
    TEST_ASSERT_NOT_EQUAL(0, strcmp(read_failure_message(ReadFailure::NotAttempted, true),
                                    read_failure_message(ReadFailure::NoReply, true)));
    TEST_ASSERT_NOT_EQUAL(0, strcmp(read_failure_message(ReadFailure::NotAttempted, false),
                                    read_failure_message(ReadFailure::NoReply, false)));
    TEST_ASSERT_TRUE(strlen(read_failure_log_suffix(ReadFailure::NotAttempted)) > 0);

    // Retrying cannot fix a configuration error, so both texts read the same.
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::NotAttempted, true),
                             read_failure_message(ReadFailure::NotAttempted, false));

    // Retrying and final wording differ, so the log shows the sequence ending.
    TEST_ASSERT_NOT_EQUAL(0, strcmp(read_failure_message(ReadFailure::CrcFailed, true),
                                    read_failure_message(ReadFailure::CrcFailed, false)));

    // None falls back to the no-response wording and adds no log suffix.
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::NoReply, true),
                             read_failure_message(ReadFailure::None, true));
    TEST_ASSERT_EQUAL_STRING("", read_failure_log_suffix(ReadFailure::None));
    TEST_ASSERT_EQUAL_STRING("", read_failure_log_suffix(ReadFailure::NoReply));
    TEST_ASSERT_TRUE(strlen(read_failure_log_suffix(ReadFailure::CrcFailed)) > 0);
    TEST_ASSERT_TRUE(strlen(read_failure_log_suffix(ReadFailure::ParseRejected)) > 0);
}

// A request the send allow-list refused is a firmware bug: the text must say
// so, and must not send the user to METER_CODE or the radio.
void test_send_refused_message_names_the_send_guard(void)
{
    for (bool retrying : {true, false})
    {
        const char *message = read_failure_message(ReadFailure::SendRefused, retrying);
        TEST_ASSERT_NOT_NULL(strstr(message, "send guard"));
        TEST_ASSERT_NOT_NULL(strstr(message, "firmware bug"));
        TEST_ASSERT_NULL(strstr(message, "METER_CODE"));
        TEST_ASSERT_NOT_EQUAL(0, strcmp(message, read_failure_message(ReadFailure::NotAttempted, retrying)));
        TEST_ASSERT_NOT_EQUAL(0, strcmp(message, read_failure_message(ReadFailure::NoReply, retrying)));
    }
    TEST_ASSERT_NOT_NULL(strstr(read_failure_log_suffix(ReadFailure::SendRefused), "send guard"));
}

// A default-constructed tmeter_data (the value returned when no read is
// attempted) must classify as "no failure recorded", not as a corrupted frame.
void test_tmeter_data_defaults_to_no_failure(void)
{
    tmeter_data data{};
    TEST_ASSERT_TRUE(ReadFailure::None == data.failure);

    tmeter_data zeroed;
    memset(&zeroed, 0, sizeof(zeroed));
    TEST_ASSERT_TRUE(ReadFailure::None == zeroed.failure);
}

// ---------------------------------------------------------------------------
// Mutation coverage against the captured frames.
//
// The CRC trailer is the only thing standing between a corrupted reception and
// a bogus reading published to Home Assistant, so verify it exhaustively rather
// than with a single hand-picked flipped bit: every one-bit corruption of a
// real, CRC-valid frame must be rejected.
// ---------------------------------------------------------------------------
void test_fixture_frames_reject_every_single_bit_flip(void)
{
    FixtureLoadResult loaded = load_fixtures();
    if (!loaded.fixture_file_found)
    {
        TEST_IGNORE_MESSAGE("fixtures.lst not found; skipping mutation coverage");
        return;
    }

    size_t frames_checked = 0;

    for (const Fixture &fx : loaded.fixtures)
    {
        if (!fx.expected_crc_valid || fx.decoded.size() < 4)
        {
            continue;
        }

        const uint8_t length_field = fx.decoded[0];
        const size_t frame_len = length_field ? (size_t)length_field : fx.decoded.size();
        if (frame_len > fx.decoded.size())
        {
            continue; // advertises more than was captured; CRC check is skipped
        }

        // Byte 0 is the length field. Corrupting it changes where the CRC is
        // read from rather than corrupting the payload, so it is excluded here
        // and covered separately in test_radian_validate_crc.
        for (size_t byte = 1; byte < frame_len; byte++)
        {
            for (int bit = 0; bit < 8; bit++)
            {
                std::vector<uint8_t> corrupted = fx.decoded;
                corrupted[byte] ^= (uint8_t)(1u << bit);

                char msg[128];
                snprintf(msg, sizeof(msg),
                         "%s: flipping bit %d of byte %u was not caught by the CRC",
                         fx.name.c_str(), bit, (unsigned)byte);
                TEST_ASSERT_FALSE_MESSAGE(
                    radian_validate_crc(corrupted.data(), corrupted.size()), msg);
            }
        }

        frames_checked++;
    }

    TEST_ASSERT_TRUE_MESSAGE(frames_checked > 0,
                             "No CRC-valid fixture frames available to mutate");
}

// The meter clock and identifier are best-effort extras: out-of-range or
// non-printable bytes must blank those fields without discarding an otherwise
// valid reading.
void test_radian_parse_clock_and_type_are_best_effort(void)
{
    // Well-formed frame with a valid clock (27/04/2026 09:59:49) and the ASCII
    // identifier "133290AL02" at bytes [32..41].
    uint8_t base[120];
    make_test_buf(base, sizeof(base), 774431UL, 6, 18);
    base[24] = 27; // day
    base[25] = 4;  // month
    base[26] = 26; // year -> 2026
    base[28] = 9;  // hour
    base[29] = 59; // minute
    base[30] = 49; // second
    memcpy(&base[32], "133290AL02", 10);
    base[42] = 0x00;

    struct radian_primary_data out;
    TEST_ASSERT_TRUE(radian_parse_primary_data(base, sizeof(base), &out));
    TEST_ASSERT_TRUE(out.clock_valid);
    TEST_ASSERT_EQUAL_STRING("133290AL02", out.meter_type);

    // Each out-of-range clock component must clear clock_valid on its own while
    // the reading itself is still accepted.
    struct ClockMutation
    {
        size_t offset;
        uint8_t value;
        const char *what;
    };
    const ClockMutation invalid_clocks[] = {
        {24, 0, "day 0"},
        {24, 32, "day 32"},
        {25, 0, "month 0"},
        {25, 13, "month 13"},
        {28, 24, "hour 24"},
        {29, 60, "minute 60"},
        {30, 60, "second 60"},
    };

    for (const ClockMutation &m : invalid_clocks)
    {
        uint8_t buf[120];
        memcpy(buf, base, sizeof(buf));
        buf[m.offset] = m.value;

        TEST_ASSERT_TRUE_MESSAGE(radian_parse_primary_data(buf, sizeof(buf), &out), m.what);
        TEST_ASSERT_FALSE_MESSAGE(out.clock_valid, m.what);
        // The reading itself survives an unset meter clock.
        TEST_ASSERT_EQUAL_UINT32(774431UL, out.volume);
    }

    // A non-printable byte inside the identifier discards the whole string
    // rather than publishing a partial one.
    {
        uint8_t buf[120];
        memcpy(buf, base, sizeof(buf));
        buf[36] = 0x07;
        TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
        TEST_ASSERT_EQUAL_STRING("", out.meter_type);
        TEST_ASSERT_TRUE(out.clock_valid);
    }

    // A leading NUL means "no identifier".
    {
        uint8_t buf[120];
        memcpy(buf, base, sizeof(buf));
        buf[32] = 0x00;
        TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
        TEST_ASSERT_EQUAL_STRING("", out.meter_type);
    }

    // Bytes [32..42] with no NUL must stay inside meter_type[12].
    {
        uint8_t buf[120];
        memcpy(buf, base, sizeof(buf));
        memset(&buf[32], 'A', 11);
        TEST_ASSERT_TRUE(radian_parse_primary_data(buf, sizeof(buf), &out));
        TEST_ASSERT_EQUAL_STRING("AAAAAAAAAAA", out.meter_type);
        TEST_ASSERT_EQUAL_size_t(11, strlen(out.meter_type));
    }
}

// Transmit-path tests, defined in test_transmit_frame.cpp
void test_request_frame_round_trips_through_the_receiver(void);
void test_request_frame_carries_the_meter_identity(void);
void test_reply_check_expects_the_reader_address_the_request_sends(void);
void test_request_frame_crc_is_valid_after_the_round_trip(void);
void test_request_frame_round_trips_for_boundary_identities(void);
void test_request_frame_starts_with_the_sync_pattern(void);
void test_request_frame_length_is_stable(void);
void test_request_frames_differ_between_meters(void);
void test_request_frame_is_deterministic(void);
void test_default_request_frame_is_unchanged(void);
void test_two_stop_bit_request_round_trips_through_the_receiver(void);
void test_serial_encoding_round_trips_arbitrary_payloads(void);
void test_serial_encoding_round_trips_all_byte_values(void);

void test_mutation_errors_crc16_must_catch_are_all_caught(void);
void test_mutation_any_wrong_length_byte_is_rejected(void);
void test_mutation_heavy_frame_damage_rarely_passes(void);
void test_mutation_truncated_captures_never_give_a_wrong_reading(void);
void test_mutation_sample_damage_never_gives_a_wrong_reading(void);
void test_mutation_noise_is_never_a_reading(void);
void test_mutation_parser_output_is_always_in_range(void);

void test_send_guard_allows_only_command_0x40(void);
void test_send_guard_refuses_a_0x40_request_of_any_other_length(void);
void test_send_guard_refuses_any_change_to_a_fixed_field(void);
void test_send_guard_lets_only_the_meter_address_vary(void);
void test_send_guard_refuses_a_wrong_crc(void);
void test_send_guard_allows_every_request_the_builder_makes(void);
void test_send_guard_refuses_any_bit_flip_on_air(void);
void test_send_guard_refuses_a_short_or_padded_buffer(void);

void test_field_parser_matches_the_old_parser_on_every_fixture(void);
void test_field_parser_matches_the_old_parser_with_changed_bytes(void);
void test_field_parser_matches_the_old_parser_on_null_input(void);

void test_every_valid_capture_is_a_reply_from_its_own_meter(void);
void test_reply_check_needs_a_data_frame_to_our_reader(void);
void test_pulse_value_codes_follow_the_protocol_table(void);
void test_pulse_value_is_read_from_byte_46(void);
void test_an_index_of_zero_is_a_reading(void);
void test_recorded_months_skip_months_that_were_not_recorded(void);
void test_reading_bounds_ignore_months_that_were_not_recorded(void);
void test_year_0_with_weekday_0_is_an_unset_clock(void);
void test_no_capture_has_an_unset_clock_or_wake_hours_the_wrong_way_round(void);

void test_reply_status_of_a_captured_frame(void);
void test_our_meters_raise_no_published_flag(void);
void test_diagnostic_flags_follow_the_protocol_bits(void);
void test_meter_id_is_reversed_and_trimmed(void);
void test_meter_id_with_a_byte_that_is_not_printable_is_empty(void);
void test_backflow_and_leak_days_come_from_the_tail(void);
void test_reply_status_stops_at_the_length_byte(void);
void test_reply_status_of_short_frames(void);
void test_reply_status_of_noise_stays_in_range(void);
void test_capture_keeps_the_full_reply_and_the_ack_as_before(void);
void test_capture_follows_other_lengths_up_to_the_longest(void);
void test_peek_reads_the_length_byte_of_every_capture(void);
void test_peek_waits_for_a_whole_first_byte(void);
void test_decode_to_end_counts_a_last_byte_held_at_mark(void);
void test_decode_to_end_needs_both_stop_bits(void);
void test_decode_to_end_closes_only_a_run_of_mark(void);
void test_decode_to_end_matches_the_plain_decode_on_every_capture(void);
void test_reply_kind_follows_length_and_control(void);
void test_reply_kind_of_every_valid_capture_is_data(void);
void test_ack_addresses_are_checked_like_a_reply(void);
void test_requests_match_the_protocol_byte_for_byte(void);
void test_requests_know_their_longest_reply(void);
void test_unknown_request_builds_nothing(void);
void test_every_request_line_codes_to_an_allowed_buffer(void);
void test_master_request_is_the_read40_request(void);
void test_longer_requests_need_more_than_the_room_left_for_0x40(void);
void test_send_guard_allows_each_listed_request(void);
void test_send_guard_allows_each_command_only_in_its_own_form(void);
void test_send_guard_allows_only_frames_1_7_and_8(void);
void test_send_guard_allows_only_blocks_3_and_36_one_at_a_time(void);
void test_send_guard_refuses_a_non_zero_time_or_access_byte(void);
void test_send_guard_refuses_any_change_to_a_listed_request(void);
void test_send_guard_refuses_other_lengths_of_every_request(void);
void test_send_guard_refuses_any_bit_flip_on_air_of_every_request(void);
void test_wake_profile_reply_fields(void);
void test_current_flow_reply_fields(void);
void test_frame1_fields(void);
void test_frame7_fields_at_both_lengths(void);
void test_frame8_fields(void);
void test_reply_parsers_need_the_exact_length(void);
void test_frame1_meter_id_follows_the_meter_id_rules(void);
void test_pr165_synthetic_frames_parse_as_their_readme_says(void);

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    UNITY_BEGIN();
    RUN_TEST(test_radian_parse_primary_volume_rejection);
    RUN_TEST(test_radian_parse_primary_time_rejection);
    RUN_TEST(test_radian_parse_primary_data_edge_cases);
    RUN_TEST(test_radian_validate_crc);
    RUN_TEST(test_radian_validate_crc_real_frame);
    RUN_TEST(test_radian_decode_roundtrip);
    RUN_TEST(test_radian_decode_rejects_empty_and_null);
    RUN_TEST(test_radian_decode_tolerates_single_sample_glitch);
    RUN_TEST(test_radian_decode_truncates_on_full_buffer);
    RUN_TEST(test_radian_decode_rejects_framing_errors);
    RUN_TEST(test_radian_decode_returns_zero_without_transitions);
    RUN_TEST(test_radian_decode_framing_error_truncates);
    RUN_TEST(test_radian_reading_within_history_bounds);
    RUN_TEST(test_radian_reading_within_history_bounds_skips_when_insufficient);
    RUN_TEST(test_radian_parse_extended_fields_home001);
    RUN_TEST(test_radian_parse_extended_fields_absent_when_short);
    RUN_TEST(test_radian_parse_clock_and_type_are_best_effort);
    RUN_TEST(test_replay_meter_fixtures);
    RUN_TEST(test_replay_raw_meter_fixtures);
    RUN_TEST(test_fixture_frames_reject_every_single_bit_flip);
    RUN_TEST(test_read_failure_messages_are_distinct);
    RUN_TEST(test_send_refused_message_names_the_send_guard);
    RUN_TEST(test_tmeter_data_defaults_to_no_failure);

    // Transmit path
    RUN_TEST(test_request_frame_round_trips_through_the_receiver);
    RUN_TEST(test_request_frame_carries_the_meter_identity);
    RUN_TEST(test_reply_check_expects_the_reader_address_the_request_sends);
    RUN_TEST(test_request_frame_crc_is_valid_after_the_round_trip);
    RUN_TEST(test_request_frame_round_trips_for_boundary_identities);
    RUN_TEST(test_request_frame_starts_with_the_sync_pattern);
    RUN_TEST(test_request_frame_length_is_stable);
    RUN_TEST(test_request_frames_differ_between_meters);
    RUN_TEST(test_request_frame_is_deterministic);
    RUN_TEST(test_default_request_frame_is_unchanged);
    RUN_TEST(test_two_stop_bit_request_round_trips_through_the_receiver);
    RUN_TEST(test_serial_encoding_round_trips_arbitrary_payloads);
    RUN_TEST(test_serial_encoding_round_trips_all_byte_values);

    // Seeded mutation of the receive path (test_mutation.cpp)
    RUN_TEST(test_mutation_errors_crc16_must_catch_are_all_caught);
    RUN_TEST(test_mutation_any_wrong_length_byte_is_rejected);
    RUN_TEST(test_mutation_heavy_frame_damage_rarely_passes);
    RUN_TEST(test_mutation_truncated_captures_never_give_a_wrong_reading);
    RUN_TEST(test_mutation_sample_damage_never_gives_a_wrong_reading);
    RUN_TEST(test_mutation_noise_is_never_a_reading);
    RUN_TEST(test_mutation_parser_output_is_always_in_range);

    // Send allow-list (test_send_guard.cpp)
    RUN_TEST(test_send_guard_allows_only_command_0x40);
    RUN_TEST(test_send_guard_refuses_a_0x40_request_of_any_other_length);
    RUN_TEST(test_send_guard_refuses_any_change_to_a_fixed_field);
    RUN_TEST(test_send_guard_lets_only_the_meter_address_vary);
    RUN_TEST(test_send_guard_refuses_a_wrong_crc);
    RUN_TEST(test_send_guard_allows_every_request_the_builder_makes);
    RUN_TEST(test_send_guard_refuses_any_bit_flip_on_air);
    RUN_TEST(test_send_guard_refuses_a_short_or_padded_buffer);

    // Field-table parser against the parser it replaced (test_field_parser.cpp)
    RUN_TEST(test_field_parser_matches_the_old_parser_on_every_fixture);
    RUN_TEST(test_field_parser_matches_the_old_parser_with_changed_bytes);
    RUN_TEST(test_field_parser_matches_the_old_parser_on_null_input);

    // Field meanings (test_semantics.cpp)
    RUN_TEST(test_every_valid_capture_is_a_reply_from_its_own_meter);
    RUN_TEST(test_reply_check_needs_a_data_frame_to_our_reader);
    RUN_TEST(test_pulse_value_codes_follow_the_protocol_table);
    RUN_TEST(test_pulse_value_is_read_from_byte_46);
    RUN_TEST(test_an_index_of_zero_is_a_reading);
    RUN_TEST(test_recorded_months_skip_months_that_were_not_recorded);
    RUN_TEST(test_reading_bounds_ignore_months_that_were_not_recorded);
    RUN_TEST(test_year_0_with_weekday_0_is_an_unset_clock);
    RUN_TEST(test_no_capture_has_an_unset_clock_or_wake_hours_the_wrong_way_round);

    // Alarms, leak, backflow and meter ID (test_reply_flags.cpp)
    RUN_TEST(test_reply_status_of_a_captured_frame);
    RUN_TEST(test_our_meters_raise_no_published_flag);
    RUN_TEST(test_diagnostic_flags_follow_the_protocol_bits);
    RUN_TEST(test_meter_id_is_reversed_and_trimmed);
    RUN_TEST(test_meter_id_with_a_byte_that_is_not_printable_is_empty);
    RUN_TEST(test_backflow_and_leak_days_come_from_the_tail);
    RUN_TEST(test_reply_status_stops_at_the_length_byte);
    RUN_TEST(test_reply_status_of_short_frames);
    RUN_TEST(test_reply_status_of_noise_stays_in_range);

    // Replies of any length (test_reply_length.cpp)
    RUN_TEST(test_capture_keeps_the_full_reply_and_the_ack_as_before);
    RUN_TEST(test_capture_follows_other_lengths_up_to_the_longest);
    RUN_TEST(test_peek_reads_the_length_byte_of_every_capture);
    RUN_TEST(test_peek_waits_for_a_whole_first_byte);
    RUN_TEST(test_decode_to_end_counts_a_last_byte_held_at_mark);
    RUN_TEST(test_decode_to_end_needs_both_stop_bits);
    RUN_TEST(test_decode_to_end_closes_only_a_run_of_mark);
    RUN_TEST(test_decode_to_end_matches_the_plain_decode_on_every_capture);
    RUN_TEST(test_reply_kind_follows_length_and_control);
    RUN_TEST(test_reply_kind_of_every_valid_capture_is_data);
    RUN_TEST(test_ack_addresses_are_checked_like_a_reply);

    // Read requests and the allow-list (test_requests.cpp, test_send_guard.cpp)
    RUN_TEST(test_requests_match_the_protocol_byte_for_byte);
    RUN_TEST(test_requests_know_their_longest_reply);
    RUN_TEST(test_unknown_request_builds_nothing);
    RUN_TEST(test_every_request_line_codes_to_an_allowed_buffer);
    RUN_TEST(test_master_request_is_the_read40_request);
    RUN_TEST(test_longer_requests_need_more_than_the_room_left_for_0x40);
    RUN_TEST(test_send_guard_allows_each_listed_request);
    RUN_TEST(test_send_guard_allows_each_command_only_in_its_own_form);
    RUN_TEST(test_send_guard_allows_only_frames_1_7_and_8);
    RUN_TEST(test_send_guard_allows_only_blocks_3_and_36_one_at_a_time);
    RUN_TEST(test_send_guard_refuses_a_non_zero_time_or_access_byte);
    RUN_TEST(test_send_guard_refuses_any_change_to_a_listed_request);
    RUN_TEST(test_send_guard_refuses_other_lengths_of_every_request);
    RUN_TEST(test_send_guard_refuses_any_bit_flip_on_air_of_every_request);

    // 0x70 and 0x6A reply parsers (test_reply_frames.cpp)
    RUN_TEST(test_wake_profile_reply_fields);
    RUN_TEST(test_current_flow_reply_fields);
    RUN_TEST(test_frame1_fields);
    RUN_TEST(test_frame7_fields_at_both_lengths);
    RUN_TEST(test_frame8_fields);
    RUN_TEST(test_reply_parsers_need_the_exact_length);
    RUN_TEST(test_frame1_meter_id_follows_the_meter_id_rules);
    RUN_TEST(test_pr165_synthetic_frames_parse_as_their_readme_says);
    return UNITY_END();
}
