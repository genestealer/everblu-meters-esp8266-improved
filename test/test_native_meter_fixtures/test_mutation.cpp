/**
 * @file test_mutation.cpp
 * @brief Seeded mutation tests for the receive path: decode, CRC, then parse
 *
 * The CRC-16/KERMIT trailer is the only integrity check between the radio and
 * a reading published to Home Assistant. These tests corrupt the captured
 * frames in the ways a real link corrupts them (bit errors, noise bursts,
 * sample slips, truncation, pure noise) and check two things:
 *
 * - Nothing crashes or writes outside its buffer, whatever arrives. The
 *   decoder output is guarded by canary bytes, and [env:native_asan] runs the
 *   same tests under AddressSanitizer and UBSan.
 * - Corruption never becomes a wrong reading. Errors that CRC-16 is
 *   guaranteed to catch (any 1 to 3 bit errors, any burst up to 16 bits) must
 *   all be caught. For heavier corruption a 16-bit CRC lets about 1 in 65,536
 *   through by chance, so those tests bound the count instead of requiring 0.
 *
 * Each test enters through radian_decode_4bitpbit(), radian_validate_crc() and
 * radian_parse_primary_data() only, the same chain get_meter_data_for_meter()
 * runs, so the tests carry over to a rewritten decoder or parser.
 *
 * The PRNG has a fixed seed, so every run makes exactly the same mutations and
 * a failure always reproduces.
 */

#include <unity.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "core/radian_decoder.h"
#include "core/radian_parser.h"
#include "fixture_files.h"

namespace
{
    // decode_4bitpbit_serial() in cc1101.cpp always passes this limit.
    constexpr int kDecodedMax = 200;
    constexpr int kCanaryLen = 32;
    constexpr uint8_t kCanary = 0xA5;

    // SplitMix64: small, fast and the same on every compiler and platform.
    struct Rng
    {
        uint64_t state;

        uint32_t next()
        {
            uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return static_cast<uint32_t>((z ^ (z >> 31)) >> 32);
        }

        uint32_t below(uint32_t n) { return n ? next() % n : 0; }
    };

    struct Reading
    {
        uint32_t volume;
        uint32_t battery;
        uint32_t counter;
        uint32_t time_start;
        uint32_t time_end;
    };

    struct Frame
    {
        std::string name;
        std::vector<uint8_t> bytes; // as decoded, including any tail past the length byte
        size_t frame_len;           // the length byte: CRC trailer ends here
        Reading expected;
    };

    struct RawFrame
    {
        std::string name;
        std::vector<uint8_t> raw;
        Reading expected;
    };

    struct PipelineResult
    {
        uint8_t decoded_len;
        bool accepted; // CRC valid and the parser returned a reading
        Reading reading;
    };

    bool same_reading(const Reading &a, const Reading &b)
    {
        return a.volume == b.volume && a.battery == b.battery && a.counter == b.counter &&
               a.time_start == b.time_start && a.time_end == b.time_end;
    }

    Reading to_reading(const radian_primary_data &d)
    {
        return Reading{d.volume, d.battery_left, d.reads_counter, d.time_start, d.time_end};
    }

    /// CRC check then parse, as get_meter_data_for_meter() does after decode.
    bool crc_and_parse(const uint8_t *buf, size_t len, Reading &out)
    {
        if (!radian_validate_crc(buf, len))
        {
            return false;
        }
        radian_primary_data parsed;
        if (!radian_parse_primary_data(buf, len, &parsed))
        {
            return false;
        }
        out = to_reading(parsed);
        return true;
    }

    /// The whole receive chain from the oversampled buffer, with a guard on
    /// the decoder's output buffer.
    PipelineResult run_pipeline(const std::vector<uint8_t> &raw, int decoded_max = kDecodedMax)
    {
        std::vector<uint8_t> out(static_cast<size_t>(decoded_max) + kCanaryLen, kCanary);
        PipelineResult r{};
        r.decoded_len = radian_decode_4bitpbit(raw.empty() ? nullptr : raw.data(),
                                               static_cast<int>(raw.size()), out.data(), decoded_max);

        TEST_ASSERT_TRUE_MESSAGE(r.decoded_len <= decoded_max, "decoder reported more bytes than it may write");
        for (int i = 0; i < kCanaryLen; i++)
        {
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(kCanary, out[static_cast<size_t>(decoded_max + i)],
                                           "decoder wrote past decoded_max");
        }

        r.accepted = crc_and_parse(out.data(), r.decoded_len, r.reading);
        return r;
    }

