#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "t.h"
#include "heat.h"

static int64_t utc(int y, int mo, int d, int h, int mi)
{
    struct tm tm;
    memset(&tm, 0, sizeof tm);
    tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d;
    tm.tm_hour = h; tm.tm_min = mi;
    return (int64_t)timegm(&tm);
}

static void set_tz(const char *tz) { setenv("TZ", tz, 1); tzset(); }

static void dst_spring_forward_same_day(void)
{
    set_tz("America/New_York");
    /* 2026-03-08: clocks jump 02:00 EST -> 03:00 EDT at 07:00Z. */
    T_EQ_INT(heat_local_day(utc(2026, 3, 8, 6, 59)), heat_local_day(utc(2026, 3, 8, 7, 1)));
    T_EQ_INT(heat_local_day(utc(2026, 3, 8, 7, 1)) - heat_local_day(utc(2026, 3, 7, 12, 0)), 1);
    T_EQ_INT(heat_local_day(utc(2026, 3, 9, 12, 0)) - heat_local_day(utc(2026, 3, 8, 7, 1)), 1);
}

static void dst_fall_back_same_day(void)
{
    set_tz("America/New_York");
    /* 2026-11-01: 02:00 EDT -> 01:00 EST at 06:00Z (a 25-hour day). */
    T_EQ_INT(heat_local_day(utc(2026, 11, 1, 5, 59)), heat_local_day(utc(2026, 11, 1, 6, 1)));
    T_EQ_INT(heat_local_day(utc(2026, 11, 1, 4, 30)), heat_local_day(utc(2026, 11, 1, 23, 0)));
    T_EQ_INT(heat_local_day(utc(2026, 11, 2, 12, 0)) - heat_local_day(utc(2026, 11, 1, 6, 1)), 1);
}

static void midnight_boundary_splits_days(void)
{
    set_tz("America/New_York");
    /* Winter: EST = UTC-5, local midnight at 05:00Z. */
    T_EQ_INT(heat_local_day(utc(2026, 1, 15, 5, 1)) - heat_local_day(utc(2026, 1, 15, 4, 59)), 1);
}

static void half_hour_zone_buckets_correctly(void)
{
    set_tz("Asia/Kolkata");
    /* UTC+5:30: local midnight at 18:30Z. */
    T_EQ_INT(heat_local_day(utc(2026, 5, 10, 18, 31)) - heat_local_day(utc(2026, 5, 10, 18, 29)), 1);
    T_EQ_INT(heat_local_day(utc(2026, 5, 10, 0, 0)), heat_local_day(utc(2026, 5, 10, 18, 29)));
    T_EQ_INT(heat_local_day(0), 0);
    set_tz("America/New_York");
}

static void streak_counts_consecutive_days(void)
{
    set_tz("America/New_York");
    int64_t today = heat_local_day(utc(2026, 6, 10, 16, 0));
    int64_t ts[] = {utc(2026, 6, 8, 16, 0), utc(2026, 6, 9, 16, 0), utc(2026, 6, 10, 16, 0)};
    T_EQ_INT(heat_streak(ts, 3, today), 3);
}

static void streak_survives_empty_today_until_day_ends(void)
{
    set_tz("America/New_York");
    int64_t ts[] = {utc(2026, 6, 8, 16, 0), utc(2026, 6, 9, 16, 0)};
    T_EQ_INT(heat_streak(ts, 2, heat_local_day(utc(2026, 6, 10, 16, 0))), 2);
    /* a full empty day later it is gone */
    T_EQ_INT(heat_streak(ts, 2, heat_local_day(utc(2026, 6, 11, 16, 0))), 0);
}

static void streak_breaks_after_gap(void)
{
    set_tz("America/New_York");
    int64_t today = heat_local_day(utc(2026, 6, 10, 16, 0));
    int64_t ts[] = {utc(2026, 6, 5, 16, 0), utc(2026, 6, 6, 16, 0),
                    utc(2026, 6, 9, 16, 0), utc(2026, 6, 10, 16, 0)};
    T_EQ_INT(heat_streak(ts, 4, today), 2);
}

