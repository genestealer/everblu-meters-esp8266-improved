#include <unity.h>
#include <cmath>
#include <cstring>
#include <set>
#include "native_fakes.h"
#include "services/frequency_manager.h"

namespace
{
    constexpr float BASE = 433.82f;
    constexpr float STEP = 26.0f / 65536.0f;
    constexpr const char *REFINE_PHASE = "Refining around first response";
    const char *targetPhase = nullptr;
    int phaseAction = 0;
    bool targetVisited = false;
    bool refining = false;
    size_t refineStart = 0;
    size_t verifyStart = 0;
    int acquisitionResumes = 0;
    bool verifyingLast = false;
    bool inRefinement = false;
    int lastVerificationReads = 0;
    int carrierReads = 0;
    void scanProgress(const char *, const char *message)
    {
        refining |= strcmp(message, REFINE_PHASE) == 0;
        if (strcmp(message, REFINE_PHASE) == 0) refineStart = fakeRadio().calls.size();
        if (strcmp(message, REFINE_PHASE) == 0) inRefinement = true;
        if (strcmp(message, "Verifying candidate") == 0) verifyStart = fakeRadio().calls.size();
        if (strcmp(message, "Resuming acquisition") == 0) acquisitionResumes++;
        if (strcmp(message, "Verifying last refinement answer") == 0) verifyingLast = true;
        if (strcmp(message, "Resuming acquisition") == 0) verifyingLast = false;
        if (strcmp(message, "Resuming acquisition") == 0) inRefinement = false;
        if (strcmp(message, "Verifying stored calibration") == 0) verifyingLast = false;
        if (targetPhase == nullptr || strcmp(message, targetPhase) != 0) return;
        targetVisited = true;
        if (phaseAction == 1) FrequencyManager::requestScanCancel();
        if (phaseAction == 2) fakeRadio().initSucceeds = false;
        if (phaseAction == 3) fakeRadio().carrierFrequency = 0;
    }
    tmeter_data readScanMeter() { return get_meter_data_for_meter(21, 1234567); }
    tmeter_data readOnlyDuringAcquisition()
    {
        readScanMeter();
        return inRefinement ? FakeRadio::failure(ReadFailure::NoReply) : FakeRadio::success();
    }

    tmeter_data readWithRankedSamples()
    {
        tmeter_data data = readScanMeter();
        if (refining)
        {
            const float seed = fakeRadio().calls[refineStart - 1].frequency;
            const int index = (int)lroundf((fakeRadio().lastInitFrequency() - seed) / (6 * STEP)) + 4;
            data.freqest = (index == 1 || index == 4 || index == 7) ? 0 : 10;
        }
        return data;
    }

    bool asymmetricAcquired = false;
    bool missLastRepeat = false;
    bool lastRepeatMissed = false;
    bool failLastVerification = false;
    bool missFirstLastVerification = false;
    float asymmetricLast = NAN;
    std::set<int> asymmetricSeen;
    tmeter_data readWithAsymmetricDropouts()
    {
        tmeter_data data = readScanMeter();
        const float frequency = fakeRadio().lastInitFrequency();
        if (verifyingLast)
        {
            lastVerificationReads++;
            if (failLastVerification || (missFirstLastVerification && lastVerificationReads == 1))
                return FakeRadio::failure(ReadFailure::NoReply);
        }
        if (!refining)
        {
            if (asymmetricAcquired || fabsf(frequency - BASE) > 0.005f)
                return FakeRadio::failure(ReadFailure::NoReply);
            asymmetricAcquired = true;
            asymmetricLast = frequency;
            return data;
        }
        if (frequency < asymmetricLast - 0.008f)
            return FakeRadio::failure(ReadFailure::NoReply);
        const float seed = fakeRadio().calls[refineStart - 1].frequency;
        if (missLastRepeat && !lastRepeatMissed && fakeRadio().calls.size() > refineStart + 9 &&
            fabsf(frequency - (seed + 4 * 6 * STEP)) < STEP * 0.1f)
        {
            lastRepeatMissed = true;
            return FakeRadio::failure(ReadFailure::NoReply);
        }
        if (frequency < seed)
        {
            const int word = (int)lroundf(frequency / STEP);
            if (!asymmetricSeen.insert(word).second)
                return FakeRadio::failure(ReadFailure::NoReply);
            data.freqest = 0;
        }
        else
            data.freqest = 10;
        asymmetricLast = frequency;
        return data;
    }