    std::vector<uint8_t> unpack_samples(const std::vector<uint8_t> &raw)
    {
        std::vector<uint8_t> samples;
        samples.reserve(raw.size() * 8);
        for (uint8_t byte : raw)
        {
            for (int b = 7; b >= 0; b--)
            {
                samples.push_back(static_cast<uint8_t>((byte >> b) & 1U));
            }
        }
        return samples;
    }

    std::vector<uint8_t> pack_samples(const std::vector<uint8_t> &samples)
    {
        std::vector<uint8_t> raw((samples.size() + 7) / 8, 0);
        for (size_t i = 0; i < samples.size(); i++)
        {
            raw[i / 8] |= static_cast<uint8_t>((samples[i] & 1U) << (7 - (i % 8)));
        }
        return raw;
    }

    std::vector<RawFrame> raw_frames()
    {
        RawFixtureLoadResult loaded = load_raw_fixtures();
        std::vector<RawFrame> frames;
        for (const RawFixture &fx : loaded.fixtures)
        {
            if (fx.expected_crc_valid)
            {
                frames.push_back(RawFrame{fx.name, fx.raw,
                                          Reading{fx.expected_volume, fx.expected_battery, fx.expected_counter,
                                                  fx.expected_time_start, fx.expected_time_end}});
            }
        }
        return frames;
    }

    /// Every CRC-valid frame: the decoded fixtures plus the raw captures run
    /// through the decoder, so both kinds of capture are mutated.
    std::vector<Frame> decoded_frames()
    {
        std::vector<Frame> frames;

        FixtureLoadResult loaded = load_fixtures();
        for (const Fixture &fx : loaded.fixtures)
        {
            if (fx.expected_crc_valid && !fx.decoded.empty() && fx.decoded[0] >= 4 &&
                fx.decoded[0] <= fx.decoded.size())
            {
                frames.push_back(Frame{fx.name, fx.decoded, fx.decoded[0],
                                       Reading{fx.expected_volume, fx.expected_battery, fx.expected_counter,
                                               fx.expected_time_start, fx.expected_time_end}});
            }
        }

        for (const RawFrame &rf : raw_frames())
        {
            uint8_t buf[kDecodedMax];
            uint8_t n = radian_decode_4bitpbit(rf.raw.data(), static_cast<int>(rf.raw.size()), buf, kDecodedMax);
            if (n >= 4 && buf[0] >= 4 && buf[0] <= n)
            {
                frames.push_back(Frame{rf.name, std::vector<uint8_t>(buf, buf + n), buf[0], rf.expected});
            }
        }

        return frames;
    }

    void flip_bit(std::vector<uint8_t> &bytes, size_t bit_index)
    {
        // Bit order matches the air: LSB of each byte first.
        bytes[bit_index / 8] ^= static_cast<uint8_t>(1U << (bit_index % 8));
    }

    /// Tolerated number of CRC-valid wrong readings out of @p trials random
    /// corruptions: four times the 1-in-65,536 chance rate, plus 2.
    uint32_t chance_bound(uint32_t trials) { return trials / 65536U * 4U + 2U; }

    void report(const char *what, uint32_t trials, uint32_t recovered, uint32_t wrong)
    {
        char msg[160];
        snprintf(msg, sizeof(msg), "%s: %u trials, %u still decoded correctly, %u wrong readings accepted",
                 what, (unsigned)trials, (unsigned)recovered, (unsigned)wrong);
        TEST_MESSAGE(msg);
    }
} // namespace

