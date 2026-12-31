/**
 * @file test_read_outcome.cpp
 * @brief Tests for the MQTT build's decisions after a read (services/read_outcome.h)
 *
 * src/main.cpp itself does not build on the host, so these cover the retry,
 * cooldown, recovery-scan and scheduled-read decisions it takes from
 * read_outcome.h. The ESPHome build's MeterReader is tested separately in
 * test_native_meter_reader.
 *
 * Test registration lives in test_runner.cpp.
 */

#include <unity.h>

#include "services/read_outcome.h"

using ReadOutcome::FailedAttempt;
using ReadOutcome::FailureDecision;

static const char *const COOLDOWN_STATUS = "Failed after max retries, cooling down for 1 hour";

static FailedAttempt failedAttempt(ReadFailure failure, int retry, int maxRetries)
{
    FailedAttempt attempt;
    attempt.failure = failure;
    attempt.sequenceFailure = ReadFailure::None;
    attempt.retry = retry;
    attempt.maxRetries = maxRetries;
    attempt.confirmingRecovery = false;
    attempt.autoScanOnFailureEnabled = true;
    attempt.autoScanAfterFailureDone = false;
    return attempt;
}

// Feeds the same failure back the way onUpdateData() does and counts the attempts.
static int attemptsUntilGivingUp(ReadFailure failure, int maxRetries)
{
    FailedAttempt attempt = failedAttempt(failure, 0, maxRetries);
    int attempts = 1;
    while (true)
    {
        const FailureDecision decision = ReadOutcome::decideFailure(attempt);
        if (!decision.retry) return attempts;
        attempt.sequenceFailure = decision.sequenceFailure;
        attempt.retry++;
        attempts++;
        if (attempts > maxRetries + 1) return attempts;
    }
}

// Stand-ins for the main.cpp globals that ReadOutcome::ReadState refers to.
struct MqttGlobals
{
    int retry = 0;
    bool inCooldown = false;
    unsigned long lastFailedAttempt = 0;
    ReadFailure sequenceFailure = ReadFailure::None;
    bool autoScanAfterFailureDone = false;
    bool postScanReadAttempted = false;
    bool isScheduledRead = false;
    bool confirmationQueued = false;
    bool confirmingRecovery = false;

    ReadOutcome::ReadState state()
    {
        return {retry, inCooldown, lastFailedAttempt, sequenceFailure, autoScanAfterFailureDone,
                postScanReadAttempted, isScheduledRead, confirmationQueued, confirmingRecovery};
    }
};

void test_read_outcome_manual_read_after_a_failed_scheduled_read_is_not_scheduled(void)
{
    // A scheduled read that failed all its retries leaves the flag set.
    MqttGlobals globals;
    ReadOutcome::startReadSequence(globals.state(), true, false);
    TEST_ASSERT_TRUE(globals.isScheduledRead);

    // A manual or forced read is not the scheduled read, so it must not auto-align the read time.
    ReadOutcome::startReadSequence(globals.state(), false, false);
    TEST_ASSERT_FALSE(globals.isScheduledRead);
}

void test_read_outcome_read_sequence_start_resets_the_retry_count(void)
{
    MqttGlobals globals;
    globals.retry = 3;
    ReadOutcome::startReadSequence(globals.state(), false, false);
    TEST_ASSERT_EQUAL_INT(0, globals.retry);

    globals.retry = 3;
    ReadOutcome::startReadSequence(globals.state(), true, false);
    TEST_ASSERT_EQUAL_INT(0, globals.retry);
}

void test_read_outcome_read_sequence_start_arms_one_recovery_scan(void)
{
    // Each scheduled reading arms a fresh recovery scan and post-scan read.
    MqttGlobals globals;
    globals.autoScanAfterFailureDone = true;
    globals.postScanReadAttempted = true;
    ReadOutcome::startReadSequence(globals.state(), true, false);
    TEST_ASSERT_FALSE(globals.autoScanAfterFailureDone);
    TEST_ASSERT_FALSE(globals.postScanReadAttempted);

    // A manual read does not, unless scheduled readings are disabled.
    globals.autoScanAfterFailureDone = true;
    globals.postScanReadAttempted = true;
    ReadOutcome::startReadSequence(globals.state(), false, false);
    TEST_ASSERT_TRUE(globals.autoScanAfterFailureDone);
    TEST_ASSERT_TRUE(globals.postScanReadAttempted);

    ReadOutcome::startReadSequence(globals.state(), false, true);
    TEST_ASSERT_FALSE(globals.autoScanAfterFailureDone);
    TEST_ASSERT_FALSE(globals.postScanReadAttempted);
}

