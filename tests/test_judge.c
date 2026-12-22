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

/* True if /proc says pid is an unreaped zombie (Linux only). */
static int pid_is_zombie(int pid)
{
    char path[64], line[256];
    snprintf(path, sizeof path, "/proc/%d/stat", pid);
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return 0;
    char *got = fgets(line, sizeof line, f);
    fclose(f);
    char *rp = got != NULL ? strrchr(line, ')') : NULL;
    return rp != NULL && rp[1] == ' ' && rp[2] == 'Z';
}

/* True once pid no longer exists (or is only an unreaped zombie, which can
 * happen when an orphan's new parent does not reap, e.g. a container's PID 1).
 * Bounded retry: reparented orphans are reaped asynchronously. */
static int pid_gone(int pid)
{
    for (int i = 0; i < 400; i++) {
        if ((kill((pid_t)pid, 0) != 0 && errno == ESRCH) || pid_is_zombie(pid))
            return 1;
        struct timespec ts = {0, 5 * 1000000L};
        nanosleep(&ts, NULL);
    }
    return 0;
}

/* Every pid and the process group recorded by loop.c in wd/loop.pid are gone:
 * kill(-pgid, 0) must give ESRCH (a zombie orphan left by a non-reaping PID 1
 * is tolerated on Linux). Returns 0 if so. */