static void streak_tolerates_unsorted_and_duplicates(void)
{
    set_tz("America/New_York");
    int64_t today = heat_local_day(utc(2026, 6, 10, 16, 0));
    int64_t ts[] = {utc(2026, 6, 10, 16, 0), utc(2026, 6, 8, 16, 0), utc(2026, 6, 9, 16, 0),
                    utc(2026, 6, 9, 17, 0), utc(2026, 6, 10, 15, 0)};
    T_EQ_INT(heat_streak(ts, 5, today), 3);
}

static void streak_across_dst_change(void)
{
    set_tz("America/New_York");
    int64_t today = heat_local_day(utc(2026, 3, 10, 16, 0));
    int64_t ts[] = {utc(2026, 3, 7, 16, 0), utc(2026, 3, 8, 7, 30),
                    utc(2026, 3, 9, 16, 0), utc(2026, 3, 10, 16, 0)};
    T_EQ_INT(heat_streak(ts, 4, today), 4);
}

static void future_timestamps_ignored(void)
{
    set_tz("America/New_York");
    int64_t today = heat_local_day(utc(2026, 6, 10, 16, 0));
    int64_t ts[] = {utc(2026, 6, 9, 16, 0), utc(2026, 6, 10, 16, 0), utc(2026, 6, 12, 16, 0)};
    T_EQ_INT(heat_streak(ts, 3, today), 2);
    int out[3];
    T_EQ_INT(heat_counts(ts, 3, today, 3, out), 2);
    T_EQ_INT(out[2], 1);
    /* only a future timestamp: no streak */
    T_EQ_INT(heat_streak(ts + 2, 1, today), 0);
}

static void empty_input_streak_zero(void)
{
    T_EQ_INT(heat_streak(NULL, 0, 20000), 0);
    int out[4] = {9, 9, 9, 9};
    T_EQ_INT(heat_counts(NULL, 0, 20000, 4, out), 0);
    T_EQ_INT(out[0] + out[1] + out[2] + out[3], 0);
}

static void counts_fill_window_oldest_first(void)
{
    set_tz("America/New_York");
    int64_t today = heat_local_day(utc(2026, 6, 10, 16, 0));
    int64_t ts[] = {utc(2026, 6, 1, 16, 0), utc(2026, 6, 8, 16, 0), utc(2026, 6, 10, 10, 0),
                    utc(2026, 6, 10, 11, 0)};
    int out[3];
    T_EQ_INT(heat_counts(ts, 4, today, 3, out), 3);
    T_EQ_INT(out[0], 1);
    T_EQ_INT(out[1], 0);
    T_EQ_INT(out[2], 2);
    T_EQ_INT(heat_counts(ts, 4, today, 0, out), 0);
}

static void render_uses_no_escape_codes_when_color_off(void)
{
    int counts[10] = {0, 1, 2, 3, 4, 6, 7, 20, 0, 1};
    char buf[1024];
    size_t need = heat_render(counts, 10, 20000, 0, buf, sizeof buf);
    T_CHECK(strchr(buf, '\x1b') == NULL);
    T_EQ_INT(need, strlen(buf));
    T_CHECK(strncmp(buf, "Mon ", 4) == 0);
    T_CHECK(strstr(buf, "Sun ") != NULL);
    int rows = 0, glyphs[5] = {0};
    for (const char *p = buf; *p; p++) {
        if (*p == '\n') rows++;
        else if (*p == '.') glyphs[0]++;
        else if (*p == ':') glyphs[1]++;
        else if (*p == '+') glyphs[2]++;
        else if (*p == '*') glyphs[3]++;
        else if (*p == '#') glyphs[4]++;
    }
    T_EQ_INT(rows, 7);
    T_EQ_INT(glyphs[0], 2);   /* two zeros */
    T_EQ_INT(glyphs[1], 2);   /* 1, 1 */
    T_EQ_INT(glyphs[2], 2);   /* 2, 3 */
    T_EQ_INT(glyphs[3], 2);   /* 4, 6 */
    T_EQ_INT(glyphs[4], 2);   /* 7, 20 */
}

static void render_emits_color_when_on(void)
{
    int counts[3] = {0, 1, 9};
    char buf[1024];
    heat_render(counts, 3, 20000, 1, buf, sizeof buf);
    T_CHECK(strstr(buf, "\x1b[") != NULL);
    T_CHECK(strstr(buf, "\x1b[0m") != NULL);
}

