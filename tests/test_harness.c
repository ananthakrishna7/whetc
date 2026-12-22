/* Proves the harness itself: a failing check must make a binary exit non-zero. */
#include "t.h"
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

/* Runs body in a child with its own counters; returns the child's exit status. */
static int child_status(void (*body)(void))
{
    pid_t pid = fork();
    if (pid == 0) {
        if (freopen("/dev/null", "w", stderr) == NULL) _exit(99);
        body();
        _exit(t_summary());
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 255;
}

static void body_pass(void)     { T_EQ_INT(1, 1); T_EQ_STR("a", "a"); T_CHECK(1); }
static void body_fail_int(void) { T_EQ_INT(1, 2); }
static void body_fail_str(void) { T_EQ_STR("a", "b"); }
static void body_fail_null(void){ T_EQ_STR(NULL, "b"); }

static void failing_checks_exit_nonzero(void)
{
    T_EQ_INT(child_status(body_pass), 0);
    T_CHECK(child_status(body_fail_int) != 0);
    T_CHECK(child_status(body_fail_str) != 0);
    T_CHECK(child_status(body_fail_null) != 0);
}

int main(void)
{
    T_RUN(failing_checks_exit_nonzero);
    return t_summary();
}