// CRC-16/KERMIT (polynomial 0x1021) has Hamming distance 4 at these lengths
// and detects every burst of up to 16 bits, so none of these may get through.
// Byte 0 (the length) is excluded: changing it moves the CRC window instead of
// corrupting the data under it, which test_mutation_any_wrong_length_byte_is_rejected covers.
void test_mutation_errors_crc16_must_catch_are_all_caught(void)
{
    std::vector<Frame> frames = decoded_frames();
    TEST_ASSERT_TRUE_MESSAGE(!frames.empty(), "No CRC-valid frames to mutate");

    Rng rng{0x5EED0001ULL};
    uint32_t checked = 0;

    for (const Frame &f : frames)
    {
        const size_t first_bit = 8;
        const size_t bit_span = f.frame_len * 8 - first_bit;

        for (int flips = 1; flips <= 3; flips++)
        {
            for (int trial = 0; trial < 2000; trial++)
            {
                std::vector<uint8_t> m = f.bytes;
                size_t used[3] = {0, 0, 0};
                for (int i = 0; i < flips; i++)
                {
                    size_t pos;
                    bool again;
                    do
                    {
                        pos = first_bit + rng.below(static_cast<uint32_t>(bit_span));
                        again = false;
                        for (int j = 0; j < i; j++)
                            again = again || used[j] == pos;
                    } while (again);
                    used[i] = pos;
                    flip_bit(m, pos);
                }
                char msg[96];
                snprintf(msg, sizeof(msg), "%s: %d-bit error passed the CRC (trial %d)", f.name.c_str(), flips, trial);
                TEST_ASSERT_FALSE_MESSAGE(radian_validate_crc(m.data(), m.size()), msg);
                checked++;
            }
        }

        for (size_t burst = 2; burst <= 16; burst++)
        {
            for (int trial = 0; trial < 300; trial++)
            {
                std::vector<uint8_t> m = f.bytes;
                const size_t start = first_bit + rng.below(static_cast<uint32_t>(bit_span - burst + 1));
                flip_bit(m, start);
                flip_bit(m, start + burst - 1);
                for (size_t b = start + 1; b < start + burst - 1; b++)
                {
                    if (rng.below(2))
                        flip_bit(m, b);
                }
                char msg[96];
                snprintf(msg, sizeof(msg), "%s: %u-bit burst passed the CRC (trial %d)", f.name.c_str(),
                         (unsigned)burst, trial);
                TEST_ASSERT_FALSE_MESSAGE(radian_validate_crc(m.data(), m.size()), msg);
                checked++;
            }
        }
    }

    TEST_ASSERT_TRUE(checked > 0);
}

// Every other value of the length byte, exhaustively. Not guaranteed by the
// CRC's design, but with the fixed set of captures the outcome is fixed too.
void test_mutation_any_wrong_length_byte_is_rejected(void)
{
    std::vector<Frame> frames = decoded_frames();
    TEST_ASSERT_TRUE_MESSAGE(!frames.empty(), "No CRC-valid frames to mutate");

    for (const Frame &f : frames)
    {
        for (int len = 0; len < 256; len++)
        {
            if (len == f.bytes[0])
                continue;
            std::vector<uint8_t> m = f.bytes;
            m[0] = static_cast<uint8_t>(len);
            Reading r{};
            char msg[96];
            snprintf(msg, sizeof(msg), "%s: length byte %d was accepted", f.name.c_str(), len);
            TEST_ASSERT_FALSE_MESSAGE(crc_and_parse(m.data(), m.size(), r), msg);
        }
    }
}

// Heavier damage to the decoded bytes: overwritten runs, inserted, deleted and
// swapped bytes. Some get through by chance; none may get through often.
void test_mutation_heavy_frame_damage_rarely_passes(void)
{
    std::vector<Frame> frames = decoded_frames();
    TEST_ASSERT_TRUE_MESSAGE(!frames.empty(), "No CRC-valid frames to mutate");

    Rng rng{0x5EED0002ULL};
    uint32_t trials = 0;
    uint32_t unchanged = 0;
    uint32_t wrong = 0;

    for (const Frame &f : frames)
    {
        for (int trial = 0; trial < 4000; trial++)
        {
            std::vector<uint8_t> m = f.bytes;
            switch (rng.below(4))
            {
            case 0: // overwrite 1 to 32 random bytes
            {
                const uint32_t n = 1 + rng.below(32);
                for (uint32_t i = 0; i < n; i++)
                    m[rng.below(static_cast<uint32_t>(m.size()))] = static_cast<uint8_t>(rng.next());
                break;
            }
            case 1: // a byte slips in
                m.insert(m.begin() + rng.below(static_cast<uint32_t>(m.size())), static_cast<uint8_t>(rng.next()));
                break;
            case 2: // a byte goes missing
                m.erase(m.begin() + rng.below(static_cast<uint32_t>(m.size())));
                break;
            default: // two bytes swap places
                std::swap(m[rng.below(static_cast<uint32_t>(m.size()))], m[rng.below(static_cast<uint32_t>(m.size()))]);
                break;
            }

            Reading r{};
            if (crc_and_parse(m.data(), m.size(), r))
            {
                // Damage confined to the bytes after the frame, or a swap of
                // two equal bytes, leaves the reading as it was.
                if (same_reading(r, f.expected))
                    unchanged++;
                else
                    wrong++;
            }
            trials++;
        }
    }

    report("heavy frame damage", trials, unchanged, wrong);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(chance_bound(trials), wrong);
}

