#include "judge.h"

#include "outcmp.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define OUT_CAP ((size_t)16 << 20)
#define COMPILE_MS 30000
#define COMPILE_CAP ((size_t)1 << 20)
#define ERR_KEEP 1024
#define PATHBUF (PATH_MAX + 16)
#define QBUF (2 * PATHBUF + 8)

/** What to run and under which limits (internal). */
typedef struct RunSpec {
    const char *cmd;         /**< passed to /bin/sh -c */
    const char *cwd;         /**< child working directory */
    const char *stdin_path;  /**< file for stdin, or NULL for /dev/null */
    int merge_err;           /**< nonzero: stderr shares the stdout pipe */
    int timeout_ms;          /**< wall-clock limit */
    long cpu_s;              /**< RLIMIT_CPU seconds, 0 = none */
    long as_bytes;           /**< RLIMIT_AS bytes, 0 = none */
    size_t out_cap;          /**< stdout capture cap */
    size_t err_cap;          /**< stderr bytes kept (the rest is read and discarded) */
} RunSpec;

typedef enum RunStatus { RUN_DONE, RUN_TIMEOUT, RUN_OVERFLOW, RUN_FAIL } RunStatus;

/** Result of one run (internal). out is malloc'd and NUL-terminated. */
typedef struct RunOut {
    RunStatus status;
    int wstatus;             /**< waitpid status when RUN_DONE */
    char *out;
    size_t len;
    size_t outcap;           /**< allocated size of out */
    char *err;               /**< stderr kept up to err_cap; malloc'd, NUL-terminated */
    size_t errlen;
    size_t errcap;           /**< allocated size of err */
    int err_trunc;           /**< nonzero: stderr beyond err_cap was discarded */
    int ms;
    char why[128];           /**< RUN_FAIL reason */
} RunOut;

const char *verdict_str(Verdict v)
{
    switch (v) {
    case V_AC: return "AC";
    case V_WA: return "WA";
    case V_TLE: return "TLE";
    case V_RE: return "RE";
    case V_CE: return "CE";
    case V_OLE: return "OLE";
    }
    return "?";
}

static long mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

#if defined(__GNUC__) || defined(__clang__)
#define PRINTF_FMT(f, a) __attribute__((format(printf, f, a)))
#else
#define PRINTF_FMT(f, a)
#endif

static void set_detail(JudgeResult *r, const char *fmt, ...) PRINTF_FMT(2, 3);
static void set_detail(JudgeResult *r, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->detail, sizeof r->detail, fmt, ap);
    va_end(ap);
}

static void fail(RunOut *ro, const char *what)
{
    ro->status = RUN_FAIL;
    snprintf(ro->why, sizeof ro->why, "%s: %s", what, strerror(errno));
}

static void close_fd(int *fd)
{
    if (*fd >= 0) {
        close(*fd);
        *fd = -1;
    }
}

static int set_nonblock_cloexec(int fd)
{
    int fl = fcntl(fd, F_GETFL);
    if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) < 0)
        return -1;
    int fdf = fcntl(fd, F_GETFD);
    if (fdf < 0 || fcntl(fd, F_SETFD, fdf | FD_CLOEXEC) < 0)
        return -1;
    return 0;
}

/* Grow *buf (currently *cap bytes) geometrically so it holds at least need
 * bytes. Returns 0 on success, -1 if out of memory. */
static int grow(char **buf, size_t *cap, size_t need)
{
    if (need <= *cap)
        return 0;
    size_t nc = *cap < 256 ? 256 : *cap;
    while (nc < need)
        nc *= 2;
    char *nb = realloc(*buf, nc);
    if (nb == NULL)
        return -1;
    *buf = nb;
    *cap = nc;
    return 0;
}

/* Drain what is readable now from fd, but not past the deadline. Returns 1 at
 * EOF (or hard error), 0 if more may come. stdout data goes to ro->out
 * (overflow sets *over); stderr data is kept up to sp->err_cap bytes and the
 * rest is read and discarded, so a flood cannot grow memory. */
