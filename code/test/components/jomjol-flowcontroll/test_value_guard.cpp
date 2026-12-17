#include <unity.h>
#include "ValueGuard.h"

// Emulates the post-processing: max. rate 0.05 unit/min, round every 0.5 min, negative readings rejected
struct ValueGuardSim {
    double pre;
    double minutes = 0;
    int held = 0;
    ValueGuard guard;

    void step(double read)
    {
        minutes += 0.5;
        double allowed = 0.05 * minutes;
        if (read < pre) {
            if (guard.checkNegative(read, allowed)) {
                pre = read;
                minutes = 0;
            }
            return;
        }
        if (read - pre > allowed) {
            return;     // rate too high
        }
        ValueGuard::Result r = guard.checkAccepted(read, pre, allowed, minutes);
        if (r == ValueGuard::HOLD_NEW || r == ValueGuard::HOLD_PENDING) {
            held++;
            return;
        }
        pre = read;
        minutes = 0;
    }
};

void test_value_guard()
{
    {   // constant flow is never held
        ValueGuardSim s{100};
        double v = 100;
        for (int i = 0; i < 200; i++) { v += 0.005; s.step(v); }
        TEST_ASSERT_EQUAL_INT(0, s.held);
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, v, s.pre);
    }
    {   // a large flow starts: held two rounds, then followed without loss
        ValueGuardSim s{100};
        double v = 100;
        for (int i = 0; i < 100; i++) { s.step(v); }
        for (int i = 0; i < 50; i++) { v += 0.02; s.step(v); }
        TEST_ASSERT_EQUAL_INT(2, s.held);
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, v, s.pre);
    }
    {   // single misreading is never taken over
        ValueGuardSim s{100};
        for (int i = 0; i < 50; i++) { s.step(100); }
        s.step(100.02);
        for (int i = 0; i < 20; i++) { s.step(100); }
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, 100, s.pre);
    }
    {   // misreading repeated 3 times is taken over, then rolled back by the correct readings
        ValueGuardSim s{100};
        for (int i = 0; i < 50; i++) { s.step(100); }
        for (int i = 0; i < 3; i++) { s.step(100.02); }
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, 100.02, s.pre);
        for (int i = 0; i < 20; i++) { s.step(100); }
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, 100, s.pre);
    }
    {   // without max. rate check the guard does nothing
        ValueGuard g;
        TEST_ASSERT_EQUAL_INT(ValueGuard::ACCEPT, g.checkAccepted(200, 100, 0, 0.5));
        TEST_ASSERT_FALSE(g.checkNegative(50, 0));
    }
}
