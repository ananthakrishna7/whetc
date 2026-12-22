#include "problem.h"
#include "conf.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_META (64 * 1024)

static void fail(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

static void fail(char *err, size_t errlen, const char *fmt, ...)
{
    if (!err || errlen == 0)
        return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
    err[errlen - 1] = '\0';
}

/* Copy s into dst[cap] only if it fits with its NUL. Returns 0 on success. */
static int copy_exact(char *dst, size_t cap, const char *s)
{
    size_t len = strlen(s);
    if (len >= cap)
        return -1;
    memcpy(dst, s, len + 1);
    return 0;
}

/* 2-48 chars of [a-z0-9-], no leading/trailing/double hyphen. */
static int problem_slug_ok(const char *s)
{
    size_t len = strlen(s);
    if (len < 2 || len > 48 || s[0] == '-' || s[len - 1] == '-')
        return 0;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return 0;
        if (c == '-' && s[i + 1] == '-')
            return 0;
    }
    return 1;
}

/* Read a whole file (at most MAX_META bytes) into a malloc'd string. */
static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    char *buf = malloc(MAX_META + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(buf, 1, MAX_META + 1, f);
    int bad = ferror(f) || n > MAX_META;
    fclose(f);
    if (bad) {
        free(buf);
        return NULL;
    }
    buf[n] = '\0';
    return buf;
}

/* Optional string key: absent -> *out NULL; wrong type -> error. Returns 0 or -1. */
static int opt_str(const Conf *c, const char *slug, const char *key, const char **out,
                   char *err, size_t errlen)
{
    *out = NULL;
    ConfStatus st = conf_get_str(c, "", key, out);
    if (st == CONF_WRONG_TYPE) {
        *out = NULL;
        fail(err, errlen, "problem '%s': meta.toml: %s must be a string", slug, key);
        return -1;
    }
    return 0;
}

/* Fill a fixed buffer from an optional string key. Returns 0 or -1 (message set). */
static int str_field(const Conf *c, const char *slug, const char *key, char *dst, size_t cap,
                     char *err, size_t errlen)
{
    const char *v;
    if (opt_str(c, slug, key, &v, err, errlen) != 0)
        return -1;
    if (!v)
        return 0;
    if (copy_exact(dst, cap, v) != 0) {
        fail(err, errlen, "problem '%s': %s is too long (max %zu characters)", slug, key, cap - 1);
        return -1;
    }
    return 0;
}

static int in_range(const Conf *c, const char *slug, const char *key, long dflt, long lo, long hi,
                    int *out, char *err, size_t errlen)
{
    long v = dflt;
    if (conf_get_int(c, "", key, &v) == CONF_WRONG_TYPE) {
        fail(err, errlen, "problem '%s': meta.toml: %s must be an integer", slug, key);
        return -1;
    }
    if (v < lo || v > hi) {
        fail(err, errlen, "problem '%s': %s must be %ld..%ld (got %ld)", slug, key, lo, hi, v);
        return -1;
    }
    *out = (int)v;
    return 0;
}

/* Count contiguous NN.in/NN.out pairs in <dir>/tests. Returns count or -1. */
static long count_tests(const char *dir, const char *slug, char *err, size_t errlen)
{
    char path[600];
    snprintf(path, sizeof path, "%s/tests", dir);
    DIR *d = opendir(path);
    if (!d) {
        fail(err, errlen, "problem '%s': no tests (cannot open %s/tests)", slug, dir);
        return -1;
    }
    char has_in[100] = {0}, has_out[100] = {0};
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        const char *nm = e->d_name;
        if (nm[0] >= '0' && nm[0] <= '9' && nm[1] >= '0' && nm[1] <= '9') {
            int k = (nm[0] - '0') * 10 + (nm[1] - '0');
            if (strcmp(nm + 2, ".in") == 0)
                has_in[k] = 1;
            else if (strcmp(nm + 2, ".out") == 0)
                has_out[k] = 1;
        }
    }
    closedir(d);
    for (int k = 0; k < 100; k++) {
        if (has_in[k] != has_out[k]) {
            fail(err, errlen, "problem '%s': %02d.%s has no matching %02d.%s", slug, k,
                 has_in[k] ? "in" : "out", k, has_in[k] ? "out" : "in");
            return -1;
        }
    }
    long n = 0;
    while (n + 1 < 100 && has_in[n + 1])
        n++;
    for (int k = (int)n + 2; k < 100; k++) {
        if (has_in[k]) {
            fail(err, errlen, "problem '%s': test %02ld is missing but %02d exists", slug, n + 1, k);
            return -1;
        }
    }
    if (n == 0) {
        fail(err, errlen, "problem '%s': no tests (need tests/01.in and tests/01.out)", slug);
        return -1;
    }
    return n;
}

