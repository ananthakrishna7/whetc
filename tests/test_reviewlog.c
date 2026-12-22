#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "t.h"
#include "reviewlog.h"

static ReviewEvent ev(const char *id, const char *problem, int64_t ts, int q,
                      const char *device)
{
    ReviewEvent e;
    memset(&e, 0, sizeof e);
    strcpy(e.id, id);
    strcpy(e.problem, problem);
    e.ts = ts;
    e.quality = q;
    strcpy(e.device, device);
    return e;
}

static int same(const ReviewEvent *x, const ReviewEvent *y)
{
    return strcmp(x->id, y->id) == 0 && strcmp(x->problem, y->problem) == 0 &&
           x->ts == y->ts && x->quality == y->quality &&
           strcmp(x->device, y->device) == 0;
}

static int same_list(const ReviewEvent *x, size_t xn, const ReviewEvent *y, size_t yn)
{
    if (xn != yn) {
        return 0;
    }
    for (size_t i = 0; i < xn; i++) {
        if (!same(&x[i], &y[i])) {
            return 0;
        }
    }
    return 1;
}

static void merge_is_union_by_id(void)
{
    ReviewEvent a[] = {ev("a1", "p", 10, 4, "d1"), ev("a2", "p", 20, 4, "d1")};
    ReviewEvent b[] = {ev("a2", "p", 20, 4, "d1"), ev("b1", "q", 15, 5, "d2")};
    size_t n = 99;
    ReviewEvent *m = rl_merge(a, 2, b, 2, &n);
    T_CHECK(m != NULL);
    T_EQ_INT(n, 3);
    free(m);
}

static void merge_is_idempotent(void)
{
    ReviewEvent a[] = {ev("a1", "p", 10, 4, "d1"), ev("a2", "p", 20, 4, "d1")};
    ReviewEvent b[] = {ev("a2", "p", 20, 4, "d1"), ev("b1", "q", 15, 5, "d2")};
    size_t n1 = 0, n2 = 0;
    ReviewEvent *m1 = rl_merge(a, 2, b, 2, &n1);
    ReviewEvent *m2 = rl_merge(m1, n1, b, 2, &n2);
    T_CHECK(m1 != NULL && m2 != NULL);
    T_CHECK(same_list(m1, n1, m2, n2));
    free(m1);
    free(m2);
}

static void merge_sorted_by_ts_then_id(void)
{
    ReviewEvent a[] = {ev("z", "p", 5, 4, "d"), ev("b", "p", 5, 4, "d")};
    ReviewEvent b[] = {ev("a", "p", 5, 4, "d"), ev("c", "p", 1, 4, "d")};
    size_t n = 0;
    ReviewEvent *m = rl_merge(a, 2, b, 2, &n);
    T_EQ_INT(n, 4);
    if (m != NULL && n == 4) {
        T_EQ_STR(m[0].id, "c");
        T_EQ_STR(m[1].id, "a");
        T_EQ_STR(m[2].id, "b");
        T_EQ_STR(m[3].id, "z");
    }
    free(m);
}

static void merge_handles_empty_sides(void)
{
    ReviewEvent a[] = {ev("a1", "p", 10, 4, "d1")};
    size_t n = 99;
    ReviewEvent *m = rl_merge(a, 1, NULL, 0, &n);
    T_EQ_INT(n, 1);
    T_CHECK(m != NULL && same(&m[0], &a[0]));
    free(m);

    m = rl_merge(NULL, 0, a, 1, &n);
    T_EQ_INT(n, 1);
    T_CHECK(m != NULL && same(&m[0], &a[0]));
    free(m);

    n = 99;
    m = rl_merge(NULL, 0, NULL, 0, &n);
    T_EQ_INT(n, 0);
    T_CHECK(m != NULL); /* documented: non-NULL even when empty */
    free(m);
}

static void duplicate_ids_with_different_data_keep_first_by_ts_then_id(void)
{
    ReviewEvent a[] = {ev("x", "p", 30, 4, "d1")};
    ReviewEvent b[] = {ev("x", "p", 20, 5, "d2")};
    ReviewEvent c[] = {ev("y", "p", 7, 3, "dB")};
    ReviewEvent d[] = {ev("y", "p", 7, 3, "dA")};
    size_t n1 = 0, n2 = 0;
    ReviewEvent *m1 = rl_merge(a, 1, b, 1, &n1);
    ReviewEvent *m2 = rl_merge(b, 1, a, 1, &n2);
    T_EQ_INT(n1, 1);
    T_CHECK(m1 != NULL && m2 != NULL && same_list(m1, n1, m2, n2));
    if (m1 != NULL && n1 == 1) {
        T_EQ_INT(m1[0].ts, 20);
        T_EQ_INT(m1[0].quality, 5);
    }
    free(m1);
    free(m2);

    /* tie on ts: device decides */
    m1 = rl_merge(c, 1, d, 1, &n1);
    m2 = rl_merge(d, 1, c, 1, &n2);
    T_CHECK(m1 != NULL && m2 != NULL && same_list(m1, n1, m2, n2));
    if (m1 != NULL && n1 == 1) {
        T_EQ_STR(m1[0].device, "dA");
    }
    free(m1);
    free(m2);

    /* duplicate within one input */
    ReviewEvent e[] = {ev("x", "p", 30, 4, "d1"), ev("x", "p", 20, 5, "d2")};
    m1 = rl_merge(e, 2, NULL, 0, &n1);
    T_EQ_INT(n1, 1);
    if (m1 != NULL && n1 == 1) {
        T_EQ_INT(m1[0].ts, 20);
    }
    free(m1);
}