void test_read_outcome_send_refused_ends_after_one_attempt(void)
{
    const FailureDecision decision = ReadOutcome::decideFailure(failedAttempt(ReadFailure::SendRefused, 0, 5));

    TEST_ASSERT_TRUE(decision.sendRefused);
    TEST_ASSERT_FALSE(decision.retry);
    TEST_ASSERT_FALSE(decision.startRecoveryScan);
    TEST_ASSERT_TRUE(decision.countFailedRead);
    TEST_ASSERT_EQUAL_INT(1, attemptsUntilGivingUp(ReadFailure::SendRefused, 5));
}

void test_read_outcome_crc_failure_retries_up_to_max_retries(void)
{
    TEST_ASSERT_EQUAL_INT(1, attemptsUntilGivingUp(ReadFailure::CrcFailed, 1));
    TEST_ASSERT_EQUAL_INT(3, attemptsUntilGivingUp(ReadFailure::CrcFailed, 3));

    TEST_ASSERT_TRUE(ReadOutcome::decideFailure(failedAttempt(ReadFailure::CrcFailed, 1, 3)).retry);
    TEST_ASSERT_FALSE(ReadOutcome::decideFailure(failedAttempt(ReadFailure::CrcFailed, 2, 3)).retry);
}

void test_read_outcome_recovery_scan_only_ends_an_enabled_streak_once(void)
{
    // Still retrying: no scan yet.
    TEST_ASSERT_FALSE(ReadOutcome::decideFailure(failedAttempt(ReadFailure::NoReply, 1, 3)).startRecoveryScan);

    // The final attempt of the sequence starts it.
    FailedAttempt attempt = failedAttempt(ReadFailure::NoReply, 2, 3);
    TEST_ASSERT_TRUE(ReadOutcome::decideFailure(attempt).startRecoveryScan);

    attempt.autoScanOnFailureEnabled = false;
    TEST_ASSERT_FALSE(ReadOutcome::decideFailure(attempt).startRecoveryScan);

    attempt.autoScanOnFailureEnabled = true;
    attempt.autoScanAfterFailureDone = true;
    TEST_ASSERT_FALSE(ReadOutcome::decideFailure(attempt).startRecoveryScan);
}

void test_read_outcome_recovery_confirmation_is_not_counted_again(void)
{
    // The confirmation read gets one attempt: main.cpp queues it with retry = max - 1.
    FailedAttempt attempt = failedAttempt(ReadFailure::NoReply, 4, 5);
    TEST_ASSERT_TRUE(ReadOutcome::decideFailure(attempt).countFailedRead);

    attempt.confirmingRecovery = true;
    const FailureDecision decision = ReadOutcome::decideFailure(attempt);
    TEST_ASSERT_FALSE(decision.retry);
    TEST_ASSERT_FALSE(decision.countFailedRead);

    // A retrying attempt is never counted.
    TEST_ASSERT_FALSE(ReadOutcome::decideFailure(failedAttempt(ReadFailure::NoReply, 0, 5)).countFailedRead);
}

void test_read_outcome_start_clears_both_confirmation_flags_together(void)
{
    // #238: a scan holding the radio drops the read but still clears both flags.
    bool queued = true;
    bool confirming = true;
    ReadOutcome::ReadStart start = ReadOutcome::startRead(true, queued, confirming);
    TEST_ASSERT_FALSE(start.proceed);
    TEST_ASSERT_TRUE(start.confirmation);
    TEST_ASSERT_TRUE(start.confirmingRecovery);
    TEST_ASSERT_FALSE(queued);
    TEST_ASSERT_FALSE(confirming);

    queued = true;
    confirming = false;
    start = ReadOutcome::startRead(false, queued, confirming);
    TEST_ASSERT_TRUE(start.proceed);
    TEST_ASSERT_TRUE(start.confirmation);
    TEST_ASSERT_FALSE(start.confirmingRecovery);
    TEST_ASSERT_FALSE(queued);

    queued = false;
    confirming = true;
    start = ReadOutcome::startRead(false, queued, confirming);
    TEST_ASSERT_FALSE(start.confirmation);
    TEST_ASSERT_TRUE(start.confirmingRecovery);
    TEST_ASSERT_FALSE(confirming);
}

