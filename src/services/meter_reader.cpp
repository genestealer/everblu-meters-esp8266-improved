/**
 * @file meter_reader.cpp
 * @brief Implementation of MeterReader orchestrator
 */

#include "meter_reader.h"
#include "meter_history.h"
#include "schedule_manager.h"

// Conditional includes based on build environment
#ifdef USE_ESPHOME
#include "utils.h"
#include "wifi_serial.h"
#include "logging.h"
#else
#include "../core/utils.h"
#include "../core/wifi_serial.h"
#include "../core/logging.h"
#endif

#include <Arduino.h>

// Schedule check interval (milliseconds)
static const unsigned long SCHEDULE_CHECK_INTERVAL_MS = 500;

// Statistics publish interval (milliseconds) - 5 minutes
static const unsigned long STATS_PUBLISH_INTERVAL_MS = 300000;

// Retry delay (milliseconds) - 5 seconds between retry attempts
static const unsigned long RETRY_DELAY_MS = 5000;

// Produce a concise, MQTT-style summary of the latest reading for ESPHome logs
static void logReadableSummary(const tmeter_data &data, const IConfigProvider *config)
{
    // A divisor of 0 (not configured) takes the units from the meter's pulse value.
    printMeterDataSummary(&data, config->isMeterGas(), config->getGasVolumeDivisor());

    // Print historical data if available
    if (data.history_available && MeterHistory::isHistoryValid(data.history))
    {
        MeterHistory::printToSerial(data.history, static_cast<uint32_t>(data.volume), "[HISTORY]");
    }
}

MeterReader::MeterReader(IConfigProvider *config, ITimeProvider *timeProvider, IDataPublisher *publisher)
    : m_config(config), m_timeProvider(timeProvider), m_publisher(publisher), m_initialized(false), m_readingInProgress(false), m_isScheduledRead(false), m_haConnected(false), m_scanInProgress(false), m_retryCount(0), m_inCooldown(false), m_lastFailedAttempt(0), m_nextRetryTime(0), m_autoScanAfterFailureDone(false), m_retryFailureReason(ReadFailure::None), m_totalReadAttempts(0), m_successfulReads(0), m_failedReads(0), m_lastErrorMessage("None"), m_lastScheduleCheck(0), m_lastStatsPublish(0), m_readHourLocal(10), m_readMinuteLocal(0), m_lastScheduledReadDateKey(-1), m_pendingScheduledReadDateKey(-1)
{
}

MeterReader *MeterReader::s_active_reader = nullptr;
bool MeterReader::s_radioConnected = false;
int MeterReader::s_readersReading = 0;
int MeterReader::s_radioUseDepth = 0;

MeterReader::~MeterReader()
{
    setReadingInProgress(false);
}

void MeterReader::setReadingInProgress(bool reading)
{
    if (reading == m_readingInProgress) return;
    m_readingInProgress = reading;
    s_readersReading += reading ? 1 : -1;
}

bool MeterReader::radioInitCallback(float freq)
{
    if (!s_active_reader)
    {
        return false;
    }
    // Scans retune through here as well, so a radio that comes back or drops out
    // during a scan is reflected straight away rather than at the next read.
    s_radioConnected = cc1101_init(freq);
    return s_radioConnected;
}

tmeter_data MeterReader::meterReadCallback()
{
    tmeter_data data{};
    if (!s_active_reader)
    {
        // An index of 0 is a reading, so an empty result must say it is a failure.
        data.failure = ReadFailure::NotAttempted;
        return data;
    }

    return get_meter_data_for_meter(
        s_active_reader->m_config->getMeterYear(),
        s_active_reader->m_config->getMeterSerial());
}

bool MeterReader::activateCallbackContext()
{
    if (!FrequencyManager::activateCalibration(m_calibration)) return false;
    s_active_reader = this;
    return true;
}

