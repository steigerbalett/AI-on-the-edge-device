#pragma once

#ifndef VALUEGUARD_H
#define VALUEGUARD_H

#include <algorithm>
#include <cmath>
#include <limits>

/*
 * Self-healing value check for one number (<NUMBER>.ValueGuard, idea from the fork of Grrzzz, own implementation).
 * Runtime state only, nothing is stored.
 *
 * The max. rate check alone has a gap: a misread value that is larger than the real value but still below the
 * max. rate is taken over and becomes the previous value. Every correct reading after it is "Neg. Rate" and is
 * discarded until the meter has caught up, which can take hours or days.
 *
 * 1. Hold: an increase much larger than the recent flow (rate) is not taken over at once. The following readings
 *    must confirm it (they must not fall back). Until then the previous value stays. A real start of a large flow
 *    is only delayed by two rounds, the value is not lost.
 * 2. Rollback: if such a jump was taken over anyway and the following readings stay consistently slightly below it
 *    (but not below the value before the jump), the jump was the misreading: the readings are taken over again.
 *
 * 3. History: the last 20 accepted readings (time, value) give the trend (median of the slopes between all pairs,
 *    robust against single misreadings) and the largest recent rate. They define what a "large step" is.
 * 4. Resync (<NUMBER>.AcceptAfterRejects, default 20): if that many readings in a row are rejected but agree with each
 *    other, the reading is taken over anyway. A misread previous value can no longer block all following readings.
 *
 * Hold and rollback are only active with the max. rate check (allowedDelta > 0). No dependencies, so that it can be
 * tested on the host.
 */
class ValueGuard {
  public:
    enum Result {
        ACCEPT,                     // normal reading
        ACCEPT_AFTER_CONFIRM,       // large step, confirmed by the following readings
        ACCEPT_OUTLIER_DISCARDED,   // normal reading, a held large step was a misreading and is dropped
        HOLD_NEW,                   // large step, first reading: keep the previous value
        HOLD_PENDING                // large step, waiting for confirmation: keep the previous value
    };

    static constexpr int CONFIRM_READINGS = 3;          // readings that must agree on a large step (incl. the first)
    static constexpr int ROLLBACK_READINGS = 5;         // consistent readings below a taken-over jump to roll it back
    static constexpr int JUMP_WATCH_READINGS = 10;      // normal readings after which a taken-over jump counts as correct
    static constexpr int HISTORY = 20;                  // accepted readings kept for the trend
    static constexpr double RATE_FACTOR = 3.0;          // a step larger than this times the recent rate is a jump
    static constexpr double FLOOR_SHARE = 0.25;         // smallest jump: share of the step the max. rate allows
    static constexpr double TOLERANCE_SHARE = 0.25;     // tolerance for "readings agree": share of the jump limit

    void reset() { *this = ValueGuard(); }

    // ---- history of the accepted readings ----
    void addAccepted(double timeMinutes, double value)
    {
        if (count > 0 && timeMinutes <= histTime[(start + count - 1) % HISTORY]) {
            return;     // same round or clock went back
        }
        if (count == HISTORY) {
            start = (start + 1) % HISTORY;
            count--;
        }
        histTime[(start + count) % HISTORY] = timeMinutes;
        histValue[(start + count) % HISTORY] = value;
        count++;
        rejectCount = 0;
    }

    int historySize() const { return count; }

    // Trend (unit per minute): median of the slopes between all pairs (Theil-Sen), 0 with less than 3 readings
    double trendRate() const
    {
        if (count < 3) {
            return 0;
        }
        double slopes[HISTORY * (HISTORY - 1) / 2];
        int n = 0;
        for (int a = 0; a < count; ++a) {
            for (int b = a + 1; b < count; ++b) {
                double dt = t(b) - t(a);
                if (dt > 0) {
                    slopes[n++] = (v(b) - v(a)) / dt;
                }
            }
        }
        if (n == 0) {
            return 0;
        }
        std::nth_element(slopes, slopes + n / 2, slopes + n);
        return slopes[n / 2];
    }

    // Largest rate between two following readings of the history (unit per minute)
    double recentRateMax() const
    {
        double rmax = 0;
        for (int i = 1; i < count; ++i) {
            double dt = t(i) - t(i - 1);
            if (dt > 0) {
                rmax = std::max(rmax, (v(i) - v(i - 1)) / dt);
            }
        }
        return rmax;
    }

    // Value expected by the trend at a time
    double predict(double timeMinutes) const
    {
        if (count == 0) {
            return 0;
        }
        return v(count - 1) + trendRate() * (timeMinutes - t(count - 1));
    }