void test_read_outcome_status_text_for_each_outcome(void)
{
    char buffer[128];
    ReadOutcome::formatRetryError(buffer, sizeof(buffer), 1, 5, ReadFailure::CrcFailed);
    TEST_ASSERT_EQUAL_STRING("Retry 1/5 - Corrupted frame received - failed CRC (weak signal or frequency offset)", buffer);

    // While retrying there is no final text.
    const FailureDecision retrying = ReadOutcome::decideFailure(failedAttempt(ReadFailure::CrcFailed, 0, 5));
    TEST_ASSERT_NULL(retrying.lastError);
    TEST_ASSERT_NULL(retrying.statusMessage);

    const FailureDecision silent = ReadOutcome::decideFailure(failedAttempt(ReadFailure::NoReply, 4, 5));
    TEST_ASSERT_EQUAL_STRING("No meter response after max retries - check distance and meter Year/Serial",
                             silent.lastError);
    TEST_ASSERT_EQUAL_STRING(COOLDOWN_STATUS, silent.statusMessage);

    const FailureDecision corrupted = ReadOutcome::decideFailure(failedAttempt(ReadFailure::CrcFailed, 4, 5));
    TEST_ASSERT_EQUAL_STRING("Corrupted frames after max retries - improve signal or run a frequency scan",
                             corrupted.lastError);
    TEST_ASSERT_EQUAL_STRING(COOLDOWN_STATUS, corrupted.statusMessage);

    const FailureDecision refused = ReadOutcome::decideFailure(failedAttempt(ReadFailure::SendRefused, 0, 5));
    TEST_ASSERT_EQUAL_STRING("Request blocked by send guard: firmware bug, report it", refused.lastError);
    TEST_ASSERT_EQUAL_STRING(refused.lastError, refused.statusMessage);
}

void test_read_outcome_final_error_keeps_the_most_informative_failure(void)
{
    // A CRC failure earlier in the sequence outlives a final silent attempt.
    FailedAttempt attempt = failedAttempt(ReadFailure::NoReply, 4, 5);
    attempt.sequenceFailure = ReadFailure::CrcFailed;
    const FailureDecision decision = ReadOutcome::decideFailure(attempt);
    TEST_ASSERT_EQUAL_INT((int)ReadFailure::CrcFailed, (int)decision.sequenceFailure);
    TEST_ASSERT_EQUAL_STRING("Corrupted frames after max retries - improve signal or run a frequency scan",
                             decision.lastError);

    // Any other failure replaces it.
    attempt.failure = ReadFailure::ParseRejected;
    TEST_ASSERT_EQUAL_INT((int)ReadFailure::ParseRejected, (int)ReadOutcome::decideFailure(attempt).sequenceFailure);
}

void test_read_outcome_scheduled_read_due_and_deferrals(void)
{
    const int today = 20261230;
    const int yesterday = 20261229;

    TEST_ASSERT_TRUE(ReadOutcome::scheduledReadDue(true, -1, today, yesterday));
    TEST_ASSERT_TRUE(ReadOutcome::scheduledReadDue(false, today, today, yesterday));
    TEST_ASSERT_FALSE(ReadOutcome::scheduledReadDue(false, -1, today, yesterday));
    TEST_ASSERT_FALSE(ReadOutcome::scheduledReadDue(true, -1, today, today));
    TEST_ASSERT_FALSE(ReadOutcome::scheduledReadDue(false, today, today, today));

    TEST_ASSERT_FALSE(ReadOutcome::deferScheduledRead(false, false, 0));
    TEST_ASSERT_TRUE(ReadOutcome::deferScheduledRead(true, false, 0));
    TEST_ASSERT_TRUE(ReadOutcome::deferScheduledRead(false, true, 0));
    TEST_ASSERT_TRUE(ReadOutcome::deferScheduledRead(false, false, 1));

    TEST_ASSERT_TRUE(ReadOutcome::confirmationServesScheduledRead(true, today));
    TEST_ASSERT_FALSE(ReadOutcome::confirmationServesScheduledRead(true, -1));
    TEST_ASSERT_FALSE(ReadOutcome::confirmationServesScheduledRead(false, today));
}

void test_read_outcome_cooldown_holds_for_its_length_across_the_wrap(void)
{
    const uint32_t hour = 3600000UL;

    TEST_ASSERT_TRUE(ReadOutcome::cooldownActive(true, 1000, 1000, hour));
    TEST_ASSERT_TRUE(ReadOutcome::cooldownActive(true, 1000 + hour - 1, 1000, hour));
    TEST_ASSERT_FALSE(ReadOutcome::cooldownActive(true, 1000 + hour, 1000, hour));
    TEST_ASSERT_FALSE(ReadOutcome::cooldownActive(false, 1000, 1000, hour));

    // A failure at millis() 0 still starts a cooldown, and one just before the
    // wrap still holds on both sides of it, including where the deadline wraps
    // but the clock has not yet.
    TEST_ASSERT_TRUE(ReadOutcome::cooldownActive(true, 0, 0, hour));
    TEST_ASSERT_TRUE(ReadOutcome::cooldownActive(true, 0xFFFFFF80UL, 0xFFFFFF00UL, hour));
    TEST_ASSERT_TRUE(ReadOutcome::cooldownActive(true, 1000, 0xFFFFFF00UL, hour));
}

