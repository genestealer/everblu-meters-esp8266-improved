/**
 * @file test_cc1101_read.cpp
 * @brief The whole meter read, driven end to end against a simulated radio
 *
 * `get_meter_data_for_meter()` is the firmware's one indivisible RF transaction:
 * a ~2 s wake-up burst clocked out of a 64-byte FIFO, an interrogation frame,
 * then two receive windows drained through the RX FIFO, software-decoded from a
 * 4x-oversampled stream, CRC-checked and parsed. On hardware it is only
 * observable through the log.
 *
 * Here the simulated CC1101 in native_cc1101_device.h models the FIFOs, the
 * MARCSTATE transitions and the GDO threshold lines, and replays a real
 * oversampled capture from test/fixtures/meter_frames/raw_frames.lst as the
 * meter's reply. That puts the transmit loop, both receive stages, the decoder,
 * the CRC check and the field parser under test without a radio.
 *
 * Test registration lives in test_runner.cpp.
 */

#include <unity.h>

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "native_cc1101_device.h"
#include "core/cc1101.h"
#include "core/crc_kermit.h"
#include "core/meter_code_parser.h"
#include "core/utils.h"
#include "services/meter_extra_reads.h"

// Mirror the driver's own optional include, so METER_CODE is visible here
// exactly when get_meter_data() can see it.
#if __has_include("private.h")
#include "private.h"
#endif

namespace
{
    constexpr float kReadFrequency = 433.82f;

    /// The meter the fixtures below were captured from.
    constexpr uint8_t kFixtureMeterYear = 20;
    constexpr uint32_t kFixtureMeterSerial = 257750;

    struct RawCapture
    {
        std::string name;
        std::vector<uint8_t> oversampled;
        uint32_t volume = 0;
        uint32_t battery = 0;
        uint32_t counter = 0;
        uint32_t timeStart = 0;
        uint32_t timeEnd = 0;
        bool crcValid = true;
    };

    std::ifstream openRawCaptures()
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

    std::vector<uint8_t> parseHex(const std::string &text)
    {
        std::vector<uint8_t> bytes;
        unsigned value = 0;
        int digits = 0;
        for (char c : text)
        {
            int nibble = -1;
            if (c >= '0' && c <= '9') nibble = c - '0';
            else if (c >= 'a' && c <= 'f') nibble = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') nibble = c - 'A' + 10;

            if (nibble < 0)
            {
                digits = 0;
                value = 0;
                continue;
            }
            value = (value << 4) | (unsigned)nibble;
            if (++digits == 2)
            {
                bytes.push_back((uint8_t)value);
                digits = 0;
                value = 0;
            }
        }
        return bytes;
    }

    /// Decode one `name|hex|volume|...` row into a capture.
    bool parseCaptureLine(const std::string &line, RawCapture &out)
    {
        std::vector<std::string> parts;
        std::string field;
        for (char c : line)
        {
            if (c == '|') { parts.push_back(field); field.clear(); }
            else { field.push_back(c); }
        }
        parts.push_back(field);
        if (parts.size() != 9)
        {
            return false;
        }
        out.name = parts[0];
        out.oversampled = parseHex(parts[1]);
        out.volume = (uint32_t)strtoul(parts[2].c_str(), nullptr, 10);
        out.battery = (uint32_t)strtoul(parts[3].c_str(), nullptr, 10);
        out.counter = (uint32_t)strtoul(parts[4].c_str(), nullptr, 10);
        out.timeStart = (uint32_t)strtoul(parts[5].c_str(), nullptr, 10);
        out.timeEnd = (uint32_t)strtoul(parts[6].c_str(), nullptr, 10);
        out.crcValid = strtoul(parts[8].c_str(), nullptr, 10) != 0;
        return true;
    }

    /// First capture in raw_frames.lst whose name starts with @p prefix.
    bool loadRawCapture(const char *prefix, RawCapture &out)
    {
        std::ifstream in = openRawCaptures();
        if (!in.good())
        {
            return false;
        }
        std::string line;
        while (std::getline(in, line))
        {
            if (line.empty() || line[0] == '#' || line.compare(0, strlen(prefix), prefix) != 0)
            {
                continue;
            }
            if (parseCaptureLine(line, out))
            {
                return true;
            }
        }
        return false;
    }

    /// Bring the radio up with a captured reply waiting for it.
    bool armRadioWithCapture(RawCapture &capture)
    {
        if (!loadRawCapture("raw_257750_a", capture))
        {
            return false;
        }
        nativeCC1101Install();
        TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
        nativeCC1101ArmReply(capture.oversampled);
        return true;
    }

    tmeter_data readFixtureMeter()
    {
        return get_meter_data_for_meter(kFixtureMeterYear, kFixtureMeterSerial);
    }

    /// The meter a raw capture came from: its name is raw_<serial>_...
    uint32_t captureSerial(const std::string &name)
    {
        return (uint32_t)strtoul(name.c_str() + 4, nullptr, 10);
    }
}

// ---------------------------------------------------------------------------
// The happy path
// ---------------------------------------------------------------------------

void test_read_decodes_a_captured_reply_into_a_reading(void)
{
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_UINT32(capture.volume, (uint32_t)data.volume);
    TEST_ASSERT_EQUAL_UINT32(capture.battery, (uint32_t)data.battery_left);
    TEST_ASSERT_EQUAL_UINT32(capture.counter, (uint32_t)data.reads_counter);
    TEST_ASSERT_EQUAL_UINT32(capture.timeStart, (uint32_t)data.time_start);
    TEST_ASSERT_EQUAL_UINT32(capture.timeEnd, (uint32_t)data.time_end);
    TEST_ASSERT_TRUE(data.history_available);
}

void test_read_reports_the_link_quality_it_measured(void)
{
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101().rssiRaw = 0x14; // -64 dBm
    nativeCC1101().lqiRaw = 0x87;  // CRC_OK set, LQI 7
    nativeCC1101().freqEst = 0xFE; // -2 LSB

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_EQUAL_UINT8(0x14, data.rssi);
    TEST_ASSERT_EQUAL_INT(-64, data.rssi_dbm);
    TEST_ASSERT_EQUAL_UINT8(0x07, data.lqi); // bit 7 is CRC_OK, not part of the LQI
    TEST_ASSERT_EQUAL_INT8(-2, data.freqest);
}

void test_read_keeps_the_frequency_estimate_from_frame_sync(void)
{
    // After the frame the FOC wanders on noise; v3.5.x read it there and saw about -9
    // on every frame, which walked the offset 7 kHz per read (#179).
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101().freqEst = 0xFB;           // -5 LSB while the frame arrives
    nativeCC1101().freqEstAfterReply = 0xF7; // -9 LSB once it has gone

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_INT8(-5, data.freqest);
    // The register really did move on, so the value above came from frame sync.
    TEST_ASSERT_EQUAL_HEX8(0xF7, native_cc1101_detail::readRegister(nativeCC1101(), 0x32, true));
}

void test_read_transmits_the_wake_up_burst_then_the_interrogation(void)
{
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101().txLog.clear();

    readFixtureMeter();

    const std::vector<uint8_t> &sent = nativeCC1101().txLog;
    // 77 eight-byte wake-up buffers plus the 39-byte interrogation frame is the
    // full ~2 s burst. The exact total depends on how far the FIFO drained, so
    // assert the shape rather than a magic number.
    TEST_ASSERT_GREATER_THAN_UINT32(39, (uint32_t)sent.size());

    // The interrogation frame is what carries the meter identity, and it is the
    // only non-0x55 content in the stream.
    std::vector<uint8_t> expected(100, 0);
    Make_Radian_Master_req(expected.data(), kFixtureMeterYear, kFixtureMeterSerial);

    bool found = false;
    for (size_t start = 0; start + 39 <= sent.size() && !found; start++)
    {
        found = memcmp(&sent[start], expected.data(), 39) == 0;
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "interrogation frame was never clocked out");
}

// ---------------------------------------------------------------------------
// Wake-up length and stop bits (#200)
// ---------------------------------------------------------------------------

namespace
{
    /// Every byte a read should push into the TX FIFO: the 0x55 wake-up blocks, then the request.
    std::vector<uint8_t> expectedTransmission(uint8_t wakeupBlocks, uint8_t stopBits)
    {
        std::vector<uint8_t> bytes((size_t)wakeupBlocks * 8, 0x55);
        uint8_t frame[100] = {0};
        const int len = Make_Radian_Master_req(frame, kFixtureMeterYear, kFixtureMeterSerial, stopBits);
        bytes.insert(bytes.end(), frame, frame + len);
        return bytes;
    }

