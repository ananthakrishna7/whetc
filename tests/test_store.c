#include "store.h"
#include "utest_int.h"

#include <errno.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define NPROC 8
#define NPER 50

static char tmp_path[256];

static void tmp_new(void)
{
    snprintf(tmp_path, sizeof tmp_path, "/tmp/whetc_store_%d_XXXXXX", (int)getpid());
    int fd = mkstemp(tmp_path);
    if (fd >= 0)
        close(fd);
}

static void tmp_rm(void)
{
    const char *suf[] = {"", "-wal", "-shm", "-journal"};
    for (int i = 0; i < 4; i++) {
        char p[300];
        snprintf(p, sizeof p, "%s%s", tmp_path, suf[i]);
        unlink(p);
    }
}

static ReviewEvent mk(const char *id, int64_t ts)
{
    ReviewEvent e;
    memset(&e, 0, sizeof e);
    snprintf(e.id, sizeof e.id, "%s", id);
    snprintf(e.problem, sizeof e.problem, "two-sum");
    e.ts = ts;
    e.quality = 4;
    snprintf(e.device, sizeof e.device, "dev");
    return e;
}

UTEST(store, roundtrip_attempts_in_memory)
{
    Store *s = store_open(":memory:");
    ASSERT_TRUE(s != NULL);
    EXPECT_EQ_INT(store_add_attempt(s, "two-sum", "c", "WA", 300), 0);
    EXPECT_EQ_INT(store_add_attempt(s, "two-sum", "c", "AC", 100), 0);
    EXPECT_EQ_INT(store_add_attempt(s, "fizz", "python", "TLE", 200), 0);
    size_t n = 99;
    int64_t *t = store_attempt_times(s, &n);
    EXPECT_TRUE(t != NULL);
    EXPECT_EQ_INT(n, 3);
    if (t != NULL && n == 3) {
        EXPECT_EQ_INT(t[0], 100);
        EXPECT_EQ_INT(t[1], 200);
        EXPECT_EQ_INT(t[2], 300);
    }
    free(t);
    EXPECT_TRUE(store_add_attempt(s, "p", "c", "0123456789abcdef", 1) != 0);
    store_close(s);
}

UTEST(store, add_review_twice_stores_once)
{
    Store *s = store_open(":memory:");
    ReviewEvent e = mk("id-1", 10);
    EXPECT_EQ_INT(store_add_review(s, &e), 0);
    e.quality = 1; /* same id, different content: ignored */
    EXPECT_EQ_INT(store_add_review(s, &e), 0);
    size_t n = 0;
    ReviewEvent *r = store_reviews(s, &n);
    EXPECT_EQ_INT(n, 1);
    if (r != NULL && n == 1) {
        EXPECT_STREQ(r[0].id, "id-1");
        EXPECT_EQ_INT(r[0].quality, 4);
        EXPECT_EQ_INT(r[0].ts, 10);
        EXPECT_STREQ(r[0].problem, "two-sum");
        EXPECT_STREQ(r[0].device, "dev");
    }
    free(r);
    store_close(s);
}

UTEST(store, reviews_persist_across_reopen)
{
    tmp_new();
    Store *s = store_open(tmp_path);
    ASSERT_TRUE(s != NULL);
    ReviewEvent e = mk("id-p", 5);
    EXPECT_EQ_INT(store_add_review(s, &e), 0);
    EXPECT_EQ_INT(store_add_attempt(s, "two-sum", "c", "AC", 7), 0);
    store_close(s);
    s = store_open(tmp_path);
    ASSERT_TRUE(s != NULL);
    size_t n = 0;
    ReviewEvent *r = store_reviews(s, &n);
    EXPECT_EQ_INT(n, 1);
    free(r);
    EXPECT_EQ_INT(store_solved(s, "two-sum"), 1);
    store_close(s);
    tmp_rm();
}

