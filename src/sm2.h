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

/*
 * Valid ranges. sm2_next() clamps its input into these ranges on entry and
 * clamps its output into them too, so any caller-supplied state (including
 * INT_MAX, INT_MIN or negative values) produces in-range results without
 * overflow:
 *   reps          0 .. 10000
 *   interval_days 0 .. 36500   (negative input is treated as 0)
 *   ease_milli    1300 .. 5000
 */

/**
 * Apply one review to a card state.
 * Quality below 3 is a failure: reps becomes 0, interval becomes 1, and ease
 * is unchanged (the q<3 vector governs; the SM-2 ease drop is not applied).
 * Quality 3 or above updates ease by 100 - d*(80 + d*20), d = 5 - quality,
 * with floor 1300 and ceiling 5000, and advances the interval: 1 day, then
 * 6 days, then previous interval times ease, capped at 36500 days.
 * @param s       state before the review; clamped to the valid ranges above.
 * @param quality grade 0..5; values outside the range are clamped to it.
 * @return the state after the review, always within the valid ranges.
 */
Sm2State sm2_next(Sm2State s, int quality);

#endif
