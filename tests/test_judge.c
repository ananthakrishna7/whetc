#include "conf.h"
#include "judge.h"
#include "outcmp.h"
#include "utest_int.h"

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define SOL "tests/fixtures/solutions/"
#define NPROC 8

static Problem *prob;
static Lang lang_c, lang_py;

/* ---- helpers ---------------------------------------------------------- */

static int load_all(void)
{
    if (prob != NULL)
        return 0;
    static char buf[8192];
    char err[128];
    FILE *f = fopen("languages.toml", "rb");
    if (f == NULL)
        return -1;
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    Conf *t = conf_parse(buf, err, sizeof err);
    if (t == NULL)
        return -1;
    int rc = lang_load(t, "c", &lang_c, err, sizeof err) |
             lang_load(t, "python", &lang_py, err, sizeof err);
    prob = problem_load("tests/fixtures/judge/echo-two", err, sizeof err);
    if (prob == NULL)
        fprintf(stderr, "problem_load: %s\n", err);
    return rc == 0 && prob != NULL ? 0 : -1;
}

static int mk_workdir(char *buf, size_t n)
{
    snprintf(buf, n, "/tmp/whetc_judge_%d_XXXXXX", (int)getpid());
    return mkdtemp(buf) != NULL ? 0 : -1;
}

static void rm_workdir(const char *dir)
{
    DIR *d = opendir(dir);
    if (d != NULL) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            char p[600];
            if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
                continue;
            snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
            unlink(p);
        }
        closedir(d);
    }
    rmdir(dir);
}

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Judge sol in a fresh workdir. Returns 0 if the workdir could be made. */
static int judge_in_tmp(const Lang *l, const char *sol, JudgeResult *r, char *wd, size_t wdn)
{
    if (load_all() != 0 || mk_workdir(wd, wdn) != 0)
        return -1;
    *r = judge_run(prob, l, sol, wd);
    return 0;
}

/* True once pid no longer exists (or is only an unreaped zombie, which can
 * happen when an orphan's new parent does not reap, e.g. a container's PID 1).
 * Bounded retry: reparented orphans are reaped asynchronously. */
static int pid_gone(int pid)
{
    for (int i = 0; i < 400; i++) {
        if (kill((pid_t)pid, 0) != 0 && errno == ESRCH)
            return 1;
        char path[64], line[256];
        snprintf(path, sizeof path, "/proc/%d/stat", pid);
        FILE *f = fopen(path, "r");
        if (f != NULL) {
            char *got = fgets(line, sizeof line, f);
            fclose(f);
            char *rp = got != NULL ? strrchr(line, ')') : NULL;
            if (rp != NULL && rp[1] == ' ' && rp[2] == 'Z')
                return 1;
        }
        struct timespec ts = {0, 5 * 1000000L};
        nanosleep(&ts, NULL);
    }
    return 0;
}

/* Every pid recorded by loop.c in wd/loop.pid is gone. Returns 0 if so. */
static int loop_pids_gone(const char *wd)
{
    char path[600];
    snprintf(path, sizeof path, "%s/loop.pid", wd);
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return 1;
    int pid, seen = 0, bad = 0;
    while (fscanf(f, "%d", &pid) == 1) {
        seen++;
        if (!pid_gone(pid))
            bad++;
    }
    fclose(f);
    return seen == 2 && bad == 0 ? 0 : 2;
}

/* ---- output_equal ------------------------------------------------------ */

UTEST(outcmp, crlf_equals_lf)
{
    EXPECT_EQ_INT(output_equal("1\n2\n", "1\r\n2\r\n"), 1);
    EXPECT_EQ_INT(output_equal("1\r\n2\r\n", "1\n2\n"), 1);
}

UTEST(outcmp, trailing_whitespace_per_line_ignored)
{
    EXPECT_EQ_INT(output_equal("a\n", "a  \n"), 1);
    EXPECT_EQ_INT(output_equal("a \t\nb\n", "a\nb \n"), 1);
    EXPECT_EQ_INT(output_equal("a\r\n", "a \t \r\n"), 1);
}

