/**
 * @file test_frequency_manager.cpp
 * @brief Host tests for the frequency calibration engine
 *
 * The deep scan is the longest-running and least observable part of the
 * firmware: on hardware a full sweep takes minutes and its decisions are only
 * visible in the log. Against the fake radio in fakes.cpp, which answers only
 * while tuned inside a simulated response window, the same code runs in
 * milliseconds and every decision is assertable.
 */

#include <unity.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <Arduino.h>

#include "native_fakes.h"
#include "services/frequency_manager.h"

namespace
{
    constexpr float BASE_FREQ = 433.82f;
    constexpr float FREQEST_TO_MHZ = 0.001587f;

    bool radioInit(float freq) { return cc1101_init(freq); }
    tmeter_data readMeter() { return get_meter_data_for_meter(21, 123456); }

    /// Every (state, message) pair the scan reported, in order.
    std::vector<std::string> g_scanStates;
    std::vector<std::string> g_scanMessages;

    void recordScanStatus(const char *state, const char *message)
    {
        g_scanStates.push_back(state != nullptr ? state : "");
        g_scanMessages.push_back(message != nullptr ? message : "");
    }

    /**
     * @brief Detect the moment the zoom pass begins.
     *
     * The zoom starts one step below the window the coarse sweep just mapped,
     * so the first downward retune of a scan marks the phase change. That is
     * the only point a test can hook without reaching into the scan's private
     * state.
     */
    bool isFirstRefineRetune(float freq)
    {
        const FakeRadio &radio = fakeRadio();
        return !radio.initFrequencies.empty() && freq < radio.lastInitFrequency();
    }

    /// Model the meter dropping out (falling asleep) as the refinement starts.
    void silenceMeterWhenRefinementStarts()
    {
        fakeRadio().onInit = [](float freq)
        {
            if (isFirstRefineRetune(freq))
            {
                fakeRadio().carrierFrequency = 0.0f;
                fakeRadio().onInit = nullptr;
            }
        };
    }

    /// Model the radio failing to retune from the refinement onwards.
    void failRadioInitWhenRefinementStarts()
    {
        fakeRadio().onInit = [](float freq)
        {
            if (isFirstRefineRetune(freq))
            {
                fakeRadio().initSucceeds = false;
                fakeRadio().onInit = nullptr;
            }
        };
    }

    /// Register the fake radio with FrequencyManager and initialise it.
    void beginManager()
    {
        FrequencyManager::setRadioInitCallback(radioInit);
        FrequencyManager::setMeterReadCallback(readMeter);
        FrequencyManager::begin(BASE_FREQ);
    }

    /// Place the simulated carrier at base + offsetKHz.
    void placeCarrier(float offsetKHz, float widthKHz = 10.0f)
    {
        fakeRadio().carrierFrequency = BASE_FREQ + offsetKHz / 1000.0f;
        fakeRadio().carrierWidthMHz = widthKHz / 1000.0f;
    }

    /**
     * @brief Assert that the scan ended tuned somewhere the meter answers.
     *
     * The zoom pass stops at the first frequency that decodes, which is the
     * lower edge of the response window rather than its centre, so the result
     * is only guaranteed to fall inside the window (plus the one scan step the
     * zoom starts below it). Adaptive FREQEST tracking refines it from there.
     */
    void assertLockedInsideWindow(float expectedOffsetKHz, float widthKHz, float stepKHz)
    {
        const float errorKHz = std::fabs(FrequencyManager::getOffset() * 1000.0f - expectedOffsetKHz);
        TEST_ASSERT_TRUE_MESSAGE(errorKHz <= widthKHz + stepKHz,
                                 "scan locked outside the meter's response window");
    }
}

void frequencyManagerSetUp()
{
    resetAllFakes();
    g_scanStates.clear();
    g_scanMessages.clear();
}

// ---------------------------------------------------------------------------
// Initialisation and persistence
// ---------------------------------------------------------------------------

void test_freq_begin_without_callbacks_is_refused(void)
{
    // begin() must not touch storage when it cannot drive the radio, otherwise
    // a misconfigured caller would silently run with an unusable manager.
    const float result = FrequencyManager::begin(BASE_FREQ);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, result);
    TEST_ASSERT_EQUAL(0, fakeStorage().beginCalls);
}

void test_freq_begin_starts_uncalibrated_when_storage_is_empty(void)
{
    beginManager();

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ, FrequencyManager::getTunedFrequency());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ, FrequencyManager::getBaseFrequency());
}