    // Answer only once in two at the exact carrier, and both times everywhere else, so
    // the frequency with the lowest |FREQEST| is not the one that decodes reliably.
    tmeter_data readWithDropouts()
    {
        if (refining && fabsf(fakeRadio().lastInitFrequency() - fakeRadio().carrierFrequency) < 0.0015f &&
            ++carrierReads % 2 == 1)
            return FakeRadio::failure(ReadFailure::NoReply);
        return readScanMeter();
    }

    // Model a meter that stops answering for a stretch of the refinement and comes back.
    int refineReads = 0;
    int quietUntil = 0;
    bool quietSpellUsed = false;
    void quietSpellScanProgress(const char *, const char *message)
    {
        if (quietSpellUsed || strcmp(message, REFINE_PHASE) != 0) return;
        quietSpellUsed = true;
        quietUntil = refineReads + 6; // three frequencies at two reads each
    }
    tmeter_data readWithQuietSpell()
    {
        if (++refineReads <= quietUntil) return FakeRadio::failure(ReadFailure::NoReply);
        return readScanMeter();
    }

    // Answer once at the very first frequency tried, wherever that is, and thereafter
    // only where the carrier really is.
    tmeter_data readOneOffThenCarrier()
    {
        tmeter_data data = readScanMeter();
        if (fakeRadio().calls.size() == 1) return FakeRadio::success();
        return data;
    }

    // Answer the first read at every frequency and never on a repeat, so no frequency
    // can ever be confirmed and every acquisition step looks like a response.
    std::set<int> frequenciesTried;
    tmeter_data readNeverTwice()
    {
        readScanMeter();
        const int word = (int)lroundf(fakeRadio().lastInitFrequency() / STEP);
        if (frequenciesTried.insert(word).second) return FakeRadio::success();
        return FakeRadio::failure(ReadFailure::NoReply);
    }

    void startManager()
    {
        FrequencyManager::setRadioInitCallback(cc1101_init);
        FrequencyManager::setMeterReadCallback(readScanMeter);
        FrequencyManager::begin(BASE);
        targetPhase = nullptr;
        targetVisited = refining = false;
        refineStart = verifyStart = 0;
        acquisitionResumes = 0;
        verifyingLast = false;
        inRefinement = false;
        lastVerificationReads = 0;
        carrierReads = 0;
        refineReads = quietUntil = 0;
        quietSpellUsed = false;
        frequenciesTried.clear();
        asymmetricAcquired = false;
        missLastRepeat = lastRepeatMissed = false;
        failLastVerification = false;
        missFirstLastVerification = false;
        asymmetricLast = NAN;
        asymmetricSeen.clear();
    }
}

void test_staged_scan_recovers_when_early_best_samples_go_silent_after_a_jump()
{
    startManager();
    fakeRadio().carrierFrequency = BASE;
    fakeRadio().carrierWidthMHz = 0.100f;
    FrequencyManager::setMeterReadCallback(readWithAsymmetricDropouts);
    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_TRUE(FrequencyManager::getTunedFrequency() >= fakeRadio().calls[refineStart - 1].frequency);
}

void test_staged_scan_verifies_last_answer_when_its_repeat_misses()
{
    for (bool stored : {false, true})
    {
        resetAllFakes();
        startManager();
        if (stored) FrequencyManager::saveFrequencyOffset(-0.020f);
        fakeRadio().carrierFrequency = BASE;
        fakeRadio().carrierWidthMHz = 0.100f;
        missLastRepeat = true;
        missFirstLastVerification = true;
        FrequencyManager::setMeterReadCallback(readWithAsymmetricDropouts);
        FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);

        TEST_ASSERT_TRUE(lastRepeatMissed);
        TEST_ASSERT_EQUAL(0, acquisitionResumes);
        TEST_ASSERT_EQUAL(3, lastVerificationReads);
        TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
        const float last = fakeRadio().calls[refineStart - 1].frequency + 4 * 6 * STEP;
        TEST_ASSERT_FLOAT_WITHIN(STEP * 0.1f, last, FrequencyManager::getTunedFrequency());
        TEST_ASSERT_EQUAL(fakeRadio().calls.size(), FrequencyManager::scanWakeUps());
    }
}