// Truncating a capture at every possible length: the CRC trailer either
// arrived or it did not, so the result is the right reading or a rejection.
void test_mutation_truncated_captures_never_give_a_wrong_reading(void)
{
    std::vector<RawFrame> frames = raw_frames();
    TEST_ASSERT_TRUE_MESSAGE(!frames.empty(), "No raw captures to mutate");

    for (const RawFrame &f : frames)
    {
        bool full_length_accepted = false;
        for (size_t len = 0; len <= f.raw.size(); len++)
        {
            std::vector<uint8_t> cut(f.raw.begin(), f.raw.begin() + static_cast<long>(len));
            PipelineResult r = run_pipeline(cut);
            if (r.accepted)
            {
                char msg[96];
                snprintf(msg, sizeof(msg), "%s cut to %u bytes gave a different reading", f.name.c_str(),
                         (unsigned)len);
                TEST_ASSERT_TRUE_MESSAGE(same_reading(r.reading, f.expected), msg);
                full_length_accepted = len == f.raw.size();
            }
        }
        TEST_ASSERT_TRUE_MESSAGE(full_length_accepted, f.name.c_str());
    }
}

// Damage at the sample level, as the CC1101 delivers it: isolated wrong
// samples, noise bursts and slips where a sample is gained or lost (clock
// drift between meter and receiver).
void test_mutation_sample_damage_never_gives_a_wrong_reading(void)
{
    std::vector<RawFrame> frames = raw_frames();
    TEST_ASSERT_TRUE_MESSAGE(!frames.empty(), "No raw captures to mutate");

    struct Kind
    {
        const char *name;
        uint32_t trials;
        uint32_t recovered;
        uint32_t wrong;
    } kinds[] = {
        {"one wrong sample", 0, 0, 0},
        {"2 to 64 wrong samples", 0, 0, 0},
        {"noise burst of 4 to 64 samples", 0, 0, 0},
        {"one sample gained or lost", 0, 0, 0},
    };

    Rng rng{0x5EED0003ULL};

    for (const RawFrame &f : frames)
    {
        const std::vector<uint8_t> clean = unpack_samples(f.raw);
        for (int trial = 0; trial < 1200; trial++)
        {
            std::vector<uint8_t> s = clean;
            const int kind = trial % 4;
            const uint32_t n = static_cast<uint32_t>(s.size());
            switch (kind)
            {
            case 0:
                s[rng.below(n)] ^= 1U;
                break;
            case 1:
            {
                const uint32_t count = 2 + rng.below(63);
                for (uint32_t i = 0; i < count; i++)
                    s[rng.below(n)] ^= 1U;
                break;
            }
            case 2:
            {
                const uint32_t len = 4 + rng.below(61);
                const uint32_t start = rng.below(n - len);
                for (uint32_t i = start; i < start + len; i++)
                    s[i] = static_cast<uint8_t>(rng.below(2));
                break;
            }
            default:
                if (rng.below(2))
                    s.insert(s.begin() + rng.below(n), static_cast<uint8_t>(rng.below(2)));
                else
                    s.erase(s.begin() + rng.below(n));
                break;
            }

            PipelineResult r = run_pipeline(pack_samples(s));
            kinds[kind].trials++;
            if (r.accepted)
            {
                if (same_reading(r.reading, f.expected))
                    kinds[kind].recovered++;
                else
                    kinds[kind].wrong++;
            }
        }
    }

    uint32_t trials = 0;
    uint32_t wrong = 0;
    for (const Kind &k : kinds)
    {
        report(k.name, k.trials, k.recovered, k.wrong);
        trials += k.trials;
        wrong += k.wrong;
    }
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(chance_bound(trials), wrong);

    // The decoder's glitch handling and run-length rounding absorb most single
    // faults. Measured at 94% (one wrong sample) and 98% (one slip) against the
    // captures; the floors stop a decoder rewrite from quietly losing that.
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32_MESSAGE(kinds[0].trials * 90 / 100, kinds[0].recovered,
                                                "decoder recovers fewer single-sample errors than before");
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32_MESSAGE(kinds[3].trials * 95 / 100, kinds[3].recovered,
                                                "decoder recovers fewer sample slips than before");
}

