#include <unity.h>
#include "ClockRoundScheduler.h"

void test_clock_round_scheduler()
{
    // 60 s interval: the next round starts at the next full minute
    TEST_ASSERT_EQUAL_INT64(120000, ClockRoundNextStartMs(60001, 60000, 0));
    TEST_ASSERT_EQUAL_INT64(120000, ClockRoundNextStartMs(119999, 60000, 0));
    // exactly on a slot: the next one (a slot is never started twice)
    TEST_ASSERT_EQUAL_INT64(180000, ClockRoundNextStartMs(120000, 60000, 0));
    // 20 s interval with 5 s offset: :05 :25 :45
    TEST_ASSERT_EQUAL_INT64(25000, ClockRoundNextStartMs(7000, 20000, 5000));
    TEST_ASSERT_EQUAL_INT64(5000, ClockRoundNextStartMs(0, 20000, 5000));
    // offset larger than the interval wraps around
    TEST_ASSERT_EQUAL_INT64(25000, ClockRoundNextStartMs(7000, 20000, 45000));
    // a round that took longer than the interval skips the missed slot
    TEST_ASSERT_EQUAL_INT64(80000, ClockRoundNextStartMs(65000, 20000, 0));
    // invalid interval: start right away
    TEST_ASSERT_EQUAL_INT64(1234, ClockRoundNextStartMs(1234, 0, 0));
    // realistic Unix time in ms (2026)
    TEST_ASSERT_EQUAL_INT64(1797465600000LL, ClockRoundNextStartMs(1797465599123LL, 30000, 0));
}
