/**
 * @file test_simulated_meter.cpp
 * @brief Frequency scans against meters modelled on recorded scans
 *
 * Every curve in test/fixtures/scan_curves/ becomes a SimulatedMeter (see
 * test/simulated_meter.h), and the real FrequencyManager scans run against it
 * over several PRNG seeds, so each run sees a different pattern of lost
 * frames. Adding a capture to that folder adds it to every scenario here.
 */

#include <unity.h>

#include <cmath>
#include <cstdio>

#include "native_fakes.h"
#include "services/frequency_manager.h"
#include "simulated_meter.h"

namespace
{
    constexpr float BASE = 433.82f;
    constexpr float WIDE_ACQUISITION_MHZ = 0.200f; // FrequencyManager's wide sweep, either side of base
    constexpr int SEEDS = 20;

    // Each request wakes the meter and costs it battery. A deep scan is
    // 42 wide steps plus refinement and verification, so this leaves room
    // for the finer fallback pass without accepting a runaway sweep. A
    // recovery scan first sweeps 33 local steps, and a meter found only by
    // the finer pass near the edge of the range then needs about 270 in all
    // (#233).
    constexpr int MAX_DEEP_SCAN_REQUESTS = 250;
    constexpr int MAX_RECOVERY_SCAN_REQUESTS = 300;

    SimulatedMeter *g_meter = nullptr;

    tmeter_data readSimulatedMeter() { return g_meter->read(fakeRadio().lastInitFrequency()); }

    std::vector<ScanCurve> loadCurves()
    {
        std::vector<ScanCurve> curves;
        for (const auto &path : scan_curves::list())
        {
            ScanCurve curve;
            std::string error;
            TEST_ASSERT_TRUE_MESSAGE(scan_curves::load(path, curve, error), error.c_str());
            curves.push_back(curve);
        }
        TEST_ASSERT_FALSE_MESSAGE(curves.empty(), "No scan curves in test/fixtures/scan_curves");
        return curves;
    }

    void startWith(SimulatedMeter &meter, float storedOffset)
    {
        resetAllFakes();
        if (storedOffset != 0.0f)
            StorageAbstraction::saveFloat("freq_offset", storedOffset, 0xABCD);
        g_meter = &meter;
        FrequencyManager::setRadioInitCallback(cc1101_init);
        FrequencyManager::setMeterReadCallback(readSimulatedMeter);
        FrequencyManager::begin(BASE);
    }

    void runToEnd()
    {
        int guard = 0;
        while (FrequencyManager::isScanInProgress() && guard++ < 5000)
            FrequencyManager::loopScan();
    }

    void assertLockedOn(const SimulatedMeter &meter, int maxRequests, const char *what)
    {
        TEST_ASSERT_TRUE_MESSAGE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found, what);
        const float tuned = FrequencyManager::getTunedFrequency();
        TEST_ASSERT_TRUE_MESSAGE(tuned >= meter.bandLow() && tuned <= meter.bandHigh(), what);
        // The meter must still answer where the scan left the radio, or the
        // first scheduled read after the scan misses.
        TEST_ASSERT_TRUE_MESSAGE(meter.wouldTransmit(tuned), what);
        TEST_ASSERT_LESS_OR_EQUAL_INT_MESSAGE(maxRequests, meter.requests(), what);
    }
} // namespace