void test_staged_scan_resumes_if_last_answer_verification_fails()
{
    startManager();
    fakeRadio().carrierFrequency = BASE;
    fakeRadio().carrierWidthMHz = 0.100f;
    missLastRepeat = true;
    failLastVerification = true;
    FrequencyManager::setMeterReadCallback(readWithAsymmetricDropouts);
    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);

    TEST_ASSERT_TRUE(lastRepeatMissed);
    TEST_ASSERT_EQUAL(3, lastVerificationReads);
    TEST_ASSERT_GREATER_THAN(0, acquisitionResumes);
    TEST_ASSERT_EQUAL(fakeRadio().calls.size(), FrequencyManager::scanWakeUps());
}

void test_staged_scan_stops_after_three_empty_refinements()
{
    startManager();
    FrequencyManager::setMeterReadCallback(readOnlyDuringAcquisition);
    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);

    TEST_ASSERT_EQUAL(2, acquisitionResumes);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound);
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);
    TEST_ASSERT_EQUAL(fakeRadio().calls.size(), FrequencyManager::scanWakeUps());
}

void test_staged_scan_stops_or_reports_fault_in_repeat_and_last_verification()
{
    const char *phases[] = {"Repeating refinement candidates", "Verifying last refinement answer"};
    for (const char *phase : phases)
    {
        for (int action : {1, 2})
        {
            resetAllFakes();
            startManager();
            fakeRadio().carrierFrequency = BASE;
            fakeRadio().carrierWidthMHz = 0.100f;
            missLastRepeat = true;
            targetPhase = phase;
            phaseAction = action;
            FrequencyManager::setMeterReadCallback(readWithAsymmetricDropouts);
            FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);
            TEST_ASSERT_TRUE_MESSAGE(targetVisited, phase);
            TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Aborted);
            TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);
        }
    }
}

void test_staged_scan_repeats_the_best_samples_and_last_answer()
{
    startManager();
    fakeRadio().carrierFrequency = BASE + 0.020f;
    fakeRadio().carrierWidthMHz = 0.090f;
    FrequencyManager::setMeterReadCallback(readWithRankedSamples);
    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_GREATER_THAN(0, refineStart);
    TEST_ASSERT_EQUAL(12, verifyStart - refineStart);
    const float seed = fakeRadio().calls[refineStart - 1].frequency;
    for (int i = 0; i < 9; i++)
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, seed + (i - 4) * 6 * STEP, fakeRadio().calls[refineStart + i].frequency);
    const int best[] = {4, 7, 8};
    for (int i = 0; i < 3; i++)
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, fakeRadio().calls[refineStart + best[i]].frequency,
                                 fakeRadio().calls[refineStart + 9 + i].frequency);
}

void test_staged_scan_limits_refinement_and_counts_all_wakeups()
{
    for (bool stored : {false, true})
    {
        resetAllFakes();
        startManager();
        fakeRadio().carrierFrequency = BASE + 0.020f;
        fakeRadio().carrierWidthMHz = 0.090f;
        if (stored) FrequencyManager::saveFrequencyOffset(0.010f);

        FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);

        TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
        TEST_ASSERT_GREATER_THAN(0, refineStart);
        TEST_ASSERT_GREATER_THAN(refineStart, verifyStart);
        TEST_ASSERT_EQUAL(12, verifyStart - refineStart);
        TEST_ASSERT_EQUAL(stored ? 6 : 3, fakeRadio().calls.size() - verifyStart);
        TEST_ASSERT_EQUAL(fakeRadio().calls.size(), FrequencyManager::scanWakeUps());
        char report[128];
        FrequencyManager::describeLastScan(report, sizeof(report));
        char expected[32];
        snprintf(expected, sizeof(expected), "%u wake-ups sent", (unsigned)fakeRadio().calls.size());
        TEST_ASSERT_NOT_NULL(strstr(report, expected));
    }
}

