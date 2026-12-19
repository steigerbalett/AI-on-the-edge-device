#include <unity.h>
#include "ValueGuard.h"

// Emulates the post-processing: max. rate 0.05 unit/min, round every 0.5 min, negative readings rejected
struct ValueGuardSim {
    double pre;
    double minutes = 0;     // since the previous value
    double now = 0;         // clock in minutes
    int held = 0;
    int resyncs = 0;
    ValueGuard guard;

    void accept(double read)
    {
        pre = read;
        minutes = 0;
        guard.addAccepted(now, read);
    }

    void reject(double read)
    {
        if (guard.noteRejected(read, now, 0.0002, 0.05, 20)) {
            resyncs++;
            accept(read);
        }
    }

    void step(double read)
    {
        minutes += 0.5;
        now += 0.5;
        double allowed = 0.05 * minutes;
        if (read < pre) {
            if (guard.checkNegative(read, allowed)) {
                guard.reset();
                accept(read);
            }
            else {
                reject(read);
            }
            return;
        }
        if (read - pre > allowed) {
            reject(read);       // rate too high
            return;
        }
        ValueGuard::Result r = guard.checkAccepted(read, pre, allowed, minutes);
        if (r == ValueGuard::HOLD_NEW || r == ValueGuard::HOLD_PENDING) {
            held++;
            reject(read);
            return;
        }
        accept(read);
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
    {   // the previous value was set much too high (e.g. by hand): after 20 consistent readings they are taken over
        ValueGuardSim s{105};
        double v = 100;
        for (int i = 0; i < 19; i++) { v += 0.001; s.step(v); }
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, 105, s.pre);
        v += 0.001; s.step(v);
        TEST_ASSERT_EQUAL_INT(1, s.resyncs);
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, v, s.pre);
        for (int i = 0; i < 10; i++) { v += 0.001; s.step(v); }
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, v, s.pre);
    }
    {   // random misreadings do not agree with each other: no resync
        ValueGuardSim s{100};
        for (int i = 0; i < 60; i++) { s.step(i % 2 ? 99.0 : 98.5); }
        TEST_ASSERT_EQUAL_INT(0, s.resyncs);
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, 100, s.pre);
    }
    {   // trend of the history: constant flow 0.004 per round = 0.008 per minute
        ValueGuardSim s{100};
        double v = 100;
        for (int i = 0; i < 30; i++) { v += 0.004; s.step(v); }
        TEST_ASSERT_EQUAL_INT(20, s.guard.historySize());
        TEST_ASSERT_DOUBLE_WITHIN(1e-6, 0.008, s.guard.trendRate());
        TEST_ASSERT_DOUBLE_WITHIN(1e-6, v + 0.004, s.guard.predict(s.now + 0.5));
    }
    {   // without max. rate check the guard does nothing
        ValueGuard g;
        TEST_ASSERT_EQUAL_INT(ValueGuard::ACCEPT, g.checkAccepted(200, 100, 0, 0.5));
        TEST_ASSERT_FALSE(g.checkNegative(50, 0));
    }
}
