/**
 * @file delayed_calls.h
 * @brief Fixed-size queue of one-shot delayed calls that is safe across the millis() wrap
 *
 * Replaces EspMQTTClient::executeDelayed() in the MQTT build. The library stores
 * millis() + delay and fires once that target is <= millis(), so a delay that
 * crosses the 2^32 wrap fires at once, and a call due just before the wrap waits
 * about 49.7 days if the loop stalls across it. Each call here keeps its start
 * time and fires once now - start >= delay, which unsigned subtraction keeps
 * correct across the wrap.
 *
 * The caller passes the current time, so the queue has no Arduino dependency and
 * the host tests can drive it. Storage is a fixed array: no heap use on ESP8266.
 */

#ifndef DELAYED_CALLS_H
#define DELAYED_CALLS_H

#include <stddef.h>
#include <stdint.h>

template <size_t Capacity>
class DelayedCalls
{
public:
    typedef void (*Callback)();

    /**
     * Queue callback to run once, delayMs after now.
     *
     * A callback that is already queued is not queued again: the pending call
     * still runs, at its original time. A callback may queue itself again while
     * it runs, because it leaves the queue before it is called.
     *
     * @return false only when the queue is full and the call was not queued.
     */
    bool schedule(uint32_t now, uint32_t delayMs, Callback callback)
    {
        for (size_t i = 0; i < count_; i++)
        {
            if (calls_[i].callback == callback) return true;
        }
        if (count_ >= Capacity) return false;
        calls_[count_].callback = callback;
        calls_[count_].start = now;
        calls_[count_].delay = delayMs;
        count_++;
        return true;
    }

    /**
     * Run the due calls in the order they were queued. now must not be earlier
     * than the time passed to schedule(). Calls queued by a callback wait for a
     * later service(), so a slow callback cannot make them look overdue against
     * this now.
     */
    void service(uint32_t now)
    {
        size_t pending = count_;
        size_t i = 0;
        while (i < pending)
        {
            if (now - calls_[i].start < calls_[i].delay)
            {
                i++;
                continue;
            }
            const Callback callback = calls_[i].callback;
            for (size_t j = i + 1; j < count_; j++)
            {
                calls_[j - 1] = calls_[j];
            }
            count_--;
            pending--;
            callback();
        }
    }

    size_t size() const { return count_; }

private:
    struct Call
    {
        Callback callback;
        uint32_t start;
        uint32_t delay;
    };

    Call calls_[Capacity] = {};
    size_t count_ = 0;
};

#endif // DELAYED_CALLS_H