void test_freq_offset_survives_a_reboot(void)
{
    beginManager();
    FrequencyManager::saveFrequencyOffset(-0.0175f);

    // Simulate a restart: static state is cleared but storage is not.
    FrequencyManager::setOffset(0.0f);
    beginManager();

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, -0.0175f, FrequencyManager::getOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ - 0.0175f, FrequencyManager::getTunedFrequency());
}

void test_freq_offset_outside_the_valid_range_is_discarded(void)
{
    // A corrupted cell must not tune the radio hundreds of kHz away.
    StorageAbstraction::saveFloat("freq_offset", 5.0f, 0xABCD);
    beginManager();

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

void test_freq_offset_with_a_wrong_magic_is_discarded(void)
{
    StorageAbstraction::saveFloat("freq_offset", 0.020f, 0x1234);
    beginManager();

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

// Ported from v3.5.3 (#158): values outside the stored range are refused.
void test_freq_offset_outside_the_limit_is_not_saved(void)
{
    beginManager();
    FrequencyManager::saveFrequencyOffset(0.120f);

    FrequencyManager::saveFrequencyOffset(0.250f);
    FrequencyManager::saveFrequencyOffset(-0.250f);
    FrequencyManager::saveFrequencyOffset(NAN);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.120f, FrequencyManager::getOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.120f,
                             StorageAbstraction::loadFloat("freq_offset", 99.0f, 0xABCD));
}

void test_freq_offset_at_the_limit_is_saved(void)
{
    // Loading and the scan range both accept +-0.200 MHz, so saving must as well.
    beginManager();

    FrequencyManager::saveFrequencyOffset(0.200f);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.200f, FrequencyManager::loadFrequencyOffset());

    FrequencyManager::saveFrequencyOffset(-0.200f);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, -0.200f, FrequencyManager::loadFrequencyOffset());
}

// v3.5.x kept one offset for the whole radio under "freq_offset". Without carrying it
// over, every upgrade would start uncalibrated on the configured frequency (#179).
void test_freq_meter_calibration_carries_over_the_legacy_radio_offset(void)
{
    StorageAbstraction::saveFloat("freq_offset", 0.140717f, 0xABCD);
    StorageAbstraction::saveFloat("freq_22_8765432", 0.010f, 0xABCD);
    beginManager();

    FrequencyManager::Calibration upgraded;
    FrequencyManager::initialiseCalibration(upgraded, BASE_FREQ, "freq_21_1234567");
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(upgraded));
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.140717f, FrequencyManager::getOffset());
    const FakeStorage::Entry *saved = fakeStorage().find("freq_21_1234567");
    TEST_ASSERT_NOT_NULL(saved);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.140717f, saved->value);

    // A meter that already has its own calibration keeps it.
    FrequencyManager::Calibration calibrated;
    FrequencyManager::initialiseCalibration(calibrated, BASE_FREQ, "freq_22_8765432");
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(calibrated));
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.010f, FrequencyManager::getOffset());
}

// v3.5.3 saves offsets up to +/-200 kHz (#158); the upgrade must not discard them.
void test_freq_meter_calibration_carries_over_a_v353_offset_past_150_khz(void)
{
    StorageAbstraction::saveFloat("freq_offset", 0.180f, 0xABCD);
    beginManager();

    FrequencyManager::Calibration upgraded;
    FrequencyManager::initialiseCalibration(upgraded, BASE_FREQ, "freq_21_1234567");
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(upgraded));
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.180f, FrequencyManager::getOffset());

    FrequencyManager::Calibration rebooted;
    FrequencyManager::initialiseCalibration(rebooted, BASE_FREQ, "freq_21_1234567");
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(rebooted));
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.180f, FrequencyManager::getOffset());
}

void test_freq_reset_also_erases_the_legacy_radio_offset(void)
{
    StorageAbstraction::saveFloat("freq_offset", 0.140717f, 0xABCD);
    beginManager();
    {
        FrequencyManager::Calibration calibration;
        FrequencyManager::initialiseCalibration(calibration, BASE_FREQ, "freq_21_1234567");
        TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(calibration));
        TEST_ASSERT_TRUE(FrequencyManager::clearCalibration());
    }
    TEST_ASSERT_NULL(fakeStorage().find("freq_offset"));
    TEST_ASSERT_NULL(fakeStorage().find("freq_21_1234567"));

    // After a reboot the reset must stick rather than re-adopt the legacy offset.
    FrequencyManager::Calibration rebooted;
    FrequencyManager::initialiseCalibration(rebooted, BASE_FREQ, "freq_21_1234567");
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(rebooted));
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

