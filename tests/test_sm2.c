#include "t.h"
#include "sm2.h"

static void initial_state_is_defaults(void)
{
    Sm2State s = sm2_initial();
    T_EQ_INT(s.reps, 0);
    T_EQ_INT(s.interval_days, 0);
    T_EQ_INT(s.ease_milli, 2500);
}

static void follows_reference_vectors(void)
{
    Sm2State s = sm2_initial();

    s = sm2_next(s, 5);
    T_EQ_INT(s.reps, 1);
    T_EQ_INT(s.interval_days, 1);
    T_EQ_INT(s.ease_milli, 2600);

    s = sm2_next(s, 5);
    T_EQ_INT(s.reps, 2);
    T_EQ_INT(s.interval_days, 6);
    T_EQ_INT(s.ease_milli, 2700);

    s = sm2_next(s, 4);
    T_EQ_INT(s.reps, 3);
    T_EQ_INT(s.interval_days, 16);
    T_EQ_INT(s.ease_milli, 2700);

    s = sm2_next(s, 3);
    T_EQ_INT(s.ease_milli, 2560);
}

static void failure_resets_reps_and_interval(void)
{
    Sm2State s = {3, 16, 2700};
    Sm2State f = sm2_next(s, 2);
    T_EQ_INT(f.reps, 0);
    T_EQ_INT(f.interval_days, 1);
    T_EQ_INT(f.ease_milli, 2700);   /* ease unchanged on failure */
}

static void ease_never_drops_below_floor(void)
{
    Sm2State s = sm2_initial();
    for (int i = 0; i < 30; i++) {
        s = sm2_next(s, 3);
    }
    T_EQ_INT(s.ease_milli, 1300);
}

static void quality_is_clamped(void)
{
    Sm2State base = sm2_initial();
    Sm2State hi = sm2_next(base, 9);
    Sm2State five = sm2_next(base, 5);
    T_EQ_INT(hi.reps, five.reps);
    T_EQ_INT(hi.interval_days, five.interval_days);
    T_EQ_INT(hi.ease_milli, five.ease_milli);

    Sm2State lo = sm2_next(base, -1);
    Sm2State zero = sm2_next(base, 0);
    T_EQ_INT(lo.reps, zero.reps);
    T_EQ_INT(lo.interval_days, zero.interval_days);
    T_EQ_INT(lo.ease_milli, zero.ease_milli);
}

static void interval_is_capped(void)
{
    Sm2State s = sm2_initial();
    for (int i = 0; i < 60; i++) {
        s = sm2_next(s, 5);
    }
    T_CHECK(s.interval_days <= 36500);
    T_CHECK(s.interval_days > 0);
    T_EQ_INT(s.interval_days, 36500);
}

int main(void)
{
    T_RUN(initial_state_is_defaults);
    T_RUN(follows_reference_vectors);
    T_RUN(failure_resets_reps_and_interval);
    T_RUN(ease_never_drops_below_floor);
    T_RUN(quality_is_clamped);
    T_RUN(interval_is_capped);
    return t_summary();
}