    void assertTransmitted(const std::vector<uint8_t> &expected)
    {
        const NativeCC1101 &radio = nativeCC1101();
        TEST_ASSERT_EQUAL_UINT32((uint32_t)expected.size(), (uint32_t)radio.txLog.size());
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), radio.txLog.data(), expected.size());
        // Everything written also went out on air: the TX loop waited for the FIFO
        // to drain instead of giving up and flushing the end of the request.
        TEST_ASSERT_EQUAL_UINT32((uint32_t)expected.size(), radio.txOnAir);
    }
}

void test_wake_up_block_counts_match_each_duration(void)
{
    // 8-byte blocks of 0x55 at 2.4 kbps, 26.7 ms each.
    TEST_ASSERT_EQUAL_UINT8(77, cc1101_wakeup_blocks_for_ms(2000));
    TEST_ASSERT_EQUAL_UINT8(94, cc1101_wakeup_blocks_for_ms(2500));
    TEST_ASSERT_EQUAL_UINT8(113, cc1101_wakeup_blocks_for_ms(3000));

    TEST_ASSERT_EQUAL_UINT8(0, cc1101_wakeup_blocks_for_ms(0));
    TEST_ASSERT_EQUAL_UINT8(0, cc1101_wakeup_blocks_for_ms(2200));
    TEST_ASSERT_EQUAL_UINT8(0, cc1101_wakeup_blocks_for_ms(3500));
}

void test_tx_loop_limit_outlasts_a_three_second_wake_up(void)
{
    // The 2 s burst keeps the limit every release has used.
    TEST_ASSERT_EQUAL_UINT16(300, cc1101_tx_loop_limit(77));

    // 113 blocks and the 39-byte request are 943 bytes, 3143 ms on air. A pass of
    // the TX loop takes at least 10 ms, so the old fixed 300 ran out first.
    const uint16_t limit = cc1101_tx_loop_limit(cc1101_wakeup_blocks_for_ms(3000));
    TEST_ASSERT_GREATER_THAN_UINT16(315, limit);
}

void test_read_sends_the_default_wake_up_and_request_unchanged(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));

    readFixtureMeter();

    assertTransmitted(expectedTransmission(77, 3));
}

void test_read_sends_a_three_second_wake_up_with_two_stop_bits(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    TEST_ASSERT_TRUE(cc1101_set_wakeup_duration_ms(3000));
    TEST_ASSERT_TRUE(cc1101_set_tx_stop_bits(2));

    readFixtureMeter();

    assertTransmitted(expectedTransmission(113, 2));
}

void test_read_sends_a_two_and_a_half_second_wake_up(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    TEST_ASSERT_TRUE(cc1101_set_wakeup_duration_ms(2500));

    readFixtureMeter();

    assertTransmitted(expectedTransmission(94, 3));
}

void test_unsupported_tx_options_are_refused(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    TEST_ASSERT_FALSE(cc1101_set_wakeup_duration_ms(2200));
    TEST_ASSERT_FALSE(cc1101_set_tx_stop_bits(1));
    TEST_ASSERT_FALSE(cc1101_set_tx_stop_bits(4));

    readFixtureMeter();

    assertTransmitted(expectedTransmission(77, 3));
}

// ---------------------------------------------------------------------------
// Failure modes
// ---------------------------------------------------------------------------

void test_read_reports_no_reply_when_the_meter_stays_silent(void)
{
    // Nothing armed: the wake-up burst goes out, both receive windows time out.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::NoReply);
    TEST_ASSERT_EQUAL_INT(0, data.volume);
    TEST_ASSERT_EQUAL_UINT8(0, data.reads_counter);
}

void test_read_reports_a_corrupted_frame_rather_than_a_reading(void)
{
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    // Damage the middle of the capture: enough to break the CRC, not enough to
    // stop the frame decoding, which is exactly what a marginal link produces.
    std::vector<uint8_t> corrupted = capture.oversampled;
    for (size_t i = corrupted.size() / 2; i < corrupted.size() / 2 + 24; i++)
    {
        corrupted[i] = (uint8_t)~corrupted[i];
    }
    nativeCC1101ArmReply(corrupted);

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_INT(0, data.volume);
}

void test_read_blames_near_field_saturation_when_the_signal_is_too_strong(void)
{
    // A CRC failure at better than -50 dBm is the front-end clipping, not a weak
    // link, and the two need opposite remedies.
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    std::vector<uint8_t> corrupted = capture.oversampled;
    for (size_t i = corrupted.size() / 2; i < corrupted.size() / 2 + 24; i++)
    {
        corrupted[i] = (uint8_t)~corrupted[i];
    }
    nativeCC1101ArmReply(corrupted);
    nativeCC1101().rssiRaw = 120; // -14 dBm

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_INT(-14, data.rssi_dbm);
}

void test_read_gives_up_when_the_reply_stops_part_way_through(void)
{
    // The ACK window is satisfied but the data frame never completes, which is
    // what a meter dropping back to sleep mid-reply looks like.
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    std::vector<uint8_t> truncated(capture.oversampled.begin(), capture.oversampled.begin() + 160);
    nativeCC1101ArmReply(truncated);

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::NoReply);
}

void test_read_times_out_when_the_frame_start_never_arrives(void)
{
    // Observed on a sleeping meter: enough RF for the sync stage to trigger, then
    // nothing. The receiver must abandon the window at the frame-start wait
    // rather than sit draining an empty FIFO for the rest of the timeout.
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    // Sized to satisfy the ACK window and the data frame's sync stage, and to run
    // out immediately after: 64 (ACK sync) + 112 (ACK frame) + 64 (data sync).
    std::vector<uint8_t> finite(capture.oversampled.begin(), capture.oversampled.begin() + 240);
    nativeCC1101ArmReply(finite);
    nativeCC1101().rxRewindOnFlush = false;

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::NoReply);
    TEST_ASSERT_EQUAL_INT(0, data.volume);
}

void test_get_meter_data_resolves_the_configured_meter_code(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));

    const tmeter_data data = get_meter_data();

#ifdef METER_CODE
    // METER_CODE comes from the developer's local private.h, which may still
    // hold the template's placeholder. A valid code is handed to the radio, so
    // the outcome is whatever the (unarmed) radio reports; an invalid one is
    // refused before the radio is touched.
    uint8_t year = 0;
    uint32_t serial = 0;
    if (everblu::core::parseMeterCode(METER_CODE, &year, &serial))
    {
        TEST_ASSERT_TRUE(data.failure == ReadFailure::NoReply);
    }
    else
    {
        TEST_ASSERT_TRUE(data.failure == ReadFailure::NotAttempted);
    }
#else
    // No METER_CODE is the position a user is in before configuring one: report
    // that nothing was tried, not a radio symptom that points at the aerial.
    TEST_ASSERT_TRUE(data.failure == ReadFailure::NotAttempted);
#endif
}

// ---------------------------------------------------------------------------
// Every capture on record
// ---------------------------------------------------------------------------

void test_every_recorded_capture_replays_through_the_radio(void)
{
    // Three meters, several reads each, with different meter types, clock
    // fields and history tails. Replaying all of them exercises the parser's
    // optional-field branches on real data rather than on hand-written buffers.
    // Captures recorded with crc_valid=0 are real frames that arrived damaged:
    // the driver must report them as corrupted, not as a reading.
    std::ifstream in = openRawCaptures();
    if (!in.good())
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }

    int replayed = 0;
    int rejected = 0;
    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == '#')
        {
            continue;
        }
        RawCapture capture;
        if (!parseCaptureLine(line, capture))
        {
            continue;
        }

        nativeCC1101Install();
        TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
        nativeCC1101ArmReply(capture.oversampled);

        // Ask the meter the capture came from: a reply is only accepted from
        // the meter that was asked.
        const tmeter_data data = get_meter_data_for_meter(kFixtureMeterYear, captureSerial(capture.name));

        char message[96];
        if (!capture.crcValid)
        {
            snprintf(message, sizeof(message), "damaged capture %s was not reported as corrupted",
                     capture.name.c_str());
            TEST_ASSERT_TRUE_MESSAGE(data.failure == ReadFailure::CrcFailed, message);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, data.volume, message);
            rejected++;
            continue;
        }
        snprintf(message, sizeof(message), "capture %s did not decode", capture.name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(data.failure == ReadFailure::None, message);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(capture.volume, (uint32_t)data.volume, message);
        // Every capture carries the meter's own clock and type string.
        TEST_ASSERT_TRUE_MESSAGE(data.meter_type[0] != '\0', message);
        replayed++;
    }
    TEST_ASSERT_GREATER_THAN_INT(0, replayed);
    TEST_ASSERT_GREATER_THAN_INT(0, rejected);
}