void test_staged_scan_repeats_a_single_decoded_sample()
{
    startManager();
    const int32_t start = (int32_t)ceilf((BASE - FrequencyManager::WIDE_SCAN_RANGE_MHZ) / STEP);
    fakeRadio().carrierFrequency = (start + 50) * STEP;
    fakeRadio().carrierWidthMHz = STEP * 0.4f;
    FrequencyManager::performDeepFrequencyScan(FrequencyManager::WIDE_SCAN_RANGE_MHZ,
                                               FrequencyManager::WIDE_SCAN_STEP_MHZ, scanProgress);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_EQUAL(10, verifyStart - refineStart);
    TEST_ASSERT_FLOAT_WITHIN(STEP * 0.1f, fakeRadio().carrierFrequency, fakeRadio().calls[verifyStart - 1].frequency);
}

void test_staged_scan_falls_back_and_finds_a_narrow_carrier()
{
    startManager();
    const int32_t start = (int32_t)ceilf((BASE - FrequencyManager::WIDE_SCAN_RANGE_MHZ) / STEP);
    fakeRadio().carrierFrequency = (start + 12) * STEP;
    fakeRadio().carrierWidthMHz = STEP * 0.4f;
    FrequencyManager::performDeepFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(STEP, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency());
    int starts = 0;
    for (const auto &call : fakeRadio().calls)
        if (fabsf(call.frequency - start * STEP) < STEP * 0.1f) starts++;
    TEST_ASSERT_GREATER_OR_EQUAL(2, starts);
    FrequencyManager::begin(BASE);
    TEST_ASSERT_FLOAT_WITHIN(STEP, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency());
}

// The sweep edges are whole frequency words. For some bases float rounding put the
// edge word a few Hz outside the storable range, so a meter found there was saved and
// then rejected on the next boot (#233 review). 433.883 MHz does this at the bottom
// edge and 433.819 MHz at the top.
void test_staged_scan_offset_found_at_the_edge_of_the_range_survives_a_reboot()
{
    const float bases[] = {433.883f, 433.819f};
    const float edges[] = {-1.0f, 1.0f};
    for (float base : bases)
    {
        for (float side : edges)
        {
            resetAllFakes();
            FrequencyManager::setRadioInitCallback(cc1101_init);
            FrequencyManager::setMeterReadCallback(readScanMeter);
            FrequencyManager::begin(base);
            // Narrow enough that only the edge word itself answers.
            fakeRadio().carrierFrequency = base + side * FrequencyManager::WIDE_SCAN_RANGE_MHZ;
            fakeRadio().carrierWidthMHz = 0.0006f;
            FrequencyManager::performDeepFrequencyScan();
            TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
            const float saved = FrequencyManager::getOffset();
            TEST_ASSERT_TRUE(fabsf(saved) > FrequencyManager::WIDE_SCAN_RANGE_MHZ - 0.010f);
            FrequencyManager::begin(base);
            TEST_ASSERT_EQUAL_FLOAT(saved, FrequencyManager::getOffset());
        }
    }
}

