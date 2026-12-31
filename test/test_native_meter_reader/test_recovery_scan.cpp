#include <unity.h>
#include <cmath>
#include "native_fakes.h"
#include "services/frequency_manager.h"

namespace
{
    constexpr float BASE = 433.82f;
    constexpr float STEP = 26.0f / 65536.0f;

    tmeter_data readMeter() { return get_meter_data_for_meter(21, 1234567); }

    void startWithStoredOffset(float offset)
    {
        resetAllFakes();
        StorageAbstraction::saveFloat("freq_offset", offset, 0xABCD);
        FrequencyManager::setRadioInitCallback(cc1101_init);
        FrequencyManager::setMeterReadCallback(readMeter);
        FrequencyManager::begin(BASE);
    }

    void runRecoveryScan()
    {
        FrequencyManager::beginRecoveryScan();
        int guard = 0;
        while (FrequencyManager::isScanInProgress() && guard++ < 5000) FrequencyManager::loopScan();
    }
}

// The meter is most likely still near where it last answered, so ask there first and
// step outward rather than sweeping up from 20 kHz below (#179).
void test_recovery_scan_asks_the_saved_tuning_first()
{
    startWithStoredOffset(0.012f);
    const float tuned = FrequencyManager::getTunedFrequency();
    fakeRadio().carrierFrequency = tuned - 0.004f;
    fakeRadio().carrierWidthMHz = 0.001f;

    runRecoveryScan();

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    const auto &calls = fakeRadio().calls;
    TEST_ASSERT_GREATER_OR_EQUAL(3, (int)calls.size());
    TEST_ASSERT_FLOAT_WITHIN(STEP, tuned, calls[0].frequency);
    TEST_ASSERT_FLOAT_WITHIN(STEP, tuned + 3 * STEP, calls[1].frequency);
    TEST_ASSERT_FLOAT_WITHIN(STEP, tuned - 3 * STEP, calls[2].frequency);
}

// Field reports: Robert's meter moved 59 kHz, nick-pike's about 95 kHz, between days.
void test_recovery_scan_follows_day_to_day_drift()
{
    const float drifts[] = {0.050f, 0.059f, 0.095f, -0.059f, -0.100f};
    for (float drift : drifts)
    {
        startWithStoredOffset(0.010f);
        fakeRadio().carrierFrequency = BASE + 0.010f + drift;
        fakeRadio().carrierWidthMHz = 0.008f;

        runRecoveryScan();

        char message[64];
        snprintf(message, sizeof(message), "drift %+.0f kHz", drift * 1000.0f);
        TEST_ASSERT_TRUE_MESSAGE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found, message);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.008f, fakeRadio().carrierFrequency, FrequencyManager::getTunedFrequency(), message);
        TEST_ASSERT_LESS_THAN_INT_MESSAGE(150, (int)fakeRadio().calls.size(), message);
    }
}

// Tuned at either end of the persistable range, one side of the outward sweep runs out
// first; the sweep must carry on along the other side and never leave the range.
void test_recovery_scan_stays_inside_the_range_at_its_edges()
{
    const float edges[] = {0.200f, -0.200f};
    for (float edge : edges)
    {
        startWithStoredOffset(edge);
        fakeRadio().carrierFrequency = BASE + edge - (edge > 0 ? 0.012f : -0.012f);
        fakeRadio().carrierWidthMHz = 0.001f;

        runRecoveryScan();

        TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
        for (const auto &call : fakeRadio().calls)
        {
            TEST_ASSERT_TRUE(call.frequency >= BASE - 0.200f - STEP && call.frequency <= BASE + 0.200f + STEP);
        }
    }
}

namespace
{
    float g_carrier = 0.0f;

    // One stray decode at the first frequency asked, then only near g_carrier.
    tmeter_data readOneStrayThenCarrier()
    {
        get_meter_data_for_meter(21, 1234567); // record the call
        if (fakeRadio().calls.size() == 1) return FakeRadio::success();
        return fabsf(fakeRadio().lastInitFrequency() - g_carrier) < 0.001f ? FakeRadio::success()
                                                                          : FakeRadio::failure(ReadFailure::NoReply);
    }

    // An index of 0 is a reading (#196), so such a reply is an answer like any other.
    tmeter_data readZeroIndex()
    {
        get_meter_data_for_meter(21, 1234567);
        return fakeRadio().calls.size() == 1 ? FakeRadio::success() : FakeRadio::success(0);
    }

    // Every reply carries index 0, so acquisition itself meets one first.
    tmeter_data readOnlyZeroIndex()
    {
        get_meter_data_for_meter(21, 1234567);
        return FakeRadio::success(0);
    }
}

// A false start during the local sweep resumes outward from where it was, not upward.
void test_recovery_scan_resumes_outward_after_a_false_start()
{
    startWithStoredOffset(0.012f);
    g_carrier = FrequencyManager::getTunedFrequency() + 0.0095f;
    FrequencyManager::setMeterReadCallback(readOneStrayThenCarrier);

    runRecoveryScan();

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, g_carrier, FrequencyManager::getTunedFrequency());
}

void test_recovery_scan_counts_a_reply_with_index_zero_as_an_answer()
{
    startWithStoredOffset(0.012f);
    FrequencyManager::setMeterReadCallback(readZeroIndex);

    runRecoveryScan();

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
}

void test_recovery_scan_acquires_on_a_reply_with_index_zero()
{
    startWithStoredOffset(0.012f);
    FrequencyManager::setMeterReadCallback(readOnlyZeroIndex);

    runRecoveryScan();

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
}
