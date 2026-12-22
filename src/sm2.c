#include "sm2.h"

#define SM2_EASE_INITIAL 2500
#define SM2_EASE_FLOOR   1300
#define SM2_EASE_MAX     5000
#define SM2_INTERVAL_MAX 36500
#define SM2_REPS_MAX     10000

/* Clamp v into [lo, hi]. */
static int sm2_clamp(int v, int lo, int hi)
{
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

/* Force every field of s into its documented range. */
static Sm2State sm2_bound(Sm2State s)
{
    s.reps = sm2_clamp(s.reps, 0, SM2_REPS_MAX);
    s.interval_days = sm2_clamp(s.interval_days, 0, SM2_INTERVAL_MAX);
    s.ease_milli = sm2_clamp(s.ease_milli, SM2_EASE_FLOOR, SM2_EASE_MAX);
    return s;
}

Sm2State sm2_initial(void)
{
    Sm2State s;
    s.reps = 0;
    s.interval_days = 0;
    s.ease_milli = SM2_EASE_INITIAL;
    return s;
}

Sm2State sm2_next(Sm2State s, int quality)
{
    Sm2State out;
    int q = quality;
    int d;
    long long next;

    /* Bound the input first so no later arithmetic can overflow. */
    s = sm2_bound(s);
    out = s;

    if (q < 0) {
        q = 0;
    } else if (q > 5) {
        q = 5;
    }

    if (q < 3) {
        /* Failure: ease is deliberately left unchanged. */
        out.reps = 0;
        out.interval_days = 1;
        return sm2_bound(out);
    }

    /* SM-2 ease update: ease += 100 - d*(80 + d*20), d = 5 - q. */
    d = 5 - q;
    out.ease_milli += 100 - d * (80 + d * 20);
    out.ease_milli = sm2_clamp(out.ease_milli, SM2_EASE_FLOOR, SM2_EASE_MAX);

    out.reps = s.reps + 1;          /* s.reps <= SM2_REPS_MAX, cannot overflow */
    if (out.reps == 1) {
        out.interval_days = 1;
    } else if (out.reps == 2) {
        out.interval_days = 6;
    } else {
        next = ((long long)s.interval_days * out.ease_milli + 500) / 1000;
        out.interval_days = next > SM2_INTERVAL_MAX ? SM2_INTERVAL_MAX : (int)next;
    }
    return sm2_bound(out);
}