UTEST(outcmp, final_newline_and_trailing_blank_lines_ignored)
{
    EXPECT_EQ_INT(output_equal("a\nb\n", "a\nb"), 1);
    EXPECT_EQ_INT(output_equal("a\nb", "a\nb\n"), 1);
    EXPECT_EQ_INT(output_equal("a\n", "a\n\n\n"), 1);
    EXPECT_EQ_INT(output_equal("a\n \n\t\n", "a\n"), 1);
    EXPECT_EQ_INT(output_equal("", "\n\n"), 1);
    EXPECT_EQ_INT(output_equal("", ""), 1);
}

UTEST(outcmp, real_differences_are_detected)
{
    EXPECT_EQ_INT(output_equal("a b", "a  b"), 0);
    EXPECT_EQ_INT(output_equal("1", "2"), 0);
    EXPECT_EQ_INT(output_equal("a\n\nb\n", "a\nb\n"), 0);
    EXPECT_EQ_INT(output_equal("a\nb\n", "a\n"), 0);
    EXPECT_EQ_INT(output_equal("a\n", "a\nb\n"), 0);
    EXPECT_EQ_INT(output_equal(" a", "a"), 0);
    EXPECT_EQ_INT(output_equal("", "x"), 0);
    EXPECT_EQ_INT(output_equal("\na", "a"), 0);
}

UTEST(outcmp, null_is_never_equal)
{
    EXPECT_EQ_INT(output_equal(NULL, "a"), 0);
    EXPECT_EQ_INT(output_equal("a", NULL), 0);
    EXPECT_EQ_INT(output_equal(NULL, NULL), 0);
}

UTEST(judge, verdict_names)
{
    EXPECT_STREQ(verdict_str(V_AC), "AC");
    EXPECT_STREQ(verdict_str(V_WA), "WA");
    EXPECT_STREQ(verdict_str(V_TLE), "TLE");
    EXPECT_STREQ(verdict_str(V_RE), "RE");
    EXPECT_STREQ(verdict_str(V_CE), "CE");
    EXPECT_STREQ(verdict_str(V_OLE), "OLE");
}

UTEST(judge, setup_loads)
{
    ASSERT_EQ_INT(load_all(), 0);
    EXPECT_EQ_INT(prob->ntests, 2);
}

/* ---- judge verdicts ---------------------------------------------------- */

UTEST(judge, echo_c_is_ac)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "echo.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_AC);
    EXPECT_TRUE(r.ms >= 0 && r.ms < 1000);
    rm_workdir(wd);
}

UTEST(judge, echo_py_is_ac)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_py, SOL "echo.py", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_AC);
    rm_workdir(wd);
}

UTEST(judge, relative_and_absolute_paths_both_work)
{
    JudgeResult r;
    char wd[256], abs[1024], cwd[600];
    ASSERT_TRUE(getcwd(cwd, sizeof cwd) != NULL);
    snprintf(abs, sizeof abs, "%s/" SOL "echo.c", cwd);
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, abs, &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_AC);
    rm_workdir(wd);
}

UTEST(judge, wrong_output_is_wa_on_test_zero)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "wrong.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_WA);
    EXPECT_EQ_INT(r.failed_test, 0);
    rm_workdir(wd);
}

UTEST(judge, closing_stdin_early_and_exiting_zero_is_wa)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "early.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_WA);
    EXPECT_EQ_INT(r.failed_test, 0);
    rm_workdir(wd);
}

UTEST(judge, infinite_loop_is_tle_and_group_is_killed)
{
    JudgeResult r;
    char wd[256];
    long t0 = now_ms();
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "loop.c", &r, wd, sizeof wd), 0);
    long took = now_ms() - t0;
    EXPECT_EQ_INT(r.verdict, V_TLE);
    EXPECT_EQ_INT(r.failed_test, 0);
    EXPECT_TRUE(took < prob->time_ms + 1000 + 2000 /* includes compile */);
    EXPECT_TRUE(r.ms >= prob->time_ms - 50 && r.ms < prob->time_ms + 1000);
    EXPECT_EQ_INT(loop_pids_gone(wd), 0);
    rm_workdir(wd);
}

UTEST(judge, endless_output_is_ole_quickly)
{
    JudgeResult r;
    char wd[256];
    long t0 = now_ms();
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "flood.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_OLE);
    EXPECT_TRUE(now_ms() - t0 < 5000);
    rm_workdir(wd);
}