void MeterReader::begin()
{
    LOG_I("everblu_meter", "Initializing...");

    if (!activateCallbackContext()) return;

    // Register FrequencyManager callbacks
    FrequencyManager::setRadioInitCallback(MeterReader::radioInitCallback);
    FrequencyManager::setMeterReadCallback(MeterReader::meterReadCallback);

    float frequency = m_config->getFrequency();
    char storageKey[24];
#ifdef USE_ESPHOME
    snprintf(storageKey, sizeof(storageKey), "freq_%02u_%07lu", m_config->getMeterYear(),
             (unsigned long)m_config->getMeterSerial());
#else
    snprintf(storageKey, sizeof(storageKey), "freq_offset");
#endif
    FrequencyManager::initialiseCalibration(m_calibration, frequency, storageKey);
    FrequencyManager::setAutoScanEnabled(m_config->isAutoScanEnabled());

    // Adaptive FREQEST tracking is off (#179), so the adaptive threshold has no effect.

    float effectiveFrequency = frequency + FrequencyManager::getOffset();

    bool radio_ok = cc1101_init(effectiveFrequency);
    s_radioConnected = radio_ok; // Store radio initialization status for republish checks

    // Calculate local reading time from UTC and timezone offset. Clamp the
    // configured hour/minute to valid ranges first: a bad config (e.g.
    // read_hour=27) would otherwise compute a local time that never matches the
    // clock, so the read would never fire. Shared with ScheduleManager so the
    // clamping and conversion rules live in exactly one place.
    int utcHour = constrain(m_config->getReadHourUTC(), 0, 23);
    int utcMinute = constrain(m_config->getReadMinuteUTC(), 0, 59);
    int offsetMinutes = m_config->getTimezoneOffsetMinutes();

    ScheduleManager::localReadingTime(utcHour, utcMinute, offsetMinutes,
                                      m_readHourLocal, m_readMinuteLocal);

    LOG_I("everblu_meter", "Scheduled reading time: %02d:%02d UTC (%02d:%02d local)",
          utcHour, utcMinute, m_readHourLocal, m_readMinuteLocal);
    LOG_I("everblu_meter", "Reading schedule: %s", m_config->getReadingSchedule());

    m_initialized = true;
    LOG_I("everblu_meter", "Initialization complete");

#ifdef USE_ESPHOME
    // In ESPHome mode avoid publishing zero/blank states on boot to prevent HA from overwriting restored history.
    // However, publish radio failure state immediately to ensure visibility
    if (m_publisher)
    {
        char utc_time_buf[8];
        snprintf(utc_time_buf, sizeof(utc_time_buf), "%02d:%02d", utcHour, utcMinute);
        m_publisher->publishMeterSettings(m_config->getMeterYear(), m_config->getMeterSerial(), m_config->getReadingSchedule(), utc_time_buf, m_config->getFrequency());

        // Publish the restored calibration at boot so it is visible in Home Assistant
        // immediately - this confirms the offset survived the reboot without waiting for a read.
        m_publisher->publishFrequencyOffset(FrequencyManager::getOffset());
        m_publisher->publishTunedFrequency(FrequencyManager::getTunedFrequency());

        // Publish radio failure state immediately (success state published in republish_initial_states)
        if (!radio_ok)
        {
            m_publisher->publishRadioState("unavailable");
            m_publisher->publishStatusMessage("Error");
            m_publisher->publishError("CC1101 radio not responding - check SPI wiring");
        }
    }
#else
    // Standalone/MQTT mode: publish initial states so entities are not Unknown
    if (m_publisher)
    {
        LOG_I("everblu_meter", "Publishing initial sensor states...");

        if (radio_ok)
        {
            m_publisher->publishRadioState("Idle");
            m_publisher->publishStatusMessage("Ready");
            m_publisher->publishError("None");
        }
        else
        {
            m_publisher->publishRadioState("unavailable");
            m_publisher->publishStatusMessage("Error");
            m_publisher->publishError("CC1101 radio not responding");
        }

        // Publish initial operational states
        m_publisher->publishActiveReading(false);

        // Publish initial statistics (all zeros)
        m_publisher->publishStatistics(0, 0, 0);
        m_publisher->publishFrequencyOffset(FrequencyManager::getOffset());
        m_publisher->publishTunedFrequency(FrequencyManager::getTunedFrequency());

        LOG_I("everblu_meter", "Initial states published");
    }
    else
    {
        LOG_W("everblu_meter", "Publisher not available, cannot publish initial states");
    }
#endif
}