static int drain(int fd, int is_out, const RunSpec *sp, RunOut *ro, int *over, long deadline)
{
    char tmp[65536];
    for (;;) {
        if (mono_ms() >= deadline)
            return 0; /* the poll loop notices the timeout */
        ssize_t n;
        if (is_out) {
            size_t want = sizeof tmp;
            size_t room = sp->out_cap + 1 - ro->len;
            if (want > room)
                want = room;
            if (grow(&ro->out, &ro->outcap, ro->len + want + 1) != 0) {
                errno = ENOMEM;
                fail(ro, "realloc");
                return 1;
            }
            n = read(fd, ro->out + ro->len, want);
        } else {
            n = read(fd, tmp, sizeof tmp);
        }
        if (n > 0) {
            if (is_out) {
                ro->len += (size_t)n;
                if (ro->len > sp->out_cap) {
                    *over = 1;
                    return 0;
                }
            } else {
                size_t take = (size_t)n;
                if (take > sp->err_cap - ro->errlen) {
                    take = sp->err_cap - ro->errlen;
                    ro->err_trunc = 1;
                }
                if (take > 0) {
                    if (grow(&ro->err, &ro->errcap, ro->errlen + take + 1) != 0) {
                        errno = ENOMEM;
                        fail(ro, "realloc");
                        return 1;
                    }
                    memcpy(ro->err + ro->errlen, tmp, take);
                    ro->errlen += take;
                }
            }
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return 0;
        return 1;
    }
}

static void run_free(RunOut *ro)
{
    free(ro->out);
    free(ro->err);
    ro->out = ro->err = NULL;
}

/* Reap pid (blocking, EINTR-safe). */
static int reap(pid_t pid, int *wstatus)
{
    pid_t w;
    do {
        w = waitpid(pid, wstatus, 0);
    } while (w < 0 && errno == EINTR);
    return w == pid ? 0 : -1;
}

static void child_exec(const RunSpec *sp, int inf, const int op[2], const int ep[2])
{
    struct rlimit rl;
    sigset_t none;
    setpgid(0, 0);
    /* Do not inherit the judge's signal state: default dispositions, empty mask. */
    signal(SIGPIPE, SIG_DFL);
    signal(SIGXCPU, SIG_DFL);
    signal(SIGCHLD, SIG_DFL);
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    if (sp->cwd != NULL && chdir(sp->cwd) != 0)
        _exit(126);
    if (dup2(inf, 0) < 0 || dup2(op[1], 1) < 0 ||
        dup2(sp->merge_err ? op[1] : ep[1], 2) < 0)
        _exit(126);
    rl.rlim_cur = rl.rlim_max = 0;
    setrlimit(RLIMIT_CORE, &rl);
    if (sp->cpu_s > 0) {
        rl.rlim_cur = (rlim_t)sp->cpu_s;
        rl.rlim_max = (rlim_t)sp->cpu_s + 1;
        setrlimit(RLIMIT_CPU, &rl);
    }
    if (sp->as_bytes > 0) {
        rl.rlim_cur = rl.rlim_max = (rlim_t)sp->as_bytes;
        setrlimit(RLIMIT_AS, &rl); /* best effort: fails or is ignored on macOS */
    }
    execl("/bin/sh", "sh", "-c", sp->cmd, (char *)0);
    _exit(127);
}

/* Run one command to completion or limit. The process group is always killed
 * and the leader reaped before returning. */
static void run_cmd(const RunSpec *sp, RunOut *ro)
{
    memset(ro, 0, sizeof *ro);
    int inf = -1, op[2] = {-1, -1}, ep[2] = {-1, -1};
    long t0 = mono_ms();
    pid_t pid;
    struct sigaction dfl, oldchld;
    int chld_saved = 0;

    ro->out = malloc(1);
    ro->err = malloc(1);
    if (ro->out == NULL || ro->err == NULL) {
        errno = ENOMEM;
        fail(ro, "malloc");
        return;
    }
    ro->out[0] = ro->err[0] = '\0';
    ro->outcap = ro->errcap = 1;
    inf = open(sp->stdin_path != NULL ? sp->stdin_path : "/dev/null", O_RDONLY | O_CLOEXEC);
    if (inf < 0) {
        fail(ro, sp->stdin_path != NULL ? sp->stdin_path : "/dev/null");
        return;
    }
    if (pipe(op) != 0 || (!sp->merge_err && pipe(ep) != 0)) {
        fail(ro, "pipe");
        goto cleanup;
    }
    if (set_nonblock_cloexec(op[0]) != 0 || set_nonblock_cloexec(op[1]) != 0 ||
        (!sp->merge_err && (set_nonblock_cloexec(ep[0]) != 0 || set_nonblock_cloexec(ep[1]) != 0))) {
        fail(ro, "fcntl");
        goto cleanup;
    }
    /* The child's ends must be blocking: clear O_NONBLOCK on the write ends. */
    {
        int fl = fcntl(op[1], F_GETFL);
        if (fl < 0 || fcntl(op[1], F_SETFL, fl & ~O_NONBLOCK) < 0) {
            fail(ro, "fcntl");
            goto cleanup;
        }
        if (!sp->merge_err) {
            fl = fcntl(ep[1], F_GETFL);
            if (fl < 0 || fcntl(ep[1], F_SETFL, fl & ~O_NONBLOCK) < 0) {
                fail(ro, "fcntl");
                goto cleanup;
            }
        }
    }
    /* waitid/waitpid must not depend on the caller's SIGCHLD disposition: with
     * SIG_IGN children are auto-reaped and waitid fails with ECHILD. */
    memset(&dfl, 0, sizeof dfl);
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    if (sigaction(SIGCHLD, &dfl, &oldchld) != 0) {
        fail(ro, "sigaction");
        goto cleanup;
    }
    chld_saved = 1; /* NB: the SIGCHLD swap is process-wide, so run_cmd (used by judge_run and judge_debug) is not thread-safe */
    fflush(NULL);
    pid = fork();
    if (pid < 0) {
        fail(ro, "fork");
        goto cleanup;
    }
    if (pid == 0)
        child_exec(sp, inf, op, ep);
    setpgid(pid, pid); /* also done by the child; whichever runs first wins */
    close_fd(&inf);
    close_fd(&op[1]);
    close_fd(&ep[1]);

    {
        long deadline = t0 + sp->timeout_ms;
        int over = 0, timed_out = 0;
        while ((op[0] >= 0 || ep[0] >= 0) && ro->status != RUN_FAIL && !over) {
            struct pollfd pf[2];
            int idx[2], n = 0;
            long left = deadline - mono_ms();
            if (left <= 0) {
                timed_out = 1;
                break;
            }
            if (op[0] >= 0) {
                pf[n].fd = op[0]; pf[n].events = POLLIN; pf[n].revents = 0; idx[n++] = 0;
            }
            if (ep[0] >= 0) {
                pf[n].fd = ep[0]; pf[n].events = POLLIN; pf[n].revents = 0; idx[n++] = 1;
            }
            int pr = poll(pf, (nfds_t)n, left > INT_MAX ? INT_MAX : (int)left);
            if (pr < 0) {
                if (errno == EINTR)
                    continue;
                fail(ro, "poll");
                break;
            }
            for (int i = 0; i < n; i++) {
                if (pf[i].revents == 0)
                    continue;
                int fd = idx[i] == 0 ? op[0] : ep[0];
                if (drain(fd, idx[i] == 0, sp, ro, &over, deadline))
                    close_fd(idx[i] == 0 ? &op[0] : &ep[0]);
            }
        }
        if (ro->status != RUN_FAIL && !over && !timed_out) {
            /* Pipes are closed; wait for the leader without reaping it, so its
             * pid (our pgid) cannot be reused while stragglers are killed. */
            for (;;) {
                siginfo_t si;
                memset(&si, 0, sizeof si);
                if (waitid(P_PID, (id_t)pid, &si, WEXITED | WNOHANG | WNOWAIT) == 0 &&
                    si.si_pid == pid)
                    break;
                if (mono_ms() >= deadline) {
                    timed_out = 1;
                    break;
                }
                struct timespec ts = {0, 1000000L};
                nanosleep(&ts, NULL);
            }
        }
        kill(-pid, SIGKILL); /* group (stragglers included); ESRCH is fine */
        int ws = 0;
        if (reap(pid, &ws) != 0 && ro->status != RUN_FAIL)
            fail(ro, "waitpid");
        ro->ms = (int)(mono_ms() - t0);
        if (ro->status != RUN_FAIL) {
            if (over)
                ro->status = RUN_OVERFLOW;
            else if (timed_out)
                ro->status = RUN_TIMEOUT;
            else {
                ro->status = RUN_DONE;
                ro->wstatus = ws;
            }
        }
    }
    /* stdout is NUL-terminated (a byte was reserved by drain). */
    ro->out[ro->len > sp->out_cap ? sp->out_cap : ro->len] = '\0';
    if (ro->len > sp->out_cap)
        ro->len = sp->out_cap;
    ro->err[ro->errlen] = '\0';
cleanup:
    if (chld_saved)
        sigaction(SIGCHLD, &oldchld, NULL);
    close_fd(&inf);
    close_fd(&op[0]);
    close_fd(&op[1]);
    close_fd(&ep[0]);
    close_fd(&ep[1]);
}

static const char *sig_name(int sig)
{
    switch (sig) {
    case SIGSEGV: return "SIGSEGV";
    case SIGABRT: return "SIGABRT";
    case SIGFPE: return "SIGFPE";
    case SIGILL: return "SIGILL";
    case SIGBUS: return "SIGBUS";
    case SIGKILL: return "SIGKILL";
    case SIGTERM: return "SIGTERM";
    case SIGXCPU: return "SIGXCPU";
    case SIGXFSZ: return "SIGXFSZ";
    case SIGPIPE: return "SIGPIPE";
    default: return "signal";
    }
}

/* Read a whole file into a malloc'd NUL-terminated string. */
static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    size_t cap = 4096, len = 0;
    char *b = malloc(cap);
    while (b != NULL) {
        size_t n = fread(b + len, 1, cap - len - 1, f);
        len += n;
        if (n == 0 || ferror(f))
            break;
        if (len + 1 >= cap) {
            char *nb = realloc(b, cap * 2);
            if (nb == NULL) {
                free(b);
                b = NULL;
                break;
            }
            b = nb;
            cap *= 2;
        }
    }
    if (b != NULL && ferror(f)) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b != NULL)
        b[len] = '\0';
    return b;
}

