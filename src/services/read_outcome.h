/**
 * @file read_outcome.h
 * @brief What the MQTT build does after a meter read: retry, cooldown, recovery scan
 *
 * The decisions src/main.cpp makes around onUpdateData(), onScheduled() and the
 * end of a frequency scan, as pure functions so the host tests can cover them.
 * main.cpp keeps the globals, the MQTT publishing and the radio calls, and
 * passes the current values in. Header-only, like core/delayed_calls.h, so the
 * device build compiles the same code into main.cpp and gains no RAM.
 *
 * The ESPHome build makes the same decisions in MeterReader
 * (services/meter_reader.cpp), which has its own tests.
 */

#ifndef READ_OUTCOME_H
#define READ_OUTCOME_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "core/cc1101.h"

namespace ReadOutcome
{

/**
 * The main.cpp globals that carry a read sequence from one attempt to the next.
 * main.cpp builds one from its globals for each call, so the helpers below
 * change those globals directly; the tests build one from local variables.
 */
struct ReadState
{
    int &retry;                     // _retry: retries made in the running sequence
    bool &inCooldown;               // g_inCooldown
    unsigned long &lastFailedAttempt; // millis() when the cooldown started
    ReadFailure &sequenceFailure;   // g_retryFailureReason
    bool &autoScanAfterFailureDone; // this failure streak has had its recovery scan
    bool &postScanReadAttempted;    // this failure streak has had its post-scan read
    bool &isScheduledRead;          // the running sequence is the scheduled read
    bool &confirmationQueued;       // a post-scan confirmation read is queued
    bool &confirmingRecovery;       // the queued read confirms a recovery scan
};

/**
 * Start a read sequence: a scheduled read or a manual (or forced) trigger.
 * Each scheduled reading arms one fresh recovery scan and post-scan read: only
 * a successful read used to clear these, so a scan that swept while the meter
 * happened to be silent left the drift it exists to correct unscanned from
 * then on. With scheduled readings disabled each manual read arms them instead.
 * Every sequence says whether it is the scheduled read, as MeterReader does:
 * a manual read after a failed scheduled read must not auto-align the read time.
 */
inline void startReadSequence(const ReadState &state, bool scheduled, bool scheduledReadingsDisabled)
{
    if (scheduled || scheduledReadingsDisabled)
    {
        state.autoScanAfterFailureDone = false;
        state.postScanReadAttempted = false;
    }
    state.retry = 0;
    state.isScheduledRead = scheduled;
}

/** The confirmation flags onUpdateData() takes for one read, and whether it reads. */
struct ReadStart
{
    bool proceed;            // false: a frequency scan holds the radio, so no read
    bool confirmation;       // this is the confirmation read queued after a scan
    bool confirmingRecovery; // it confirms a recovery scan whose failure streak is already counted
};

/**
 * Take and clear both confirmation flags, whether or not the read goes ahead.
 * A confirmation dropped because a scan started must not hold up onScheduled()
 * for good, nor leave the next failed sequence marked as a recovery
 * confirmation whose streak was already counted (#238).
 */
inline ReadStart startRead(bool scanInProgress, bool &confirmationQueued, bool &confirmingRecovery)
{
    ReadStart start;
    start.confirmation = confirmationQueued;
    start.confirmingRecovery = confirmingRecovery;
    confirmationQueued = false;
    confirmingRecovery = false;
    start.proceed = !scanInProgress;
    return start;
}

/** A failed read attempt and the state it lands in. */
struct FailedAttempt
{
    ReadFailure failure;           // this attempt's failure
    ReadFailure sequenceFailure;   // most informative failure of the sequence so far
    int retry;                     // retries already made in this sequence
    int maxRetries;                // MAX_RETRIES
    bool confirmingRecovery;       // from ReadStart
    bool autoScanOnFailureEnabled; // AUTO_SCAN_ON_FAILURE_ENABLED
    bool autoScanAfterFailureDone; // this failure streak has had its recovery scan
};

/** What to do about a failed attempt. */
struct FailureDecision
{
    ReadFailure sequenceFailure; // new most informative failure of the sequence
    bool sendRefused;            // the send guard refused the request
    bool retry;                  // schedule another attempt; the fields below apply only when false
    bool countFailedRead;        // add one to the failed-reads counter
    bool startRecoveryScan;      // run the recovery scan for this failure streak
    const char *lastError;       // last_error text
    const char *statusMessage;   // status_message text
};

inline FailureDecision decideFailure(const FailedAttempt &attempt)
{
    FailureDecision decision;

    // Remember the most informative symptom of the sequence: a run of corrupted
    // frames ending in one silent timeout is still an RF quality problem, so the
    // final message should not fall back to "no response".
    decision.sequenceFailure = attempt.sequenceFailure;
    if (attempt.failure != ReadFailure::None && attempt.failure != ReadFailure::NoReply)
    {
        decision.sequenceFailure = attempt.failure;
    }

    // A request the send guard refused would be refused again on every retry.
    decision.sendRefused = attempt.failure == ReadFailure::SendRefused;
    decision.retry = attempt.retry < attempt.maxRetries - 1 && !decision.sendRefused;

    decision.countFailedRead = false;
    decision.startRecoveryScan = false;
    decision.lastError = nullptr;
    decision.statusMessage = nullptr;
    if (decision.retry) return decision;

    // A recovery confirmation's streak was counted when the scan started.
    decision.countFailedRead = !attempt.confirmingRecovery;
    decision.lastError = read_failure_message(
        decision.sequenceFailure != ReadFailure::None ? decision.sequenceFailure : attempt.failure, false);
    decision.statusMessage = decision.sendRefused ? decision.lastError
                                                  : "Failed after max retries, cooling down for 1 hour";
    // Once per failure streak: a drifted carrier is a common cause of a meter
    // that stops answering. A refused request never reached the radio.
    decision.startRecoveryScan = attempt.autoScanOnFailureEnabled && !attempt.autoScanAfterFailureDone &&
                                 !decision.sendRefused;
    return decision;
}

/**
 * last_error text while a sequence is still retrying: deliberately the symptom
 * of this attempt, not the sequence's most informative one, so the user sees
 * what just happened.
 *
 * @param attempt Retries made so far, including the one just scheduled
 */
inline void formatRetryError(char *buffer, size_t size, int attempt, int maxRetries, ReadFailure failure)
{
    snprintf(buffer, size, "Retry %d/%d - %s", attempt, maxRetries, read_failure_message(failure, true));
}

/** A successful confirmation read serves the scheduled read its scan held up. */
inline bool confirmationServesScheduledRead(bool confirmation, int pendingDateKey)
{
    return confirmation && pendingDateKey != -1;
}

/**
 * The scheduled read is due when its time has come or an earlier poll today
 * deferred it, and today's read has not run yet.
 *
 * @param pendingDateKey Date key of a deferred occurrence, already cleared if stale
 */
inline bool scheduledReadDue(bool dueNow, int pendingDateKey, int today, int lastServedDateKey)
{
    return (dueNow || pendingDateKey == today) && today != lastServedDateKey;
}

/** The cooldown after a failed sequence is still running. Unsigned arithmetic survives the millis() wrap. */
inline bool cooldownActive(bool inCooldown, uint32_t now, uint32_t lastFailedAttempt, uint32_t cooldownMs)
{
    return inCooldown && (now - lastFailedAttempt) < cooldownMs;
}

/**
 * Defer the scheduled read: a scan holds the radio, a queued confirmation read
 * will serve it or a read is still retrying and reading now would reset its
 * retry count.
 */
inline bool deferScheduledRead(bool scanInProgress, bool confirmationQueued, int retry)
{
    return scanInProgress || confirmationQueued || retry > 0;
}

/**
 * Queue a read once a scan ends. A scan started by a failed read owes that
 * reading once it has verified a tuning, even the one already stored, so a
 * meter that went quiet and came back on the same frequency does not wait out
 * the whole cooldown. Any other scan reads once if it changed the tuning.
 */
inline bool postScanReadOwed(bool scanRetryRead, bool postScanReadAttempted, float offset, float offsetBeforeScan,
                             bool scanFound)
{
    const bool owed = scanRetryRead ? !postScanReadAttempted : offset != offsetBeforeScan;
    return owed && scanFound;
}

} // namespace ReadOutcome

#endif // READ_OUTCOME_H
