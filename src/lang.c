#include "lang.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LANG_PREFIX "lang."

static void set_err(char *err, size_t errlen, const char *fmt, const char *a, const char *b)
{
    if (err && errlen) snprintf(err, errlen, fmt, a, b);
}

int lang_shell_quote(const char *path, char *buf, size_t n)
{
    size_t i = 0;
    const char *p;
    if (n == 0) return -1;
#define PUT(c) do { if (i + 1 >= n) { buf[i < n ? i : n - 1] = '\0'; return -1; } buf[i++] = (c); } while (0)
    PUT('\'');
    for (p = path; *p; p++) {
        if (*p == '\'') { PUT('\''); PUT('\\'); PUT('\''); PUT('\''); }
        else PUT(*p);
    }
    PUT('\'');
#undef PUT
    buf[i] = '\0';
    return 0;
}

int lang_expand(const char *tmpl, const char *src, const char *out, char *buf, size_t n)
{
    size_t i = 0;
    int rc = 0;
    const char *p = tmpl;
    if (n == 0) return -1;
    while (*p && rc == 0) {
        const char *add = NULL;
        char one[2] = { 0, 0 };
        if (*p == '{') {
            if (p[1] == '{') { one[0] = '{'; add = one; p += 2; }
            else if (strncmp(p, "{src}", 5) == 0) { add = src; p += 5; }
            else if (strncmp(p, "{out}", 5) == 0) { add = out; p += 5; }
            else rc = -1;
        } else if (*p == '}') {
            if (p[1] == '}') { one[0] = '}'; add = one; p += 2; }
            else rc = -1;
        } else { one[0] = *p++; add = one; }
        if (rc == 0) {
            size_t len = strlen(add);
            if (i + len >= n) rc = -1;
            else { memcpy(buf + i, add, len); i += len; }
        }
    }
    buf[i] = '\0';
    return rc;
}

size_t lang_names(const Conf *t, const char **out, size_t max)
{
    size_t cap = 16, got, i, total;
    const char **tmp;
    for (;;) {
        tmp = malloc(cap * sizeof *tmp);
        if (!tmp) return 0;
        got = conf_tables(t, LANG_PREFIX, tmp, cap);
        if (got < cap) break;
        free(tmp);
        cap *= 2;
    }
    total = got;
    for (i = 0; i < got && i < max; i++) out[i] = tmp[i] + strlen(LANG_PREFIX);
    free(tmp);
    return total;
}

static int name_ok(const char *s)
{
    size_t n = strlen(s), i;
    if (n < 1 || n > 23) return 0;
    for (i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '-')) return 0;
    }
    return 1;
}

static int ext_ok(const char *s)
{
    size_t n = strlen(s), i;
    if (n < 1 || n > 7) return 0;
    for (i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+')) return 0;
    }
    return 1;
}

/* Read string key into dst (size dstsz). required: absent is an error; else
 * dst is set to dflt (may be NULL -> ""). Returns 0 or -1 with err set. */
static int get_field(const Conf *t, const char *table, const char *key, int required,
                     const char *dflt, char *dst, size_t dstsz, int is_template,
                     char *err, size_t errlen)
{
    const char *v;
    switch (conf_get_str(t, table, key, &v)) {
    case CONF_OK:
        break;
    case CONF_ABSENT:
        if (required) { set_err(err, errlen, "language '%s': missing required key '%s'", table + strlen(LANG_PREFIX), key); return -1; }
        v = dflt ? dflt : "";
        break;
    default:
        set_err(err, errlen, "language '%s': key '%s' must be a string", table + strlen(LANG_PREFIX), key);
        return -1;
    }
    if (strlen(v) >= dstsz) {
        if (err && errlen)
            snprintf(err, errlen, "language '%s': key '%s' is too long (max %zu characters)",
                     table + strlen(LANG_PREFIX), key, dstsz - 1);
        return -1;
    }
    if (is_template) {
        char probe[1024];
        if (lang_expand(v, "s", "o", probe, sizeof probe) != 0) {
            set_err(err, errlen, "language '%s': key '%s' has an invalid placeholder or brace (only {src}, {out}, {{ and }} allowed)",
                    table + strlen(LANG_PREFIX), key);
            return -1;
        }
    }
    memcpy(dst, v, strlen(v) + 1);
    return 0;
}

int lang_load(const Conf *t, const char *name, Lang *out, char *err, size_t errlen)
{
    char table[sizeof LANG_PREFIX + 24];
    const char *names[64];
    const char **list = names;
    size_t total, i;
    int found = 0;
    Lang l;

    if (!name_ok(name)) {
        set_err(err, errlen, "invalid language name '%s'%s", name, "");
        return -1;
    }
    total = lang_names(t, NULL, 0);
    if (total > 64) {
        list = malloc(total * sizeof *list);
        if (!list) { set_err(err, errlen, "out of memory%s%s", "", ""); return -1; }
    }
    lang_names(t, list, total);
    for (i = 0; i < total; i++)
        if (strcmp(list[i], name) == 0) found = 1;
    if (list != names) free(list);
    if (!found) {
        set_err(err, errlen, "unknown language '%s'%s", name, "");
        return -1;
    }

    memset(&l, 0, sizeof l);
    snprintf(table, sizeof table, LANG_PREFIX "%s", name);
    memcpy(l.name, name, strlen(name) + 1);
    if (get_field(t, table, "ext", 1, NULL, l.ext, sizeof l.ext, 0, err, errlen)) return -1;
    if (!ext_ok(l.ext)) {
        set_err(err, errlen, "language '%s': key 'ext' must be 1-7 characters of [a-z0-9+], no dot%s", name, "");
        return -1;
    }
    if (get_field(t, table, "run", 1, NULL, l.run, sizeof l.run, 1, err, errlen)) return -1;
    if (l.run[0] == '\0') {
        set_err(err, errlen, "language '%s': key 'run' must not be empty%s", name, "");
        return -1;
    }
    if (get_field(t, table, "compile", 0, NULL, l.compile, sizeof l.compile, 1, err, errlen)) return -1;
    if (get_field(t, table, "debug_compile", 0, NULL, l.debug_compile, sizeof l.debug_compile, 1, err, errlen)) return -1;
    if (get_field(t, table, "debug_run", 0, l.run, l.debug_run, sizeof l.debug_run, 1, err, errlen)) return -1;
    *out = l;
    return 0;
}