static void add_stderr(JudgeResult *r, const RunOut *ro)
{
    size_t have = strlen(r->detail);
    if (ro->errlen > 0 && have + 1 < sizeof r->detail)
        snprintf(r->detail + have, sizeof r->detail - have, "\nstderr: %s", ro->err);
}

static JudgeResult compile_error(const char *fmt, ...) PRINTF_FMT(1, 2);
static JudgeResult compile_error(const char *fmt, ...)
{
    JudgeResult r;
    va_list ap;
    memset(&r, 0, sizeof r);
    r.verdict = V_CE;
    va_start(ap, fmt);
    vsnprintf(r.detail, sizeof r.detail, fmt, ap);
    va_end(ap);
    return r;
}

/** Resolved, quoted paths shared by judge_run and judge_debug (internal). */
typedef struct Paths {
    char src[PATHBUF], wd[PATHBUF], bin[PATHBUF + 16];
    char qsrc[QBUF], qout[QBUF];
} Paths;

/* Fill pa. Returns 0, or -1 with a message in why. missing is set to 1 if the
 * solution file does not exist. */
static int paths_init(Paths *pa, const char *solution_path, const char *workdir,
                      char *why, size_t whylen, int *missing)
{
    *missing = 0;
    if (realpath(solution_path, pa->src) == NULL) {
        *missing = 1;
        snprintf(why, whylen, "solution file not found: %s", solution_path);
        return -1;
    }
    if (realpath(workdir, pa->wd) == NULL) {
        snprintf(why, whylen, "internal error: workdir not accessible: %s", workdir);
        return -1;
    }
    if ((size_t)snprintf(pa->bin, sizeof pa->bin, "%s/solution.bin", pa->wd) >= sizeof pa->bin ||
        lang_shell_quote(pa->src, pa->qsrc, sizeof pa->qsrc) != 0 ||
        lang_shell_quote(pa->bin, pa->qout, sizeof pa->qout) != 0) {
        snprintf(why, whylen, "internal error: path too long");
        return -1;
    }
    return 0;
}