void test_freq_reset_reports_a_refused_legacy_erase(void)
{
    // The carried-over offset could not be re-saved, so only the legacy key holds it.
    StorageAbstraction::saveFloat("freq_offset", 0.140717f, 0xABCD);
    beginManager();
    fakeStorage().failSaves = true;
    FrequencyManager::Calibration calibration;
    FrequencyManager::initialiseCalibration(calibration, BASE_FREQ, "freq_21_1234567");
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(calibration));
    fakeStorage().failClears = true;

    TEST_ASSERT_FALSE(FrequencyManager::clearCalibration());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.140717f, FrequencyManager::getOffset());
    TEST_ASSERT_NOT_NULL(fakeStorage().find("freq_offset"));
}

// ESP8266 ESPHome hands out preference slots in first-use order. Reading the legacy key only
// when a meter had no offset of its own shifted the slots once every meter was calibrated.
void test_freq_meter_calibrations_survive_a_reboot_on_esp8266_preferences(void)
{
    fakeStorage().slotsInUseOrder = true;
    {
        FrequencyManager::Calibration first, second;
        FrequencyManager::initialiseCalibration(first, BASE_FREQ, "freq_21_1234567");
        FrequencyManager::initialiseCalibration(second, BASE_FREQ, "freq_22_8765432");
        TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(first));
        FrequencyManager::saveFrequencyOffset(0.010f);
        TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(second));
        FrequencyManager::saveFrequencyOffset(-0.020f);
    }
    fakeStorage().reboot();

    FrequencyManager::Calibration first, second;
    FrequencyManager::initialiseCalibration(first, BASE_FREQ, "freq_21_1234567");
    FrequencyManager::initialiseCalibration(second, BASE_FREQ, "freq_22_8765432");
    TEST_ASSERT_TRUE(first.hasStored);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.010f, first.offset);
    TEST_ASSERT_TRUE(second.hasStored);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, -0.020f, second.offset);
}

// v3.5.x's only preference was the radio offset, so it sits in the first slot. The upgrade
// must read it from there before any meter's own key takes that slot.
void test_freq_legacy_offset_is_adopted_on_esp8266_preferences(void)
{
    fakeStorage().slotsInUseOrder = true;
    StorageAbstraction::saveFloat("freq_offset", 0.140717f, 0xABCD);
    fakeStorage().reboot();

    FrequencyManager::Calibration upgraded;
    FrequencyManager::initialiseCalibration(upgraded, BASE_FREQ, "freq_21_1234567");
    TEST_ASSERT_TRUE(upgraded.hasStored);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.140717f, upgraded.offset);
}

void test_freq_auto_scan_is_requested_only_while_uncalibrated(void)
{
    beginManager();
    FrequencyManager::setAutoScanEnabled(true);
    TEST_ASSERT_TRUE(FrequencyManager::shouldPerformAutoScan());

    FrequencyManager::saveFrequencyOffset(0.010f);
    TEST_ASSERT_FALSE(FrequencyManager::shouldPerformAutoScan());

    FrequencyManager::setAutoScanEnabled(false);
    FrequencyManager::setOffset(0.0f);
    TEST_ASSERT_FALSE(FrequencyManager::shouldPerformAutoScan());
}

void test_freq_stored_offset_is_readable_without_reloading_the_manager(void)
{
    // loadFrequencyOffset() reports what is on the device, which is not always
    // the live offset: adaptive tracking moves the in-memory value between saves.
    beginManager();
    FrequencyManager::saveFrequencyOffset(0.0225f);
    FrequencyManager::setOffset(-0.0400f);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0225f, FrequencyManager::loadFrequencyOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, -0.0400f, FrequencyManager::getOffset());
}

void test_freq_releasing_the_active_calibration_ends_its_scan(void)
{
    // A calibration outlives the scan it started only if the meter that owns it
    // stays alive. Tearing it down mid-sweep must stop the state machine too,
    // or the next loopScan() would step against a destroyed profile.
    beginManager();
    {
        FrequencyManager::Calibration calibration;
        FrequencyManager::initialiseCalibration(calibration, BASE_FREQ, "freq_transient");
        TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(calibration));

        placeCarrier(30.0f, 6.0f);
        FrequencyManager::beginDeepFrequencyScan();
        FrequencyManager::loopScan();
        TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());
    }

    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Aborted);
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);

    // The default calibration is active again, so the manager is usable.
    const size_t before = fakeRadio().calls.size();
    FrequencyManager::loopScan();
    TEST_ASSERT_EQUAL(before, fakeRadio().calls.size());
}

