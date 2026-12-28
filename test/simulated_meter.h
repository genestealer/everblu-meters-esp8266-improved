/**
 * @file simulated_meter.h
 * @brief A meter that behaves like one measured on air, for scan tests
 *
 * FakeRadio's frequency-selective mode answers inside a fixed window with a
 * FREQEST proportional to the tuning error. That is a convenient shape for
 * unit tests but not a measured one. Real scans (test/fixtures/scan_curves/)
 * show much wider bands, intermittent misses inside the band, a FREQEST that
 * may carry no information at all and meters that stop answering after the
 * request frequency jumps too far from where they last answered.
 *
 * SimulatedMeter takes those properties from a recorded scan curve:
 *
 * | Property              | Taken from the curve                                   |
 * | --------------------- | ------------------------------------------------------ |
 * | Band                  | lowest to highest frequency where a frame arrived      |
 * | Missed requests       | in-band silences the silence keys do not explain       |
 * | Decode rate           | answered / (answered + heard but not decoded)          |
 * | RSSI and FREQEST      | the nearest answered step                              |
 * | Silence after jumps   | the optional silent_below/above_last_khz header keys   |
 *
 * "Heard but not decoded" is a step where the meter transmitted and the frame
 * was lost. Curves from the capture sweep build record that outcome directly
 * (answered = 2, header "# outcomes: recorded"). Older curves only have RSSI,
 * so there it is an unanswered in-band step whose RSSI is nearer the answered
 * steps than the noise floor.
 *
 * Misses are drawn from a seeded PRNG, so a scenario is repeatable and a run
 * over several seeds covers several patterns of misses.
 */

#ifndef TEST_SIMULATED_METER_H
#define TEST_SIMULATED_METER_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "native_fakes.h"

struct ScanCurvePoint
{
    float frequency;
    bool answered; // a frame decoded
    bool lost;     // a frame arrived but failed the CRC or the parser (answered = 2)
    int rssi;
    int freqest;
};

struct ScanCurve
{
    std::string name;
    std::vector<ScanCurvePoint> points;
    float silentBelowLastKHz = 0.0f; // 0: no limit
    float silentAboveLastKHz = 0.0f;
    float lastAnsweredBeforeMHz = NAN; // where the meter answered just before the first step, if known
    bool outcomesRecorded = false; // "# outcomes: recorded": lost frames are marked, RSSI is not needed
};

namespace scan_curves
{
    inline std::string trim(const std::string &s)
    {
        const size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos)
            return "";
        const size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    /// Parse one curve. Returns false (and leaves a reason in @p error) on any
    /// malformed line, so a bad capture fails loudly instead of being skipped.
    inline bool load(const std::filesystem::path &path, ScanCurve &out, std::string &error)
    {
        std::ifstream in(path);
        if (!in.good())
        {
            error = "cannot open " + path.string();
            return false;
        }
        out = ScanCurve{};
        out.name = path.stem().string();

        std::string line;
        bool sawColumns = false;
        int lineNo = 0;
        while (std::getline(in, line))
        {
            lineNo++;
            line = trim(line);
            if (line.empty())
                continue;
            if (line[0] == '#')
            {
                const std::string body = trim(line.substr(1));
                const size_t colon = body.find(':');
                if (colon == std::string::npos)
                    continue;
                const std::string key = trim(body.substr(0, colon));
                const std::string value = trim(body.substr(colon + 1));
                if (key == "silent_below_last_khz")
                    out.silentBelowLastKHz = std::strtof(value.c_str(), nullptr);
                else if (key == "silent_above_last_khz")
                    out.silentAboveLastKHz = std::strtof(value.c_str(), nullptr);
                else if (key == "outcomes")
                    out.outcomesRecorded = value == "recorded";
                else if (key == "last_answered_before_mhz")
                    out.lastAnsweredBeforeMHz = std::strtof(value.c_str(), nullptr);
                continue;
            }
            if (!sawColumns)
            {
                if (line != "seq,time_s,frequency_mhz,answered,rssi_dbm,freqest")
                {
                    error = path.string() + ": unexpected column header";
                    return false;
                }
                sawColumns = true;
                continue;
            }

            std::vector<std::string> cells;
            std::stringstream ss(line);
            std::string cell;
            while (std::getline(ss, cell, ','))
                cells.push_back(trim(cell));
            if (cells.size() != 6 || (cells[3] != "0" && cells[3] != "1" && cells[3] != "2"))
            {
                error = path.string() + ": malformed row at line " + std::to_string(lineNo);
                return false;
            }
            out.points.push_back(ScanCurvePoint{std::strtof(cells[2].c_str(), nullptr), cells[3] == "1",
                                                cells[3] == "2", std::atoi(cells[4].c_str()),
                                                std::atoi(cells[5].c_str())});
        }

        if (!sawColumns || out.points.empty())
        {
            error = path.string() + ": no rows";
            return false;
        }
        return true;
    }