void MeterReader::loop()
{
    if (!m_initialized)
        return;

    unsigned long now = millis();

    // Drive the deep frequency scan one step per loop() so the host stays
    // responsive and a Stop request can still be delivered mid-scan (issue #133).
    // FrequencyManager state is shared by every reader on the radio, so only the
    // reader that started the scan steps it (stepping it from another instance
    // would apply the wrong radio and meter identity); the rest stand down until
    // it finishes rather than retuning the radio mid-sweep.
    if (FrequencyManager::isScanInProgress())
    {
        // Keep sampling the schedule. A staged scan can run for several minutes,
        // and shouldPerformScheduledRead() can only record an occurrence it sees
        // while the scheduled minute is still current; it defers rather than
        // triggering for as long as the scan holds the radio.
        if (now - m_lastScheduleCheck >= SCHEDULE_CHECK_INTERVAL_MS)
        {
            m_lastScheduleCheck = now;
            (void)shouldPerformScheduledRead();
        }

        if (m_scanInProgress)
        {
            activateCallbackContext();
            FrequencyManager::loopScan();
            if (!FrequencyManager::isScanInProgress()) finishFrequencyScan();
        }
        return;
    }

    if (m_scanInProgress)
    {
        finishFrequencyScan();
    }

    // The scan just decoded verified frames at the new tuning, so the meter is awake
    // right now. Read it instead of sitting out the cooldown on a calibration that has
    // only just been proven to work. Cleared before the read so it cannot re-arm itself.
    if (m_postScanReadPending && !m_readingInProgress && m_publisher != nullptr && m_publisher->isReady())
    {
        m_postScanReadPending = false;
        m_postScanConfirmRead = true;
        setReadingInProgress(true);
        // A scheduled read the scan held up is served by this one if it succeeds,
        // rather than firing straight afterwards for a second read of the meter. A miss
        // leaves it owed, so it still runs with its own retries after the cooldown.
        const int heldUpDateKey = m_pendingScheduledReadDateKey;
        if (heldUpDateKey != -1) m_isScheduledRead = true;
        const unsigned long successesBefore = m_successfulReads;
        m_publisher->publishStatusMessage("Confirming new calibration");
        performReading();
        if (heldUpDateKey != -1 && m_successfulReads != successesBefore)
        {
            m_lastScheduledReadDateKey = heldUpDateKey;
            m_pendingScheduledReadDateKey = -1;
        }
        return;
    }

    // initial_read_on_boot: one read once the clock is set. A scan holding the radio
    // returns above, so the request waits for it rather than being refused (#209).
    if (m_initialReadPending && !m_readingInProgress && m_timeProvider->isTimeSynced())
    {
        m_initialReadPending = false;
        triggerReading(false);
        return;
    }

    if (!m_bootScanAttempted && !m_readingInProgress && m_timeProvider->isTimeSynced() &&
        m_publisher != nullptr && m_publisher->isReady())
    {
        m_bootScanAttempted = true;
        if (shouldPerformAutoScan())
        {
            performFrequencyScan();
            return;
        }
    }

    // Check for pending retry
    if (m_retryCount > 0 && m_nextRetryTime > 0 && now >= m_nextRetryTime)
    {
        LOG_I("MeterReader", "Retry timer expired, attempting retry %d/%d",
              m_retryCount + 1, m_config->getMaxRetries());
        m_nextRetryTime = 0;
        performReading();
        return;
    }

    // Check schedule periodically
    if (now - m_lastScheduleCheck >= SCHEDULE_CHECK_INTERVAL_MS)
    {
        m_lastScheduleCheck = now;

        if (shouldPerformScheduledRead())
        {
            triggerReading(true);
        }

        // Roll Next Wake / Next Sleep forward once they pass, so they do not go
        // stale while the device waits days for its next read. Only a window
        // worked out against a set clock has next instants to refresh.
        if (m_haveWakeWindow && m_wakeWindow.espTimeValid && m_timeProvider->isTimeSynced() &&
            m_publisher != nullptr && m_publisher->isReady())
        {
            const time_t utcNow = m_timeProvider->getCurrentTime();
            if (utcNow >= m_nextWakeUtc || utcNow >= m_nextSleepUtc)
            {
                publishWakeWindow();
            }
        }
    }

    // Publish statistics periodically
    if (now - m_lastStatsPublish >= STATS_PUBLISH_INTERVAL_MS)
    {
        m_lastStatsPublish = now;
        if (m_publisher->isReady())
        {
            m_publisher->publishStatistics(m_totalReadAttempts, m_successfulReads, m_failedReads);
            m_publisher->publishFrequencyOffset(getFrequencyOffset());
            m_publisher->publishTunedFrequency(getTunedFrequency());
        }
    }
}

bool MeterReader::shouldPerformScheduledRead()
{
    // Honour the opt-out. Manual / on-demand reads bypass this method entirely,
    // so they remain available when scheduled readings are disabled.
    if (m_config->areScheduledReadingsDisabled())
        return false;

#ifdef USE_ESPHOME
    // In ESPHome builds, avoid scheduled reads until HA API is connected
    if (!m_haConnected)
    {
        return false;
    }
#endif

    // Don't trigger if time not synchronized
    if (!m_timeProvider->isTimeSynced())
    {
        return false;
    }

    // Check if in cooldown period after failures.
    // The flag, rather than a non-zero timestamp, is what marks the cooldown as
    // running: millis() legitimately returns 0 for the first millisecond after
    // boot, and a failure landing there must not skip the cooldown entirely.
    bool inCooldown = false;
    if (m_inCooldown)
    {
        unsigned long cooldown = m_config->getRetryCooldownMs();
        if (millis() - m_lastFailedAttempt < cooldown)
        {
            inCooldown = true;
        }
        else
        {
            // Cooldown expired, reset
            m_inCooldown = false;
            m_lastFailedAttempt = 0;
        }
    }

    // Get current local time
    time_t localTime = m_timeProvider->getLocalTime(m_config->getTimezoneOffsetMinutes());
    struct tm *ptm = gmtime(&localTime);
    if (!ptm)
    {
        return false;
    }

    // Check if today is a valid reading day
    bool isDayMatch = isReadingDayForConfiguredSchedule(ptm);
    bool isTimeMatch = (ptm->tm_hour == m_readHourLocal && ptm->tm_min == m_readMinuteLocal);

    // Fire once anywhere inside the scheduled minute, guarded to one read per day.
    // The schedule check only runs every SCHEDULE_CHECK_INTERVAL_MS, so keying the
    // trigger on tm_sec == 0 meant a blocking read or frequency scan that spanned
    // the exact :00 second made the reader miss the one-second window and skip the
    // whole day's read. Servicing the entire scheduled minute widens that window
    // 60x; the date-key guard keeps it to a single read per occurrence. (A loop
    // stall longer than the full scheduled minute can still miss it.)
    const int today = ScheduleManager::dateKey(ptm);

    // An occurrence owed by an earlier day is stale: that day is over.
    if (m_pendingScheduledReadDateKey != today)
        m_pendingScheduledReadDateKey = -1;

    const bool dueNow = isDayMatch && isTimeMatch;
    if ((!dueNow && m_pendingScheduledReadDateKey != today) || today == m_lastScheduledReadDateKey)
        return false;

    // A running scan owns the radio and triggerReading() would drop the read; a
    // cooldown after failures has to run out first; a read still retrying holds the
    // radio until its sequence ends. None of them latches the day. The occurrence is
    // remembered so it is still serviced when the blocker clears, even after the
    // scheduled minute has passed: a staged scan or a retry sequence easily outlasts
    // a minute and re-sampling the clock would then find no match.
    if (FrequencyManager::isScanInProgress() || inCooldown || m_readingInProgress)
    {
        m_pendingScheduledReadDateKey = today;
        return false;
    }

    m_pendingScheduledReadDateKey = -1;
    m_lastScheduledReadDateKey = today;
    // A scan that swept while the meter happened to be silent must not disable
    // recovery for good: only a successful read cleared this guard, so the drift
    // it exists to correct went unscanned from then on. Each scheduled occurrence
    // arms one fresh attempt, which keeps the per-cooldown scanning it prevents.
    m_autoScanAfterFailureDone = false;
    return true;
}

