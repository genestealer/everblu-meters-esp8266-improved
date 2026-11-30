#include <unity.h>
#include <cmath>
#include "native_fakes.h"
#include "services/frequency_manager.h"

namespace
{
    constexpr float BASE = 433.82f;
    constexpr float STEP = 26.0f / 65536.0f;

    tmeter_data readMeter() { return get_meter_data_for_meter(20, 257750); }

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
