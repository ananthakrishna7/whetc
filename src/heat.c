#include "heat.h"

#include <string.h>
#include <time.h>

/* Days since 1970-01-01 of a proleptic Gregorian date (Hinnant). */
static int64_t days_from_civil(int64_t y, int m, int d)
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int64_t heat_local_day(int64_t ts)
{
    time_t t = (time_t)ts;
    struct tm tm;
    if (localtime_r(&t, &tm) == NULL)
        return 0;
    return days_from_civil((int64_t)tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

size_t heat_counts(const int64_t *ts, size_t n, int64_t today_day, int days, int *out)
{
    size_t counted = 0;
    if (days <= 0 || out == NULL)
        return 0;
    for (int i = 0; i < days; i++)
        out[i] = 0;
    for (size_t i = 0; i < n; i++) {
        int64_t age = today_day - heat_local_day(ts[i]);
        if (age < 0 || age >= days)
            continue;
        out[days - 1 - (int)age]++;
        counted++;
    }
    return counted;
}

int heat_streak(const int64_t *ts, size_t n, int64_t today_day)
{
    unsigned char seen[HEAT_MAX_STREAK + 1] = {0}; /* index = age in days */
    for (size_t i = 0; i < n; i++) {
        int64_t age = today_day - heat_local_day(ts[i]);
        if (age >= 0 && age <= HEAT_MAX_STREAK)
            seen[age] = 1;
    }
    int start = seen[0] ? 0 : 1;
    int streak = 0;
    for (int a = start; a <= HEAT_MAX_STREAK && seen[a]; a++)
        streak++;
    return streak > HEAT_MAX_STREAK ? HEAT_MAX_STREAK : streak;
}

/* Bounded appender: tracks the full length, copies only what fits. */
typedef struct Out {
    char *buf;
    size_t cap;
    size_t len;
} Out;

static void out_put(Out *o, const char *s)
{
    size_t l = strlen(s);
    if (o->cap > 0 && o->len < o->cap - 1) {
        size_t room = o->cap - 1 - o->len;
        memcpy(o->buf + o->len, s, l < room ? l : room);
    }
    o->len += l;
}

static int level_of(int c)
{
    if (c <= 0) return 0;
    if (c == 1) return 1;
    if (c <= 3) return 2;
    if (c <= 6) return 3;
    return 4;
}

size_t heat_render(const int *counts, int days, int use_color, char *buf, size_t buflen)
{
    static const char *const names[7] = {"Mon ", "Tue ", "Wed ", "Thu ", "Fri ", "Sat ", "Sun "};
    static const char glyph[5] = {'.', ':', '+', '*', '#'};
    static const char *const color[5] = {
        "\x1b[38;5;238m", "\x1b[38;5;22m", "\x1b[38;5;28m", "\x1b[38;5;34m", "\x1b[38;5;46m"};
    Out o = {buf, buflen, 0};

    if (days > 0 && counts != NULL) {
        /* Mon=0; 1970-01-01 (day 0) was a Thursday (3). */
        int64_t today = heat_local_day((int64_t)time(NULL));
        int64_t first = today - (days - 1);
        int offset = (int)((((first + 3) % 7) + 7) % 7);
        int weeks = (offset + days + 6) / 7;
        for (int row = 0; row < 7; row++) {
            out_put(&o, names[row]);
            for (int w = 0; w < weeks; w++) {
                int idx = w * 7 + row - offset;
                char cell[2] = {' ', 0};
                if (idx >= 0 && idx < days) {
                    int lv = level_of(counts[idx]);
                    cell[0] = glyph[lv];
                    if (use_color) out_put(&o, color[lv]);
                    out_put(&o, cell);
                    if (use_color) out_put(&o, "\x1b[0m");
                } else {
                    out_put(&o, cell);
                }
                out_put(&o, " ");
            }
            out_put(&o, "\n");
        }
    }
    if (buflen > 0)
        buf[o.len < buflen ? o.len : buflen - 1] = '\0';
    return o.len;
}