void MeterReader::triggerReading(bool isScheduled)
{
    if (!m_initialized) return;
    if (isRadioInUse())
    {
        LOG_W("everblu_meter", "Radio in use, skipping trigger");
        return;
    }
    if (m_readingInProgress)
    {
        LOG_W("everblu_meter", "Reading already in progress, skipping trigger");
        return;
    }

    // A running scan owns the radio and is stepped from loop(); starting a read
    // now would retune it mid-sweep.
    if (FrequencyManager::isScanInProgress())
    {
        LOG_W("everblu_meter", "Frequency scan in progress, skipping trigger");
        return;
    }

    m_isScheduledRead = isScheduled;
    setReadingInProgress(true);

    // Each scheduled reading arms one fresh recovery scan. With scheduled readings
    // disabled there are none, so a manual read arms it instead.
    if (m_config->areScheduledReadingsDisabled()) m_autoScanAfterFailureDone = false;

    LOG_I("everblu_meter", "Triggering %s reading...", isScheduled ? "scheduled" : "manual");

    performReading();
}

void MeterReader::performReading()
{
    // A log line or publish between here and the end of the exchange can press a
    // button on another meter, which would switch the reader and its calibration.
    RadioUse radioUse;
    if (!activateCallbackContext()) return;

    if (!m_publisher->isReady())
    {
        LOG_W("everblu_meter", "Publisher not ready, aborting read");
        setReadingInProgress(false);
        return;
    }

    // Publish status
    m_publisher->publishActiveReading(true);
    m_publisher->publishRadioState("Reading");

    // Increment attempt counter
    m_totalReadAttempts++;

    // Log current radio frequency for diagnostics
    float currentFreq = FrequencyManager::getTunedFrequency();
    float currentOffset = FrequencyManager::getOffset();

    LOG_I("everblu_meter", "Reading attempt %lu (retry %d/%d) at %.6f MHz (offset: %.3f kHz)",
          m_totalReadAttempts, m_retryCount, m_config->getMaxRetries(),
          currentFreq, currentOffset * 1000.0);

    // Perform actual meter read
    if (!radioInitCallback(getTunedFrequency()))
    {
        radioUse.release();
        s_radioConnected = false;
        handleFailedRead(ReadFailure::NotAttempted);
        // handleFailedRead() leaves the state as Reading or Idle, which reads as connected.
        // A recovery scan it started publishes its own state, which must stay visible.
        if (!m_scanInProgress) m_publisher->publishRadioState("unavailable");
        return;
    }
    s_radioConnected = true;
    struct tmeter_data meter_data = meterReadCallback();
    radioUse.release();

    // Validate data. An index of 0 and a read counter of 0 are both real values,
    // so only the failure code marks a failed read.
    if (meter_data.failure != ReadFailure::None)
    {
        handleFailedRead(meter_data.failure);
        return;
    }

    // Success!
    handleSuccessfulRead(meter_data);
}

