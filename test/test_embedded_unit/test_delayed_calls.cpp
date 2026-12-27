/**
 * @file test_delayed_calls.cpp
 * @brief Tests for the wrap-safe delayed call queue in core/delayed_calls.h
 *
 * The MQTT build uses this queue for read retries, the scheduler's 500 ms poll
 * and the confirmation read after a scan. millis() wraps every 49.7 days, so the
 * cases below place calls either side of 2^32.
 *
 * Test registration lives in test_runner.cpp.
 */

#include <unity.h>

#include <stdint.h>

#include "core/delayed_calls.h"

namespace
{
    DelayedCalls<4> *s_queue = nullptr;
    uint32_t s_now = 0;
    int s_firstRuns = 0;
    int s_secondRuns = 0;
    int s_order[4];
    int s_orderCount = 0;

    void reset(DelayedCalls<4> &queue, uint32_t now)
    {
        s_queue = &queue;
        s_now = now;
        s_firstRuns = 0;
        s_secondRuns = 0;
        s_orderCount = 0;
    }

    void first()
    {
        s_firstRuns++;
        s_order[s_orderCount++] = 1;
    }

    void second()
    {
        s_secondRuns++;
        s_order[s_orderCount++] = 2;
    }

    // Re-queues itself like the scheduler's poll chain.
    void poll()
    {
        s_firstRuns++;
        s_queue->schedule(s_now, 500, poll);
    }
}

void test_delayed_call_fires_after_the_delay_not_before(void)
{
    DelayedCalls<4> queue;
    reset(queue, 1000);
    TEST_ASSERT_TRUE(queue.schedule(1000, 5000, first));

    queue.service(1000);
    queue.service(5999);
    TEST_ASSERT_EQUAL(0, s_firstRuns);

    queue.service(6000);
    TEST_ASSERT_EQUAL(1, s_firstRuns);
    TEST_ASSERT_EQUAL(0u, queue.size());

    queue.service(20000);
    TEST_ASSERT_EQUAL(1, s_firstRuns);
}

void test_delayed_call_across_the_wrap_waits_for_the_delay(void)
{
    // millis() + 500 overflows to 0xF4. Compared against the target, the call
    // would fire straight away.
    const uint32_t start = 0xFFFFFF00u;
    DelayedCalls<4> queue;
    reset(queue, start);
    queue.schedule(start, 500, first);

    queue.service(start + 1);
    queue.service(start + 499);
    TEST_ASSERT_EQUAL(0, s_firstRuns);

    queue.service(start + 500);
    TEST_ASSERT_EQUAL(1, s_firstRuns);
}

void test_delayed_call_due_before_the_wrap_fires_after_a_stall_across_it(void)
{
    // Due at 0xFFFFFDF4, but the loop is busy until millis() has wrapped to 0x100.
    // Compared against the target, the call would wait another 49.7 days.
    const uint32_t start = 0xFFFFFC00u;
    DelayedCalls<4> queue;
    reset(queue, start);
    queue.schedule(start, 500, first);

    queue.service(start + 16);
    TEST_ASSERT_EQUAL(0, s_firstRuns);

    queue.service(0x100u);
    TEST_ASSERT_EQUAL(1, s_firstRuns);
}

void test_delayed_call_can_queue_itself_again(void)
{
    DelayedCalls<4> queue;
    reset(queue, 0);
    queue.schedule(0, 500, poll);

    // The callback runs late: millis() has reached 1200 when it queues itself
    // again. The pass that started at 500 must leave that call alone.
    s_now = 1200;
    queue.service(500);
    TEST_ASSERT_EQUAL(1, s_firstRuns);
    TEST_ASSERT_EQUAL(1u, queue.size());

    queue.service(1699);
    TEST_ASSERT_EQUAL(1, s_firstRuns);
    queue.service(1700);
    TEST_ASSERT_EQUAL(2, s_firstRuns);
    TEST_ASSERT_EQUAL(1u, queue.size());
}

void test_delayed_calls_run_in_queue_order_and_once_each(void)
{
    DelayedCalls<4> queue;
    reset(queue, 0);
    queue.schedule(0, 2000, second);
    queue.schedule(0, 500, first);
    // A second request for a pending callback does not add another run.
    TEST_ASSERT_TRUE(queue.schedule(100, 500, second));
    TEST_ASSERT_EQUAL(2u, queue.size());

    queue.service(5000);
    TEST_ASSERT_EQUAL(1, s_firstRuns);
    TEST_ASSERT_EQUAL(1, s_secondRuns);
    TEST_ASSERT_EQUAL(2, s_orderCount);
    TEST_ASSERT_EQUAL(2, s_order[0]);
    TEST_ASSERT_EQUAL(1, s_order[1]);
}

void test_delayed_calls_report_a_full_queue(void)
{
    DelayedCalls<1> queue;
    TEST_ASSERT_TRUE(queue.schedule(0, 500, first));
    TEST_ASSERT_FALSE(queue.schedule(0, 500, second));
    TEST_ASSERT_EQUAL(1u, queue.size());
}