// Defined in cc1101.cpp; not part of the public header.
struct tmeter_data parse_meter_report(uint8_t *decoded_buffer, uint8_t size);
extern void (*cc1101_test_change_request)(uint8_t *txbuffer, int txlen);

namespace
{
    /// Replace the built request with a well-formed 0x41 request (one bit from
    /// 0x40, correct length and CRC), line-coded the way the driver sends it.
    void changeRequestTo0x41(uint8_t *txbuffer, int txlen)
    {
        uint8_t frame[19] = {0x13, 0x10, 0x00, 0x45, kFixtureMeterYear,
                             (uint8_t)(kFixtureMeterSerial >> 16), (uint8_t)(kFixtureMeterSerial >> 8),
                             (uint8_t)kFixtureMeterSerial, 0x00, 0x45, 0x20, 0x0A, 0x50, 0x14, 0x00, 0x0A,
                             0x41, 0x00, 0x00};
        const uint16_t crc = crc_kermit(frame, 17);
        frame[17] = (uint8_t)(crc >> 8);
        frame[18] = (uint8_t)(crc & 0xFF);
        const uint8_t stopBits = txlen == 36 ? 2 : 3;
        const int sync = 9; // the sync pattern before the line-coded frame stays as built
        TEST_ASSERT_EQUAL_INT(txlen, sync + encode2serial_1_3(frame, sizeof(frame), txbuffer + sync, stopBits));
    }
}

void test_read_never_transmits_a_request_the_allow_list_refuses(void)
{
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101().txLog.clear(); // drop the boot-time GDO2 self-test bytes

    cc1101_test_change_request = changeRequestTo0x41;
    const tmeter_data data = readFixtureMeter();
    cc1101_test_change_request = nullptr;

    TEST_ASSERT_TRUE(data.failure == ReadFailure::SendRefused);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)nativeCC1101().txLog.size());
    TEST_ASSERT_EQUAL_UINT32(0, nativeCC1101().txOnAir);
}

void test_read_rejects_a_reply_from_another_meter(void)
{
    // A good frame, but from 259301 while 257750 was asked: replies are matched
    // to the meter by its serial (RADIAN_READ_PROTOCOL.md 2.1).
    RawCapture capture;
    if (!loadRawCapture("raw_259301_a", capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(capture.oversampled);

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL_INT(0, data.volume);
}

void test_parse_meter_report_reads_battery_0xff_as_past_its_life(void)
{
    // 0xFF is the battery past its expected life, not "not reported" (#170,
    // RADIAN_READ_PROTOCOL.md section 10): keep the reading, 0 months left.
    uint8_t frame[124] = {};
    frame[18] = 0x10; // volume 10000 L, little-endian
    frame[19] = 0x27;
    frame[31] = 0xFF;
    frame[44] = 6;
    frame[45] = 18;
    frame[48] = 7;

    tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(10000, data.volume);
    TEST_ASSERT_EQUAL(0, data.battery_left);

    frame[31] = 120;
    data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_EQUAL(120, data.battery_left);
}

void test_parse_meter_report_keeps_an_index_of_zero(void)
{
    // A new or reset meter reads 0 (section 10).
    uint8_t frame[124] = {};
    frame[31] = 120;
    frame[44] = 6;
    frame[45] = 18;

    const tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(0, data.volume);
    TEST_ASSERT_EQUAL(120, data.battery_left);
}

void test_parse_meter_report_passes_on_the_pulse_value(void)
{
    uint8_t frame[124] = {};
    frame[18] = 0x10;
    frame[19] = 0x27;
    frame[44] = 6;
    frame[45] = 18;
    frame[46] = 5; // 10 L per pulse

    tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.has_pulse_value);
    TEST_ASSERT_EQUAL_UINT8(5, data.pulse_value);
    TEST_ASSERT_EQUAL(10000, data.volume); // the index itself is not scaled here

    data = parse_meter_report(frame, 40);
    TEST_ASSERT_FALSE(data.has_pulse_value);
}

void test_parse_meter_report_drops_an_unset_meter_clock(void)
{
    // Year 0 with weekday 0 is a clock that was never set (#247, protocol 6.4).
    // Its time must not correct the wake window, so no meter_time is passed on.
    uint8_t frame[124] = {};
    frame[18] = 0x10;
    frame[19] = 0x27;
    frame[24] = 1; // 01/01/2000 00:00:00, weekday 0
    frame[25] = 1;
    frame[44] = 6;
    frame[45] = 18;

    tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(10000, data.volume);
    TEST_ASSERT_EQUAL_STRING("", data.meter_time);

    frame[27] = 6; // a Saturday: the same date is then a set clock
    data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_EQUAL_STRING("2000-01-01 00:00:00", data.meter_time);
}

namespace
{
    /// A full 0x40 reply: volume @p volume, wake hours 6 to 18 and monthly
    /// indexes (bytes 70 to 121) from @p first rising by @p step a month.
    void make_reply_with_history(uint8_t *frame, uint32_t volume, uint32_t first, uint32_t step)
    {
        std::memset(frame, 0, 124);
        for (int b = 0; b < 4; b++)
        {
            frame[18 + b] = (uint8_t)(volume >> (8 * b));
        }
        frame[31] = 100;
        frame[44] = 6;
        frame[45] = 18;
        frame[48] = 7;
        for (int month = 0; month < 13; month++)
        {
            const uint32_t index = first + step * (uint32_t)month;
            for (int b = 0; b < 4; b++)
            {
                frame[70 + 4 * month + b] = (uint8_t)(index >> (8 * b));
            }
        }
    }
}

void test_parse_meter_report_handles_short_frames(void)
{
    uint8_t frame[124];
    make_reply_with_history(frame, 10000, 5000, 100);

    // Too short for the parser at all.
    tmeter_data data = parse_meter_report(frame, 29);
    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL(0, data.volume);

    // Index present, but no battery, hours or history.
    data = parse_meter_report(frame, 40);
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(10000, data.volume);
    TEST_ASSERT_EQUAL(0, data.battery_left);
    TEST_ASSERT_FALSE(data.history_available);

    // One byte short of 12 monthly indexes: still no history.
    data = parse_meter_report(frame, 117);
    TEST_ASSERT_EQUAL(100, data.battery_left);
    TEST_ASSERT_FALSE(data.history_available);
    TEST_ASSERT_EQUAL_UINT32(0, data.history[0]);

    // 12 monthly indexes: history from the oldest month, the 13th left at 0.
    data = parse_meter_report(frame, 118);
    TEST_ASSERT_TRUE(data.history_available);
    TEST_ASSERT_EQUAL_UINT32(5000, data.history[0]);
    TEST_ASSERT_EQUAL_UINT32(6100, data.history[11]);
    TEST_ASSERT_EQUAL_UINT32(0, data.history[12]);
}

void test_parse_meter_report_drops_a_history_that_goes_down(void)
{
    uint8_t frame[124];
    make_reply_with_history(frame, 10000, 5000, 100);
    frame[70 + 4 * 5] = 0; // month 5: 5500 becomes 5376, below month 4

    tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(10000, data.volume); // the reading is kept
    TEST_ASSERT_FALSE(data.history_available);
    TEST_ASSERT_EQUAL_UINT32(0, data.history[0]);
}

void test_parse_meter_report_rejects_a_reading_far_above_its_history(void)
{
    // Newest month 6200 and at most 100 a month: more than 100 x 100 above it
    // is an implausible spike and the whole reading is dropped.
    uint8_t frame[124];
    make_reply_with_history(frame, 6200 + 10001, 5000, 100);
    tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_EQUAL(0, data.volume);
    TEST_ASSERT_FALSE(data.history_available);
    // An index of 0 is a reading now, so the drop must be marked as a failure.
    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);

    make_reply_with_history(frame, 6200 + 10000, 5000, 100);
    data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_EQUAL(6200 + 10000, data.volume);
    TEST_ASSERT_TRUE(data.history_available);
}

namespace
{
    /// Set monthly index @p month (0 = oldest) of a frame from make_reply_with_history().
    void set_month(uint8_t *frame, int month, uint32_t index)
    {
        for (int b = 0; b < 4; b++)
        {
            frame[70 + 4 * month + b] = (uint8_t)(index >> (8 * b));
        }
    }
}