// The model must reproduce what the capture shows, or the scenarios below
// would be testing an invented meter after all.
void test_simulated_meter_matches_its_capture(void)
{
    for (const ScanCurve &curve : loadCurves())
    {
        SimulatedMeter meter(curve, 1);
        TEST_ASSERT_TRUE_MESSAGE(meter.hasBand(), curve.name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(meter.decodeRate() > 0.0 && meter.decodeRate() <= 1.0, curve.name.c_str());

        // Replay the capture in order. Wherever the meter transmitted, the
        // model must transmit too. A silent in-band step the band and silence
        // keys cannot explain is a request the meter missed; a few happen on
        // air, but a model that has to call many of them chance is wrong.
        int inBand = 0;
        int unexplained = 0;
        meter.setLastAnswered(curve.lastAnsweredBeforeMHz);
        for (size_t i = 0; i < curve.points.size(); i++)
        {
            const ScanCurvePoint &p = curve.points[i];
            const bool transmitted = meter.transmittedIn(p);
            const bool expected = meter.wouldTransmit(p.frequency);
            if (p.frequency >= meter.bandLow() && p.frequency <= meter.bandHigh())
                inBand++;
            char msg[128];
            snprintf(msg, sizeof(msg), "%s: step %u at %.6f MHz transmitted in the capture but not in the model",
                     curve.name.c_str(), (unsigned)(i + 1), p.frequency);
            if (transmitted)
                TEST_ASSERT_TRUE_MESSAGE(expected, msg);
            else if (expected)
                unexplained++;
            if (p.answered)
                meter.setLastAnswered(p.frequency);
        }
        char msg[128];
        snprintf(msg, sizeof(msg), "%s: %d of %d in-band steps silent with no rule to explain them",
                 curve.name.c_str(), unexplained, inBand);
        TEST_MESSAGE(msg);
        TEST_ASSERT_LESS_OR_EQUAL_INT_MESSAGE(inBand / 10, unexplained, msg);
    }
}

void test_simulated_meter_deep_scan_finds_every_captured_meter(void)
{
    for (const ScanCurve &curve : loadCurves())
    {
        int most = 0;
        for (int seed = 1; seed <= SEEDS; seed++)
        {
            SimulatedMeter meter(curve, (uint64_t)seed);
            startWith(meter, 0.0f);
            // A real meter remembers where it last answered, which is what its
            // silence rules work from: yesterday's read, in the band centre.
            meter.setLastAnswered(meter.bandCentre());

            FrequencyManager::beginDeepFrequencyScan();
            runToEnd();

            char what[96];
            snprintf(what, sizeof(what), "%s, seed %d", curve.name.c_str(), seed);
            assertLockedOn(meter, MAX_DEEP_SCAN_REQUESTS, what);
            most = std::max(most, meter.requests());
        }
        char msg[128];
        snprintf(msg, sizeof(msg), "%s: deep scan locked on for all %d seeds, at most %d meter wake-ups",
                 curve.name.c_str(), SEEDS, most);
        TEST_MESSAGE(msg);
    }
}

// #233: rommess's meter last answered at 433.981049 MHz (+161 kHz) and then its
// calibration was lost. His meter ignores a request more than about 8 kHz below where
// it last answered, so a sweep that stops at base + 150 kHz never wakes it. Any offset
// that can be stored must be reachable again from the base, by either scan.
void test_simulated_meter_scans_reach_every_offset_that_can_be_stored(void)
{
    const float lastAnswered[] = {BASE + 0.161049f, BASE + 0.190f, BASE - 0.190f};

    for (const ScanCurve &curve : loadCurves())
    {
        int most = 0;
        for (float where : lastAnswered)
        {
            for (int recovery = 0; recovery <= 1; recovery++)
            {
                for (int seed = 1; seed <= SEEDS; seed++)
                {
                    SimulatedMeter meter(curve, (uint64_t)seed);
                    meter.drift(where - meter.bandCentre());
                    meter.setLastAnswered(where);
                    startWith(meter, 0.0f);

                    if (recovery)
                        FrequencyManager::beginRecoveryScan();
                    else
                        FrequencyManager::beginDeepFrequencyScan();
                    runToEnd();

                    char what[112];
                    snprintf(what, sizeof(what), "%s, %s scan, meter at %+.0f kHz, seed %d", curve.name.c_str(),
                             recovery ? "recovery" : "deep", (where - BASE) * 1000.0f, seed);
                    assertLockedOn(meter, recovery ? MAX_RECOVERY_SCAN_REQUESTS : MAX_DEEP_SCAN_REQUESTS, what);
                    most = std::max(most, meter.requests());
                }
            }
        }
        char msg[128];
        snprintf(msg, sizeof(msg), "%s: found at every storable offset, at most %d meter wake-ups",
                 curve.name.c_str(), most);
        TEST_MESSAGE(msg);
    }
}

// Between one day's read and the next the band moves. Field reports put that
// at 50 to 100 kHz (Robert's meter 59 kHz, nick-pike's about 95 kHz); the
// smaller steps stay inside the local sweep, the larger force the wide one.
// The last drift takes every captured band beyond the storable range.
void test_simulated_meter_recovery_scan_follows_the_band_between_days(void)
{
    const float drifts[] = {0.004f, -0.004f, 0.015f, -0.015f, 0.059f, -0.059f, 0.095f, -0.095f, 0.200f};
    int unreachable = 0;

    for (const ScanCurve &curve : loadCurves())
    {
        int most = 0;
        for (float drift : drifts)
        {
            for (int seed = 1; seed <= SEEDS; seed++)
            {
                SimulatedMeter meter(curve, (uint64_t)seed);

                // Yesterday the scan left the radio in the middle of the band
                // and the meter last answered there.
                const float yesterday = meter.bandCentre();
                startWith(meter, yesterday - BASE);
                for (int i = 0; i < 10 && meter.read(yesterday).failure != ReadFailure::None; i++)
                {
                }
                meter.drift(drift);

                const int before = meter.requests();
                FrequencyManager::beginRecoveryScan();
                runToEnd();

                char what[96];
                snprintf(what, sizeof(what), "%s, drift %+.0f kHz, seed %d", curve.name.c_str(), drift * 1000.0f,
                         seed);

                // The recovery scan sweeps 20 kHz either side of yesterday's
                // tuning, then base +/- 200 kHz, the whole range a calibration
                // can be stored in. A band that has drifted beyond that cannot
                // be found; the scan must then say so and leave the radio on
                // yesterday's tuning.
                const bool inWide =
                    meter.bandHigh() >= BASE - WIDE_ACQUISITION_MHZ && meter.bandLow() <= BASE + WIDE_ACQUISITION_MHZ;
                if (!inWide)
                {
                    TEST_ASSERT_TRUE_MESSAGE(
                        FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound, what);
                    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.0005f, yesterday, FrequencyManager::getTunedFrequency(), what);
                    unreachable++;
                    continue;
                }
                assertLockedOn(meter, before + MAX_RECOVERY_SCAN_REQUESTS, what);
                most = std::max(most, meter.requests() - before);
            }
        }
        char msg[128];
        snprintf(msg, sizeof(msg), "%s: recovery scans used at most %d meter wake-ups", curve.name.c_str(), most);
        TEST_MESSAGE(msg);
    }
    TEST_ASSERT_GREATER_THAN_MESSAGE(0, unreachable, "No drift left the storable range, so the not-found case went untested");
}

// When a curve records each read's outcome, that record decides whether the
// meter transmitted; RSSI is only a guess for curves that lack it.
void test_simulated_meter_trusts_recorded_outcomes_over_rssi(void)
{
    ScanCurve curve;
    curve.name = "synthetic";
    curve.points = {
        {433.800f, true, false, -60, 0},  // decoded
        {433.805f, false, false, -60, 0}, // silent, but loud
        {433.810f, true, false, -60, 0},  // decoded
        {433.900f, false, false, -100, 0}, // noise floor, out of band
    };

    curve.outcomesRecorded = false;
    SimulatedMeter guessed(curve, 1);
    TEST_ASSERT_TRUE(guessed.transmittedIn(curve.points[1]));

    curve.outcomesRecorded = true;
    SimulatedMeter recorded(curve, 1);
    TEST_ASSERT_FALSE(recorded.transmittedIn(curve.points[1]));
    // The silent step is then a missed request, not a lost frame.
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, (float)recorded.decodeRate());
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.0f / 3.0f, (float)recorded.transmitRate());
}
