/* heat: activity heatmap and streak, bucketed by LOCAL calendar day.
 * Day numbers are "days since 1970-01-01" in the process's local time zone.
 * Every timestamp is converted with localtime_r on its own, so DST changes
 * and zone offsets (including half-hour zones) never shift a bucket. */
#ifndef WHETC_HEAT_H
#define WHETC_HEAT_H

#include <stddef.h>
#include <stdint.h>

/** Longest streak heat_streak can report: a longer run is reported as exactly
 *  this many days, and activity older than this is not examined. */
#define HEAT_MAX_STREAK 3660

/**
 * Local calendar day of a UTC timestamp.
 * Uses localtime_r on this one timestamp (never a fixed offset) and converts
 * the broken-down local date to a day number via days-from-civil.
 * @param ts seconds since the Unix epoch (UTC).
 * @return days since 1970-01-01 in the local time zone at ts; 0 if the
 *         timestamp cannot be converted (localtime_r failure).
 */
int64_t heat_local_day(int64_t ts);

/**
 * Count activity per local day over a window ending today.
 * out[0] is the oldest day (today_day - days + 1), out[days-1] is today.
 * Timestamps outside the window, and those after today_day (clock skew), are
 * ignored. ts need not be sorted.
 * @param ts        timestamps (UTC seconds), may be NULL if n is 0.
 * @param n         number of timestamps.
 * @param today_day local day number of "today" (see heat_local_day).
 * @param days      window length; must be > 0.
 * @param out       receives days counts; all entries are written (zeroed first).
 * @return number of timestamps counted into the window; 0 if days <= 0 or
 *         out is NULL (nothing is written then).
 */
size_t heat_counts(const int64_t *ts, size_t n, int64_t today_day, int days, int *out);

/**
 * Current streak of consecutive active local days.
 * Counts back from today if today has activity, otherwise from yesterday, so
 * the streak survives until the end of an empty today. Timestamps whose local
 * day is after today_day are ignored. Input may be unsorted or contain
 * duplicates. No allocation; the result is capped at HEAT_MAX_STREAK.
 * @param ts        timestamps (UTC seconds), may be NULL if n is 0.
 * @param n         number of timestamps.
 * @param today_day local day number of "today".
 * @return streak length in days, 0 if neither today nor yesterday is active.
 */
int heat_streak(const int64_t *ts, size_t n, int64_t today_day);

/**
 * Render counts as a GitHub-style grid: 7 rows (Mon..Sun), one column per
 * week, each row prefixed by its weekday name, newline-terminated.
 * counts[days-1] is the local day today_day, which fixes the weekday of every
 * cell; the day number to weekday map uses 1970-01-01 = Thursday. Pure: the
 * clock is never read. The first column may be partial and
 * cells outside the range are blank.
 * Level per count: 0 -> 0, 1 -> 1, 2-3 -> 2, 4-6 -> 3, 7+ -> 4 (negative = 0),
 * drawn as '.', ':', '+', '*', '#'. With use_color nonzero each cell is
 * wrapped in 256-colour ANSI escapes; with use_color 0 no escapes are emitted.
 * Truncation: never writes past buflen; the output is cut to buflen-1 bytes
 * and always NUL-terminated (buflen 0 writes nothing).
 * @param counts    per-day counts, oldest first.
 * @param days      number of entries; <= 0 renders an empty string.
 * @param today_day local day number (see heat_local_day) of counts[days-1].
 * @param use_color nonzero to emit ANSI colour.
 * @param buf       destination buffer.
 * @param buflen    size of buf in bytes.
 * @return full length the output needs, excluding the NUL (snprintf style);
 *         the output was truncated iff the result is >= buflen.
 */
size_t heat_render(const int *counts, int days, int64_t today_day, int use_color, char *buf, size_t buflen);

#endif
