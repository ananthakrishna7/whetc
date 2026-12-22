#include "conf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tomlc17.h"

struct Conf {
    toml_result_t res;
    char **names;      /* flattened dotted names of every non-top table */
    size_t nnames, cap;
};

static int names_add(Conf *t, const char *path)
{
    if (t->nnames == t->cap) {
        size_t ncap = t->cap ? t->cap * 2 : 8;
        char **p = realloc(t->names, ncap * sizeof *p);
        if (!p) return -1;
        t->names = p;
        t->cap = ncap;
    }
    char *dup = strdup(path);
    if (!dup) return -1;
    t->names[t->nnames++] = dup;
    return 0;
}

/* Depth-first walk collecting dotted names of nested tables. */
static int collect(Conf *t, toml_datum_t tab, const char *path)
{
    for (int i = 0; i < tab.u.tab.size; i++) {
        toml_datum_t v = tab.u.tab.value[i];
        if (v.type != TOML_TABLE) continue;
        size_t plen = strlen(path), klen = (size_t)tab.u.tab.len[i];
        char *full = malloc(plen + klen + 2);
        if (!full) return -1;
        memcpy(full, path, plen);
        if (plen) full[plen++] = '.';
        memcpy(full + plen, tab.u.tab.key[i], klen);
        full[plen + klen] = '\0';
        int rc = names_add(t, full);
        if (rc == 0) rc = collect(t, v, full);
        free(full);
        if (rc != 0) return -1;
    }
    return 0;
}

Conf *conf_parse(const char *src, char *err, size_t errlen)
{
    if (err && errlen) err[0] = '\0';
    Conf *t = calloc(1, sizeof *t);
    if (!t) {
        if (err && errlen) snprintf(err, errlen, "out of memory");
        return NULL;
    }
    t->res = toml_parse(src, (int)strlen(src));
    if (!t->res.ok) {
        if (err && errlen) snprintf(err, errlen, "%s", t->res.errmsg);
        toml_free(t->res);
        free(t);
        return NULL;
    }
    if (collect(t, t->res.toptab, "") != 0) {
        if (err && errlen) snprintf(err, errlen, "out of memory");
        conf_free(t);
        return NULL;
    }
    return t;
}

void conf_free(Conf *t)
{
    if (!t) return;
    for (size_t i = 0; i < t->nnames; i++) free(t->names[i]);
    free(t->names);
    toml_free(t->res);
    free(t);
}

/* Find key within dotted table; type TOML_UNKNOWN when absent. */
static toml_datum_t find(const Conf *t, const char *table, const char *key)
{
    toml_datum_t none = {0};
    toml_datum_t tab = t->res.toptab;
    if (table && *table) {
        tab = toml_seek(tab, table);
        if (tab.type != TOML_TABLE) return none;
    }
    return toml_get(tab, key);
}

const char *conf_str(const Conf *t, const char *table, const char *key)
{
    toml_datum_t d = find(t, table, key);
    return d.type == TOML_STRING ? d.u.s : NULL;
}

long conf_int(const Conf *t, const char *table, const char *key, long dflt)
{
    toml_datum_t d = find(t, table, key);
    return d.type == TOML_INT64 ? (long)d.u.int64 : dflt;
}

int conf_bool(const Conf *t, const char *table, const char *key, int dflt)
{
    toml_datum_t d = find(t, table, key);
    return d.type == TOML_BOOLEAN ? (d.u.boolean ? 1 : 0) : dflt;
}

size_t conf_str_array(const Conf *t, const char *table, const char *key,
                      const char **out, size_t max)
{
    toml_datum_t d = find(t, table, key);
    if (d.type != TOML_ARRAY) return 0;
    for (int i = 0; i < d.u.arr.size; i++)
        if (d.u.arr.elem[i].type != TOML_STRING) return 0;
    size_t n = (size_t)d.u.arr.size < max ? (size_t)d.u.arr.size : max;
    for (size_t i = 0; i < n; i++) out[i] = d.u.arr.elem[i].u.s;
    return n;
}

ConfStatus conf_get_str(const Conf *t, const char *table, const char *key, const char **out)
{
    toml_datum_t d = find(t, table, key);
    if (d.type == TOML_UNKNOWN) return CONF_ABSENT;
    if (d.type != TOML_STRING) return CONF_WRONG_TYPE;
    *out = d.u.s;
    return CONF_OK;
}

ConfStatus conf_get_int(const Conf *t, const char *table, const char *key, long *out)
{
    toml_datum_t d = find(t, table, key);
    if (d.type == TOML_UNKNOWN) return CONF_ABSENT;
    if (d.type != TOML_INT64) return CONF_WRONG_TYPE;
    *out = (long)d.u.int64;
    return CONF_OK;
}

ConfStatus conf_get_bool(const Conf *t, const char *table, const char *key, int *out)
{
    toml_datum_t d = find(t, table, key);
    if (d.type == TOML_UNKNOWN) return CONF_ABSENT;
    if (d.type != TOML_BOOLEAN) return CONF_WRONG_TYPE;
    *out = d.u.boolean ? 1 : 0;
    return CONF_OK;
}

ConfStatus conf_get_str_array(const Conf *t, const char *table, const char *key,
                              const char **out, size_t max, size_t *count)
{
    toml_datum_t d = find(t, table, key);
    if (d.type == TOML_UNKNOWN) return CONF_ABSENT;
    if (d.type != TOML_ARRAY) return CONF_WRONG_TYPE;
    for (int i = 0; i < d.u.arr.size; i++)
        if (d.u.arr.elem[i].type != TOML_STRING) return CONF_WRONG_TYPE;
    size_t n = (size_t)d.u.arr.size < max ? (size_t)d.u.arr.size : max;
    for (size_t i = 0; i < n; i++) out[i] = d.u.arr.elem[i].u.s;
    *count = n;
    return CONF_OK;
}

size_t conf_tables(const Conf *t, const char *prefix, const char **out, size_t max)
{
    size_t plen = strlen(prefix), n = 0;
    for (size_t i = 0; i < t->nnames && n < max; i++)
        if (strncmp(t->names[i], prefix, plen) == 0) out[n++] = t->names[i];
    return n;
}