static int loop_pids_gone(const char *wd)
{
    char path[600];
    snprintf(path, sizeof path, "%s/loop.pid", wd);
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return 1;
    int v[3], seen = 0, bad = 0;
    while (seen < 3 && fscanf(f, "%d", &v[seen]) == 1) {
        if (!pid_gone(v[seen]))
            bad++;
        seen++;
    }
    fclose(f);
    if (seen != 3 || bad != 0)
        return 2;
    for (int i = 0; i < 400; i++) {
        if (kill((pid_t)-v[2], 0) != 0 && errno == ESRCH)
            return 0;
        if (pid_is_zombie(v[1]))
            return 0;
        struct timespec ts = {0, 5 * 1000000L};
        nanosleep(&ts, NULL);
    }
    return 3;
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
    EXPECT_TRUE(r.ms >= 0 && r.ms < 5000);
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
    EXPECT_EQ_INT(loop_pids_gone(wd), 0); /* incl. kill(-pgid, 0) == ESRCH */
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

/* ---- fold-ins: signal state, NUL bytes, stderr flood -------------------- */

UTEST(judge, ignored_sigchld_in_caller_does_not_cause_false_tle)
{
    JudgeResult r;
    char wd[256];
    struct sigaction ign, old;
    memset(&ign, 0, sizeof ign);
    ign.sa_handler = SIG_IGN;
    sigemptyset(&ign.sa_mask);
    ASSERT_EQ_INT(load_all(), 0);
    ASSERT_EQ_INT(sigaction(SIGCHLD, &ign, &old), 0);
    int rc = judge_in_tmp(&lang_c, SOL "echo.c", &r, wd, sizeof wd);
    struct sigaction now;
    sigaction(SIGCHLD, NULL, &now);
    int still_ign = now.sa_handler == SIG_IGN;
    sigaction(SIGCHLD, &old, NULL);
    ASSERT_EQ_INT(rc, 0);
    EXPECT_EQ_INT(r.verdict, V_AC);
    EXPECT_TRUE(r.ms < 5000);
    EXPECT_TRUE(still_ign); /* the caller's disposition is restored */
    rm_workdir(wd);
}

UTEST(judge, child_starts_with_default_signals_and_empty_mask)
{
    JudgeResult r;
    char wd[256];
    struct sigaction ign, o1, o2, o3;
    sigset_t blk, oldmask;
    memset(&ign, 0, sizeof ign);
    ign.sa_handler = SIG_IGN;
    sigemptyset(&ign.sa_mask);
    ASSERT_EQ_INT(load_all(), 0);
    sigaction(SIGPIPE, &ign, &o1);
    sigaction(SIGXCPU, &ign, &o2);
    sigaction(SIGCHLD, &ign, &o3);
    sigemptyset(&blk);
    sigaddset(&blk, SIGUSR1);
    sigprocmask(SIG_BLOCK, &blk, &oldmask);
    int rc = judge_in_tmp(&lang_c, SOL "sigdfl.c", &r, wd, sizeof wd);
    sigprocmask(SIG_SETMASK, &oldmask, NULL);
    sigaction(SIGPIPE, &o1, NULL);
    sigaction(SIGXCPU, &o2, NULL);
    sigaction(SIGCHLD, &o3, NULL);
    ASSERT_EQ_INT(rc, 0);
    EXPECT_EQ_INT(r.verdict, V_AC);
    rm_workdir(wd);
}

UTEST(judge, embedded_nul_byte_is_not_accepted_by_truncation)
{
    JudgeResult r;
    char wd[256];
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "nul.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_WA);
    EXPECT_EQ_INT(r.failed_test, 0);
    rm_workdir(wd);
}

UTEST(judge, endless_stderr_flood_is_tle_quickly_and_bounded)
{
    JudgeResult r;
    char wd[256];
    long t0 = now_ms();
    ASSERT_EQ_INT(judge_in_tmp(&lang_c, SOL "errflood.c", &r, wd, sizeof wd), 0);
    EXPECT_EQ_INT(r.verdict, V_TLE);
    EXPECT_TRUE(now_ms() - t0 < prob->time_ms + 1000 + 3000 /* incl. compile */);
    EXPECT_TRUE(strstr(r.detail, "time limit of") != NULL);
    rm_workdir(wd);
}

/* ---- judge_debug ------------------------------------------------------- */

/* Run judge_debug into a malloc'd string (caller frees). */
static int debug_capture(const Lang *l, const char *sol, size_t idx, char **text)
{
    char wd[256];
    char *buf = NULL;
    size_t blen = 0;
    if (load_all() != 0 || mk_workdir(wd, sizeof wd) != 0)
        return -99;
    FILE *o = open_memstream(&buf, &blen);
    if (o == NULL)
        return -99;
    int rc = judge_debug(prob, l, sol, idx, wd, o);
    fclose(o);
    rm_workdir(wd);
    *text = buf;
    return rc;
}

UTEST(debug, heap_overflow_reports_asan)
{
    char *t = NULL;
    int rc = debug_capture(&lang_c, SOL "overflow.c", 0, &t);
    ASSERT_EQ_INT(rc, 0);
    ASSERT_TRUE(t != NULL);
    /* Fails loudly (not skipped) if the host toolchain lacks ASan. */
    int has_asan = strstr(t, "AddressSanitizer") != NULL;
    int has_kind = strstr(t, "heap-buffer-overflow") != NULL;
    int has_write = strstr(t, "WRITE of size 4") != NULL;
    /* The faulting frame is "main .../overflow.c:11" when the host has a working
     * symbolizer (addr2line / llvm-symbolizer); without one it is only
     * "(.../solution.bin+0x...)". Either way the report must point at our code. */
    int has_frame = strstr(t, "overflow.c") != NULL || strstr(t, "solution.bin") != NULL;
    if (!(has_asan && has_kind && has_write && has_frame))
        fprintf(stderr, "---- captured debug output ----\n%s\n---- end ----\n", t);
    EXPECT_TRUE(has_asan);
    EXPECT_TRUE(has_kind);
    EXPECT_TRUE(has_write);
    EXPECT_TRUE(has_frame);
    free(t);
}

UTEST(debug, python_exception_shows_traceback)
{
    char *t = NULL;
    /* Test 1 is "hello world": third_word() raises IndexError. */
    int rc = debug_capture(&lang_py, SOL "pyerr.py", 0, &t);
    ASSERT_EQ_INT(rc, 0);
    ASSERT_TRUE(t != NULL);
    EXPECT_TRUE(strstr(t, "Traceback") != NULL);
    EXPECT_TRUE(strstr(t, "IndexError") != NULL);
    free(t);
}

UTEST(debug, passing_run_returns_zero_and_shows_stdout)
{
    char *t = NULL;
    ASSERT_EQ_INT(debug_capture(&lang_c, SOL "echo.c", 1, &t), 0);
    ASSERT_TRUE(t != NULL);
    EXPECT_TRUE(strstr(t, "== stdout ==") != NULL);
    EXPECT_TRUE(strstr(t, "== exit: 0") != NULL);
    free(t);
}

UTEST(debug, stderr_flood_is_truncated_with_visible_marker)
{
    char *t = NULL;
    ASSERT_EQ_INT(debug_capture(&lang_c, SOL "errflood.c", 0, &t), 0);
    ASSERT_TRUE(t != NULL);
    EXPECT_TRUE(strstr(t, "(stderr truncated at 1048576 bytes)") != NULL);
    EXPECT_TRUE(strstr(t, "timed out") != NULL);
    free(t);
}

UTEST(debug, build_failure_returns_minus_one_with_output)
{
    char *t = NULL;
    int rc = debug_capture(&lang_c, SOL "bad.c", 0, &t);
    EXPECT_EQ_INT(rc, -1);
    ASSERT_TRUE(t != NULL);
    EXPECT_TRUE(strstr(t, "bad.c") != NULL);
    free(t);
}

UTEST(debug, unknown_test_index_returns_minus_one)
{
    char *t = NULL;
    int rc = debug_capture(&lang_c, SOL "echo.c", 99, &t);
    EXPECT_EQ_INT(rc, -1);
    ASSERT_TRUE(t != NULL);
    EXPECT_TRUE(strstr(t, "test") != NULL && strlen(t) > 0);
    free(t);
}

UTEST_MAIN();