void test_parse_meter_report_keeps_a_history_with_unrecorded_months(void)
{
    // A module fitted four months ago (oldest nine months 0) and one month
    // missing in the middle: a 0 is a month not recorded, not a fall (6.4).
    uint8_t frame[124];
    make_reply_with_history(frame, 10000, 5000, 100);
    for (int month = 0; month < 9; month++)
    {
        set_month(frame, month, 0);
    }
    set_month(frame, 11, 0);

    const tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_TRUE(data.history_available);
    TEST_ASSERT_EQUAL_UINT32(0, data.history[0]);
    TEST_ASSERT_EQUAL_UINT32(5900, data.history[9]);
    TEST_ASSERT_EQUAL_UINT32(0, data.history[11]);
    TEST_ASSERT_EQUAL_UINT32(6200, data.history[12]);
}

void test_parse_meter_report_checks_history_against_an_index_of_zero(void)
{
    // An index of 0 is a reading, so a history far above it (more than
    // 1,000,000 over) is dropped like for any other index; the reading is kept.
    uint8_t frame[124];
    make_reply_with_history(frame, 0, 2000000, 100);

    const tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(0, data.volume);
    TEST_ASSERT_FALSE(data.history_available);
}

void test_parse_meter_report_compares_the_newest_recorded_month(void)
{
    // The newest month is 0 (not recorded), so the month before it is the one
    // compared with the index: 1,000,001 above it drops the history.
    uint8_t frame[124];
    make_reply_with_history(frame, 10000, 5000, 100);
    set_month(frame, 11, 10000 + 1000001);
    set_month(frame, 12, 0);

    const tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(10000, data.volume);
    TEST_ASSERT_FALSE(data.history_available);
}

void test_parse_meter_report_judges_a_spike_on_recorded_months_only(void)
{
    // Recorded months 500100, 500110, 500120: 10 a month. The step up from the
    // unrecorded zeros is not usage, so 5000 more is a 500-fold spike.
    uint8_t frame[124];
    make_reply_with_history(frame, 500120 + 5000, 499000, 100);
    for (int month = 0; month < 10; month++)
    {
        set_month(frame, month, 0);
    }
    set_month(frame, 10, 500100);
    set_month(frame, 11, 500110);
    set_month(frame, 12, 500120);

    const tmeter_data data = parse_meter_report(frame, sizeof(frame));
    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL(0, data.volume);
}

// ---------------------------------------------------------------------------
// Entering receive
// ---------------------------------------------------------------------------

void test_receive_recovers_a_radio_that_ignores_the_first_rx_strobe(void)
{
    // A CC1101 left in RXFIFO_OVERFLOW ignores SRX. The driver flushes and
    // re-strobes once, which must be enough to get it listening again.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101().rxEntryFailures = 1;

    cc1101_rec_mode();

    TEST_ASSERT_EQUAL_UINT8(0x0D, nativeCC1101().marcstate);
}

void test_receive_gives_up_on_a_radio_that_never_enters_rx(void)
{
    // Without a bounded wait this spun forever feeding the watchdog, so the
    // firmware hung with no reboot. It must return and let the caller fail.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101().rxEntryFailures = 0xFFFF;

    cc1101_rec_mode();

    TEST_ASSERT_EQUAL_UINT8(0x11, nativeCC1101().marcstate);
}

// ---------------------------------------------------------------------------
// Replies of any length (#198)
// ---------------------------------------------------------------------------

namespace
{
    /// Oversampled samples, packed eight to a byte, first sample in bit 7.
    struct MeterSamples
    {
        std::vector<uint8_t> samples;

        void level(int value, int count)
        {
            for (int i = 0; i < count; i++)
            {
                samples.push_back((uint8_t)(value & 1));
            }
        }

        std::vector<uint8_t> packed(size_t raw_bytes) const
        {
            std::vector<uint8_t> out(raw_bytes, 0xFF);
            for (size_t i = 0; i < samples.size() && i / 8 < raw_bytes; i++)
            {
                if (!samples[i])
                {
                    out[i / 8] = (uint8_t)(out[i / 8] & ~(0x80 >> (i % 8)));
                }
            }
            return out;
        }
    };

    enum class AfterFrame
    {
        Noise, // the meter stops and the receiver hears noise
        Mark,  // the meter holds its carrier at mark, as it does before its data frame
    };

    /// A frame as the receiver's FIFO holds it after the frame-start sync: from
    /// data bit 0 of the length byte, each byte as 8 data bits (least significant
    /// first), 2 stop bits and a quarter-bit idle, then a start bit (section 3).
    std::vector<uint8_t> meterStream(const std::vector<uint8_t> &frame, AfterFrame after, size_t raw_bytes = 1200)
    {
        MeterSamples s;
        for (size_t n = 0; n < frame.size(); n++)
        {
            if (n > 0)
            {
                s.level(0, 4); // start bit
            }
            for (int bit = 0; bit < 8; bit++)
            {
                s.level((frame[n] >> bit) & 1, 4);
            }
            s.level(1, 9); // 2 stop bits and a quarter-bit idle
        }
        if (after == AfterFrame::Noise)
        {
            uint32_t lcg = 12345;
            while (s.samples.size() < raw_bytes * 8)
            {
                lcg = lcg * 1103515245u + 12345u;
                s.level((int)((lcg >> 16) & 1), 4);
            }
        }
        return s.packed(raw_bytes);
    }

    /// Envelope of a frame from the fixture meter to our reader (section 4.1).
    std::vector<uint8_t> replyFrame(uint8_t control, const std::vector<uint8_t> &payload,
                                    uint32_t serial = kFixtureMeterSerial)
    {
        std::vector<uint8_t> frame = {0, control, 0x00, 0x45, 0x20, 0x0A, 0x50, 0x14,
                                      0x00, 0x45, kFixtureMeterYear, (uint8_t)(serial >> 16),
                                      (uint8_t)(serial >> 8), (uint8_t)serial,
                                      0x00, (uint8_t)(control == 0x06 ? 0x06 : 0x01)};
        frame.insert(frame.end(), payload.begin(), payload.end());
        frame[0] = (uint8_t)(frame.size() + 2);
        const uint16_t crc = crc_kermit(frame.data(), frame.size());
        frame.push_back((uint8_t)(crc >> 8));
        frame.push_back((uint8_t)(crc & 0xFF));
        return frame;
    }

    /// The meter's acknowledgement: control 0x06, no payload (section 3).
    std::vector<uint8_t> ackFrame(uint32_t serial = kFixtureMeterSerial)
    {
        return replyFrame(0x06, {}, serial);
    }

    /// A 0x40 reply without its optional tail (L = 52, section 6.1): index
    /// 123456, a set clock, battery 100 months, wake hours 6 to 18, counter 9.
    std::vector<uint8_t> shortReadingFrame()
    {
        std::vector<uint8_t> payload(34, 0);
        payload[2] = 0x40; // index 123456 = 0x0001E240, bytes 18 to 21
        payload[3] = 0xE2;
        payload[4] = 0x01;
        payload[8] = 15; // 15/06/2026 10:20:30, a Monday
        payload[9] = 6;
        payload[10] = 26;
        payload[11] = 1;
        payload[12] = 10;
        payload[13] = 20;
        payload[14] = 30;
        payload[15] = 100;
        payload[28] = 6;
        payload[29] = 18;
        payload[30] = 4;
        payload[31] = 1;
        payload[32] = 9;
        return replyFrame(0x11, payload);
    }

    /// A 0x40 reply whose tail stops after 12 monthly indexes (L = 120). The
    /// tail items are optional (section 5.1). Months 100000 to 111000.
    std::vector<uint8_t> twelveMonthFrame()
    {
        std::vector<uint8_t> frame = shortReadingFrame();
        std::vector<uint8_t> payload(frame.begin() + 16, frame.end() - 2);
        payload.resize(120 - 18, 0);
        for (int month = 0; month < 12; month++)
        {
            const uint32_t index = 100000u + 1000u * (uint32_t)month;
            for (int b = 0; b < 4; b++)
            {
                payload[70 - 16 + 4 * month + b] = (uint8_t)(index >> (8 * b));
            }
        }
        return replyFrame(0x11, payload);
    }

    /// Bytes the receiver pulled from the reply in each window's data stage,
    /// newest last. Every window flushes three times: at the start, before its
    /// data stage and at the end.
    size_t drainedInWindowFromEnd(size_t windows_back)
    {
        const std::vector<size_t> &flushes = nativeCC1101().rxPosAtFlush;
        const size_t index = flushes.size() - 1 - 3 * windows_back;
        return index < flushes.size() ? flushes[index] : 0;
    }
}