    inline std::filesystem::path directory()
    {
        const char *candidates[] = {"test/fixtures/scan_curves", "../test/fixtures/scan_curves",
                                    "../../test/fixtures/scan_curves", "../../../test/fixtures/scan_curves"};
        for (const char *c : candidates)
        {
            std::error_code ec;
            if (std::filesystem::is_directory(c, ec))
                return c;
        }
        return {};
    }

    /// Every *.csv in test/fixtures/scan_curves/, sorted by name.
    inline std::vector<std::filesystem::path> list()
    {
        std::vector<std::filesystem::path> paths;
        const std::filesystem::path dir = directory();
        if (dir.empty())
            return paths;
        for (const auto &entry : std::filesystem::directory_iterator(dir))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".csv")
                paths.push_back(entry.path());
        }
        std::sort(paths.begin(), paths.end());
        return paths;
    }
} // namespace scan_curves

class SimulatedMeter
{
public:
    SimulatedMeter(const ScanCurve &curve, uint64_t seed) : m_curve(curve), m_rng(seed)
    {
        std::vector<int> noise;
        std::vector<int> answeredRssi;
        m_bandLow = 1e9f;
        m_bandHigh = -1e9f;
        for (const ScanCurvePoint &p : curve.points)
        {
            // A recorded lost frame proves the meter transmitted there too.
            if (p.answered || p.lost)
            {
                m_bandLow = std::min(m_bandLow, p.frequency);
                m_bandHigh = std::max(m_bandHigh, p.frequency);
            }
            if (p.answered)
                answeredRssi.push_back(p.rssi);
        }
        for (const ScanCurvePoint &p : curve.points)
        {
            if (!p.answered && !inBand(p.frequency))
                noise.push_back(p.rssi);
        }
        m_noiseRssi = noise.empty() ? -90 : median(noise);
        const int heardRssi = answeredRssi.empty() ? m_noiseRssi : median(answeredRssi);
        m_heardThreshold = (heardRssi + m_noiseRssi) / 2;

        // Replay the capture in order: a silent in-band step that the silence
        // keys do not explain is a request the meter simply missed.
        int answered = 0;
        int heardNotDecoded = 0;
        int missed = 0;
        float last = curve.lastAnsweredBeforeMHz;
        for (const ScanCurvePoint &p : curve.points)
        {
            if (!inBand(p.frequency))
                continue;
            if (p.answered)
                answered++;
            else if (transmittedIn(p))
                heardNotDecoded++;
            else if (wouldTransmitAfter(p.frequency, last))
                missed++;
            if (p.answered)
                last = p.frequency;
        }
        const int transmitted = answered + heardNotDecoded;
        m_decodeRate = answered ? (double)answered / (double)transmitted : 0.0;
        m_transmitRate = transmitted ? (double)transmitted / (double)(transmitted + missed) : 0.0;
    }

    bool hasBand() const { return m_bandHigh >= m_bandLow; }
    float bandLow() const { return m_bandLow + m_shift; }
    float bandHigh() const { return m_bandHigh + m_shift; }
    float bandCentre() const { return (bandLow() + bandHigh()) / 2.0f; }
    double decodeRate() const { return m_decodeRate; }
    double transmitRate() const { return m_transmitRate; }
    int requests() const { return m_requests; }

