#include "reviewlog.h"
#include <stdlib.h>
#include <string.h>

#define RL_SECONDS_PER_DAY 86400

static int rl_cmp_i64(int64_t x, int64_t y)
{
    return (x > y) - (x < y);
}

/* Order by (ts, id): the output order. */
static int rl_cmp_ts_id(const void *pa, const void *pb)
{
    const ReviewEvent *x = pa, *y = pb;
    int c = rl_cmp_i64(x->ts, y->ts);
    return c != 0 ? c : strcmp(x->id, y->id);
}

/* Order by id, then (ts, device, problem, quality): the first of each id
 * group is the copy to keep. */
static int rl_cmp_id_content(const void *pa, const void *pb)
{
    const ReviewEvent *x = pa, *y = pb;
    int c = strcmp(x->id, y->id);
    if (c == 0) {
        c = rl_cmp_i64(x->ts, y->ts);
    }
    if (c == 0) {
        c = strcmp(x->device, y->device);
    }
    if (c == 0) {
        c = strcmp(x->problem, y->problem);
    }
    if (c == 0) {
        c = (x->quality > y->quality) - (x->quality < y->quality);
    }
    return c;
}

ReviewEvent *rl_merge(const ReviewEvent *a, size_t an,
                      const ReviewEvent *b, size_t bn, size_t *out_n)
{
    size_t total = an + bn;
    ReviewEvent *buf = malloc((total > 0 ? total : 1) * sizeof *buf);
    if (buf == NULL) {
        *out_n = 0;
        return NULL;
    }
    if (an > 0) {
        memcpy(buf, a, an * sizeof *buf);
    }
    if (bn > 0) {
        memcpy(buf + an, b, bn * sizeof *buf);
    }
    size_t kept = 0;
    if (total > 0) {
        qsort(buf, total, sizeof *buf, rl_cmp_id_content);
        for (size_t i = 0; i < total; i++) {
            if (kept == 0 || strcmp(buf[kept - 1].id, buf[i].id) != 0) {
                buf[kept++] = buf[i];
            }
        }
        qsort(buf, kept, sizeof *buf, rl_cmp_ts_id);
    }
    *out_n = kept;
    return buf;
}

Sm2State rl_state(const ReviewEvent *evs, size_t n, const char *problem,
                  int64_t *due_ts)
{
    Sm2State s = sm2_initial();
    if (due_ts != NULL) {
        *due_ts = 0;
    }
    ReviewEvent *sel = malloc((n > 0 ? n : 1) * sizeof *sel);
    if (sel == NULL) {
        return s;
    }
    size_t m = 0;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(evs[i].problem, problem) == 0) {
            sel[m++] = evs[i];
        }
    }
    if (m > 0) {
        qsort(sel, m, sizeof *sel, rl_cmp_ts_id);
        for (size_t i = 0; i < m; i++) {
            s = sm2_next(s, sel[i].quality);
        }
        if (due_ts != NULL) {
            *due_ts = sel[m - 1].ts + (int64_t)s.interval_days * RL_SECONDS_PER_DAY;
        }
    }
    free(sel);
    return s;
}