void test_read_captures_a_full_reply_as_before(void)
{
    // The full 124-byte 0x40 reply and the 18-byte acknowledgement are captured
    // exactly as every release has: 748 and 112 oversampled bytes.
    RawCapture capture;
    if (!armRadioWithCapture(capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101().rxPosAtFlush.clear();

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_UINT32(748, (uint32_t)drainedInWindowFromEnd(0));
    TEST_ASSERT_EQUAL_UINT32(112, (uint32_t)drainedInWindowFromEnd(1));
}

void test_read_stops_a_short_reply_at_its_length_byte(void)
{
    // A reply without the tail is followed by noise. The capture stops eight
    // bytes after the frame, so nothing after it is read as history.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(meterStream(shortReadingFrame(), AfterFrame::Noise));

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(123456, data.volume);
    TEST_ASSERT_EQUAL(100, data.battery_left);
    TEST_ASSERT_EQUAL(9, data.reads_counter);
    TEST_ASSERT_FALSE(data.history_available);
    TEST_ASSERT_FALSE(data.has_tail);
    TEST_ASSERT_EQUAL_UINT32(((52 + 8) * 12 / 8 + 1) * 4, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_parses_only_up_to_the_length_byte(void)
{
    // The 13th monthly index would sit where this frame has its CRC and the
    // capture has noise. History is read from the frame alone.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(meterStream(twelveMonthFrame(), AfterFrame::Noise));

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_TRUE(data.history_available);
    TEST_ASSERT_EQUAL_UINT32(100000, data.history[0]);
    TEST_ASSERT_EQUAL_UINT32(111000, data.history[11]);
    TEST_ASSERT_EQUAL_UINT32(0, data.history[12]);
}

void test_read_keeps_the_full_capture_for_a_length_byte_below_an_acknowledgement(void)
{
    // No frame is shorter than the acknowledgement: a length byte of 5 is noise.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    std::vector<uint8_t> frame = shortReadingFrame();
    frame[0] = 5;
    nativeCC1101ArmReply(meterStream(frame, AfterFrame::Noise));

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_UINT32(748, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_reports_a_one_byte_reply_as_no_reading(void)
{
    // An error-code reply (L = 19, section 5.5). 0x40 has no error replies, so
    // it is a failed read, never a reading of noise after the frame.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(meterStream(replyFrame(0x11, {0x04}), AfterFrame::Noise));

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL(0, data.volume);
    TEST_ASSERT_EQUAL_UINT32(((19 + 8) * 12 / 8 + 1) * 4, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_takes_the_acknowledgement_then_the_data_frame(void)
{
    // The meter holds its carrier at mark after the acknowledgement, so its last
    // byte is not closed by a start bit.
    RawCapture capture;
    if (!loadRawCapture("raw_257750_a", capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({meterStream(ackFrame(), AfterFrame::Mark), capture.oversampled});

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_UINT32(capture.volume, (uint32_t)data.volume);
}

void test_read_listens_again_after_an_acknowledgement_in_the_data_window(void)
{
    // The acknowledgement window heard nothing, so the acknowledgement arrives
    // in the data window. The data frame follows it, so listen once more.
    RawCapture capture;
    if (!loadRawCapture("raw_257750_a", capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(ackFrame(), AfterFrame::Mark), capture.oversampled});

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_UINT32(capture.volume, (uint32_t)data.volume);
    TEST_ASSERT_EQUAL_UINT32(112, (uint32_t)drainedInWindowFromEnd(1));
}

void test_read_does_not_listen_again_for_a_damaged_acknowledgement(void)
{
    // Only a checked acknowledgement is worth waiting another second for.
    RawCapture capture;
    if (!loadRawCapture("raw_257750_a", capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    std::vector<uint8_t> ack = ackFrame();
    ack.back() ^= 0x01;
    nativeCC1101ArmWindows({{}, meterStream(ack, AfterFrame::Mark), capture.oversampled});

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)nativeCC1101().rxWindowIndex);
}

void test_read_does_not_listen_again_for_another_meters_acknowledgement(void)
{
    RawCapture capture;
    if (!loadRawCapture("raw_257750_a", capture))
    {
        TEST_IGNORE_MESSAGE("raw_frames.lst not found; skipping radio replay");
    }
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(ackFrame(kFixtureMeterSerial + 1), AfterFrame::Mark), capture.oversampled});

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)nativeCC1101().rxWindowIndex);
}

namespace
{
    /// @p raw_bytes of alternating samples, then @p stream. Single-sample runs
    /// are glitches to the decoder, so nothing in the lead frames a byte.
    std::vector<uint8_t> afterUnframedLead(size_t raw_bytes, const std::vector<uint8_t> &stream)
    {
        std::vector<uint8_t> out(raw_bytes, 0x55);
        out.insert(out.end(), stream.begin(), stream.end());
        return out;
    }

    /// Everything the firmware logs from here to the end of the test. The
    /// buffer is static because a failed assertion leaves the test with a
    /// longjmp, and tearDown() detaches it.
    std::string &captureLog()
    {
        static std::string text;
        text.clear();
        NativeSerial::capture() = &text;
        return text;
    }

    bool logContains(const std::string &log, const char *needle)
    {
        return log.find(needle) != std::string::npos;
    }

    size_t logCount(const std::string &log, const char *needle)
    {
        size_t count = 0;
        for (size_t at = log.find(needle); at != std::string::npos; at = log.find(needle, at + 1))
            count++;
        return count;
    }
}

void test_read_listens_again_only_once(void)
{
    // A second acknowledgement where the data frame should be is a failed read,
    // and the firmware says it is listening again only for the first.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    const std::vector<uint8_t> ack = meterStream(ackFrame(), AfterFrame::Mark);
    nativeCC1101ArmWindows({{}, ack, ack, ack});
    const std::string &log = captureLog();

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL_UINT32(3, (uint32_t)nativeCC1101().rxWindowIndex);
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)logCount(log, "listening again for the data frame"));
}

void test_read_follows_the_length_byte_when_the_reply_arrives_a_few_bytes_at_a_time(void)
{
    // The length byte is only looked for once 16 raw bytes are in; a reply that
    // trickles in 8 bytes a poll is still captured to its own length.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(meterStream(shortReadingFrame(), AfterFrame::Noise));
    nativeCC1101().rxChunk = 8;

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(123456, data.volume);
    TEST_ASSERT_EQUAL_UINT32(((52 + 8) * 12 / 8 + 1) * 4, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_keeps_looking_for_a_length_byte_behind_samples_that_do_not_decode(void)
{
    // The first 16 and 24 raw bytes frame nothing. The length byte decodes by
    // the 32nd, which is still inside the 64 the driver waits for it.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(afterUnframedLead(20, meterStream(shortReadingFrame(), AfterFrame::Noise)));
    nativeCC1101().rxChunk = 8;

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(123456, data.volume);
    TEST_ASSERT_EQUAL_UINT32(((52 + 8) * 12 / 8 + 1) * 4, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_keeps_the_full_capture_when_no_length_byte_decodes_in_64_bytes(void)
{
    // After 64 raw bytes without a length byte the driver stops looking and
    // captures the longest reply. A length found later would size the capture
    // from the wrong start and cut this frame short.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(afterUnframedLead(72, meterStream(shortReadingFrame(), AfterFrame::Noise)));
    nativeCC1101().rxChunk = 8;

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL(123456, data.volume);
    TEST_ASSERT_EQUAL_UINT32(748, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_reports_a_capture_that_decodes_to_nothing_as_corrupted(void)
{
    // Energy in the data window, but not one framed byte: a frame arrived and
    // could not be read, which is not the same as no reply.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(std::vector<uint8_t>(1200, 0x55));

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_UINT32(748, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_keeps_the_full_capture_for_a_length_byte_above_the_longest_reply(void)
{
    // No 0x40 reply is longer than 124 bytes: a length byte of 200 is noise.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    std::vector<uint8_t> frame = shortReadingFrame();
    frame[0] = 200;
    nativeCC1101ArmReply(meterStream(frame, AfterFrame::Noise));

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_UINT32(748, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_keeps_the_raw_bytes_already_read_when_the_length_byte_comes_late(void)
{
    // 57 raw bytes a poll and a lead that frames nothing: the acknowledgement's
    // length byte is found at 114 raw bytes, past the 112 its capture needs.
    // The capture ends there, and the debug log gives the size it really took.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, afterUnframedLead(57, meterStream(ackFrame(), AfterFrame::Mark))});
    nativeCC1101().rxChunk = 57;
#if DEBUG_CC1101
    const std::string &log = captureLog();
#endif

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_UINT32(114, (uint32_t)drainedInWindowFromEnd(0));
#if DEBUG_CC1101
    TEST_ASSERT_TRUE(logContains(log, "Length byte 18: capturing 114 raw bytes"));
#endif
}

void test_read_rejects_a_one_byte_reply_from_another_meter(void)
{
    // A one-byte reply is only reported as this meter's answer when this meter
    // sent it; from anyone else it is a frame that is not ours.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmReply(meterStream(replyFrame(0x11, {0x04}, kFixtureMeterSerial + 1), AfterFrame::Noise));
    const std::string &log = captureLog();

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL(0, data.volume);
    TEST_ASSERT_TRUE(logContains(log, "Reply is not data from meter 20-0257750"));
    TEST_ASSERT_FALSE(logContains(log, "one-byte reply"));
}

// ---------------------------------------------------------------------------
// A transmitter that stops draining
// ---------------------------------------------------------------------------

void test_read_sends_no_request_when_the_transmit_fifo_stops_draining(void)
{
    // The FIFO stops draining once the last wake-up block is in, so room for
    // the request never comes and none of it is written.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101().txLog.clear(); // drop the boot-time GDO2 self-test bytes
    nativeCC1101().txStallAtTxLogSize = (size_t)77 * 8;
    const uint32_t gdo2Timeouts = cc1101_get_gdo2_timeout_count();

    const tmeter_data data = readFixtureMeter();

    TEST_ASSERT_TRUE(data.failure == ReadFailure::NoReply);
    TEST_ASSERT_EQUAL_UINT32(77 * 8, (uint32_t)nativeCC1101().txLog.size());
    TEST_ASSERT_FALSE(nativeCC1101().txOverflow);
#if defined(GDO2)
    // With GDO2 wired the wait is on that line, and a wait that runs out is counted.
    TEST_ASSERT_GREATER_THAN_UINT32(gdo2Timeouts, cc1101_get_gdo2_timeout_count());
#else
    TEST_ASSERT_EQUAL_UINT32(gdo2Timeouts, cc1101_get_gdo2_timeout_count());
#endif
}

// ---------------------------------------------------------------------------
// Read requests other than 0x40 (#198). These tests drive cc1101_read_request()
// and the optional read service on the simulated radio.
// ---------------------------------------------------------------------------

#include "fixtures/full_fdr/pr165_synthetic.h"

namespace
{
    const RadianRequest kNewRequests[] = {RadianRequest::Frame1, RadianRequest::Frame7, RadianRequest::Frame8,
                                          RadianRequest::WakeProfile, RadianRequest::CurrentFlow};

    /// The wake-up blocks, then the request as Make_Radian_Request() builds it.
    std::vector<uint8_t> expectedRequestTransmission(RadianRequest request, uint8_t stopBits)
    {
        std::vector<uint8_t> bytes((size_t)77 * 8, 0x55);
        uint8_t frame[100] = {0};
        const int len = Make_Radian_Request(frame, request, kFixtureMeterYear, kFixtureMeterSerial, stopBits);
        bytes.insert(bytes.end(), frame, frame + len);
        return bytes;
    }

    struct radian_read_result readRequest(RadianRequest request, uint8_t *frame, size_t frame_size,
                                          uint8_t year = kFixtureMeterYear, uint32_t serial = kFixtureMeterSerial)
    {
        return cc1101_read_request(year, serial, request, frame, frame_size);
    }

    /// A frame 8 reply from the fixture meter (L = 139), payload counting up.
    std::vector<uint8_t> frame8Reply(uint32_t serial = kFixtureMeterSerial)
    {
        std::vector<uint8_t> payload(139 - 18);
        for (size_t i = 0; i < payload.size(); i++)
        {
            payload[i] = (uint8_t)i;
        }
        return replyFrame(0x11, payload, serial);
    }
}

void test_read_request_sends_each_request_whole(void)
{
    // 0x70 and 0x6A requests are longer than the room the transmit loop has
    // for a request, so the rest is written as the FIFO drains. All of it must
    // go out, in order, with no byte lost to a full FIFO.
    for (RadianRequest request : kNewRequests)
    {
        for (uint8_t stopBits = 2; stopBits <= 3; stopBits++)
        {
            nativeCC1101Install();
            TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
            TEST_ASSERT_TRUE(cc1101_set_tx_stop_bits(stopBits));
            uint8_t frame[139];

            const struct radian_read_result result = readRequest(request, frame, sizeof(frame));

            TEST_ASSERT_TRUE(result.failure == ReadFailure::NoReply);
            assertTransmitted(expectedRequestTransmission(request, stopBits));
            TEST_ASSERT_FALSE(nativeCC1101().txOverflow);
        }
    }
}

void test_read_request_stops_when_the_fifo_runs_dry_between_the_parts(void)
{
    // If the ESP stalls after the first 39 request bytes, the radio stops with
    // the request cut short (no CRC) and the rest is never sent.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    const size_t first_part = (size_t)77 * 8 + 39;
    nativeCC1101().underflowAtTxLogSize = first_part;
    uint8_t frame[139];

    const struct radian_read_result result = readRequest(RadianRequest::Frame8, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::NoReply);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)first_part, (uint32_t)nativeCC1101().txLog.size());
    TEST_ASSERT_EQUAL_UINT32((uint32_t)first_part, nativeCC1101().txOnAir);
}

void test_read_request_gives_up_on_the_rest_when_the_fifo_stops_draining(void)
{
    // The first 39 request bytes go in, then the FIFO holds still: there is never
    // room for the rest, so it is not written and the shortfall is logged.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101().txLog.clear(); // drop the boot-time GDO2 self-test bytes
    const size_t first_part = (size_t)77 * 8 + 39;
    nativeCC1101().txStallAtTxLogSize = first_part;
    uint8_t request[100];
    TEST_ASSERT_GREATER_THAN_INT(39, Make_Radian_Request(request, RadianRequest::Frame8, kFixtureMeterYear,
                                                         kFixtureMeterSerial, 3));
    uint8_t frame[139];
    const std::string &log = captureLog();

    const struct radian_read_result result = readRequest(RadianRequest::Frame8, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::NoReply);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)first_part, (uint32_t)nativeCC1101().txLog.size());
    TEST_ASSERT_FALSE(nativeCC1101().txOverflow);
    TEST_ASSERT_TRUE(logContains(log, "The request was not sent whole"));
}

void test_read_request_takes_a_139_byte_reply(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    const std::vector<uint8_t> reply = frame8Reply();
    nativeCC1101ArmWindows({meterStream(ackFrame(), AfterFrame::Mark), meterStream(reply, AfterFrame::Noise)});
    uint8_t frame[139];

    const struct radian_read_result result = readRequest(RadianRequest::Frame8, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::None);
    TEST_ASSERT_FALSE(result.error_reply);
    TEST_ASSERT_EQUAL_UINT8(139, result.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(reply.data(), frame, reply.size());
    TEST_ASSERT_EQUAL_UINT32((139 * 12 / 8 + 1) * 4, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_request_takes_the_pr165_synthetic_frames(void)
{
    // Consistency check only: these frames are synthetic (pr165_synthetic.h).
    struct Case
    {
        RadianRequest request;
        const uint8_t *frame;
        size_t len;
    };
    const Case cases[] = {{RadianRequest::Frame7, kPr165Frame7, sizeof(kPr165Frame7)},
                          {RadianRequest::Frame8, kPr165Frame8, sizeof(kPr165Frame8)}};
    for (const Case &c : cases)
    {
        nativeCC1101Install();
        TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
        nativeCC1101ArmWindows({{}, meterStream(std::vector<uint8_t>(c.frame, c.frame + c.len), AfterFrame::Noise)});
        uint8_t frame[139];

        const struct radian_read_result result = readRequest(c.request, frame, sizeof(frame), kPr165MeterYear,
                                                             kPr165MeterSerial);

        TEST_ASSERT_TRUE(result.failure == ReadFailure::None);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)c.len, result.length);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(c.frame, frame, c.len);
    }
}

void test_read_request_captures_a_block_reply_to_its_length(void)
{
    // 0x6A block 3: status and three bytes, L = 22.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    const std::vector<uint8_t> reply = replyFrame(0x11, {0x00, 6, 18, 0x1F});
    nativeCC1101ArmWindows({meterStream(ackFrame(), AfterFrame::Mark), meterStream(reply, AfterFrame::Noise)});
    uint8_t frame[139];

    const struct radian_read_result result = readRequest(RadianRequest::WakeProfile, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_UINT8(22, result.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(reply.data(), frame, reply.size());
    TEST_ASSERT_EQUAL_UINT32((22 * 12 / 8 + 1) * 4, (uint32_t)drainedInWindowFromEnd(0));
}

void test_read_request_reports_the_meters_error_code(void)
{
    // Code 7: access field missing (protocol 5.5).
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({meterStream(ackFrame(), AfterFrame::Mark),
                            meterStream(replyFrame(0x11, {0x07}), AfterFrame::Noise)});
    uint8_t frame[139];

    const struct radian_read_result result = readRequest(RadianRequest::Frame1, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_TRUE(result.error_reply);
    TEST_ASSERT_EQUAL_UINT8(7, result.error_code);
    TEST_ASSERT_EQUAL_UINT8(0, result.length);
}

void test_read_request_rejects_a_reply_from_another_meter(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(frame8Reply(kFixtureMeterSerial + 1), AfterFrame::Noise)});
    uint8_t frame[139];

    const struct radian_read_result result = readRequest(RadianRequest::Frame8, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_FALSE(result.error_reply);
    TEST_ASSERT_EQUAL_UINT8(0, result.length);
}

void test_read_request_rejects_an_acknowledgement_or_a_frame_too_long_for_the_buffer(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(frame8Reply(), AfterFrame::Noise)});
    uint8_t frame[139];

    struct radian_read_result result = readRequest(RadianRequest::Frame8, frame, 138);
    TEST_ASSERT_TRUE(result.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_EQUAL_UINT8(0, result.length);

    // Acknowledgements in both windows: no data frame came.
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    const std::vector<uint8_t> ack = meterStream(ackFrame(), AfterFrame::Mark);
    nativeCC1101ArmWindows({ack, ack, ack});
    result = readRequest(RadianRequest::Frame8, frame, sizeof(frame));
    TEST_ASSERT_TRUE(result.failure == ReadFailure::ParseRejected);
    TEST_ASSERT_FALSE(result.error_reply);
}

void test_read_request_of_an_unknown_kind_sends_nothing(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    uint8_t frame[139];

    const struct radian_read_result result = readRequest((RadianRequest)200, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::SendRefused);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)nativeCC1101().txLog.size());
    TEST_ASSERT_EQUAL_UINT32(0, nativeCC1101().txOnAir);
}

void test_read_request_reports_the_link_quality(void)
{
    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101().rssiRaw = 0x14; // -64 dBm
    nativeCC1101().lqiRaw = 0x87;
    nativeCC1101().freqEst = 0xFE;
    nativeCC1101ArmWindows({{}, meterStream(frame8Reply(), AfterFrame::Noise)});
    uint8_t frame[139];

    const struct radian_read_result result = readRequest(RadianRequest::Frame8, frame, sizeof(frame));

    TEST_ASSERT_TRUE(result.failure == ReadFailure::None);
    TEST_ASSERT_EQUAL_UINT8(0x14, result.rssi);
    TEST_ASSERT_EQUAL_INT(-64, result.rssi_dbm);
    TEST_ASSERT_EQUAL_UINT8(0x07, result.lqi);
    TEST_ASSERT_EQUAL_INT8(-2, result.freqest);
}

void test_extra_read_wake_profile_keeps_meter_hours_and_weekdays(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {0, 9, 17, 0xC5}), AfterFrame::Noise)});
    MeterExtraReads::FormattedReading reading{};

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::WakeProfile, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.ok());
    TEST_ASSERT_EQUAL_STRING("{\"opening_hour\":9,\"closing_hour\":17,\"weekday_mask\":69,\"weekdays\":\"Mon Wed Sun\"}",
                             reading.value);
    assertTransmitted(expectedRequestTransmission(RadianRequest::WakeProfile, 3));
}

void test_extra_read_wake_profile_rejects_unknown_hours(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {0, 8, 0xFF, 0}), AfterFrame::Noise)});
    radian_wake_profile profile{9, 17, 0x1F};

    const auto result = MeterExtraReads::readWakeProfile(kFixtureMeterYear, kFixtureMeterSerial, profile);

    TEST_ASSERT_FALSE(result.ok());
    TEST_ASSERT_TRUE(result.issue == MeterExtraReads::ReplyIssue::InvalidWakeHours);
    TEST_ASSERT_EQUAL_UINT8(17, profile.closing_hour);
    char status[96];
    MeterExtraReads::formatResult(result, status, sizeof(status));
    TEST_ASSERT_EQUAL_STRING("Invalid meter wake hours", status);
}

void test_extra_read_wake_profile_rejects_opening_after_closing(void)
{
    // Both hours are on the clock, but the window would close before it opens.
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {0, 18, 6, 0x1F}), AfterFrame::Noise)});
    radian_wake_profile profile{9, 17, 0x1F};

    const auto result = MeterExtraReads::readWakeProfile(kFixtureMeterYear, kFixtureMeterSerial, profile);

    TEST_ASSERT_FALSE(result.ok());
    TEST_ASSERT_TRUE(result.issue == MeterExtraReads::ReplyIssue::InvalidWakeHours);
    TEST_ASSERT_EQUAL_UINT8(9, profile.opening_hour);
    TEST_ASSERT_EQUAL_UINT8(17, profile.closing_hour);
}