Problem *problem_load(const char *dir, char *err, size_t errlen)
{
    if (err && errlen)
        err[0] = '\0';
    size_t dlen = strlen(dir);
    while (dlen > 1 && dir[dlen - 1] == '/')
        dlen--;
    if (dlen >= sizeof(((Problem *)0)->dir)) {
        fail(err, errlen, "problem path is too long (max %zu characters)", sizeof(((Problem *)0)->dir) - 1);
        return NULL;
    }
    const char *base = dir + dlen;
    while (base > dir && base[-1] != '/')
        base--;
    size_t blen = (size_t)(dir + dlen - base);
    Problem *p = calloc(1, sizeof *p);
    if (!p) {
        fail(err, errlen, "out of memory");
        return NULL;
    }
    memcpy(p->dir, dir, dlen);
    if (blen >= sizeof p->slug) {
        fail(err, errlen, "problem '%.20s...': slug is too long (max 48 characters)", base);
        goto bad;
    }
    memcpy(p->slug, base, blen);
    if (!problem_slug_ok(p->slug)) {
        fail(err, errlen, "problem '%s': invalid slug (2-48 chars of a-z, 0-9, '-'; no leading, trailing or double '-')", p->slug);
        goto bad;
    }

    char path[600];
    snprintf(path, sizeof path, "%s/meta.toml", p->dir);
    char *text = read_file(path);
    if (!text) {
        fail(err, errlen, "problem '%s': cannot read %s (missing, unreadable or over %d bytes)", p->slug, path, MAX_META);
        goto bad;
    }
    char cerr[160];
    Conf *c = conf_parse(text, cerr, sizeof cerr);
    free(text);
    if (!c) {
        fail(err, errlen, "problem '%s': meta.toml: %s", p->slug, cerr);
        goto bad;
    }

    const char *title, *diff;
    if (opt_str(c, p->slug, "title", &title, err, errlen) ||
        opt_str(c, p->slug, "difficulty", &diff, err, errlen))
        goto badc;
    if (!title || !*title) {
        fail(err, errlen, "problem '%s': meta.toml needs a title", p->slug);
        goto badc;
    }
    if (!diff || (strcmp(diff, "easy") && strcmp(diff, "medium") && strcmp(diff, "hard"))) {
        fail(err, errlen, "problem '%s': difficulty must be easy, medium or hard", p->slug);
        goto badc;
    }
    if (copy_exact(p->difficulty, sizeof p->difficulty, diff) != 0)
        goto badc;
    if (copy_exact(p->title, sizeof p->title, title) != 0) {
        fail(err, errlen, "problem '%s': title is too long (max %zu characters)", p->slug, sizeof p->title - 1);
        goto badc;
    }
    if (in_range(c, p->slug, "time_ms", 2000, 100, 60000, &p->time_ms, err, errlen) ||
        in_range(c, p->slug, "mem_mb", 256, 16, 4096, &p->mem_mb, err, errlen))
        goto badc;

    snprintf(p->source, sizeof p->source, "original");
    const char *src;
    if (opt_str(c, p->slug, "source", &src, err, errlen))
        goto badc;
    if (src) {
        if (strcmp(src, "original") && strcmp(src, "link-only")) {
            fail(err, errlen, "problem '%s': source must be \"original\" or \"link-only\"", p->slug);
            goto badc;
        }
        copy_exact(p->source, sizeof p->source, src);
    }
    if (str_field(c, p->slug, "source_url", p->source_url, sizeof p->source_url, err, errlen) ||
        str_field(c, p->slug, "source_licence", p->source_licence, sizeof p->source_licence, err, errlen) ||
        str_field(c, p->slug, "attribution", p->attribution, sizeof p->attribution, err, errlen))
        goto badc;

    const char *tags[9];
    size_t nt = 0;
    if (conf_get_str_array(c, "", "tags", tags, 9, &nt) == CONF_WRONG_TYPE) {
        fail(err, errlen, "problem '%s': meta.toml: tags must be an array of strings", p->slug);
        goto badc;
    }
    if (nt > 8) {
        fail(err, errlen, "problem '%s': too many tags (max 8)", p->slug);
        goto badc;
    }
    for (size_t i = 0; i < nt; i++) {
        if (copy_exact(p->tags[i], sizeof p->tags[i], tags[i]) != 0) {
            fail(err, errlen, "problem '%s': tags: \"%.24s...\" is too long (max %zu characters)", p->slug, tags[i], sizeof p->tags[i] - 1);
            goto badc;
        }
    }
    p->ntags = nt;
    conf_free(c);

    long nn = count_tests(p->dir, p->slug, err, errlen);
    if (nn < 0)
        goto bad;
    p->ntests = (size_t)nn;
    return p;

badc:
    conf_free(c);
bad:
    free(p);
    return NULL;
}

static int diff_rank(const char *d)
{
    return strcmp(d, "easy") == 0 ? 0 : strcmp(d, "medium") == 0 ? 1 : 2;
}

static int cmp_problem(const void *a, const void *b)
{
    const Problem *x = *(Problem *const *)a, *y = *(Problem *const *)b;
    int r = diff_rank(x->difficulty) - diff_rank(y->difficulty);
    return r ? r : strcmp(x->slug, y->slug);
}

Problem **problems_list(const char *root, size_t *n, size_t *skipped)
{
    *n = 0;
    if (skipped)
        *skipped = 0;
    DIR *d = opendir(root);
    if (!d)
        return NULL;
    Problem **arr = NULL;
    size_t cnt = 0, cap = 0, skip = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.')
            continue;
        char path[1024];
        if (snprintf(path, sizeof path, "%s/%s", root, e->d_name) >= (int)sizeof path) {
            skip++;
            continue;
        }
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode))
            continue;
        Problem *p = problem_load(path, NULL, 0);
        if (!p) {
            skip++;
            continue;
        }
        if (cnt == cap) {
            size_t ncap = cap ? cap * 2 : 16;
            Problem **t = realloc(arr, ncap * sizeof *arr);
            if (!t) {
                free(p);
                problems_free(arr, cnt);
                closedir(d);
                *n = 0;
                return NULL;
            }
            arr = t;
            cap = ncap;
        }
        arr[cnt++] = p;
    }
    closedir(d);
    if (cnt > 1)
        qsort(arr, cnt, sizeof *arr, cmp_problem);
    *n = cnt;
    if (skipped)
        *skipped = skip;
    return arr;
}

void problems_free(Problem **p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        free(p[i]);
    free(p);
}

void problem_test_path(const Problem *p, size_t i, int want_out, char *buf, size_t n)
{
    if (n == 0)
        return;
    snprintf(buf, n, "%s/tests/%02zu.%s", p->dir, i + 1, want_out ? "out" : "in");
}
