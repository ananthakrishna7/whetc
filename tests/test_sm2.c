#include <limits.h>
#include <stddef.h>
#include "utest_int.h"
#include "sm2.h"

UTEST(sm2, initial_state_is_defaults)
{
    Sm2State s = sm2_initial();
    EXPECT_EQ_INT(s.reps, 0);
    EXPECT_EQ_INT(s.interval_days, 0);
    EXPECT_EQ_INT(s.ease_milli, 2500);
}

UTEST(sm2, follows_reference_vectors)
{
    Sm2State s = sm2_initial();

    s = sm2_next(s, 5);
    EXPECT_EQ_INT(s.reps, 1);
    EXPECT_EQ_INT(s.interval_days, 1);
    EXPECT_EQ_INT(s.ease_milli, 2600);

    s = sm2_next(s, 5);
    EXPECT_EQ_INT(s.reps, 2);
    EXPECT_EQ_INT(s.interval_days, 6);
    EXPECT_EQ_INT(s.ease_milli, 2700);

    s = sm2_next(s, 4);
    EXPECT_EQ_INT(s.reps, 3);
    EXPECT_EQ_INT(s.interval_days, 16);
    EXPECT_EQ_INT(s.ease_milli, 2700);

    s = sm2_next(s, 3);
    EXPECT_EQ_INT(s.ease_milli, 2560);
}

UTEST(sm2, failure_resets_reps_and_interval)
{
    Sm2State s = {3, 16, 2700};
    Sm2State f = sm2_next(s, 2);
    EXPECT_EQ_INT(f.reps, 0);
    EXPECT_EQ_INT(f.interval_days, 1);
    EXPECT_EQ_INT(f.ease_milli, 2700);   /* ease unchanged on failure */
}

UTEST(sm2, ease_never_drops_below_floor)
{
    Sm2State s = sm2_initial();
    for (int i = 0; i < 30; i++) {
        s = sm2_next(s, 3);
    }
    EXPECT_EQ_INT(s.ease_milli, 1300);
}

UTEST(sm2, quality_is_clamped)
{
    Sm2State base = sm2_initial();
    Sm2State hi = sm2_next(base, 9);
    Sm2State five = sm2_next(base, 5);
    EXPECT_EQ_INT(hi.reps, five.reps);
    EXPECT_EQ_INT(hi.interval_days, five.interval_days);
    EXPECT_EQ_INT(hi.ease_milli, five.ease_milli);

    Sm2State lo = sm2_next(base, -1);
    Sm2State zero = sm2_next(base, 0);
    EXPECT_EQ_INT(lo.reps, zero.reps);
    EXPECT_EQ_INT(lo.interval_days, zero.interval_days);
    EXPECT_EQ_INT(lo.ease_milli, zero.ease_milli);
}

UTEST(sm2, interval_is_capped)
{
    Sm2State s = sm2_initial();
    for (int i = 0; i < 60; i++) {
        s = sm2_next(s, 5);
    }
    EXPECT_TRUE(s.interval_days <= 36500);
    EXPECT_TRUE(s.interval_days > 0);
    EXPECT_EQ_INT(s.interval_days, 36500);
}

static int in_range(Sm2State s)
{
    return s.reps >= 0 && s.reps <= 10000
        && s.interval_days >= 0 && s.interval_days <= 36500
        && s.ease_milli >= 1300 && s.ease_milli <= 5000;
}

UTEST(sm2, extreme_inputs_stay_in_range)
{
    Sm2State inputs[] = {
        {INT_MAX, 1, 2500},
        {INT_MIN, 1, 2500},
        {3, INT_MAX, 2500},
        {3, INT_MIN, 2500},
        {3, -5, 2500},
        {3, 16, INT_MAX},
        {3, 16, INT_MIN},
        {3, 16, -1},
        {10000, 36500, 5000},
    };
    size_t n = sizeof inputs / sizeof inputs[0];
    for (size_t i = 0; i < n; i++) {
        for (int q = -2; q <= 7; q++) {
            Sm2State out = sm2_next(inputs[i], q);
            EXPECT_TRUE(in_range(out));
        }
    }
}

UTEST(sm2, huge_reps_do_not_overflow)
{
    Sm2State s = {INT_MAX, 1, 2500};
    Sm2State out = sm2_next(s, 5);
    EXPECT_EQ_INT(out.reps, 10000);
    EXPECT_TRUE(in_range(out));
}

UTEST(sm2, negative_interval_is_treated_as_zero)
{
    Sm2State neg = sm2_next((Sm2State){3, -5, 2500}, 4);
    Sm2State zero = sm2_next((Sm2State){3, 0, 2500}, 4);
    EXPECT_EQ_INT(neg.reps, zero.reps);
    EXPECT_EQ_INT(neg.interval_days, zero.interval_days);
    EXPECT_EQ_INT(neg.ease_milli, zero.ease_milli);
}

UTEST_MAIN();