void MeterReader::handleSuccessfulRead(const tmeter_data &data)
{
    LOG_I("everblu_meter", "Read successful!");

    // Reset retry state
    resetRetryState();
    m_inCooldown = false;

    // Allow a fresh failure-recovery frequency scan on the next failure streak
    m_autoScanAfterFailureDone = false;

    // Update statistics
    m_successfulReads++;
    m_lastErrorMessage = "None";
    m_publisher->publishError(m_lastErrorMessage);

    // Get timestamp
    char iso8601[32];
    time_t now = m_timeProvider->getCurrentTime();
    strftime(iso8601, sizeof(iso8601), "%FT%TZ", gmtime(&now));

    // Emit a concise, MQTT-style summary into the ESPHome log
    logReadableSummary(data, m_config);

    // gas_volume_divisor stays an override; say once if the meter disagrees.
    const int configuredDivisor = m_config->getGasVolumeDivisor();
    const VolumeScale scale = volumeScaleFor(&data, m_config->isMeterGas(), configuredDivisor);
    if (!m_gasDivisorWarningLogged && gasDivisorOverridesMeter(scale, m_config->isMeterGas(), configuredDivisor))
    {
        LOG_W("everblu_meter", "gas_volume_divisor %d differs from the meter's pulse value (divisor %lu); keeping %d",
              configuredDivisor, (unsigned long)scale.meterGasDivisor, configuredDivisor);
        m_gasDivisorWarningLogged = true;
    }

    // Publish meter data
    m_publisher->publishMeterReading(data, iso8601);

    // Wake window in real local time. An unset ESP clock is passed as 0 so the
    // helper falls back to the raw hours and leaves the offset unknown.
    // Opening after closing breaks protocol 6.1 (#247): those hours are not used
    // for scheduling, so the previous window and read time stay.
    const bool wakeHoursInOrder = data.time_start <= data.time_end;
    if (!wakeHoursInOrder)
    {
        LOG_W("everblu_meter", "Meter wake hours the wrong way round (opens %02d:00, closes %02d:00): not used for scheduling",
              data.time_start, data.time_end);
    }
    else
    {
        const time_t utcForWindow = m_timeProvider->isTimeSynced() ? now : 0;
        m_wakeWindow = MeterClock::compute(data.meter_time, data.time_start, data.time_end,
                                           utcForWindow, m_config->getTimezoneOffsetMinutes());
        m_haveWakeWindow = true;
        if (m_wakeWindow.offsetKnown())
        {
            LOG_I("everblu_meter", "Meter clock offset %ld min; wake window %02d:%02d-%02d:%02d local",
                  (long)m_wakeWindow.clockOffsetMinutes,
                  m_wakeWindow.wakeLocalMinute / 60, m_wakeWindow.wakeLocalMinute % 60,
                  m_wakeWindow.sleepLocalMinute / 60, m_wakeWindow.sleepLocalMinute % 60);
        }
        else
        {
            LOG_I("everblu_meter", "Meter clock offset unknown (%s); using raw wake window %02d:00-%02d:00",
                  m_wakeWindow.espTimeValid ? "no meter clock in frame" : "ESP time not set",
                  data.time_start, data.time_end);
        }
        publishWakeWindow();
    }

    if (wakeHoursInOrder && m_isScheduledRead && m_config->isAutoAlignReadingTime())
    {
        autoAlignToWakeWindow();
    }
    // As in the MQTT build: once a read succeeds, a later confirmation read after a
    // manual scan is not the scheduled read and must not align the read time again.
    m_isScheduledRead = false;

    // Published unconditionally: a reading that decoded no history must clear the
    // sensor rather than leave the previous reading's JSON in place.
    m_publisher->publishHistory(data.history, data.history_available);

    // Publish updated statistics
    m_publisher->publishStatistics(m_totalReadAttempts, m_successfulReads, m_failedReads);
    // This meter's own tuning: an automation on the reading may already have read another meter.
    m_publisher->publishFrequencyOffset(getFrequencyOffset());
    m_publisher->publishTunedFrequency(getTunedFrequency());

    // Update status
    m_publisher->publishActiveReading(false);
    m_publisher->publishRadioState("Idle");
    m_publisher->publishStatusMessage("Reading successful");

    setReadingInProgress(false);

    LOG_I("everblu_meter", "Data published successfully");
}

void MeterReader::publishWakeWindow()
{
    if (!m_haveWakeWindow || m_publisher == nullptr)
        return;

    m_nextWakeUtc = 0;
    m_nextSleepUtc = 0;
    if (m_wakeWindow.espTimeValid && m_timeProvider->isTimeSynced())
    {
        const time_t now = m_timeProvider->getCurrentTime();
        const int tz = m_config->getTimezoneOffsetMinutes();
        m_nextWakeUtc = MeterClock::nextOccurrenceUtc(m_wakeWindow.wakeLocalMinute, now, tz);
        m_nextSleepUtc = MeterClock::nextOccurrenceUtc(m_wakeWindow.sleepLocalMinute, now, tz);
    }

    m_publisher->publishWakeWindow(m_wakeWindow, m_nextWakeUtc, m_nextSleepUtc);
}

void MeterReader::getReadingTimeUtc(int &hourUtc, int &minuteUtc) const
{
    int utcMinute = (m_readHourLocal * 60 + m_readMinuteLocal - m_config->getTimezoneOffsetMinutes()) % (24 * 60);
    if (utcMinute < 0)
        utcMinute += 24 * 60;
    hourUtc = utcMinute / 60;
    minuteUtc = utcMinute % 60;
}