UTEST(store, solved_only_after_ac)
{
    Store *s = store_open(":memory:");
    EXPECT_EQ_INT(store_solved(s, "two-sum"), 0);
    store_add_attempt(s, "two-sum", "c", "WA", 1);
    EXPECT_EQ_INT(store_solved(s, "two-sum"), 0);
    store_add_attempt(s, "fizz", "c", "AC", 2);
    EXPECT_EQ_INT(store_solved(s, "two-sum"), 0);
    store_add_attempt(s, "two-sum", "c", "AC", 3);
    EXPECT_EQ_INT(store_solved(s, "two-sum"), 1);
    store_close(s);
}

UTEST(store, open_unwritable_path_returns_null)
{
    EXPECT_TRUE(store_open("/nonexistent-dir-whetc/x.db") == NULL);
}

UTEST(store, open_newer_schema_returns_null)
{
    tmp_new();
    Store *s = store_open(tmp_path);
    ASSERT_TRUE(s != NULL);
    store_close(s);
    sqlite3 *db = NULL;
    EXPECT_EQ_INT(sqlite3_open(tmp_path, &db), SQLITE_OK);
    EXPECT_EQ_INT(sqlite3_exec(db, "PRAGMA user_version=2", NULL, NULL, NULL), SQLITE_OK);
    EXPECT_EQ_INT(sqlite3_close(db), SQLITE_OK);
    EXPECT_TRUE(store_open(tmp_path) == NULL);
    tmp_rm();
}

/* Run fn(k) in NPROC children; each opens its own handle. Returns the number
 * of children that did not exit 0. */
static int run_children(int nproc, int (*fn)(int))
{
    pid_t pids[NPROC];
    for (int k = 0; k < nproc; k++) {
        fflush(NULL);
        pids[k] = fork();
        if (pids[k] == 0)
            _exit(fn(k));
    }
    int bad = 0;
    for (int k = 0; k < nproc; k++) {
        int st = 0;
        if (pids[k] < 0 || waitpid(pids[k], &st, 0) < 0 ||
            !WIFEXITED(st) || WEXITSTATUS(st) != 0)
            bad++;
    }
    return bad;
}

static int child_distinct(int k)
{
    Store *s = store_open(tmp_path);
    if (s == NULL)
        return 1;
    for (int i = 0; i < NPER; i++) {
        char id[40];
        snprintf(id, sizeof id, "w%d-%03d", k, i);
        ReviewEvent e = mk(id, 1000 + i);
        if (store_add_review(s, &e) != 0)
            return 2;
    }
    store_close(s);
    return 0;
}

static int child_same_ids(int k)
{
    (void)k;
    Store *s = store_open(tmp_path);
    if (s == NULL)
        return 1;
    for (int i = 0; i < NPER; i++) {
        char id[40];
        snprintf(id, sizeof id, "shared-%03d", i);
        ReviewEvent e = mk(id, 2000 + i);
        if (store_add_review(s, &e) != 0)
            return 2;
    }
    store_close(s);
    return 0;
}

/* Fork n children that block on a pipe until the parent closes its write end,
 * so all of them call fn at the same instant. Returns the count of children
 * that did not exit 0. */