void test_read_outcome_post_scan_read_owed(void)
{
    // A scan started by a failed read owes one read once it finds the meter, even on the same offset.
    TEST_ASSERT_TRUE(ReadOutcome::postScanReadOwed(true, false, 0.01f, 0.01f, true));
    TEST_ASSERT_FALSE(ReadOutcome::postScanReadOwed(true, true, 0.02f, 0.01f, true));
    TEST_ASSERT_FALSE(ReadOutcome::postScanReadOwed(true, false, 0.01f, 0.01f, false));

    // Any other scan reads only when it moved the offset.
    TEST_ASSERT_TRUE(ReadOutcome::postScanReadOwed(false, false, 0.02f, 0.01f, true));
    TEST_ASSERT_FALSE(ReadOutcome::postScanReadOwed(false, false, 0.01f, 0.01f, true));
    TEST_ASSERT_FALSE(ReadOutcome::postScanReadOwed(false, false, 0.02f, 0.01f, false));
}

void test_read_outcome_failed_sequence_enters_cooldown(void)
{
    MqttGlobals globals;
    globals.retry = 4;
    globals.sequenceFailure = ReadFailure::CrcFailed;
    globals.isScheduledRead = true;
    ReadOutcome::enterCooldown(globals.state(), 12345);

    TEST_ASSERT_TRUE(globals.inCooldown);
    TEST_ASSERT_EQUAL_UINT32(12345, globals.lastFailedAttempt);
    TEST_ASSERT_EQUAL_INT(0, globals.retry);
    TEST_ASSERT_EQUAL_INT((int)ReadFailure::None, (int)globals.sequenceFailure);
    // A recovery scan's confirmation read can still serve this scheduled read.
    TEST_ASSERT_TRUE(globals.isScheduledRead);

    // A failure at millis() 0 is still a cooldown.
    MqttGlobals atBoot;
    ReadOutcome::enterCooldown(atBoot.state(), 0);
    TEST_ASSERT_TRUE(atBoot.inCooldown);
}

void test_read_outcome_success_resets_the_sequence(void)
{
    MqttGlobals globals;
    globals.retry = 2;
    globals.inCooldown = true;
    globals.lastFailedAttempt = 777;
    globals.sequenceFailure = ReadFailure::NoReply;
    globals.autoScanAfterFailureDone = true;
    globals.postScanReadAttempted = true;
    globals.isScheduledRead = true;
    ReadOutcome::finishSuccessfulRead(globals.state());

    TEST_ASSERT_EQUAL_INT(0, globals.retry);
    TEST_ASSERT_FALSE(globals.inCooldown);
    TEST_ASSERT_EQUAL_UINT32(0, globals.lastFailedAttempt);
    TEST_ASSERT_EQUAL_INT((int)ReadFailure::None, (int)globals.sequenceFailure);
    TEST_ASSERT_FALSE(globals.autoScanAfterFailureDone);
    TEST_ASSERT_FALSE(globals.postScanReadAttempted);
    TEST_ASSERT_FALSE(globals.isScheduledRead);
}

void test_read_outcome_scheduled_read_clears_an_expired_cooldown(void)
{
    MqttGlobals globals;
    globals.inCooldown = true;
    globals.lastFailedAttempt = 777;
    ReadOutcome::clearCooldown(globals.state());
    TEST_ASSERT_FALSE(globals.inCooldown);
    TEST_ASSERT_EQUAL_UINT32(0, globals.lastFailedAttempt);
}

void test_read_outcome_confirmation_read_after_a_recovery_scan(void)
{
    const int today = 20261230;
    MqttGlobals globals;
    globals.inCooldown = true;
    globals.lastFailedAttempt = 777;
    ReadOutcome::queueConfirmationRead(globals.state(), true, today, 5);

    TEST_ASSERT_TRUE(globals.postScanReadAttempted);
    TEST_ASSERT_TRUE(globals.confirmingRecovery);
    TEST_ASSERT_TRUE(globals.autoScanAfterFailureDone);
    TEST_ASSERT_FALSE(globals.inCooldown);
    TEST_ASSERT_EQUAL_UINT32(0, globals.lastFailedAttempt);
    TEST_ASSERT_TRUE(globals.isScheduledRead);
    TEST_ASSERT_TRUE(globals.confirmationQueued);
    // One attempt: decideFailure() gives up at retry == maxRetries - 1.
    TEST_ASSERT_EQUAL_INT(4, globals.retry);

    // After a failed scheduled read the day is already served, so nothing is owed,
    // but the confirmation read is still that scheduled read and keeps its flag.
    MqttGlobals afterScheduled;
    afterScheduled.isScheduledRead = true;
    ReadOutcome::queueConfirmationRead(afterScheduled.state(), true, -1, 5);
    TEST_ASSERT_TRUE(afterScheduled.isScheduledRead);
}