/* Run the compile template (merged stdout+stderr). Returns 0 if it succeeded;
 * otherwise -1 with ro filled in, or -2 if the template cannot be expanded. */
static int compile_step(const char *tmpl, const Paths *pa, RunOut *ro)
{
    char cmd[QBUF * 2 + 300];
    RunSpec sp;
    if (lang_expand(tmpl, pa->qsrc, pa->qout, cmd, sizeof cmd) != 0)
        return -2;
    memset(&sp, 0, sizeof sp);
    sp.cmd = cmd; sp.cwd = pa->wd; sp.merge_err = 1;
    sp.timeout_ms = COMPILE_MS; sp.out_cap = COMPILE_CAP; sp.err_cap = ERR_KEEP;
    run_cmd(&sp, ro);
    return ro->status == RUN_DONE && ro->wstatus == 0 ? 0 : -1;
}

JudgeResult judge_run(const Problem *p, const Lang *l, const char *solution_path,
                      const char *workdir)
{
    JudgeResult r;
    Paths pa;
    char why[256], cmd[QBUF * 2 + 300];
    int missing;
    memset(&r, 0, sizeof r);
    r.verdict = V_RE;
    if (p == NULL || l == NULL || solution_path == NULL || workdir == NULL) {
        set_detail(&r, "internal error: null argument");
        return r;
    }
    if (paths_init(&pa, solution_path, workdir, why, sizeof why, &missing) != 0) {
        if (missing)
            return compile_error("%s", why);
        set_detail(&r, "%s", why);
        return r;
    }
    const char *wd = pa.wd;

    if (l->compile[0] != '\0') {
        RunOut ro;
        int crc = compile_step(l->compile, &pa, &ro);
        if (crc == -2) {
            set_detail(&r, "internal error: bad compile command");
            return r;
        }
        if (crc != 0) {
            r.verdict = V_CE;
            if (ro.status == RUN_FAIL) {
                r.verdict = V_RE;
                set_detail(&r, "internal error: %s", ro.why);
            } else if (ro.status == RUN_TIMEOUT)
                set_detail(&r, "compilation timed out after %d s", COMPILE_MS / 1000);
            else {
                snprintf(r.detail, sizeof r.detail, "%s", ro.out);
                if (r.detail[0] == '\0')
                    set_detail(&r, "compilation failed");
            }
        }
        run_free(&ro);
        if (crc != 0)
            return r;
    }

    if (lang_expand(l->run, pa.qsrc, pa.qout, cmd, sizeof cmd) != 0) {
        set_detail(&r, "internal error: bad run command");
        return r;
    }
    r.verdict = V_AC;
    for (size_t i = 0; i < p->ntests; i++) {
        char inpath[PATHBUF + 32], outpath[PATHBUF + 32];
        RunSpec sp;
        RunOut ro;
        problem_test_path(p, i, 0, inpath, sizeof inpath);
        problem_test_path(p, i, 1, outpath, sizeof outpath);
        memset(&sp, 0, sizeof sp);
        sp.cmd = cmd; sp.cwd = wd; sp.stdin_path = inpath;
        sp.timeout_ms = p->time_ms;
        sp.cpu_s = (p->time_ms + 999) / 1000 + 1;
        sp.as_bytes = (long)p->mem_mb * 1024 * 1024;
        sp.out_cap = OUT_CAP; sp.err_cap = ERR_KEEP;
        run_cmd(&sp, &ro);
        if (ro.ms > r.ms)
            r.ms = ro.ms;
        r.failed_test = i;
        if (ro.status == RUN_FAIL) {
            r.verdict = V_RE;
            set_detail(&r, "internal error: %s", ro.why);
        } else if (ro.status == RUN_TIMEOUT) {
            r.verdict = V_TLE;
            set_detail(&r, "test %zu: time limit of %d ms exceeded", i + 1, p->time_ms);
        } else if (ro.status == RUN_OVERFLOW) {
            r.verdict = V_OLE;
            set_detail(&r, "test %zu: output exceeded 16 MiB", i + 1);
        } else if (WIFSIGNALED(ro.wstatus)) {
            int sig = WTERMSIG(ro.wstatus);
            if (sig == SIGXCPU) {
                r.verdict = V_TLE;
                set_detail(&r, "test %zu: CPU time limit exceeded", i + 1);
            } else {
                r.verdict = V_RE;
                set_detail(&r, "test %zu: killed by %s (%d)", i + 1, sig_name(sig), sig);
                add_stderr(&r, &ro);
            }
        } else if (WEXITSTATUS(ro.wstatus) != 0) {
            /* A shell that forks instead of exec'ing reports a signal death as
             * exit status 128+signal (dash does this). */
            int code = WEXITSTATUS(ro.wstatus);
            if (code == 128 + SIGXCPU) {
                r.verdict = V_TLE;
                set_detail(&r, "test %zu: CPU time limit exceeded", i + 1);
            } else {
                r.verdict = V_RE;
                if (code > 128 && code < 128 + 64)
                    set_detail(&r, "test %zu: exit code %d (killed by %s, %d)", i + 1, code,
                               sig_name(code - 128), code - 128);
                else
                    set_detail(&r, "test %zu: exit code %d", i + 1, code);
                add_stderr(&r, &ro);
            }
        } else {
            char *exp = slurp(outpath);
            if (exp == NULL) {
                r.verdict = V_RE;
                set_detail(&r, "internal error: cannot read %s", outpath);
            } else {
                if (strlen(ro.out) == ro.len && output_equal(exp, ro.out)) {
                    /* an embedded NUL would make output_equal see a truncated string */
                    free(exp);
                    run_free(&ro);
                    continue;
                }
                r.verdict = V_WA;
                set_detail(&r, "test %zu: wrong answer", i + 1);
                add_stderr(&r, &ro);
                free(exp);
            }
        }
        run_free(&ro);
        return r;
    }
    r.failed_test = 0;
    return r;
}

