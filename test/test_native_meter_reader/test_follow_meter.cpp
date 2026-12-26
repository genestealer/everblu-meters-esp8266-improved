#include <unity.h>
#include <cmath>
#include "native_fakes.h"
#include "services/frequency_manager.h"

// Issue #179: replays the behaviour seen in rommess's 22 Sep scan log. His meter decoded
// across a wide band, but went silent whenever a request came more than ~8 kHz below the
// last frequency it had answered on. The existing fakes are memoryless, so they never
// exercise the order in which the scan visits frequencies.
namespace
{
    constexpr float BASE = 433.82f;
    float bandLow = 0.0f;
    float bandHigh = 0.0f;
    float lastAnswered = NAN;

    tmeter_data readMeterWithMemory()
    {
        const float frequency = fakeRadio().lastInitFrequency();
        const bool inBand = frequency >= bandLow && frequency <= bandHigh;
        const bool farBelowLastAnswer = !std::isnan(lastAnswered) && frequency < lastAnswered - 0.008f;
        if (!inBand || farBelowLastAnswer) return FakeRadio::failure(ReadFailure::NoReply);
        lastAnswered = frequency;
        return FakeRadio::success(12345, -1);
    }

    void scanFor(float low, float high)
    {
        bandLow = low;
        bandHigh = high;
        lastAnswered = NAN;
        FrequencyManager::setRadioInitCallback(cc1101_init);
        FrequencyManager::setMeterReadCallback(readMeterWithMemory);
        FrequencyManager::begin(BASE);
        FrequencyManager::performDeepFrequencyScan();
    }

    void assertFoundAndReadable()
    {
        TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found);
        cc1101_init(FrequencyManager::getTunedFrequency());
        TEST_ASSERT_TRUE(readMeterWithMemory().failure == ReadFailure::None);
    }
}

// rommess, 22 Sep: answers from 433.891 MHz to beyond 433.95 MHz.
void test_follow_meter_scan_finds_a_meter_with_a_wide_band()
{
    scanFor(433.891f, 433.970f);
    assertFoundAndReadable();
}

// Richard's meter 3, 30 Nov: the band ends just above the first frequency that answers.
void test_follow_meter_scan_finds_a_meter_whose_band_ends_at_the_first_hit()
{
    scanFor(433.879f, 433.8886f);
    assertFoundAndReadable();
}
