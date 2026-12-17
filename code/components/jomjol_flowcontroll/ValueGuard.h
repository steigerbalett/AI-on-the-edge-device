#pragma once

#ifndef VALUEGUARD_H
#define VALUEGUARD_H

#include <algorithm>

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
 * Only active with the max. rate check (allowedDelta > 0). No dependencies, so that it can be tested on the host.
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
    static constexpr double RATE_DECAY = 0.995;         // decay of the largest recent rate per accepted reading
    static constexpr double RATE_FACTOR = 3.0;          // a step larger than this times the recent rate is a jump
    static constexpr double FLOOR_SHARE = 0.25;         // smallest jump: share of the step the max. rate allows
    static constexpr double TOLERANCE_SHARE = 0.25;     // tolerance for "readings agree": share of the jump limit

    void reset() { *this = ValueGuard(); }

    // Increase since the previous value from which it is a jump
    double jumpLimit(double allowedDelta, double minutes) const
    {
        return std::max(RATE_FACTOR * rateMax * std::max(minutes, 0.0), FLOOR_SHARE * allowedDelta);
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
                    if (minutes > 0) {
                        rateMax = std::max(rateMax, delta / minutes);   // e.g. a large flow started: next steps are normal
                    }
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
        rateMax *= RATE_DECAY;
        if (minutes > 0 && delta > 0) {
            rateMax = std::max(rateMax, delta / minutes);
        }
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
    double rateMax = 0.0;           // largest recent rate (unit per minute) of accepted readings, decays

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
