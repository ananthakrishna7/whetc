/* sm2: pure integer SM-2 spaced-repetition scheduler.
 * No I/O, no allocation, no globals, no includes. Integer arithmetic only so
 * results are identical on every platform and the module stays tractable for
 * Frama-C. Grades used by callers: Again=1, Hard=3, Good=4, Easy=5. */
#ifndef WHETC_SM2_H
#define WHETC_SM2_H

/** Scheduler state for one card. */
typedef struct Sm2State {
    int reps;          /**< consecutive successful reviews; 0 after a failure */
    int interval_days; /**< days until the next review */
    int ease_milli;    /**< ease factor times 1000 (2500 means 2.5) */
} Sm2State;

/**
 * State of a card that has never been reviewed.
 * @return {reps 0, interval_days 0, ease_milli 2500}.
 */
Sm2State sm2_initial(void);

/**
 * Apply one review to a card state.
 * Quality below 3 is a failure: reps and interval reset to 0 and 1, ease is
 * unchanged. Quality 3 or above updates ease (floor 1300) and advances the
 * interval: 1 day, then 6 days, then previous interval times ease, capped at
 * 36500 days.
 * @param s       state before the review.
 * @param quality grade 0..5; values outside the range are clamped to it.
 * @return the state after the review.
 */
Sm2State sm2_next(Sm2State s, int quality);

#endif