#define DEBUG_ERR_CAP ((size_t)1 << 20)

int judge_debug(const Problem *p, const Lang *l, const char *solution_path, size_t test_index,
                const char *workdir, FILE *out)
{
    Paths pa;
    char why[256], cmd[QBUF * 2 + 300], inpath[PATHBUF + 32];
    int missing;
    RunSpec sp;
    RunOut ro;

    if (out == NULL)
        return -1;
    if (p == NULL || l == NULL || solution_path == NULL || workdir == NULL) {
        fprintf(out, "internal error: null argument\n");
        return -1;
    }
    if (test_index >= p->ntests) {
        fprintf(out, "no such test: index %zu, but the problem has %zu test(s)\n", test_index,
                p->ntests);
        return -1;
    }
    if (paths_init(&pa, solution_path, workdir, why, sizeof why, &missing) != 0) {
        fprintf(out, "%s\n", why);
        return -1;
    }
    const char *ctmpl = l->debug_compile[0] != '\0' ? l->debug_compile : l->compile;
    if (ctmpl[0] != '\0') {
        int crc = compile_step(ctmpl, &pa, &ro);
        if (crc == -2) {
            fprintf(out, "internal error: bad debug compile command\n");
            return -1;
        }
        if (crc != 0) {
            if (ro.status == RUN_FAIL)
                fprintf(out, "internal error: %s\n", ro.why);
            else if (ro.status == RUN_TIMEOUT)
                fprintf(out, "build timed out after %d s\n", COMPILE_MS / 1000);
            else {
                fprintf(out, "== build failed ==\n");
                fwrite(ro.out, 1, ro.len, out);
            }
            run_free(&ro);
            return -1;
        }
        run_free(&ro);
    }
    if (lang_expand(l->debug_run, pa.qsrc, pa.qout, cmd, sizeof cmd) != 0) {
        fprintf(out, "internal error: bad debug run command\n");
        return -1;
    }
    problem_test_path(p, test_index, 0, inpath, sizeof inpath);
    memset(&sp, 0, sizeof sp);
    sp.cmd = cmd; sp.cwd = pa.wd; sp.stdin_path = inpath;
    sp.timeout_ms = p->time_ms;
    sp.cpu_s = (p->time_ms + 999) / 1000 + 1;
    sp.out_cap = OUT_CAP; sp.err_cap = DEBUG_ERR_CAP; /* no RLIMIT_AS: ASan needs the address space */
    run_cmd(&sp, &ro);
    if (ro.status == RUN_FAIL) {
        fprintf(out, "internal error: %s\n", ro.why);
        run_free(&ro);
        return -1;
    }
    fprintf(out, "== stdout ==\n");
    fwrite(ro.out, 1, ro.len, out);
    if (ro.len > 0 && ro.out[ro.len - 1] != '\n')
        fputc('\n', out);
    fprintf(out, "== stderr ==\n");
    fwrite(ro.err, 1, ro.errlen, out);
    if (ro.errlen > 0 && ro.err[ro.errlen - 1] != '\n')
        fputc('\n', out);
    if (ro.err_trunc)
        fprintf(out, "(stderr truncated at %zu bytes)\n", (size_t)DEBUG_ERR_CAP);
    if (ro.status == RUN_TIMEOUT)
        fprintf(out, "== exit: timed out after %d ms ==\n", p->time_ms);
    else if (ro.status == RUN_OVERFLOW)
        fprintf(out, "== exit: output exceeded 16 MiB (truncated) ==\n");
    else if (WIFSIGNALED(ro.wstatus))
        fprintf(out, "== exit: killed by %s (%d) ==\n", sig_name(WTERMSIG(ro.wstatus)),
                WTERMSIG(ro.wstatus));
    else
        fprintf(out, "== exit: %d ==\n", WEXITSTATUS(ro.wstatus));
    run_free(&ro);
    return 0;
}