void test_freq_scan_that_cannot_persist_its_result_is_abandoned(void)
{
    // Storage that refuses the write leaves the radio tuned to a calibration no
    // reboot would restore, so the scan has to report the failure rather than
    // pretend it succeeded.
    beginManager();
    placeCarrier(30.0f, 6.0f);
    fakeStorage().failSaves = true;

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Aborted);
    TEST_ASSERT_NULL(fakeStorage().find("freq_offset"));
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

// ---------------------------------------------------------------------------
// Deep scan
// ---------------------------------------------------------------------------

void test_freq_scan_finds_a_carrier_above_the_base_frequency(void)
{
    beginManager();
    placeCarrier(30.0f, 6.0f);

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    TEST_ASSERT_TRUE(FrequencyManager::getOffset() > 0.0f);
    assertLockedInsideWindow(30.0f, 6.0f, 2.5f);
}

void test_freq_scan_finds_a_carrier_below_the_base_frequency(void)
{
    beginManager();
    placeCarrier(-25.0f, 6.0f);

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    TEST_ASSERT_TRUE(FrequencyManager::getOffset() < 0.0f);
    assertLockedInsideWindow(-25.0f, 6.0f, 2.5f);
}

void test_freq_scan_persists_its_result(void)
{
    beginManager();
    placeCarrier(20.0f, 6.0f);

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    const float saved = StorageAbstraction::loadFloat("freq_offset", 99.0f, 0xABCD);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, FrequencyManager::getOffset(), saved);
}

void test_freq_scan_leaves_the_radio_tuned_to_the_result(void)
{
    beginManager();
    placeCarrier(15.0f, 6.0f);

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, FrequencyManager::getTunedFrequency(),
                             fakeRadio().lastInitFrequency());
}

void test_freq_scan_without_a_carrier_keeps_the_base_frequency(void)
{
    beginManager();
    fakeRadio().carrierFrequency = 0.0f; // Meter never answers

    FrequencyManager::performDeepFrequencyScan(0.020f, 0.0025f);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ, fakeRadio().lastInitFrequency());
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);

    FrequencyManager::saveFrequencyOffset(0.060760f);
    FrequencyManager::performDeepFrequencyScan(0.020f, 0.0025f);
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ + 0.060760f, fakeRadio().lastInitFrequency());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.060760f, FrequencyManager::getOffset());
    TEST_ASSERT_EQUAL(1, fakeStorage().saveCalls);
}

void test_freq_scan_aborts_when_the_radio_stops_responding(void)
{
    beginManager();
    placeCarrier(10.0f, 6.0f);
    fakeRadio().initSucceeds = false;

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    // One failed init attempt, then out: no point sweeping a dead radio.
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);
}

void test_freq_scan_can_be_cancelled_and_restores_the_known_good_tuning(void)
{
    beginManager();
    FrequencyManager::saveFrequencyOffset(0.012f);
    placeCarrier(30.0f, 6.0f);

    // A scan clears the cancel flag when it starts, so the request has to come
    // from inside the sweep, as it does when the user presses stop.
    fakeRadio().cancelScanAfterCalls = 3;

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    TEST_ASSERT_EQUAL(3, (int)fakeRadio().calls.size());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.012f, FrequencyManager::getOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ + 0.012f, fakeRadio().lastInitFrequency());
}