UTEST(judge, null_dereference_is_re_with_signal_in_detail)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "crash.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_RE);
    EXPECT_EQ_INT(r.failed_test, 0);
    EXPECT_TRUE(strstr(r.detail, "SIGSEGV") != NULL || strstr(r.detail, "SIGBUS") != NULL);
    rm_workdir(wd);
}

UTEST(judge, syntax_error_is_ce_with_compiler_text)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "bad.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_CE);
    EXPECT_TRUE(strstr(r.detail, "bad.c") != NULL);
    EXPECT_TRUE(strlen(r.detail) < sizeof r.detail);
    rm_workdir(wd);
}

UTEST(judge, missing_solution_is_ce)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "does-not-exist.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_CE);
    EXPECT_TRUE(strstr(r.detail, "does-not-exist.c") != NULL);
    rm_workdir(wd);
}

UTEST(judge, solution_path_with_quote_and_space_is_handled)
{
    char wd[256], src[600];
    ASSERT_EQ_INT(load_all(), 0);
    ASSERT_EQ_INT(mk_workdir(wd, sizeof wd), 0);
    snprintf(src, sizeof src, "%s/it's echo.c", wd);
    FILE *f = fopen(SOL "echo.c", "rb");
    FILE *g = fopen(src, "wb");
    ASSERT_TRUE(f != NULL && g != NULL);
    int c;
    while ((c = fgetc(f)) != EOF)
        fputc(c, g);
    fclose(f);
    fclose(g);
    JudgeResult r = judge_run(prob, &lang_c, src, wd);
    EXPECT_EQ_INT(r.verdict, V_AC);
    rm_workdir(wd);
}

/* ---- races ------------------------------------------------------------- */

/* Fork n children that wait on a pipe barrier, then run fn(k). Returns the
 * number of children that did not exit 0. */
static int run_barrier(int nproc, int (*fn)(int))
{
    pid_t pids[NPROC];
    int fds[2];
    if (nproc > NPROC || pipe(fds) != 0)
        return nproc;
    for (int k = 0; k < nproc; k++) {
        fflush(NULL);
        pids[k] = fork();
        if (pids[k] == 0) {
            char c;
            ssize_t got;
            close(fds[1]);
            do {
                got = read(fds[0], &c, 1); /* EOF is the release signal */
            } while (got < 0 && errno == EINTR);
            if (got < 0)
                _exit(3);
            close(fds[0]);
            _exit(fn(k));
        }
    }
    close(fds[0]);
    close(fds[1]);
    int bad = 0;
    for (int k = 0; k < nproc; k++) {
        int st = 0;
        if (pids[k] < 0 || waitpid(pids[k], &st, 0) < 0 || !WIFEXITED(st) ||
            WEXITSTATUS(st) != 0)
            bad++;
    }
    return bad;
}

static int child_echo(int k)
{
    JudgeResult r;
    char wd[256];
    if (mk_workdir(wd, sizeof wd) != 0)
        return 1;
    r = k % 2 ? judge_run(prob, &lang_c, SOL "echo.c", wd)
              : judge_run(prob, &lang_py, SOL "echo.py", wd);
    rm_workdir(wd);
    return r.verdict == V_AC ? 0 : 2;
}

UTEST(judge, parallel_judges_do_not_interfere)
{
    ASSERT_EQ_INT(load_all(), 0);
    EXPECT_EQ_INT(run_barrier(NPROC, child_echo), 0);
}

static int child_loop(int k)
{
    JudgeResult r;
    char wd[256];
    (void)k;
    if (mk_workdir(wd, sizeof wd) != 0)
        return 1;
    r = judge_run(prob, &lang_c, SOL "loop.c", wd);
    int rc = 0;
    if (r.verdict != V_TLE || r.failed_test != 0)
        rc = 2;
    else if (loop_pids_gone(wd) != 0)
        rc = 3;
    rm_workdir(wd);
    return rc;
}

UTEST(judge, tle_is_stable_under_load)
{
    ASSERT_EQ_INT(load_all(), 0);
    EXPECT_EQ_INT(run_barrier(NPROC, child_loop), 0);
}

UTEST_MAIN();
