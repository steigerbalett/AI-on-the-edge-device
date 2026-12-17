#pragma once

#ifndef CLOCKROUNDSCHEDULER_H
#define CLOCKROUNDSCHEDULER_H

#include <cstdint>

/*
 * Rounds synchronized to the clock ([AutoTimer] SynchronizeToClock, idea from the T-FLOW branch of vozf17):
 * a round starts at every multiple of the interval on the wall clock (Unix time), shifted by TimeOffsetSeconds.
 * Interval 60 s -> hh:mm:00, 20 s -> :00 :20 :40, 15 min -> :00 :15 :30 :45.
 * A slot that was missed because the round took longer is skipped, the next one in the future is used.
 */
inline int64_t ClockRoundNextStartMs(int64_t nowMs, int64_t intervalMs, int64_t offsetMs)
{
    if (intervalMs <= 0) {
        return nowMs;
    }
    offsetMs %= intervalMs;
    if (offsetMs < 0) {
        offsetMs += intervalMs;
    }
    int64_t shifted = nowMs - offsetMs;
    int64_t slot = shifted / intervalMs;
    if (shifted % intervalMs < 0) {
        slot--;         // floor for times before the offset
    }
    return (slot + 1) * intervalMs + offsetMs;      // always strictly after now
}

#endif // CLOCKROUNDSCHEDULER_H
