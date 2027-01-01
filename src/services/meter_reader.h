/**
 * @file meter_reader.h
 * @brief Orchestrator for meter reading operations
 *
 * Coordinates meter reading, scheduling, and data publishing using
 * abstract interfaces. This is the main entry point for meter operations
 * and is platform-agnostic through dependency injection.
 *
 * Usage:
 * ```cpp
 * MeterReader reader(configProvider, timeProvider, dataPublisher);
 * reader.begin();
 * // In loop:
 * reader.loop();
 * // Manual trigger:
 * reader.triggerReading(false); // false = not scheduled
 * ```
 */

#ifndef METER_READER_H
#define METER_READER_H

#if __has_include("../adapters/config_provider.h")
#include "../adapters/config_provider.h"
#elif __has_include("config_provider.h")
#include "config_provider.h"
#else
#error "Missing config_provider.h"
#endif

#if __has_include("../adapters/time_provider.h")
#include "../adapters/time_provider.h"
#elif __has_include("time_provider.h")
#include "time_provider.h"
#else
#error "Missing time_provider.h"
#endif

#if __has_include("../adapters/data_publisher.h")
#include "../adapters/data_publisher.h"
#elif __has_include("data_publisher.h")
#include "data_publisher.h"
#else
#error "Missing data_publisher.h"
#endif
#include "../core/cc1101.h"
#include "frequency_manager.h"

/**
 * @class MeterReader
 * @brief Orchestrates meter reading operations with scheduling
 *
 * This class is the core coordinator for all meter reading operations.
 * It uses dependency injection to work with different platforms
 * (standalone MQTT, ESPHome, etc.) without modification.
 */
class MeterReader
{
public:
    /**
     * @brief Constructor
     * @param config Configuration provider
     * @param timeProvider Time synchronization provider
     * @param publisher Data publisher
     */
    MeterReader(IConfigProvider *config, ITimeProvider *timeProvider, IDataPublisher *publisher);
    ~MeterReader();

    /**
     * @brief Initialize meter reader and subsystems
     *
     * Initializes:
     * - CC1101 radio
     * - FrequencyManager
     * - Scheduling engine
     */
    void begin();

    /**
     * @brief Main loop processing
     *
     * Should be called regularly from main loop.
     * Handles:
     * - Schedule checking
     * - Retry management
     * - Statistics updates
     */
    void loop();

    /**
     * @brief Trigger a manual meter reading
     * @param isScheduled true if triggered by schedule, false if manual
     */
    void triggerReading(bool isScheduled);

    /**
     * @brief Ask for one manual reading as soon as the clock is set (initial_read_on_boot)
     *
     * Taken from loop(), so a scan holding the radio delays it rather than refusing it.
     */
    void requestInitialRead() { m_initialReadPending = true; }

    /**
     * @brief Start a Deep frequency scan (window-map + zoom) to recalibrate the carrier offset
     *
     * Returns immediately: the scan is then stepped from loop(), so the host stays
     * responsive and stopReading() can abort it mid-scan.
     */
    void performFrequencyScan(bool deep = true);
    float getFrequencyOffset() const { return m_calibration.offset; }
    float getTunedFrequency() const { return m_calibration.baseFrequency + m_calibration.offset; }
    void setAdaptiveThreshold(int threshold) { m_calibration.adaptiveThreshold = threshold > 0 ? threshold : 1; }
    bool shouldPerformAutoScan() const { return m_calibration.autoScan && !m_calibration.hasStored; }

    /** @brief This meter's last scan result with its wake-up count, for the Diagnostic Report (#249). */
    void describeLastScan(char *buffer, size_t size) const
    {
        FrequencyManager::describeLastScan(m_calibration, buffer, size);
    }

    /**
     * @brief Check whether a deep frequency scan is currently running
     * @return true while the scan state machine is being stepped
     */
    bool isScanInProgress() const { return m_scanInProgress; }

    /**
     * @brief Reset frequency offset to 0
     */
    void resetFrequencyOffset();

    /**
     * @brief Stop the current reading sequence
     *
     * Cancels any pending retry and returns the reader to idle so it stops
     * retrying and does not start the next queued read. Also aborts an in-progress
     * deep frequency scan at its next step boundary. A blocking RF transfer that is
     * already in flight cannot be interrupted mid-transaction.
     */
    void stopReading();

    /**
     * @brief Get current read statistics
     * @param totalAttempts Output: total read attempts
     * @param successfulReads Output: successful reads
     * @param failedReads Output: failed reads
     */
    void getStatistics(unsigned long &totalAttempts, unsigned long &successfulReads,
                       unsigned long &failedReads) const;

    /**
     * @brief Check if a reading is currently in progress
     * @return true if reading active
     */
    bool isReadingInProgress() const { return m_readingInProgress; }
    static bool isAnyReadingInProgress() { return s_readersReading > 0; }

    /**
     * @brief Marks the shared radio as in use until released or destroyed
     *
     * Held from the moment a read, scan or reset switches the radio to its meter
     * until the exchange or retune returns. Reads, scans and frequency resets on
     * any meter are refused while one is held, because ESPHome can run a button
     * press synchronously from a log line or a publish in that window.
     */
    class RadioUse
    {
    public:
        RadioUse() { s_radioUseDepth++; }
        ~RadioUse() { release(); }
        void release() noexcept
        {
            if (!m_held) return;
            m_held = false;
            s_radioUseDepth--;
        }
        RadioUse(const RadioUse &) = delete;
        RadioUse &operator=(const RadioUse &) = delete;

