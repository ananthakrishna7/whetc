#include "store.h"

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STORE_SCHEMA_VERSION 1
#define STORE_OPEN_BUDGET_MS 5000
#define STORE_VERDICT_MAX 15

struct Store {
    sqlite3 *db;
};

static int store_exec_rc(sqlite3 *db, const char *sql)
{
    return sqlite3_exec(db, sql, NULL, NULL, NULL);
}

static int store_exec(sqlite3 *db, const char *sql)
{
    return store_exec_rc(db, sql) == SQLITE_OK ? 0 : -1;
}

/* Result of one attempt at a step that may race with other processes. */
enum { STEP_OK = 0, STEP_FATAL = -1, STEP_RETRY = 1 };

static int step_from_rc(int rc)
{
    if (rc == SQLITE_OK)
        return STEP_OK;
    return (rc == SQLITE_BUSY || rc == SQLITE_LOCKED) ? STEP_RETRY : STEP_FATAL;
}

/* Journal mode: 1 wal, 2 memory, 0 other, -1 error/busy. */
static int store_is_wal(sqlite3 *db)
{
    sqlite3_stmt *st = NULL;
    int r = -1;
    if (sqlite3_prepare_v2(db, "PRAGMA journal_mode", -1, &st, NULL) != SQLITE_OK)
        return -1;
    if (sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *m = sqlite3_column_text(st, 0);
        r = 0;
        if (m != NULL && strcmp((const char *)m, "wal") == 0)
            r = 1;
        else if (m != NULL && strcmp((const char *)m, "memory") == 0)
            r = 2; /* in-memory database: WAL does not apply */
    }
    sqlite3_finalize(st);
    return r;
}

static int store_set_wal(sqlite3 *db)
{
    int m = store_is_wal(db);
    if (m == 1 || m == 2)
        return STEP_OK;
    int r = step_from_rc(store_exec_rc(db, "PRAGMA journal_mode=WAL"));
    if (r != STEP_OK)
        return r;
    m = store_is_wal(db);
    return (m == 1 || m == 2) ? STEP_OK : STEP_RETRY;
}

/* Create the schema inside one write transaction; refuse newer versions
 * (STEP_FATAL). BUSY/LOCKED anywhere gives STEP_RETRY with the transaction
 * rolled back. */
static int store_init_schema(sqlite3 *db)
{
    int rc = store_exec_rc(db, "BEGIN IMMEDIATE");
    if (rc != SQLITE_OK)
        return step_from_rc(rc);
    sqlite3_stmt *st = NULL;
    int ver = -1;
    rc = sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &st, NULL);
    if (rc == SQLITE_OK) {
        rc = sqlite3_step(st);
        if (rc == SQLITE_ROW) {
            ver = sqlite3_column_int(st, 0);
            rc = SQLITE_OK;
        }
    }
    sqlite3_finalize(st);
    if (rc != SQLITE_OK || ver < 0 || ver > STORE_SCHEMA_VERSION) {
        store_exec(db, "ROLLBACK");
        return rc != SQLITE_OK ? step_from_rc(rc) : STEP_FATAL;
    }
    rc = store_exec_rc(db,
            "CREATE TABLE IF NOT EXISTS attempts("
            " id INTEGER PRIMARY KEY, problem TEXT NOT NULL, lang TEXT NOT NULL,"
            " verdict TEXT NOT NULL, ts INTEGER NOT NULL);"
            "CREATE INDEX IF NOT EXISTS attempts_problem ON attempts(problem);"
            "CREATE TABLE IF NOT EXISTS reviews("
            " id TEXT PRIMARY KEY, problem TEXT NOT NULL, ts INTEGER NOT NULL,"
            " quality INTEGER NOT NULL, device TEXT NOT NULL);"
            "PRAGMA user_version = 1");
    if (rc != SQLITE_OK) {
        store_exec(db, "ROLLBACK");
        return step_from_rc(rc);
    }
    rc = store_exec_rc(db, "COMMIT");
    if (rc != SQLITE_OK) {
        store_exec(db, "ROLLBACK");
        return step_from_rc(rc);
    }
    return STEP_OK;
}

static int64_t store_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Run step(db) until it stops returning STEP_RETRY or the budget is spent.
 * Backoff doubles from 1 ms to 64 ms. Returns 0 on success, -1 on failure. */
static int store_retry(sqlite3 *db, int (*step)(sqlite3 *))
{
    int64_t deadline = store_now_ms() + STORE_OPEN_BUDGET_MS;
    long wait_ms = 1;
    for (;;) {
        int r = step(db);
        if (r == STEP_OK)
            return 0;
        if (r == STEP_FATAL || store_now_ms() >= deadline)
            return -1;
        struct timespec d = {0, wait_ms * 1000000L};
        nanosleep(&d, NULL);
        if (wait_ms < 64)
            wait_ms *= 2;
    }
}