    /// True when a recorded step shows the meter transmitted: a frame arrived,
    /// or (for curves without recorded outcomes) its RSSI is nearer the
    /// answered steps than the noise floor.
    bool transmittedIn(const ScanCurvePoint &p) const
    {
        if (p.answered || p.lost)
            return true;
        return !m_curve.outcomesRecorded && p.rssi >= m_heardThreshold;
    }

    /// Set where the meter last answered, for replaying a capture step by step.
    void setLastAnswered(float frequency) { m_lastAnswered = frequency; }

    /// Move the whole band, as day-to-day crystal drift does. The meter's
    /// memory of where it last answered moves with it.
    void drift(float mhz)
    {
        m_shift += mhz;
        if (!std::isnan(m_lastAnswered))
            m_lastAnswered += mhz;
    }

    /// True when a request at @p frequency would draw a transmission, before
    /// the chance of losing the frame is applied.
    bool wouldTransmit(float frequency) const { return wouldTransmitAfter(frequency, m_lastAnswered); }

    /// As wouldTransmit(), for a meter that last answered at @p lastAnswered.
    bool wouldTransmitAfter(float frequency, float lastAnswered) const
    {
        if (frequency < bandLow() || frequency > bandHigh())
            return false;
        if (!std::isnan(lastAnswered))
        {
            const float belowKHz = (lastAnswered - frequency) * 1000.0f;
            if (m_curve.silentBelowLastKHz > 0.0f && belowKHz > m_curve.silentBelowLastKHz)
                return false;
            if (m_curve.silentAboveLastKHz > 0.0f && -belowKHz > m_curve.silentAboveLastKHz)
                return false;
        }
        return true;
    }

    tmeter_data read(float frequency)
    {
        m_requests++;
        if (!wouldTransmit(frequency))
        {
            tmeter_data silent = FakeRadio::failure(ReadFailure::NoReply);
            silent.rssi_dbm = m_noiseRssi;
            return silent;
        }

        if (uniform() >= m_transmitRate)
        {
            tmeter_data missed = FakeRadio::failure(ReadFailure::NoReply);
            missed.rssi_dbm = m_noiseRssi;
            return missed;
        }

        const ScanCurvePoint &near = nearestAnswered(frequency - m_shift);
        if (uniform() >= m_decodeRate)
        {
            tmeter_data lost = FakeRadio::failure(ReadFailure::CrcFailed);
            lost.rssi_dbm = near.rssi;
            return lost;
        }

        m_lastAnswered = frequency;
        tmeter_data data = FakeRadio::success(12345, (int8_t)near.freqest);
        data.rssi_dbm = near.rssi;
        return data;
    }

private:
    static int median(std::vector<int> v)
    {
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    }

    bool inBand(float curveFrequency) const
    {
        return curveFrequency >= m_bandLow && curveFrequency <= m_bandHigh;
    }

    const ScanCurvePoint &nearestAnswered(float curveFrequency) const
    {
        const ScanCurvePoint *best = nullptr;
        for (const ScanCurvePoint &p : m_curve.points)
        {
            if (p.answered && (!best || std::fabs(p.frequency - curveFrequency) <
                                            std::fabs(best->frequency - curveFrequency)))
                best = &p;
        }
        return *best;
    }

    double uniform()
    {
        // SplitMix64, so the sequence is the same on every platform.
        uint64_t z = (m_rng += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        z ^= z >> 31;
        return (double)(z >> 11) / 9007199254740992.0;
    }

    ScanCurve m_curve;
    uint64_t m_rng;
    float m_bandLow;
    float m_bandHigh;
    float m_shift = 0.0f;
    float m_lastAnswered = NAN;
    int m_noiseRssi;
    int m_heardThreshold;
    double m_decodeRate;
    double m_transmitRate;
    int m_requests = 0;
};

#endif