void MeterReader::autoAlignToWakeWindow()
{
    // Start from the configured read minute every time so repeated alignment
    // cannot keep adding the clock offset to the minute.
    int configuredHourLocal = 0;
    int configuredMinuteLocal = 0;
    const int tz = m_config->getTimezoneOffsetMinutes();
    ScheduleManager::localReadingTime(m_config->getReadHourUTC(), m_config->getReadMinuteUTC(), tz,
                                      configuredHourLocal, configuredMinuteLocal);

    const int aligned = ScheduleManager::alignedReadMinuteOfDay(
        m_wakeWindow.wakeLocalMinute, m_wakeWindow.sleepLocalMinute, configuredMinuteLocal,
        m_config->useAutoAlignMidpoint());
    if (aligned < 0)
    {
        LOG_W("everblu_meter", "Cannot auto-align: meter wake window is empty");
        return;
    }

    m_readHourLocal = aligned / 60;
    m_readMinuteLocal = aligned % 60;

    int utcHour = 0;
    int utcMinute = 0;
    getReadingTimeUtc(utcHour, utcMinute);

    char utcBuf[8];
    snprintf(utcBuf, sizeof(utcBuf), "%02d:%02d", utcHour, utcMinute);
    LOG_I("everblu_meter", "Auto-aligned reading time to %02d:%02d local (%s UTC)",
          m_readHourLocal, m_readMinuteLocal, utcBuf);

    m_publisher->publishMeterSettings(m_config->getMeterYear(), m_config->getMeterSerial(),
                                      m_config->getReadingSchedule(), utcBuf, m_config->getFrequency());
}

void MeterReader::handleFailedRead(ReadFailure reason)
{
    // The confirmation read after a scan is a single attempt: the retry sequence that
    // triggered the scan has already run, so a miss here ends the streak rather than
    // starting a fresh one against tuning that was just swept.
    const bool finalAttempt = m_postScanConfirmRead;
    m_postScanConfirmRead = false;
    // A refused request would be refused again on every retry and scan step.
    const bool sendRefused = reason == ReadFailure::SendRefused;

    LOG_W("everblu_meter", "Read failed (attempt %d/%d)%s",
          m_retryCount + 1, m_config->getMaxRetries(),
          read_failure_log_suffix(reason));

    // Remember the most informative symptom of the sequence: a run of corrupted
    // frames ending in one silent timeout is still an RF quality problem, so the
    // final message should not fall back to "no response".
    if (reason != ReadFailure::None && reason != ReadFailure::NoReply)
    {
        m_retryFailureReason = reason;
    }

    if (!finalAttempt && !sendRefused && m_retryCount < m_config->getMaxRetries() - 1)
    {
        // Schedule retry after delay.
        // The "Active Reading" sensor and the radio state are re-asserted on
        // every attempt but never cleared between them, so they don't drop to
        // idle mid-sequence and make the read look finished. They are cleared
        // only on final success or after max retries.
        // m_readingInProgress also stays true to keep the sequence atomic (the
        // retry timer in loop() calls performReading() directly, bypassing the
        // m_readingInProgress guard).
        m_retryCount++;
        m_nextRetryTime = millis() + RETRY_DELAY_MS;
        // Deliberately the symptom of THIS attempt, not the sticky
        // m_retryFailureReason: while a sequence is still running the user wants
        // to see what just happened. Only the final message below prefers the
        // most informative symptom of the whole sequence.
        m_lastErrorMessage = read_failure_message(reason, true);

        m_publisher->publishStatusMessage("Retry scheduled");
        m_publisher->publishError(m_lastErrorMessage);

        LOG_I("everblu_meter", "Retry %d/%d scheduled in %lu seconds",
              m_retryCount + 1, m_config->getMaxRetries(), RETRY_DELAY_MS / 1000);
    }
    else
    {
        // Max retries reached. A recovery scan's confirmation read ends a streak that
        // was already counted when the scan started.
        if (!(finalAttempt && m_scanIsRecovery)) m_failedReads++;
        m_inCooldown = true;
        m_lastFailedAttempt = millis();
        m_lastErrorMessage = read_failure_message(
            m_retryFailureReason != ReadFailure::None ? m_retryFailureReason : reason, false);

        m_publisher->publishError(m_lastErrorMessage);
        m_publisher->publishStatusMessage(sendRefused ? m_lastErrorMessage : "Failed after max retries");
        m_publisher->publishStatistics(m_totalReadAttempts, m_successfulReads, m_failedReads);
        m_publisher->publishFrequencyOffset(FrequencyManager::getOffset());
        m_publisher->publishActiveReading(false);
        m_publisher->publishRadioState("Idle");

        resetRetryState();
        setReadingInProgress(false);

        unsigned long cooldownSec = m_config->getRetryCooldownMs() / 1000;
        LOG_W("everblu_meter", "Entering cooldown period (%lu seconds)", cooldownSec);

        // When the meter cannot be reached after all retries, a drifted carrier
        // frequency (crystal offset) is a common cause. Automatically run a
        // frequency scan once per failure streak so users who never trigger a
        // manual scan still get recalibrated. The guard is reset by the next
        // successful read and by each scheduled reading (or each manual read while
        // scheduled readings are disabled), so we don't burn power scanning on every
        // cooldown when the meter is genuinely unreachable (e.g. dead battery).
        //
        // In multi-meter setups this always scans against THIS meter (the one
        // that just exhausted its retries) - activateCallbackContext() was set
        // for it at the start of performReading(), so the scan's RF responses
        // come from the same meter, not whichever meter last pressed a button.
        // finalAttempt means a scan has just finished, so sweeping again immediately
        // would only repeat what was measured seconds ago.
        if (!finalAttempt && !sendRefused && m_config->isAutoScanOnFailureEnabled() && !m_autoScanAfterFailureDone)
        {
            m_autoScanAfterFailureDone = true;
            m_scanIsRecovery = true;
            LOG_W("everblu_meter",
                  "Running automatic frequency scan for meter %02u-%06lu after failed reads... "
                  "(disable with auto_scan_on_failure / AUTO_SCAN_ON_FAILURE_ENABLED)",
                  m_config->getMeterYear(), (unsigned long) m_config->getMeterSerial());
            m_publisher->publishStatusMessage("Auto frequency scan after failed reads");
            m_offsetBeforeScan = FrequencyManager::getOffset();
            FrequencyManager::beginRecoveryScan(scanStatusCallback);
            m_scanInProgress = FrequencyManager::isScanInProgress();
        }
    }
}