static int run_children_barrier(int nproc, int (*fn)(int))
{
    enum { MAXP = 16 };
    pid_t pids[MAXP];
    int fds[2];
    if (nproc > MAXP || pipe(fds) != 0)
        return nproc;
    for (int k = 0; k < nproc; k++) {
        fflush(NULL);
        pids[k] = fork();
        if (pids[k] == 0) {
            char c;
            close(fds[1]);
            ssize_t got;
            do {
                got = read(fds[0], &c, 1); /* 0 (EOF) is the release signal */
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
        if (pids[k] < 0 || waitpid(pids[k], &st, 0) < 0 ||
            !WIFEXITED(st) || WEXITSTATUS(st) != 0)
            bad++;
    }
    return bad;
}

static int child_open_close(int k)
{
    (void)k;
    Store *s = store_open(tmp_path);
    if (s == NULL)
        return 1;
    store_close(s);
    return 0;
}

UTEST(store, concurrent_first_open_on_fresh_file)
{
    for (int round = 0; round < 25; round++) {
        tmp_new();
        unlink(tmp_path); /* truly fresh: no file at all */
        EXPECT_EQ_INT(run_children_barrier(16, child_open_close), 0);
        Store *s = store_open(tmp_path);
        EXPECT_TRUE(s != NULL);
        store_close(s);
        tmp_rm();
    }
}

UTEST(store, concurrent_writers_on_fresh_file_with_barrier)
{
    tmp_new();
    unlink(tmp_path);
    EXPECT_EQ_INT(run_children_barrier(NPROC, child_distinct), 0);
    Store *s = store_open(tmp_path);
    size_t n = 0;
    ReviewEvent *r = store_reviews(s, &n);
    EXPECT_EQ_INT(n, NPROC * NPER);
    free(r);
    store_close(s);
    tmp_rm();
}

UTEST(store, concurrent_writers_do_not_lose_events)
{
    tmp_new();
    EXPECT_EQ_INT(run_children(NPROC, child_distinct), 0);
    Store *s = store_open(tmp_path);
    size_t n = 0;
    ReviewEvent *r = store_reviews(s, &n);
    EXPECT_EQ_INT(n, NPROC * NPER);
    free(r);
    store_close(s);
    tmp_rm();
}

UTEST(store, concurrent_duplicate_ids_store_once)
{
    tmp_new();
    EXPECT_EQ_INT(run_children(NPROC, child_same_ids), 0);
    Store *s = store_open(tmp_path);
    size_t n = 0;
    ReviewEvent *r = store_reviews(s, &n);
    EXPECT_EQ_INT(n, NPER);
    free(r);
    store_close(s);
    tmp_rm();
}

static int child_writer_half(int k)
{
    return child_distinct(k);
}

UTEST(store, reader_during_writes_sees_consistent_rows)
{
    tmp_new();
    Store *init = store_open(tmp_path);
    ASSERT_TRUE(init != NULL);
    store_close(init);
    enum { W = 4 };
    pid_t pids[W];
    for (int k = 0; k < W; k++) {
        fflush(NULL);
        pids[k] = fork();
        if (pids[k] == 0)
            _exit(child_writer_half(k));
    }
    Store *s = store_open(tmp_path);
    ASSERT_TRUE(s != NULL);
    size_t prev = 0;
    int reads = 0, bad_rows = 0, shrank = 0, errors = 0;
    int running = W;
    while (running > 0 || reads < 3) {
        size_t n = 0;
        ReviewEvent *r = store_reviews(s, &n);
        if (r == NULL) {
            errors++;
        } else {
            for (size_t i = 0; i < n; i++)
                if (r[i].id[0] != 'w' || strcmp(r[i].problem, "two-sum") != 0 ||
                    r[i].quality != 4 || strcmp(r[i].device, "dev") != 0 ||
                    (i > 0 && strcmp(r[i].id, r[i-1].id) == 0))
                    bad_rows++;
            if (n < prev)
                shrank++;
            prev = n;
            free(r);
        }
        reads++;
        for (int k = 0; k < W; k++) {
            if (pids[k] > 0) {
                int st;
                pid_t w = waitpid(pids[k], &st, WNOHANG);
                if (w == pids[k]) {
                    EXPECT_TRUE(WIFEXITED(st) && WEXITSTATUS(st) == 0);
                    pids[k] = 0;
                    running--;
                }
            }
        }
    }
    EXPECT_EQ_INT(errors, 0);
    EXPECT_EQ_INT(bad_rows, 0);
    EXPECT_EQ_INT(shrank, 0);
    size_t n = 0;
    free(store_reviews(s, &n));
    EXPECT_EQ_INT(n, W * NPER);
    store_close(s);
    tmp_rm();
}

UTEST_MAIN();