static void replay_matches_sm2_vectors(void)
{
    /* deliberately unsorted */
    ReviewEvent evs[] = {ev("e3", "p", 3000, 4, "d"), ev("e1", "p", 1000, 5, "d"),
                         ev("e2", "p", 2000, 5, "d")};
    int64_t due = -1;
    Sm2State s = rl_state(evs, 3, "p", &due);
    T_EQ_INT(s.reps, 3);
    T_EQ_INT(s.interval_days, 16);
    T_EQ_INT(s.ease_milli, 2700);
    T_EQ_INT(due, 3000 + 16 * 86400);

    s = rl_state(evs, 3, "never", &due);
    T_EQ_INT(s.reps, 0);
    T_EQ_INT(s.ease_milli, 2500);
    T_EQ_INT(due, 0);

    s = rl_state(NULL, 0, "p", &due);
    T_EQ_INT(due, 0);
    s = rl_state(evs, 3, "p", NULL);
    T_EQ_INT(s.reps, 3);
}

static void replay_ignores_other_problems(void)
{
    ReviewEvent evs[] = {ev("e1", "p", 1000, 5, "d"), ev("o1", "q", 1500, 1, "d"),
                         ev("e2", "p", 2000, 5, "d"), ev("o2", "q", 9999, 1, "d")};
    int64_t due = 0;
    Sm2State s = rl_state(evs, 4, "p", &due);
    T_EQ_INT(s.reps, 2);
    T_EQ_INT(s.interval_days, 6);
    T_EQ_INT(due, 2000 + 6 * 86400);
}

static void replay_applies_identical_duplicates_once(void)
{
    ReviewEvent evs[] = {ev("e1", "p", 1000, 5, "d"), ev("e1", "p", 1000, 5, "d"),
                         ev("e2", "p", 2000, 5, "d")};
    int64_t due = 0;
    Sm2State s = rl_state(evs, 3, "p", &due);
    T_EQ_INT(s.reps, 2);
    T_EQ_INT(s.interval_days, 6);
    T_EQ_INT(due, 2000 + 6 * 86400);
}

static void replay_same_ts_id_different_quality_is_order_independent(void)
{
    ReviewEvent x[] = {ev("e", "p", 1000, 5, "d"), ev("e", "p", 1000, 1, "d")};
    ReviewEvent y[] = {ev("e", "p", 1000, 1, "d"), ev("e", "p", 1000, 5, "d")};
    int64_t d1 = 0, d2 = 0;
    Sm2State s1 = rl_state(x, 2, "p", &d1);
    Sm2State s2 = rl_state(y, 2, "p", &d2);
    T_EQ_INT(s1.reps, s2.reps);
    T_EQ_INT(s1.interval_days, s2.interval_days);
    T_EQ_INT(s1.ease_milli, s2.ease_milli);
    T_EQ_INT(d1, d2);
    T_EQ_INT(s1.reps, 1); /* q=1 then q=5 */
}

static void merge_size_overflow_returns_null(void)
{
    ReviewEvent one = ev("a", "p", 1, 4, "d");
    size_t n = 99;
    ReviewEvent *m = rl_merge(&one, SIZE_MAX / 2, &one, SIZE_MAX / 2, &n);
    T_CHECK(m == NULL);
    T_EQ_INT(n, 0);
    n = 99;
    m = rl_merge(&one, SIZE_MAX, &one, 2, &n);
    T_CHECK(m == NULL);
    T_EQ_INT(n, 0);
}

int main(void)
{
    T_RUN(merge_is_union_by_id);
    T_RUN(merge_is_idempotent);
    T_RUN(merge_sorted_by_ts_then_id);
    T_RUN(merge_handles_empty_sides);
    T_RUN(duplicate_ids_with_different_data_keep_first_by_ts_then_id);
    T_RUN(replay_matches_sm2_vectors);
    T_RUN(replay_ignores_other_problems);
    T_RUN(replay_applies_identical_duplicates_once);
    T_RUN(replay_same_ts_id_different_quality_is_order_independent);
    T_RUN(merge_size_overflow_returns_null);
    return t_summary();
}