    private:
        bool m_held = true;
    };
    static bool isRadioInUse() { return s_radioUseDepth > 0; }

    /**
     * @brief Check if CC1101 radio initialized successfully
     * @return true if radio is connected and initialized
     *
     * Every meter shares the one radio, so this is the latest result from any of them.
     */
    bool isRadioConnected() const { return s_radioConnected; }

    /**
     * @brief Scheduled read time currently in use, in UTC
     *
     * Differs from the configured time once auto-align has moved it into the
     * meter's wake window.
     */
    void getReadingTimeUtc(int &hourUtc, int &minuteUtc) const;

    /**
     * @brief Get last error message
     * @return Error message string
     */
    const char *getLastError() const { return m_lastErrorMessage; }

    /**
     * @brief Set Home Assistant connection state (ESPHome builds)
     * @param connected true when HA is connected via ESPHome API
     */
    void setHAConnected(bool connected);

    /**
     * @brief Republish the radio state, status, error and Active Reading (ESPHome reconnect)
     *
     * A scan or a read can already be running when Home Assistant reconnects, so that
     * is reported rather than Idle and Ready. A radio that failed keeps "unavailable".
     */
    void publishReconnectState();

private:
    static MeterReader *s_active_reader;
    static bool s_radioConnected; // CC1101 initialisation result, shared like the radio itself
    static int s_readersReading;  // Meters with a read sequence holding the shared radio, retries included
    static int s_radioUseDepth;   // RadioUse objects alive, see RadioUse

    void setReadingInProgress(bool reading);

    static bool radioInitCallback(float freq);
    static tmeter_data meterReadCallback();

    bool activateCallbackContext();
    static void scanStatusCallback(const char *state, const char *message);
    void finishFrequencyScan();
    bool isReadingDayForConfiguredSchedule(const struct tm *ptm) const;

    /**
     * @brief Perform actual meter reading operation
     *
     * Handles:
     * - Radio communication
     * - Data validation
     * - Retry logic
     * - Publishing results
     */
    void performReading();

    /**
     * @brief Check if it's time for a scheduled reading
     * @return true if schedule conditions are met
     */
    bool shouldPerformScheduledRead();

    /**
     * @brief Handle successful reading
     * @param data Meter data
     */
    void handleSuccessfulRead(const tmeter_data &data);

    /**
     * @brief Handle failed reading attempt
     * @param reason Why the attempt produced no usable data
     */
    void handleFailedRead(ReadFailure reason);

    /**
     * @brief Reset retry counter and cooldown
     */
    void resetRetryState();

    /**
     * @brief Publish the cached wake window with freshly computed next instants
     */
    void publishWakeWindow();

    /**
     * @brief Move this reader's scheduled read time into the meter's wake window
     */
    void autoAlignToWakeWindow();

    // Dependencies (injected)
    IConfigProvider *m_config;
    ITimeProvider *m_timeProvider;
    IDataPublisher *m_publisher;
    FrequencyManager::Calibration m_calibration;
    bool m_bootScanAttempted = false;

    // State tracking
    bool m_initialized;
    bool m_readingInProgress;
    bool m_isScheduledRead;
    bool m_haConnected;
    bool m_scanInProgress;  // True while a non-blocking deep frequency scan is being stepped from loop()

    // Retry management
    int m_retryCount;
    bool m_inCooldown;                // True while the post-failure cooldown is running
    unsigned long m_lastFailedAttempt;
    unsigned long m_nextRetryTime;
    bool m_autoScanAfterFailureDone;  // Guards the failure-recovery frequency scan to once per failure streak
    bool m_gasDivisorWarningLogged{false}; // gas_volume_divisor disagreeing with the meter is logged once
    bool m_postScanReadPending = false;   // A scan verified a tuning and loop() owes one confirmation read
    bool m_postScanConfirmRead = false;   // The read in flight is that confirmation, so a miss is final
    bool m_scanIsRecovery = false;        // The latest scan followed a failed read, so it owes that reading
    bool m_initialReadPending = false;    // requestInitialRead() was called and loop() has not taken the read yet
    float m_offsetBeforeScan = 0.0f;      // Offset when the running scan started, to spot a real change
    ReadFailure m_retryFailureReason; // Most informative failure seen so far in the current retry sequence

    // Statistics
    unsigned long m_totalReadAttempts;
    unsigned long m_successfulReads;
    unsigned long m_failedReads;

    // Error tracking
    const char *m_lastErrorMessage;

    // Timing
    unsigned long m_lastScheduleCheck;
    unsigned long m_lastStatsPublish;

    // Schedule state cache
    int m_readHourLocal;
    int m_readMinuteLocal;
    int m_lastScheduledReadDateKey;  // ScheduleManager::dateKey() of the last serviced scheduled read; -1 = none yet
    int m_pendingScheduledReadDateKey; // Occurrence owed but deferred by a scan or cooldown; -1 = none owed

    // Wake window from the last successful read, corrected for the meter's clock
    MeterWakeWindow m_wakeWindow;
    bool m_haveWakeWindow = false;
    time_t m_nextWakeUtc = 0;
    time_t m_nextSleepUtc = 0;
};

#endif // METER_READER_H