void MeterReader::resetRetryState()
{
    m_retryCount = 0;
    m_nextRetryTime = 0;
    m_retryFailureReason = ReadFailure::None;
    m_postScanConfirmRead = false;
}

void MeterReader::stopReading()
{
    // A blocking RF transfer already in flight cannot be aborted mid-transaction;
    // this cancels any pending retry sequence and returns the reader to idle so
    // it stops retrying and won't start the next queued read.
    const bool wasActive = m_readingInProgress || m_retryCount > 0 || m_nextRetryTime > 0 || m_scanInProgress ||
                           m_postScanReadPending;

    resetRetryState();
    setReadingInProgress(false);
    m_postScanReadPending = false;

    // One CC1101 is shared, but each meter has its own Stop button. Only the meter
    // that started a scan can cancel it, so tell the user which button to press
    // instead of appearing to do nothing. This meter's own retries are still stopped;
    // the radio state is left to the scan.
    if (FrequencyManager::isScanInProgress() && !m_scanInProgress)
    {
        char message[96];
        if (s_active_reader && s_active_reader->m_config)
            snprintf(message, sizeof(message), "Scan belongs to meter %02u-%06lu - use that meter's Stop button",
                     s_active_reader->m_config->getMeterYear(),
                     (unsigned long) s_active_reader->m_config->getMeterSerial());
        else
            snprintf(message, sizeof(message), "Scan belongs to another meter - use that meter's Stop button");
        LOG_W("everblu_meter", "%s", message);
        if (m_publisher)
        {
            if (wasActive)
            {
                m_publisher->publishActiveReading(false);
                m_publisher->publishStatusMessage("Reading stopped");
                LOG_I("everblu_meter", "Reading stopped by user; pending retries cancelled");
            }
            m_publisher->publishError(message);
        }
        return;
    }

    // Also ask any in-progress deep frequency scan to bail at its next step
    // boundary (it cannot be interrupted within a single blocking step).
    if (m_scanInProgress) FrequencyManager::requestScanCancel();

    if (wasActive)
    {
        m_publisher->publishActiveReading(false);
        m_publisher->publishRadioState("Idle");
        m_publisher->publishStatusMessage("Reading stopped");
        LOG_I("everblu_meter", "Reading stopped by user; pending retries cancelled");
    }
    else
    {
        LOG_I("everblu_meter", "Stop requested but no reading was active");
    }
}

void MeterReader::performFrequencyScan(bool deep)
{
    if (!m_initialized)
    {
        LOG_W("everblu_meter", "Frequency scan ignored: meter reader not initialised");
        return;
    }
    if (FrequencyManager::isScanInProgress())
    {
        LOG_W("everblu_meter", "Frequency scan already running - ignoring request");
        return;
    }
    if (m_readingInProgress)
    {
        LOG_W("everblu_meter", "Frequency scan ignored: reading in progress");
        return;
    }
    if (isRadioInUse())
    {
        LOG_W("everblu_meter", "Frequency scan ignored: radio in use");
        return;
    }
    // Until the scan flag is set, a log line or publish could start another meter's read.
    RadioUse radioUse;

    if (!activateCallbackContext()) return;
    LOG_I("everblu_meter", "Starting frequency scan using meter %02u-%06lu (%s)...",
          m_config->getMeterYear(), (unsigned long) m_config->getMeterSerial(),
          m_config->isMeterGas() ? "gas" : "water");
    LOG_I("everblu_meter", "Scan centred on %.6f MHz (this meter is configured for %.6f MHz)",
          FrequencyManager::getBaseFrequency(), m_config->getFrequency());

    // Non-blocking: loop() steps the scan and publishes the result when it ends.
    m_offsetBeforeScan = FrequencyManager::getOffset();
    m_scanIsRecovery = false; // Asked for by the user, not owed a reading
    // A scheduled read that failed or was stopped left the flag set. The confirmation
    // read after this scan is the scheduled read only if one is owed (#261).
    m_isScheduledRead = false;
    if (deep)
        FrequencyManager::beginDeepFrequencyScan(FrequencyManager::WIDE_SCAN_RANGE_MHZ,
                                                 FrequencyManager::WIDE_SCAN_STEP_MHZ, scanStatusCallback);
    else
        FrequencyManager::beginRecoveryScan(scanStatusCallback);
    m_scanInProgress = FrequencyManager::isScanInProgress();

    if (m_publisher)
    {
        m_publisher->publishRadioState("Frequency Scanning");
        m_publisher->publishStatusMessage(deep ? "Deep frequency scan running" : "Frequency scan running");
    }
}