void test_extra_read_labels_name_every_kind(void)
{
    TEST_ASSERT_EQUAL_STRING("Wake profile", MeterExtraReads::label(MeterExtraReads::Kind::WakeProfile));
    TEST_ASSERT_EQUAL_STRING("Current flow", MeterExtraReads::label(MeterExtraReads::Kind::CurrentFlow));
    TEST_ASSERT_EQUAL_STRING("Full FDR", MeterExtraReads::label(MeterExtraReads::Kind::FullFdr));
    TEST_ASSERT_EQUAL_STRING("Frame 1", MeterExtraReads::label(MeterExtraReads::Kind::Frame1));
    // Count is the number of kinds, not a read; it gets the same wording as an
    // unknown kind read through readAndFormat().
    TEST_ASSERT_EQUAL_STRING("Unknown optional read", MeterExtraReads::label(MeterExtraReads::Kind::Count));
}

void test_extra_read_wake_profile_can_report_no_listening_days(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {0, 6, 18, 0x80}), AfterFrame::Noise)});
    MeterExtraReads::FormattedReading reading{};

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::WakeProfile, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.ok());
    TEST_ASSERT_EQUAL_STRING("{\"opening_hour\":6,\"closing_hour\":18,\"weekday_mask\":0,\"weekdays\":\"None\"}",
                             reading.value);
    char status[96];
    MeterExtraReads::formatResult(result, status, sizeof(status));
    TEST_ASSERT_EQUAL_STRING("OK", status);
}

