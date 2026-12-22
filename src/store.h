/* store: SQLite persistence for attempts and review events.
 * One file may be shared by several processes (WAL, 5 s busy timeout). */
#ifndef WHETC_STORE_H
#define WHETC_STORE_H

#include <stddef.h>
#include <stdint.h>
#include "reviewlog.h"

/** Opaque handle to an open database. */
typedef struct Store Store;

/**
 * Open (creating if needed) the database at path and ensure the schema exists.
 * Sets WAL journalling and a 5000 ms busy timeout. Safe to call concurrently
 * from several processes on the same path.
 * @param path  file path, or ":memory:".
 * @return a handle to release with store_close, or NULL on any SQLite error
 *         or when the database was written by a newer schema version
 *         (PRAGMA user_version greater than 1).
 */
Store *store_open(const char *path);

/**
 * Close a store and free its resources.
 * @param s  handle from store_open; NULL is allowed and ignored.
 */
void store_close(Store *s);

/**
 * Record one solve attempt.
 * @param s        open store.
 * @param problem  problem slug.
 * @param lang     language key (e.g. "c").
 * @param verdict  free-text verdict of at most 15 chars ("AC", "WA", ...).
 * @param ts       attempt time, Unix seconds UTC.
 * @return 0 on success, nonzero on SQLite error or invalid argument.
 */
int store_add_attempt(Store *s, const char *problem, const char *lang,
                      const char *verdict, int64_t ts);

/**
 * Record one review event. Idempotent on e->id: adding an id that already
 * exists leaves the stored row unchanged and still returns 0.
 * @param s  open store.
 * @param e  event to store (copied).
 * @return 0 on success (including the duplicate case), nonzero on error.
 */
int store_add_review(Store *s, const ReviewEvent *e);

/**
 * Fetch all review events, ordered by (ts, id), at most one per id.
 * @param s  open store.
 * @param n  receives the count; must not be NULL.
 * @return a malloc'd array the caller frees (non-NULL on success, even when
 *         empty and *n == 0), or NULL with *n == 0 on error.
 */
ReviewEvent *store_reviews(Store *s, size_t *n);

/**
 * Fetch the timestamps of all attempts in ascending order.
 * @param s  open store.
 * @param n  receives the count; must not be NULL.
 * @return a malloc'd array the caller frees (non-NULL on success, even when
 *         empty), or NULL with *n == 0 on error.
 */
int64_t *store_attempt_times(Store *s, size_t *n);

/**
 * Tell whether a problem has an accepted attempt.
 * @param s        open store.
 * @param problem  problem slug.
 * @return 1 if any attempt has verdict "AC", 0 if none, -1 on error.
 */
int store_solved(Store *s, const char *problem);

#endif
