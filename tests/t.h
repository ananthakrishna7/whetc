/* Minimal test harness. Include from a test file, define test functions
 * (void fn(void)), call T_RUN(fn) from main(), return t_summary(). */
#ifndef WHETC_T_H
#define WHETC_T_H

#include <stdio.h>
#include <string.h>

static int t_checks_passed;
static int t_checks_failed;

#define T_CHECK(cond)                                                       \
    do {                                                                    \
        if (cond) {                                                         \
            t_checks_passed++;                                              \
        } else {                                                            \
            t_checks_failed++;                                              \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                   \
    } while (0)

#define T_EQ_INT(a, b)                                                      \
    do {                                                                    \
        long long t_a_ = (long long)(a), t_b_ = (long long)(b);             \
        if (t_a_ == t_b_) {                                                 \
            t_checks_passed++;                                              \
        } else {                                                            \
            t_checks_failed++;                                              \
            fprintf(stderr, "FAIL %s:%d: %s == %s (%lld != %lld)\n",        \
                    __FILE__, __LINE__, #a, #b, t_a_, t_b_);                \
        }                                                                   \
    } while (0)

#define T_EQ_STR(a, b)                                                      \
    do {                                                                    \
        const char *t_a_ = (a), *t_b_ = (b);                                \
        if (t_a_ != NULL && t_b_ != NULL && strcmp(t_a_, t_b_) == 0) {      \
            t_checks_passed++;                                              \
        } else {                                                            \
            t_checks_failed++;                                              \
            fprintf(stderr, "FAIL %s:%d: %s == %s (\"%s\" != \"%s\")\n",    \
                    __FILE__, __LINE__, #a, #b,                             \
                    t_a_ ? t_a_ : "(null)", t_b_ ? t_b_ : "(null)");        \
        }                                                                   \
    } while (0)

#define T_RUN(fn) ((fn)())

/* Prints "N passed, M failed"; returns non-zero when any check failed. */
static inline int t_summary(void)
{
    printf("%d passed, %d failed\n", t_checks_passed, t_checks_failed);
    return t_checks_failed != 0;
}

#endif