static void render_never_overflows_and_terminates(void)
{
    int counts[30];
    for (int i = 0; i < 30; i++) counts[i] = i;
    char full[4096];
    size_t need = heat_render(counts, 30, 20000, 1, full, sizeof full);
    T_EQ_INT(need, strlen(full));
    for (size_t cap = 0; cap <= 64; cap++) {
        char guard[80];
        memset(guard, 'Z', sizeof guard);
        size_t r = heat_render(counts, 30, 20000, 1, guard, cap);
        T_EQ_INT(r, need);
        for (size_t i = cap; i < sizeof guard; i++)
            T_CHECK(guard[i] == 'Z');
        if (cap > 0) {
            T_EQ_INT(strlen(guard), cap - 1);
            T_CHECK(strncmp(guard, full, cap - 1) == 0);
        }
    }
    char one[1] = {'x'};
    heat_render(counts, 0, 20000, 0, one, 1);
    T_EQ_INT(one[0], 0);
}

static void render_weekday_alignment_is_fixed_by_today_day(void)
{
    set_tz("America/New_York");
    int counts[1] = {5};
    char buf[256];
    /* 2026-06-08 is a Monday, 2026-06-14 a Sunday. */
    heat_render(counts, 1, heat_local_day(utc(2026, 6, 8, 16, 0)), 0, buf, sizeof buf);
    T_CHECK(strstr(buf, "Mon * \n") != NULL);
    T_CHECK(strstr(buf, "Sun   \n") != NULL);
    heat_render(counts, 1, heat_local_day(utc(2026, 6, 14, 16, 0)), 0, buf, sizeof buf);
    T_CHECK(strstr(buf, "Sun * \n") != NULL);
    T_CHECK(strstr(buf, "Mon   \n") != NULL);
    /* Sunday then Monday: two columns, Mon row blank first, '*' second. */
    int two[2] = {5, 5};
    heat_render(two, 2, heat_local_day(utc(2026, 6, 15, 16, 0)), 0, buf, sizeof buf);
    T_CHECK(strstr(buf, "Mon   * \n") != NULL);
    T_CHECK(strstr(buf, "Sun *   \n") != NULL);
}

static void streak_caps_at_max(void)
{
    static int64_t ts[HEAT_MAX_STREAK + 1];
    int64_t today = 20000;
    for (int i = 0; i <= HEAT_MAX_STREAK; i++)
        ts[i] = (int64_t)(today - i) * 86400 + 12 * 3600;
    set_tz("UTC");
    T_EQ_INT(heat_streak(ts, HEAT_MAX_STREAK, today), HEAT_MAX_STREAK);
    T_EQ_INT(heat_streak(ts, HEAT_MAX_STREAK + 1, today), HEAT_MAX_STREAK);
    set_tz("America/New_York");
}

int main(void)
{
    const char *old = getenv("TZ");
    char saved[128] = "";
    if (old) { strncpy(saved, old, sizeof saved - 1); }
    T_RUN(dst_spring_forward_same_day);
    T_RUN(dst_fall_back_same_day);
    T_RUN(midnight_boundary_splits_days);
    T_RUN(half_hour_zone_buckets_correctly);
    T_RUN(streak_counts_consecutive_days);
    T_RUN(streak_survives_empty_today_until_day_ends);
    T_RUN(streak_breaks_after_gap);
    T_RUN(streak_tolerates_unsorted_and_duplicates);
    T_RUN(streak_across_dst_change);
    T_RUN(future_timestamps_ignored);
    T_RUN(empty_input_streak_zero);
    T_RUN(counts_fill_window_oldest_first);
    T_RUN(render_uses_no_escape_codes_when_color_off);
    T_RUN(render_emits_color_when_on);
    T_RUN(render_never_overflows_and_terminates);
    T_RUN(render_weekday_alignment_is_fixed_by_today_day);
    T_RUN(streak_caps_at_max);
    if (old) setenv("TZ", saved, 1); else unsetenv("TZ");
    tzset();
    return t_summary();
}