// The response band is far wider than the tuning resolution, so the first frequency
// that answers may sit at a marginal corner of it. Refinement samples a short window
// either side rather than accepting the acquisition hit outright.
void test_staged_scan_refines_on_both_sides_of_the_first_response()
{
    startManager();
    fakeRadio().carrierFrequency = BASE + 0.060f;
    fakeRadio().carrierWidthMHz = 0.0075f;
    FrequencyManager::performDeepFrequencyScan(FrequencyManager::WIDE_SCAN_RANGE_MHZ,
                                               FrequencyManager::WIDE_SCAN_STEP_MHZ, scanProgress);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(0.0075f, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency());
    TEST_ASSERT_GREATER_THAN(0, refineStart);
    TEST_ASSERT_GREATER_THAN(refineStart, verifyStart);
    const float seed = fakeRadio().calls[refineStart - 1].frequency;
    float lowest = fakeRadio().calls[refineStart].frequency;
    float highest = lowest;
    for (size_t index = refineStart; index < verifyStart; index++)
    {
        const float frequency = fakeRadio().calls[index].frequency;
        if (frequency < lowest) lowest = frequency;
        if (frequency > highest) highest = frequency;
    }
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, seed - 4 * 6 * STEP, lowest);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, seed + 4 * 6 * STEP, highest);
    TEST_ASSERT_TRUE(FrequencyManager::getTunedFrequency() >= lowest);
    TEST_ASSERT_TRUE(FrequencyManager::getTunedFrequency() <= highest);
}

// The real radio decodes over a band far wider than the tuning resolution, so a scan
// that tried to map that band's edges swept 171 kHz at 793 Hz: over 400 reads, around
// 25 minutes, far longer than the meter stays awake. Cost must not scale with the band.
void test_staged_scan_cost_does_not_scale_with_the_response_band()
{
    startManager();
    fakeRadio().carrierFrequency = BASE + 0.020f;
    fakeRadio().carrierWidthMHz = 0.090f;

    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    // Acquisition walks up to the band, then a fixed nine frequencies and verification.
    TEST_ASSERT_LESS_THAN(60, (int)fakeRadio().calls.size());
}

// A response near the end of the range leaves no room for a full window either side.
// Clipping the window to the range bound used to shift the whole grid off the seed, so
// the one frequency known to answer was never sampled again and the scan gave up.
void test_staged_scan_samples_the_seed_when_the_window_is_clipped()
{
    startManager();
    const int32_t localStart = (int32_t)ceilf((BASE - 0.020f) / STEP);
    fakeRadio().carrierFrequency = (localStart + 3) * STEP;
    fakeRadio().carrierWidthMHz = STEP * 0.4f;

    FrequencyManager::beginRecoveryScan();
    while (FrequencyManager::isScanInProgress()) FrequencyManager::loopScan();

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(STEP, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency());
}

// One decode proves very little when the meter answers on its own schedule. A response
// that refinement cannot reproduce must not end a scan that still has most of its
// range untested: the real carrier here sits well above the frequency that answered.
void test_staged_scan_resumes_after_a_response_it_cannot_reproduce()
{
    startManager();
    fakeRadio().carrierFrequency = BASE + 0.060f;
    fakeRadio().carrierWidthMHz = 0.0075f;
    FrequencyManager::setMeterReadCallback(readOneOffThenCarrier);

    FrequencyManager::performDeepFrequencyScan();

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(0.0075f, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency());
}

// The counterpart bound: resuming must not let a meter that answers once and sleeps
// restart the sweep over and over, which would cost a refinement window every time.
void test_staged_scan_gives_up_after_repeated_false_starts()
{
    startManager();
    FrequencyManager::setMeterReadCallback(readNeverTwice);

    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound);
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);
    // Three refinement windows at most: around 22 reads each, plus acquisition.
    TEST_ASSERT_LESS_THAN(120, (int)fakeRadio().calls.size());
}

void test_calibration_profiles_keep_independent_storage_and_tracking()
{
    startManager();
    FrequencyManager::Calibration first;
    FrequencyManager::Calibration second;
    FrequencyManager::initialiseCalibration(first, BASE, "meter_first");
    FrequencyManager::initialiseCalibration(second, BASE + 0.010f, "meter_second");
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(first));
    FrequencyManager::saveFrequencyOffset(0.120f);
    FrequencyManager::setAdaptiveThreshold(2);
    FrequencyManager::adaptiveFrequencyTracking(4);
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(second));
    FrequencyManager::saveFrequencyOffset(-0.130f);
    FrequencyManager::setAdaptiveThreshold(3);
    FrequencyManager::adaptiveFrequencyTracking(-4);
    TEST_ASSERT_EQUAL(1, first.successfulReads);
    TEST_ASSERT_EQUAL(1, second.successfulReads);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.120f, first.offset);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, -0.130f, second.offset);
    FrequencyManager::initialiseCalibration(first, BASE, "meter_first");
    FrequencyManager::initialiseCalibration(second, BASE + 0.010f, "meter_second");
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.120f, first.offset);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, -0.130f, second.offset);
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(first));
    FrequencyManager::beginDeepFrequencyScan();
    TEST_ASSERT_FALSE(FrequencyManager::activateCalibration(second));
    FrequencyManager::requestScanCancel();
    FrequencyManager::loopScan();
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE + 0.120f, fakeRadio().lastInitFrequency());
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(second));
}

