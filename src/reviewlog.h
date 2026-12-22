/* reviewlog: pure logic for merging and replaying review events.
 * No I/O. rl_merge allocates; rl_state does not. */
#ifndef WHETC_REVIEWLOG_H
#define WHETC_REVIEWLOG_H

#include <stddef.h>
#include <stdint.h>
#include "sm2.h"

/** One graded review of one problem on one device. All strings are NUL-terminated. */
typedef struct ReviewEvent {
    char id[37];      /**< globally unique event id (UUID text) */
    char problem[64]; /**< problem slug */
    int64_t ts;       /**< review time, Unix seconds */
    int quality;      /**< grade passed to sm2_next (Again=1, Hard=3, Good=4, Easy=5) */
    char device[32];  /**< device that recorded the event */
} ReviewEvent;

/**
 * Merge two event lists into one deterministic list.
 * The result is the union by id, sorted by (ts, id) ascending. If the same id
 * appears more than once (within or across inputs) with different contents,
 * the copy kept is the smallest by (ts, device, problem, quality), compared
 * in that order (strings with strcmp). Output therefore never depends on
 * argument order or input order, and merging is idempotent.
 * @param a,an   first list and its length (a may be NULL when an is 0).
 * @param b,bn   second list and its length (b may be NULL when bn is 0).
 * @param out_n  receives the result length; must not be NULL.
 * @return a malloc'd array the caller frees. Never NULL on success, even when
 *         the result is empty (then *out_n is 0). Returns NULL with *out_n = 0
 *         only on failure: if an+bn
 *         exceeds SIZE_MAX/sizeof(ReviewEvent) (checked first, inputs are not
 *         read) or malloc fails; both share this return, NULL with *out_n == 0.
 */
ReviewEvent *rl_merge(const ReviewEvent *a, size_t an,
                      const ReviewEvent *b, size_t bn, size_t *out_n);

/**
 * Replay the events of one problem through SM-2.
 * Events of other problems are ignored. The input need not be sorted: events
 * are replayed in (ts, id, quality, device) order, so the result does not
 * depend on input order. Events of the problem that are identical in all
 * those fields (same id repeated) are applied once. No allocation; cannot
 * fail. Cost is O(k*n) for k matching events. This is the only function that knows which
 * scheduling algorithm is in use.
 * @param evs      events (may be NULL when n is 0).
 * @param n        number of events.
 * @param problem  problem slug to select.
 * @param due_ts   if not NULL, receives last review ts + interval_days*86400,
 *                 or 0 when the problem was never reviewed.
 * @return the resulting state; sm2_initial() when never reviewed.
 */
Sm2State rl_state(const ReviewEvent *evs, size_t n, const char *problem,
                  int64_t *due_ts);

#endif