Store *store_open(const char *path)
{
    if (path == NULL)
        return NULL;
    Store *s = calloc(1, sizeof *s);
    if (s == NULL)
        return NULL;
    if (sqlite3_open(path, &s->db) != SQLITE_OK) {
        store_close(s);
        return NULL;
    }
    /* Before any PRAGMA, so the busy handler covers every later statement. */
    sqlite3_busy_timeout(s->db, 5000);
    if (store_retry(s->db, store_set_wal) != 0 ||
        store_retry(s->db, store_init_schema) != 0) {
        store_close(s);
        return NULL;
    }
    return s;
}

void store_close(Store *s)
{
    if (s == NULL)
        return;
    sqlite3_close(s->db);
    free(s);
}

int store_add_attempt(Store *s, const char *problem, const char *lang,
                      const char *verdict, int64_t ts)
{
    if (s == NULL || problem == NULL || lang == NULL || verdict == NULL ||
        strlen(verdict) > STORE_VERDICT_MAX)
        return -1;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(s->db,
            "INSERT INTO attempts(problem, lang, verdict, ts) VALUES(?,?,?,?)",
            -1, &st, NULL) != SQLITE_OK)
        return -1;
    sqlite3_bind_text(st, 1, problem, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, lang, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, verdict, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 4, ts);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE ? 0 : -1;
}

int store_add_review(Store *s, const ReviewEvent *e)
{
    if (s == NULL || e == NULL)
        return -1;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(s->db,
            "INSERT OR IGNORE INTO reviews(id, problem, ts, quality, device)"
            " VALUES(?,?,?,?,?)", -1, &st, NULL) != SQLITE_OK)
        return -1;
    sqlite3_bind_text(st, 1, e->id, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, e->problem, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 3, e->ts);
    sqlite3_bind_int(st, 4, e->quality);
    sqlite3_bind_text(st, 5, e->device, -1, SQLITE_STATIC);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return rc == SQLITE_DONE ? 0 : -1;
}

static void copy_col(char *dst, size_t cap, sqlite3_stmt *st, int col)
{
    const unsigned char *t = sqlite3_column_text(st, col);
    snprintf(dst, cap, "%s", t ? (const char *)t : "");
}

ReviewEvent *store_reviews(Store *s, size_t *n)
{
    if (n == NULL)
        return NULL;
    *n = 0;
    if (s == NULL)
        return NULL;
    sqlite3_stmt *st = NULL;
    /* One statement = one read snapshot, so count and rows agree. */
    if (sqlite3_prepare_v2(s->db,
            "SELECT id, problem, ts, quality, device FROM reviews ORDER BY ts, id",
            -1, &st, NULL) != SQLITE_OK)
        return NULL;
    size_t cap = 16, len = 0;
    ReviewEvent *out = malloc(cap * sizeof *out);
    int rc;
    while (out != NULL && (rc = sqlite3_step(st)) == SQLITE_ROW) {
        if (len == cap) {
            ReviewEvent *g = realloc(out, cap * 2 * sizeof *out);
            if (g == NULL) {
                free(out);
                out = NULL;
                break;
            }
            out = g;
            cap *= 2;
        }
        ReviewEvent *e = &out[len++];
        copy_col(e->id, sizeof e->id, st, 0);
        copy_col(e->problem, sizeof e->problem, st, 1);
        e->ts = sqlite3_column_int64(st, 2);
        e->quality = sqlite3_column_int(st, 3);
        copy_col(e->device, sizeof e->device, st, 4);
    }
    if (out != NULL && rc != SQLITE_DONE) {
        free(out);
        out = NULL;
    }
    sqlite3_finalize(st);
    if (out != NULL)
        *n = len;
    return out;
}

int64_t *store_attempt_times(Store *s, size_t *n)
{
    if (n == NULL)
        return NULL;
    *n = 0;
    if (s == NULL)
        return NULL;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(s->db, "SELECT ts FROM attempts ORDER BY ts, id",
                           -1, &st, NULL) != SQLITE_OK)
        return NULL;
    size_t cap = 16, len = 0;
    int64_t *out = malloc(cap * sizeof *out);
    int rc = SQLITE_DONE;
    while (out != NULL && (rc = sqlite3_step(st)) == SQLITE_ROW) {
        if (len == cap) {
            int64_t *g = realloc(out, cap * 2 * sizeof *out);
            if (g == NULL) {
                free(out);
                out = NULL;
                break;
            }
            out = g;
            cap *= 2;
        }
        out[len++] = sqlite3_column_int64(st, 0);
    }
    if (out != NULL && rc != SQLITE_DONE) {
        free(out);
        out = NULL;
    }
    sqlite3_finalize(st);
    if (out != NULL)
        *n = len;
    return out;
}

int store_solved(Store *s, const char *problem)
{
    if (s == NULL || problem == NULL)
        return -1;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(s->db,
            "SELECT 1 FROM attempts WHERE problem=? AND verdict='AC' LIMIT 1",
            -1, &st, NULL) != SQLITE_OK)
        return -1;
    sqlite3_bind_text(st, 1, problem, -1, SQLITE_STATIC);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    return rc == SQLITE_ROW ? 1 : rc == SQLITE_DONE ? 0 : -1;
}