void test_extra_read_preserves_the_raw_flow_uint32(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {0, 0xEF, 0xCD, 0xAB, 0x89}), AfterFrame::Noise)});
    MeterExtraReads::FormattedReading reading{};

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::CurrentFlow, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.ok());
    TEST_ASSERT_EQUAL_STRING("2309737967", reading.value);
    assertTransmitted(expectedRequestTransmission(RadianRequest::CurrentFlow, 3));
}

void test_extra_read_rejects_another_blocks_layout(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {0, 6, 18, 0x1F}), AfterFrame::Noise)});
    MeterExtraReads::FormattedReading reading{};
    strcpy(reading.value, "last good value");

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::CurrentFlow, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_FALSE(result.ok());
    TEST_ASSERT_TRUE(result.issue == MeterExtraReads::ReplyIssue::UnexpectedLayout);
    TEST_ASSERT_EQUAL_STRING("last good value", reading.value);
    char status[96];
    MeterExtraReads::formatResult(result, status, sizeof(status));
    TEST_ASSERT_EQUAL_STRING("Unexpected reply length or layout", status);
    assertTransmitted(expectedRequestTransmission(RadianRequest::CurrentFlow, 3));
}

void test_extra_read_reports_short_status_codes_without_returning_data(void)
{
    static const char *const expected[] = {
        "Meter sent no data (code 0: no data returned)",
        "Meter refused the read (code 1: wrong request length)",
        "Meter refused the read (code 2: unsupported block)",
        "Meter refused the read (code 3: unspecified error)",
        "Meter refused the read (code 4: unsupported frame)",
        "Meter refused the read (code 5: unsupported product)",
        "Meter refused the read (code 6: wrong meter state)",
        "Meter refused the read (code 7: access field missing)",
        "Meter refused the read (code 8: access field wrong)",
        "Meter refused the read (code 9: nothing to return)",
        "Meter refused the read (code 10: unknown error)",
    };
    for (uint8_t code = 0; code < sizeof(expected) / sizeof(expected[0]); code++)
    {
        nativeCC1101Install();
        TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
        nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {code}), AfterFrame::Noise)});
        MeterExtraReads::FormattedReading reading{};
        strcpy(reading.value, "last good value");

        const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::WakeProfile, kFixtureMeterYear,
                                                          kFixtureMeterSerial, reading);

        TEST_ASSERT_FALSE(result.ok());
        TEST_ASSERT_EQUAL_STRING("last good value", reading.value);
        char status[96];
        MeterExtraReads::formatResult(result, status, sizeof(status));
        TEST_ASSERT_EQUAL_STRING(expected[code], status);
        assertTransmitted(expectedRequestTransmission(RadianRequest::WakeProfile, 3));
    }
}