void MeterReader::resetFrequencyOffset()
{
    if (FrequencyManager::isScanInProgress() || m_readingInProgress || !m_initialized || isRadioInUse()) return;
    RadioUse radioUse;
    if (!activateCallbackContext()) return;

    LOG_I("everblu_meter", "Resetting frequency offset to 0");

    // Erase rather than store a zero, so the meter counts as uncalibrated again and
    // auto-scan and the stored-calibration quality guard both re-arm.
    if (!FrequencyManager::clearCalibration())
    {
        LOG_W("everblu_meter", "Could not erase stored calibration - offset left at %.3f kHz",
              FrequencyManager::getOffset() * 1000.0f);
        if (m_publisher) m_publisher->publishError("Frequency offset reset failed - storage write error");
        return;
    }

    // Reinitialize radio with base frequency
    float baseFrequency = FrequencyManager::getBaseFrequency();
    bool radio_ok = radioInitCallback(baseFrequency);
    radioUse.release();
    s_radioConnected = radio_ok;

    if (radio_ok)
    {
        LOG_I("everblu_meter", "Radio reinitialized with base frequency: %.6f MHz", baseFrequency);
    }
    else
    {
        LOG_E("everblu_meter", "Radio reinit failed at base frequency: %.6f MHz", baseFrequency);
    }

    // Publish the reset values
    if (m_publisher)
    {
        m_publisher->publishFrequencyOffset(0.0);
        m_publisher->publishTunedFrequency(baseFrequency);
    }
}

void MeterReader::scanStatusCallback(const char *state, const char *message)
{
    if (!s_active_reader || !s_active_reader->m_publisher) return;
    s_active_reader->m_publisher->publishStatusMessage(message);
    s_active_reader->m_publisher->publishRadioState(state);
}

void MeterReader::finishFrequencyScan()
{
    m_scanInProgress = false;
    // m_scanIsRecovery is kept: a failed confirmation read checks it.
    const bool recovery = m_scanIsRecovery;
    if (!m_publisher) return;
    const float offset = getFrequencyOffset();
    m_publisher->publishFrequencyOffset(offset);
    m_publisher->publishTunedFrequency(getTunedFrequency());

    // The scan reports a radio fault as "Error", but a radio that no longer retunes is
    // unavailable, which is the only state Radio Connected reads as off.
    if (!s_radioConnected) m_publisher->publishRadioState("unavailable");

    // Found means a candidate was verified against repeat decodes, so the meter answered.
    // A recovery scan still owes the read that provoked it, even when the tuning it
    // confirmed is the one already stored: a meter that went quiet and came back on the
    // same frequency would otherwise sit out the cooldown despite having just answered.
    // A scan the user asked for owes nothing, so there an unchanged offset queues nothing.
    if (FrequencyManager::lastScanOutcome() == FrequencyManager::ScanOutcome::Found &&
        (recovery || offset != m_offsetBeforeScan))
    {
        m_postScanReadPending = true;
        LOG_I("everblu_meter", "Scan verified %.6f MHz (offset %.3f kHz) - taking one confirmation read",
              getTunedFrequency(), offset * 1000.0);
    }
}

void MeterReader::getStatistics(unsigned long &totalAttempts, unsigned long &successfulReads,
                                unsigned long &failedReads) const
{
    totalAttempts = m_totalReadAttempts;
    successfulReads = m_successfulReads;
    failedReads = m_failedReads;
}

void MeterReader::setHAConnected(bool connected)
{
    m_haConnected = connected;
}

void MeterReader::publishReconnectState()
{
    if (!m_publisher) return;

    // Another meter's scan holds the shared radio too, so ask FrequencyManager.
    const bool scanning = FrequencyManager::isScanInProgress();
    // Stays true between retries, so a reconnect then still reports the read.
    const bool reading = m_readingInProgress;
    if (s_radioConnected)
    {
        // The radio-state sensor is shared, so another meter's read counts as well.
        const char *radioState = scanning ? "Frequency Scanning" : (s_readersReading > 0 ? "Reading" : "Idle");
        const bool ready = !scanning && !reading;
        LOG_D("everblu_meter", "Reconnect: radio state %s, status Ready and error None published: %d", radioState,
              ready);
        m_publisher->publishRadioState(radioState);
        if (ready)
        {
            m_publisher->publishStatusMessage("Ready");
            m_publisher->publishError("None");
        }
    }
    else
    {
        LOG_D("everblu_meter", "Reconnect: radio unavailable, state and status kept");
    }
    m_publisher->publishActiveReading(reading);
}

bool MeterReader::isReadingDayForConfiguredSchedule(const struct tm *ptm) const
{
    // Read the schedule live from this instance's config (multi-meter setups run
    // independent schedules) but defer the matching rules to the shared,
    // stateless helper so there is only one implementation of them.
    return ScheduleManager::matchesReadingDay(m_config->getReadingSchedule(), ptm);
}