    // ---- resync after many rejected readings ----
    /*
     * A reading was rejected. lowTol: allowed decrease between two rejected readings (resolution); upPerMinute: largest
     * increase per minute between two rejected readings (max. rate, 0 = no limit); needed: readings in a row (0 = off).
     * true: "needed" rejected readings in a row agree with each other: take this reading over.
     */
    bool noteRejected(double value, double timeMinutes, double lowTol, double upPerMinute, int needed)
    {
        if (needed <= 0) {
            rejectCount = 0;
            return false;
        }
        if (rejectCount > 0) {
            double dt = std::max(timeMinutes - rejectTime, 0.0);
            double upTol = (upPerMinute > 0) ? upPerMinute * dt + lowTol : std::numeric_limits<double>::infinity();
            if (value < rejectLast - lowTol || value > rejectLast + upTol) {
                rejectCount = 0;    // does not agree with the readings before: count again
            }
        }
        rejectLast = value;
        rejectTime = timeMinutes;
        if (++rejectCount >= needed) {
            reset();                // start again from the taken-over reading
            return true;
        }
        return false;
    }

    int rejectedInARow() const { return rejectCount; }

    // Increase since the previous value from which it is a jump
    double jumpLimit(double allowedDelta, double minutes) const
    {
        double rate = std::max(recentRateMax(), std::max(trendRate(), 0.0));
        return std::max(RATE_FACTOR * rate * std::max(minutes, 0.0), FLOOR_SHARE * allowedDelta);
    }

    /*
     * Reading that passed the negative and max. rate checks.
     * allowedDelta: max. increase since the previous value the rate check allows (0 = no rate check: guard inactive)
     * minutes: time since the previous value
     */
    Result checkAccepted(double value, double previous, double allowedDelta, double minutes)
    {
        if (allowedDelta <= 0) {
            candidateActive = false;
            return ACCEPT;
        }

        const double limit = jumpLimit(allowedDelta, minutes);
        const double tolerance = TOLERANCE_SHARE * limit;
        const double delta = value - previous;

        if (delta > limit) {
            if (candidateActive && value >= candidateValue - tolerance) {
                candidateValue = value;
                if (++candidateCount >= CONFIRM_READINGS) {
                    candidateActive = false;
                    jumpActive = true;
                    jumpPre = previous;
                    jumpValue = value;
                    jumpLimitAtJump = limit;
                    jumpNormalCount = 0;
                    negativeCount = 0;
                    return ACCEPT_AFTER_CONFIRM;
                }
                return HOLD_PENDING;
            }
            candidateActive = true;     // first reading, or the earlier candidate fell back: new candidate
            candidateValue = value;
            candidateCount = 1;
            return HOLD_NEW;
        }

        const bool discarded = candidateActive;
        candidateActive = false;
        negativeCount = 0;
        if (jumpActive && value >= jumpValue && ++jumpNormalCount >= JUMP_WATCH_READINGS) {
            jumpActive = false;
        }
        return discarded ? ACCEPT_OUTLIER_DISCARDED : ACCEPT;
    }

    /*
     * Reading that is rejected as negative rate.
     * true: the jump taken over last was the misreading, take this reading over as new previous value
     */
    bool checkNegative(double value, double allowedDelta)
    {
        if (!jumpActive || allowedDelta <= 0) {
            negativeCount = 0;
            return false;
        }
        const double limit = std::min(jumpLimitAtJump, jumpValue - jumpPre);  // limit of the jump (not growing with the time)
        const double tolerance = TOLERANCE_SHARE * limit;

        // a plausible reading between the value before the jump and clearly below the jump
        if (value < jumpPre - tolerance || value > jumpValue - limit) {
            negativeCount = 0;
            return false;
        }
        if (negativeCount > 0 && value < negativeLast - tolerance) {
            negativeCount = 0;      // readings do not agree (they must not fall)
        }
        negativeCount++;
        negativeLast = value;
        if (negativeCount >= ROLLBACK_READINGS) {
            jumpActive = false;
            negativeCount = 0;
            candidateActive = false;
            return true;
        }
        return false;
    }

    bool isHolding() const { return candidateActive; }

  private:
    double histTime[HISTORY] = {};  // accepted readings (minutes, value), ring buffer, oldest at start
    double histValue[HISTORY] = {};
    int start = 0;
    int count = 0;
    double t(int i) const { return histTime[(start + i) % HISTORY]; }
    double v(int i) const { return histValue[(start + i) % HISTORY]; }

    int rejectCount = 0;            // rejected readings in a row that agree with each other
    double rejectLast = 0.0;
    double rejectTime = 0.0;

    bool candidateActive = false;   // large step waiting for confirmation
    double candidateValue = 0.0;
    int candidateCount = 0;

    bool jumpActive = false;        // a large step was taken over and is still watched
    double jumpPre = 0.0;
    double jumpValue = 0.0;
    double jumpLimitAtJump = 0.0;
    int jumpNormalCount = 0;

    int negativeCount = 0;          // consistent readings below the jump
    double negativeLast = 0.0;
};

#endif // VALUEGUARD_H