void test_freq_scan_keeps_a_good_stored_offset_when_the_candidate_is_worse(void)
{
    // Issue #104: a strong response tens of kHz off the true carrier must not
    // be allowed to overwrite a calibration that is already better centred.
    beginManager();
    placeCarrier(0.0f, 30.0f); // Wide window centred exactly on the base frequency
    FrequencyManager::saveFrequencyOffset(0.0f);

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    // The window map hits the low edge first, so the candidate is off centre.
    // The quality guard compares |FREQEST| and keeps the stored offset.
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

void test_freq_scan_replaces_a_stored_offset_that_no_longer_decodes(void)
{
    // The meter has drifted well away from where it used to be found.
    beginManager();
    FrequencyManager::saveFrequencyOffset(-0.040f);
    placeCarrier(35.0f, 5.0f);

    FrequencyManager::performDeepFrequencyScan(0.060f, 0.0025f);

    TEST_ASSERT_TRUE(FrequencyManager::getOffset() > 0.0f);
    assertLockedInsideWindow(35.0f, 5.0f, 2.5f);
}

void test_freq_scan_narrow_range_visits_fewer_steps_than_a_deep_sweep(void)
{
    beginManager();
    fakeRadio().carrierFrequency = 0.0f;

    FrequencyManager::performDeepFrequencyScan(0.020f, 0.001f);
    const int narrowSteps = (int)fakeRadio().calls.size();

    fakeRadio().calls.clear();
    FrequencyManager::performDeepFrequencyScan(0.150f, 0.0025f);
    const int deepSteps = (int)fakeRadio().calls.size();

    TEST_ASSERT_GREATER_THAN(narrowSteps, deepSteps);
}

void test_freq_scan_advances_one_step_per_loop_and_stops_between_steps(void)
{
    // Issue #133: the scan is stepped from the host loop, so a stop request
    // raised between steps (as the Stop button does) is honoured immediately.
    beginManager();
    FrequencyManager::saveFrequencyOffset(0.012f);
    placeCarrier(30.0f, 6.0f);

    FrequencyManager::beginDeepFrequencyScan(0.050f, 0.0025f);
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size()); // Nothing swept yet

    FrequencyManager::loopScan();
    FrequencyManager::loopScan();
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size()); // Exactly one read per step
    TEST_ASSERT_TRUE(FrequencyManager::isScanInProgress());

    FrequencyManager::requestScanCancel();
    FrequencyManager::loopScan();

    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_EQUAL(2, (int)fakeRadio().calls.size()); // Aborted before the next read
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.012f, FrequencyManager::getOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ + 0.012f, fakeRadio().lastInitFrequency());
}

void test_freq_scan_ignores_a_second_start_while_one_is_running(void)
{
    beginManager();
    placeCarrier(30.0f, 6.0f);

    FrequencyManager::beginDeepFrequencyScan(0.050f, 0.0025f);
    FrequencyManager::loopScan();
    const int stepsSoFar = (int)fakeRadio().calls.size();

    // A second button press must not restart the sweep from the beginning.
    FrequencyManager::beginDeepFrequencyScan(0.050f, 0.0025f);
    FrequencyManager::loopScan();

    TEST_ASSERT_EQUAL(stepsSoFar + 1, (int)fakeRadio().calls.size());
}

void test_freq_scan_refuses_to_start_without_callbacks(void)
{
    // Without a radio to drive, the scan must not arm its state machine: a
    // half-started scan would block every later read from the host loop.
    FrequencyManager::beginDeepFrequencyScan(0.020f, 0.0025f);

    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());
}

void test_freq_loop_scan_does_nothing_when_no_scan_is_running(void)
{
    // The host pumps loopScan() unconditionally, so an idle call has to be free.
    beginManager();
    placeCarrier(30.0f, 6.0f);

    FrequencyManager::loopScan();

    TEST_ASSERT_FALSE(FrequencyManager::isScanInProgress());
    TEST_ASSERT_EQUAL(0, (int)fakeRadio().calls.size());
}

void test_freq_scan_reports_its_result_through_the_status_callback(void)
{
    beginManager();
    placeCarrier(20.0f, 6.0f);

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f, recordScanStatus);

    TEST_ASSERT_GREATER_OR_EQUAL(2, (int)g_scanStates.size());
    TEST_ASSERT_EQUAL_STRING("Frequency Scanning", g_scanStates.front().c_str());
    TEST_ASSERT_EQUAL_STRING("Idle", g_scanStates.back().c_str());
    // Refinement and verification reads wake the meter too, so they are in the count.
    const std::string expected = "Deep scan complete - verified calibration (" +
                                 std::to_string(fakeRadio().calls.size()) + " wake-ups sent)";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), g_scanMessages.back().c_str());
}

void test_freq_scan_reports_a_failed_sweep_through_the_status_callback(void)
{
    beginManager();
    fakeRadio().carrierFrequency = 0.0f; // Meter never answers

    FrequencyManager::performDeepFrequencyScan(0.020f, 0.0025f, recordScanStatus);

    TEST_ASSERT_EQUAL(2, (int)g_scanStates.size());
    TEST_ASSERT_EQUAL_STRING("Idle", g_scanStates.back().c_str());
    const std::string expected =
        "Deep scan failed - no meter response (" + std::to_string(fakeRadio().calls.size()) + " wake-ups sent)";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), g_scanMessages.back().c_str());
}

