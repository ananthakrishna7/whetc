#include "sm2.h"

#define SM2_EASE_INITIAL 2500
#define SM2_EASE_FLOOR   1300
#define SM2_INTERVAL_MAX 36500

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
    Sm2State out = s;
    int q = quality;
    int d;
    long long next;

    if (q < 0) {
        q = 0;
    } else if (q > 5) {
        q = 5;
    }

    if (q < 3) {
        out.reps = 0;
        out.interval_days = 1;
        return out;
    }

    /* SM-2 ease update: ease += 100 - d*(80 + d*20), d = 5 - q. */
    d = 5 - q;
    out.ease_milli += 100 - d * (80 + d * 20);
    if (out.ease_milli < SM2_EASE_FLOOR) {
        out.ease_milli = SM2_EASE_FLOOR;
    }

    out.reps = s.reps + 1;
    if (out.reps == 1) {
        out.interval_days = 1;
    } else if (out.reps == 2) {
        out.interval_days = 6;
    } else {
        next = ((long long)s.interval_days * out.ease_milli + 500) / 1000;
        out.interval_days = next > SM2_INTERVAL_MAX ? SM2_INTERVAL_MAX : (int)next;
    }
    return out;
}