// Buffers that never held a meter frame: what the radio hands over when it
// triggers on noise or another transmitter. Also run with very small output
// buffers, which exercise the decoder's buffer-full exits.
void test_mutation_noise_is_never_a_reading(void)
{
    Rng rng{0x5EED0004ULL};
    const size_t lengths[] = {1, 2, 17, 100, 748, 1500};
    const int decoded_limits[] = {1, 2, 4, 30, kDecodedMax};
    uint32_t trials = 0;
    uint32_t accepted = 0;

    const uint8_t patterns[] = {0x00, 0xFF, 0x55, 0xAA, 0xF0, 0x0F, 0xCC, 0x33};
    for (size_t len : lengths)
    {
        for (uint8_t p : patterns)
        {
            for (int limit : decoded_limits)
            {
                PipelineResult r = run_pipeline(std::vector<uint8_t>(len, p), limit);
                accepted += r.accepted ? 1U : 0U;
                trials++;
            }
        }
    }

    for (size_t len : lengths)
    {
        for (int trial = 0; trial < 300; trial++)
        {
            std::vector<uint8_t> raw(len);
            if (trial % 2 == 0)
            {
                for (uint8_t &b : raw)
                    b = static_cast<uint8_t>(rng.next());
            }
            else
            {
                // Runs of 1 to 12 equal samples: closer to demodulated noise
                // than white noise, so the decoder emits plenty of bytes.
                std::vector<uint8_t> s;
                uint8_t level = static_cast<uint8_t>(rng.below(2));
                while (s.size() < len * 8)
                {
                    const uint32_t run = 1 + rng.below(12);
                    for (uint32_t i = 0; i < run && s.size() < len * 8; i++)
                        s.push_back(level);
                    level ^= 1U;
                }
                raw = pack_samples(s);
            }
            const int limit = decoded_limits[rng.below(sizeof(decoded_limits) / sizeof(decoded_limits[0]))];
            PipelineResult r = run_pipeline(raw, limit);
            accepted += r.accepted ? 1U : 0U;
            trials++;
        }
    }

    char msg[96];
    snprintf(msg, sizeof(msg), "noise buffers: %u trials, %u accepted as a reading", (unsigned)trials,
             (unsigned)accepted);
    TEST_MESSAGE(msg);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(chance_bound(trials), accepted);
}

// The parser on arbitrary bytes at every size it might be handed. Normally it
// only sees CRC-checked frames, but it must still stay inside the buffer and
// only return readings that respect its own limits.
void test_mutation_parser_output_is_always_in_range(void)
{
    Rng rng{0x5EED0005ULL};
    std::vector<Frame> frames = decoded_frames();

    for (int trial = 0; trial < 6000; trial++)
    {
        const size_t size = rng.below(kDecodedMax + 1);
        std::vector<uint8_t> buf(size);
        if (!frames.empty() && trial % 2 == 0)
        {
            // Start from a real frame so the parser's acceptance paths run too.
            const Frame &f = frames[rng.below(static_cast<uint32_t>(frames.size()))];
            for (size_t i = 0; i < size; i++)
                buf[i] = i < f.bytes.size() ? f.bytes[i] : static_cast<uint8_t>(rng.next());
            const uint32_t edits = rng.below(4);
            for (uint32_t i = 0; i < edits && size > 0; i++)
                buf[rng.below(static_cast<uint32_t>(size))] = static_cast<uint8_t>(rng.next());
        }
        else
        {
            for (uint8_t &b : buf)
                b = static_cast<uint8_t>(rng.next());
        }

        radian_primary_data d;
        if (!radian_parse_primary_data(buf.empty() ? nullptr : buf.data(), size, &d))
            continue;

        TEST_ASSERT_TRUE(size >= 30);
        TEST_ASSERT_TRUE(d.volume > 0 && d.volume <= 1000000000UL);
        if (size >= 49)
        {
            TEST_ASSERT_TRUE(d.time_start <= 23 && d.time_end <= 23);
        }
        if (d.clock_valid)
        {
            TEST_ASSERT_TRUE(d.clock_day >= 1 && d.clock_day <= 31);
            TEST_ASSERT_TRUE(d.clock_month >= 1 && d.clock_month <= 12);
            TEST_ASSERT_TRUE(d.clock_hour <= 23 && d.clock_minute <= 59 && d.clock_second <= 59);
        }
        const size_t type_len = strnlen(d.meter_type, sizeof(d.meter_type));
        TEST_ASSERT_TRUE(type_len < sizeof(d.meter_type));
        for (size_t i = 0; i < type_len; i++)
        {
            TEST_ASSERT_TRUE(d.meter_type[i] >= 0x20 && d.meter_type[i] <= 0x7E);
        }
        TEST_ASSERT_EQUAL(size >= 118, d.history_available);
    }
}