// Every scan step wakes the meter for a full read, which advances its read counter and
// uses some of its battery, so the scan counts them (#249). A meter that never answers
// gives the longest scan of each kind; the recovery scan also widens to the full range.
void test_freq_scan_counts_every_meter_wake_up(void)
{
    beginManager();
    fakeRadio().carrierFrequency = 0.0f;
    FrequencyManager::performDeepFrequencyScan();
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound);
    TEST_ASSERT_EQUAL((int)fakeRadio().calls.size(), (int)FrequencyManager::scanWakeUps());

    resetAllFakes();
    beginManager();
    fakeRadio().carrierFrequency = 0.0f;
    FrequencyManager::beginRecoveryScan();
    while (FrequencyManager::isScanInProgress()) FrequencyManager::loopScan();
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound);
    TEST_ASSERT_EQUAL((int)fakeRadio().calls.size(), (int)FrequencyManager::scanWakeUps());
}

void test_freq_scan_keeps_its_report_without_a_status_callback(void)
{
    beginManager();
    fakeRadio().carrierFrequency = 0.0f;
    FrequencyManager::performDeepFrequencyScan(0.020f, 0.0025f, nullptr);

    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::NotFound);
    TEST_ASSERT_EQUAL((int)fakeRadio().calls.size(), (int)FrequencyManager::scanWakeUps());
    const std::string expected =
        "Deep scan failed - no meter response (" + std::to_string(fakeRadio().calls.size()) + " wake-ups sent)";
    char text[96];
    FrequencyManager::describeLastScan(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), text);
}

// A stopped scan reports what it used so far, and the next scan counts from zero.
void test_freq_scan_wake_up_count_is_per_scan(void)
{
    beginManager();
    fakeRadio().carrierFrequency = 0.0f;
    FrequencyManager::beginDeepFrequencyScan(0.020f, 0.0025f, recordScanStatus);
    FrequencyManager::loopScan();
    FrequencyManager::requestScanCancel();
    FrequencyManager::loopScan();
    TEST_ASSERT_EQUAL(1, (int)FrequencyManager::scanWakeUps());
    TEST_ASSERT_EQUAL_STRING("Deep scan cancelled (1 wake-up sent)", g_scanMessages.back().c_str());

    FrequencyManager::beginRecoveryScan();
    TEST_ASSERT_EQUAL(0, (int)FrequencyManager::scanWakeUps());
    FrequencyManager::loopScan();
    FrequencyManager::loopScan();
    TEST_ASSERT_EQUAL(2, (int)FrequencyManager::scanWakeUps());
}

// A request the send guard refused, or a read that never reached the radio, did
// not wake the meter, so the count leaves it out (#271 review).
void test_freq_scan_does_not_count_requests_that_were_not_sent(void)
{
    beginManager();
    fakeRadio().responses = {FakeRadio::failure(ReadFailure::SendRefused),
                             FakeRadio::failure(ReadFailure::NotAttempted),
                             FakeRadio::failure(ReadFailure::NoReply)};
    FrequencyManager::beginDeepFrequencyScan(0.020f, 0.0025f, recordScanStatus);
    FrequencyManager::loopScan();
    FrequencyManager::loopScan();
    FrequencyManager::loopScan();
    TEST_ASSERT_EQUAL(3, (int)fakeRadio().calls.size());
    TEST_ASSERT_EQUAL(1, (int)FrequencyManager::scanWakeUps());

    FrequencyManager::requestScanCancel();
    FrequencyManager::loopScan();
    TEST_ASSERT_EQUAL_STRING("Deep scan cancelled (1 wake-up sent)", g_scanMessages.back().c_str());
}