void test_extra_read_keeps_short_refusal_distinct_from_unknown_data_status(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {7}), AfterFrame::Noise)});
    uint32_t flow = 42;
    char status[96];

    auto result = MeterExtraReads::readCurrentFlow(kFixtureMeterYear, kFixtureMeterSerial, flow);

    TEST_ASSERT_FALSE(result.ok());
    TEST_ASSERT_TRUE(result.issue == MeterExtraReads::ReplyIssue::ShortReply);
    MeterExtraReads::formatResult(result, status, sizeof(status));
    TEST_ASSERT_EQUAL_STRING("Meter refused the read (code 7: access field missing)", status);
    TEST_ASSERT_EQUAL_UINT32(42, flow);
    assertTransmitted(expectedRequestTransmission(RadianRequest::CurrentFlow, 3));

    nativeCC1101Install();
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {7, 1, 2, 3, 4}), AfterFrame::Noise)});
    result = MeterExtraReads::readCurrentFlow(kFixtureMeterYear, kFixtureMeterSerial, flow);

    TEST_ASSERT_FALSE(result.ok());
    TEST_ASSERT_TRUE(result.issue == MeterExtraReads::ReplyIssue::UnexpectedStatus);
    MeterExtraReads::formatResult(result, status, sizeof(status));
    TEST_ASSERT_EQUAL_STRING("Unexpected data status 7", status);
    TEST_ASSERT_EQUAL_UINT32(42, flow);
}

void test_extra_read_full_fdr_joins_both_frames_in_storage_order(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    std::vector<uint8_t> payload7(RADIAN_FRAME7_LEN_REPORTED - 18, 0);
    payload7[6] = 5;     // pulse value
    payload7[7] = 10;    // start hour
    payload7[8] = 0x41;  // daily, start day 1
    payload7[9] = 0x31;  // uint8, turn factor 10
    payload7[19] = 0x12; // low byte of the global index
    payload7[20] = 0x34;
    for (uint8_t i = 0; i < 88; i++)
        payload7[23 + i] = 92 + i;
    payload7[117] = 0x13; // Observed extra bytes are outside the archive.
    std::vector<uint8_t> payload8(RADIAN_FRAME8_LEN - 18, 0);
    payload8[7] = 0x80; // stored flag of the current month
    for (uint8_t i = 0; i < 92; i++)
        payload8[21 + i] = i;
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, payload7), AfterFrame::Noise),
                            {}, meterStream(replyFrame(0x11, payload8), AfterFrame::Noise)});
    MeterExtraReads::FormattedReading reading{};

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::FullFdr, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.ok());
    // The Base64 encoding of bytes 0 to 179, generated independently.
    TEST_ASSERT_EQUAL_STRING("AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8gISIjJCUmJygpKissLS4vMDEyMzQ1Njc4OTo7"
                             "PD0+P0BBQkNERUZHSElKS0xNTk9QUVJTVFVWV1hZWltcXV5fYGFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3"
                             "eHl6e3x9fn+AgYKDhIWGh4iJiouMjY6PkJGSk5SVlpeYmZqbnJ2en6ChoqOkpaanqKmqq6ytrq+wsbKz",
                             reading.value);
    TEST_ASSERT_EQUAL_STRING("{\"global_index_pulses\":13330,\"pulse_value\":5,\"period\":2,\"start_day\":1,"
                             "\"start_hour\":10,\"turn_factor_code\":1,\"resolution\":3,"
                             "\"leak_days_hex\":\"8000000000000000000000000000\"}", reading.metadata);
    const std::string expected =
        std::string("{\"samples\":\"") + reading.value + "\",\"metadata\":" + reading.metadata + "}";
    char mqttPayload[464];
    TEST_ASSERT_TRUE(MeterExtraReads::formatFdrMqttPayload(reading, mqttPayload, sizeof(mqttPayload)));
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), mqttPayload);
    TEST_ASSERT_FALSE(MeterExtraReads::formatFdrMqttPayload(reading, mqttPayload, expected.size()));
    auto tx = expectedRequestTransmission(RadianRequest::Frame7, 3);
    const auto next = expectedRequestTransmission(RadianRequest::Frame8, 3);
    tx.insert(tx.end(), next.begin(), next.end());
    assertTransmitted(tx);
}

void test_extra_read_full_fdr_does_not_send_frame8_after_refusal(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, {4}), AfterFrame::Noise)});
    MeterExtraReads::FdrArchive archive{};
    archive.global_index = 47;

    const auto result = MeterExtraReads::readFullFdr(kFixtureMeterYear, kFixtureMeterSerial, archive);

    TEST_ASSERT_FALSE(result.ok());
    TEST_ASSERT_TRUE(result.issue == MeterExtraReads::ReplyIssue::ShortReply);
    TEST_ASSERT_EQUAL_UINT8(4, result.code);
    TEST_ASSERT_EQUAL_UINT32(47, archive.global_index);
    assertTransmitted(expectedRequestTransmission(RadianRequest::Frame7, 3));
}

void test_extra_read_full_fdr_formats_nothing_when_the_meter_is_silent(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    MeterExtraReads::FormattedReading reading{};

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::FullFdr, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.failure == ReadFailure::NoReply);
    TEST_ASSERT_EQUAL_STRING("", reading.value);
    TEST_ASSERT_EQUAL_STRING("", reading.metadata);
    assertTransmitted(expectedRequestTransmission(RadianRequest::Frame7, 3));
}

void test_extra_read_full_fdr_does_not_replace_an_archive_with_one_part(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    const std::vector<uint8_t> payload7(RADIAN_FRAME7_LEN - 18, 0);
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, payload7), AfterFrame::Noise),
                            {}, meterStream(replyFrame(0x11, {9}), AfterFrame::Noise)});
    MeterExtraReads::FdrArchive archive{};
    archive.samples[179] = 99;

    const auto result = MeterExtraReads::readFullFdr(kFixtureMeterYear, kFixtureMeterSerial, archive);

    TEST_ASSERT_FALSE(result.ok());
    TEST_ASSERT_EQUAL_UINT8(9, result.code);
    TEST_ASSERT_EQUAL_UINT8(99, archive.samples[179]);
}

void test_extra_read_frame1_is_one_attempt_without_a_0x40_read(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    std::vector<uint8_t> payload(RADIAN_FRAME1_LEN - 18, 0);
    payload[1] = 41;
    payload[15] = 5; // pulse value
    payload[16] = 0xFF; // battery code is not an ordinary months reading
    payload[37] = 23; // interrogation counter
    nativeCC1101ArmWindows({{}, meterStream(replyFrame(0x11, payload), AfterFrame::Noise)});
    MeterExtraReads::FormattedReading reading{};

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::Frame1, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.ok());
    TEST_ASSERT_EQUAL_STRING("{\"index_pulses\":41,\"reads_counter\":23,\"battery_code\":255,\"pulse_value\":5}",
                             reading.value);
    assertTransmitted(expectedRequestTransmission(RadianRequest::Frame1, 3));
}

void test_extra_read_frame1_has_no_fallback_when_the_meter_is_silent(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    MeterExtraReads::FormattedReading reading{};

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::Frame1, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.failure == ReadFailure::NoReply);
    TEST_ASSERT_EQUAL_STRING("", reading.value);
    char status[96];
    MeterExtraReads::formatResult(result, status, sizeof(status));
    TEST_ASSERT_EQUAL_STRING(read_failure_message(ReadFailure::NoReply, true), status);
    assertTransmitted(expectedRequestTransmission(RadianRequest::Frame1, 3));
}

void test_extra_read_rejects_unknown_kind_without_transmitting(void)
{
    TEST_ASSERT_TRUE(cc1101_init(kReadFrequency));
    nativeCC1101().txLog.clear(); // Ignore the radio self-test during initialisation.
    MeterExtraReads::FormattedReading reading{};
    strcpy(reading.value, "last good value");

    const auto result = MeterExtraReads::readAndFormat(MeterExtraReads::Kind::Count, kFixtureMeterYear,
                                                      kFixtureMeterSerial, reading);

    TEST_ASSERT_TRUE(result.failure == ReadFailure::NotAttempted);
    TEST_ASSERT_EQUAL_STRING("last good value", reading.value);
    char status[96];
    MeterExtraReads::formatResult(result, status, sizeof(status));
    TEST_ASSERT_EQUAL_STRING("Unknown optional read", status);
    TEST_ASSERT_TRUE(nativeCC1101().txLog.empty());
}