void test_read_outcome_confirmation_read_after_a_manual_scan(void)
{
    // A manual scan that moved the offset: no streak to mark and no scheduled read owed.
    MqttGlobals globals;
    globals.confirmingRecovery = true;
    ReadOutcome::queueConfirmationRead(globals.state(), false, -1, 1);

    TEST_ASSERT_FALSE(globals.postScanReadAttempted);
    TEST_ASSERT_FALSE(globals.confirmingRecovery);
    TEST_ASSERT_TRUE(globals.autoScanAfterFailureDone);
    TEST_ASSERT_FALSE(globals.isScheduledRead);
    TEST_ASSERT_TRUE(globals.confirmationQueued);
    TEST_ASSERT_EQUAL_INT(0, globals.retry);
}

void test_read_outcome_manual_scan_after_a_failed_scheduled_read_is_not_scheduled(void)
{
    // #261: a scheduled read that failed or was stopped leaves the flag set with
    // nothing owed. A later manual scan's confirmation read is not that scheduled
    // read, so it must not auto-align the read time.
    MqttGlobals globals;
    globals.isScheduledRead = true;
    ReadOutcome::queueConfirmationRead(globals.state(), false, -1, 1);
    TEST_ASSERT_FALSE(globals.isScheduledRead);

    // A scheduled read the manual scan held up is still owed: the confirmation read serves it.
    MqttGlobals owed;
    ReadOutcome::queueConfirmationRead(owed.state(), false, 20261230, 1);
    TEST_ASSERT_TRUE(owed.isScheduledRead);
}

void test_read_outcome_stale_pending_date_key_is_dropped(void)
{
    TEST_ASSERT_EQUAL_INT(20261230, ReadOutcome::livePendingDateKey(20261230, 20261230));
    TEST_ASSERT_EQUAL_INT(-1, ReadOutcome::livePendingDateKey(20261229, 20261230));
    // Only after the clock went back, for example an NTP correction across midnight.
    TEST_ASSERT_EQUAL_INT(-1, ReadOutcome::livePendingDateKey(20261231, 20261230));
    TEST_ASSERT_EQUAL_INT(-1, ReadOutcome::livePendingDateKey(-1, 20261230));
}

void test_read_outcome_busy_commands_are_refused_with_a_reason(void)
{
    TEST_ASSERT_EQUAL_STRING("Busy: frequency scan in progress", ReadOutcome::busyReason(true, false, 0));
    TEST_ASSERT_EQUAL_STRING("Busy: frequency scan in progress", ReadOutcome::busyReason(true, true, 2));
    TEST_ASSERT_EQUAL_STRING("Busy: read retries in progress", ReadOutcome::busyReason(false, true, 2));
    // Read commands are not held up by retries.
    TEST_ASSERT_NULL(ReadOutcome::busyReason(false, false, 2));
    TEST_ASSERT_NULL(ReadOutcome::busyReason(false, true, 0));

    TEST_ASSERT_FALSE(ReadOutcome::radioBusy(false, 0));
    TEST_ASSERT_TRUE(ReadOutcome::radioBusy(true, 0));
    TEST_ASSERT_TRUE(ReadOutcome::radioBusy(false, 1));
}

void test_read_outcome_reconnect_states(void)
{
    TEST_ASSERT_EQUAL_STRING("false", ReadOutcome::reconnectActiveReading(0));
    TEST_ASSERT_EQUAL_STRING("true", ReadOutcome::reconnectActiveReading(1));

    TEST_ASSERT_EQUAL_STRING("unavailable", ReadOutcome::reconnectRadioState(false, true, 1));
    TEST_ASSERT_EQUAL_STRING("Frequency Scanning", ReadOutcome::reconnectRadioState(true, true, 1));
    TEST_ASSERT_EQUAL_STRING("Reading", ReadOutcome::reconnectRadioState(true, false, 1));
    TEST_ASSERT_EQUAL_STRING("Idle", ReadOutcome::reconnectRadioState(true, false, 0));
}