void test_staged_scan_cancels_every_phase_without_saving()
{
    const char *phases[] = {"Wide acquisition", "Finer acquisition fallback", REFINE_PHASE,
        "Verifying candidate", "Verifying stored calibration", "Saving calibration"};
    for (const char *phase : phases)
    {
        resetAllFakes();
        startManager();
        FrequencyManager::saveFrequencyOffset(-0.020f);
        fakeRadio().carrierFrequency = BASE + 0.060f;
        fakeRadio().carrierWidthMHz = 0.0075f;
        if (strcmp(phase, "Finer acquisition fallback") == 0) fakeRadio().carrierFrequency = 0;
        targetPhase = phase;
        phaseAction = 1;
        FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);
        TEST_ASSERT_TRUE_MESSAGE(targetVisited, phase);
        TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Aborted);
        TEST_ASSERT_EQUAL(1, fakeStorage().saveCalls);
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, BASE - 0.020f, fakeRadio().lastInitFrequency());
    }
}

void test_staged_scan_radio_faults_never_save_candidates()
{
    const char *phases[] = {"Wide acquisition", REFINE_PHASE, "Verifying candidate",
        "Verifying stored calibration", "Saving calibration"};
    for (const char *phase : phases)
    {
        resetAllFakes();
        startManager();
        FrequencyManager::saveFrequencyOffset(-0.020f);
        fakeRadio().carrierFrequency = BASE + 0.060f;
        targetPhase = phase;
        phaseAction = 2;
        FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);
        TEST_ASSERT_TRUE_MESSAGE(targetVisited, phase);
        TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Aborted);
        TEST_ASSERT_EQUAL(1, fakeStorage().saveCalls);
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.020f, FrequencyManager::getOffset());
    }
}

void test_staged_scan_requires_verification_without_prior_calibration()
{
    startManager();
    fakeRadio().carrierFrequency = BASE + 0.060f;
    targetPhase = "Verifying candidate";
    phaseAction = 3;
    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);
    TEST_ASSERT_TRUE(targetVisited);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound);
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, BASE, fakeRadio().lastInitFrequency());
}

void test_staged_scan_prefers_reliable_decodes_over_lower_error()
{
    startManager();
    fakeRadio().carrierFrequency = BASE + 0.060f;
    fakeRadio().carrierWidthMHz = 0.0075f;
    FrequencyManager::setMeterReadCallback(readWithDropouts);
    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, scanProgress);
    TEST_ASSERT_TRUE(refining);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_GREATER_OR_EQUAL(0.0015f, fabsf(FrequencyManager::getTunedFrequency() - fakeRadio().carrierFrequency));
    TEST_ASSERT_FLOAT_WITHIN(0.0075f, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency());
}

// Meters duty-cycle, so a run of misses is not proof the tuning is wrong. Refinement
// samples its whole window rather than standing down part way through it.
void test_staged_scan_carries_on_through_a_quiet_spell()
{
    startManager();
    fakeRadio().carrierFrequency = BASE + 0.060f;
    fakeRadio().carrierWidthMHz = 0.0075f;
    FrequencyManager::setMeterReadCallback(readWithQuietSpell);

    FrequencyManager::performDeepFrequencyScan(0.150f, 0.010f, quietSpellScanProgress);

    TEST_ASSERT_TRUE(quietSpellUsed);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(0.0075f, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency());
}