// The Diagnostic Report shows each meter's own last scan, as the scan reported it (#249).
void test_freq_last_scan_is_described_per_meter(void)
{
    beginManager();
    fakeRadio().carrierFrequency = 0.0f;
    FrequencyManager::Calibration first;
    FrequencyManager::Calibration second;
    FrequencyManager::initialiseCalibration(first, BASE_FREQ, "meter_first");
    FrequencyManager::initialiseCalibration(second, BASE_FREQ, "meter_second");
    char text[96];
    FrequencyManager::describeLastScan(first, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("none since start-up", text);

    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(first));
    FrequencyManager::performDeepFrequencyScan(0.020f, 0.0025f, recordScanStatus);
    FrequencyManager::describeLastScan(first, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING(g_scanMessages.back().c_str(), text);
    FrequencyManager::describeLastScan(second, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("none since start-up", text);

    // The MQTT build asks about the active calibration, its only meter.
    FrequencyManager::describeLastScan(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING(g_scanMessages.back().c_str(), text);
    TEST_ASSERT_TRUE(FrequencyManager::activateCalibration(second));
    FrequencyManager::describeLastScan(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("none since start-up", text);
}

void test_freq_scan_keeps_the_stored_offset_when_the_candidate_stops_answering(void)
{
    // The meter drops out between the coarse sweep and the refinement, so neither the
    // refinement nor the post-lock verification decodes anything. A calibration that
    // is already known good must survive that (issue #104).
    beginManager();
    FrequencyManager::saveFrequencyOffset(0.012f);
    placeCarrier(20.0f, 6.0f);
    silenceMeterWhenRefinementStarts();

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.012f, FrequencyManager::getOffset());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, BASE_FREQ + 0.012f, fakeRadio().lastInitFrequency());
}

void test_freq_scan_saves_nothing_when_the_refinement_cannot_retune(void)
{
    beginManager();
    placeCarrier(20.0f, 6.0f);
    failRadioInitWhenRefinementStarts();

    FrequencyManager::performDeepFrequencyScan(0.050f, 0.0025f, recordScanStatus);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
    TEST_ASSERT_EQUAL(0, fakeStorage().saveCalls);
    TEST_ASSERT_TRUE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Aborted);
    // A retune that fails sends nothing, so it is not a wake-up.
    TEST_ASSERT_EQUAL((int)fakeRadio().calls.size(), (int)FrequencyManager::scanWakeUps());
    // The report shows the message the scan ended with, including the one that replaces
    // the original when restoring the tuning also fails.
    char lastScan[96];
    FrequencyManager::describeLastScan(lastScan, sizeof(lastScan));
    TEST_ASSERT_EQUAL_STRING(g_scanMessages.back().c_str(), lastScan);
    const char *restoreFault = "Radio fault while restoring tuning (";
    TEST_ASSERT_EQUAL_STRING_LEN(restoreFault, lastScan, strlen(restoreFault));
    // Unlike a Stop, a radio that cannot retune is a fault the user has to see.
    TEST_ASSERT_EQUAL_STRING("Error", g_scanStates.back().c_str());
}

// A scan that found nothing, or was stopped, ends by retuning to the saved calibration.
// When that retune fails the radio is at fault whatever the scan found, so it must show
// Error rather than Idle.
void test_freq_scan_reports_a_radio_fault_when_restoring_the_tuning_fails(void)
{
    const bool stops[] = {false, true};
    for (bool stop : stops)
    {
        frequencyManagerSetUp();
        beginManager();
        FrequencyManager::saveFrequencyOffset(0.012f);
        fakeRadio().carrierFrequency = 0.0f; // Meter never answers
        // The sweep stays within 5 kHz of the base, so only the retune to the saved
        // calibration lands here.
        fakeRadio().onInit = [](float freq)
        {
            if (fabsf(freq - (BASE_FREQ + 0.012f)) < 0.0005f) fakeRadio().initSucceeds = false;
        };

        FrequencyManager::beginDeepFrequencyScan(0.005f, 0.0025f, recordScanStatus);
        if (stop)
        {
            FrequencyManager::loopScan();
            FrequencyManager::requestScanCancel();
        }
        while (FrequencyManager::isScanInProgress()) FrequencyManager::loopScan();

        const char *context = stop ? "stopped scan" : "scan that found nothing";
        TEST_ASSERT_TRUE_MESSAGE(FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Aborted,
                                 context);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Error", g_scanStates.back().c_str(), context);
        const char *restoreFault = "Radio fault while restoring tuning (";
        TEST_ASSERT_EQUAL_STRING_LEN_MESSAGE(restoreFault, g_scanMessages.back().c_str(), strlen(restoreFault),
                                             context);
    }
}

// ---------------------------------------------------------------------------
// Adaptive tracking
// ---------------------------------------------------------------------------

void test_freq_adaptive_tracking_waits_for_the_threshold(void)
{
    beginManager();
    FrequencyManager::setAdaptiveThreshold(5);

    for (int i = 0; i < 4; i++)
    {
        FrequencyManager::adaptiveFrequencyTracking(50);
        TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
    }

    FrequencyManager::adaptiveFrequencyTracking(50);
    TEST_ASSERT_FLOAT_WITHIN(0.0005f, 50 * FREQEST_TO_MHZ * 0.5f, FrequencyManager::getOffset());
}

void test_freq_adaptive_tracking_applies_half_the_average_error(void)
{
    beginManager();
    FrequencyManager::setAdaptiveThreshold(4);

    // Average of 10, 20, 30, 40 is 25 LSB; half of that is applied.
    FrequencyManager::adaptiveFrequencyTracking(10);
    FrequencyManager::adaptiveFrequencyTracking(20);
    FrequencyManager::adaptiveFrequencyTracking(30);
    FrequencyManager::adaptiveFrequencyTracking(40);

    TEST_ASSERT_FLOAT_WITHIN(0.0005f, 25 * FREQEST_TO_MHZ * 0.5f, FrequencyManager::getOffset());
}

void test_freq_adaptive_tracking_cancels_symmetric_noise(void)
{
    beginManager();
    FrequencyManager::setAdaptiveThreshold(4);

    FrequencyManager::adaptiveFrequencyTracking(30);
    FrequencyManager::adaptiveFrequencyTracking(-30);
    FrequencyManager::adaptiveFrequencyTracking(25);
    FrequencyManager::adaptiveFrequencyTracking(-25);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

void test_freq_adaptive_tracking_corrects_downwards(void)
{
    beginManager();
    FrequencyManager::setAdaptiveThreshold(2);

    FrequencyManager::adaptiveFrequencyTracking(-60);
    FrequencyManager::adaptiveFrequencyTracking(-60);

    TEST_ASSERT_FLOAT_WITHIN(0.0005f, -60 * FREQEST_TO_MHZ * 0.5f, FrequencyManager::getOffset());
    TEST_ASSERT_TRUE(FrequencyManager::getOffset() < 0.0f);
}

void test_freq_adaptive_tracking_retunes_and_saves_after_adjusting(void)
{
    beginManager();
    FrequencyManager::setAdaptiveThreshold(2);
    fakeRadio().initFrequencies.clear();

    FrequencyManager::adaptiveFrequencyTracking(40);
    FrequencyManager::adaptiveFrequencyTracking(40);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, FrequencyManager::getTunedFrequency(),
                             fakeRadio().lastInitFrequency());
    TEST_ASSERT_FLOAT_WITHIN(0.000001f, FrequencyManager::getOffset(),
                             StorageAbstraction::loadFloat("freq_offset", 99.0f, 0xABCD));
}

void test_freq_reset_adaptive_tracking_discards_the_accumulator(void)
{
    beginManager();
    FrequencyManager::setAdaptiveThreshold(3);

    FrequencyManager::adaptiveFrequencyTracking(60);
    FrequencyManager::adaptiveFrequencyTracking(60);
    FrequencyManager::resetAdaptiveTracking();
    FrequencyManager::adaptiveFrequencyTracking(60);

    TEST_ASSERT_FLOAT_WITHIN(0.000001f, 0.0f, FrequencyManager::getOffset());
}

void test_freq_scan_result_is_a_plain_tmeter_data_by_value(void)
{
    // PR #138: a divergent local copy of tmeter_data in frequency_manager.h
    // undersized the caller's return slot and corrupted the stack during a
    // scan. Reading a full struct back through the scan callback path and
    // checking every field guards against that regressing.
    beginManager();

    tmeter_data probe = FakeRadio::success(555555, 77);
    probe.history_available = true;
    for (int i = 0; i < 13; i++)
    {
        probe.history[i] = (uint32_t)(0xA0000000u + (uint32_t)i);
    }
    snprintf(probe.meter_time, sizeof(probe.meter_time), "2026-04-27 09:59:49");
    snprintf(probe.meter_type, sizeof(probe.meter_type), "133290AL02");
    fakeRadio().responses.push_back(probe);

    tmeter_data result = readMeter();

    TEST_ASSERT_EQUAL_INT(555555, result.volume);
    TEST_ASSERT_EQUAL_INT8(77, result.freqest);
    TEST_ASSERT_TRUE(result.history_available);
    for (int i = 0; i < 13; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(0xA0000000u + (uint32_t)i, result.history[i]);
    }
    TEST_ASSERT_EQUAL_STRING("2026-04-27 09:59:49", result.meter_time);
    TEST_ASSERT_EQUAL_STRING("133290AL02", result.meter_type);
}
