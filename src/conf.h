/* conf: thin TOML configuration reader over the vendored tomlc17 library.
 * Only conf.c includes tomlc17.h. Nested tables are addressed by dotted
 * name: "[lang.python]" is table "lang.python"; the top level is "". */
#ifndef WHETC_CONF_H
#define WHETC_CONF_H

#include <stddef.h>

/** Parsed configuration document. Opaque; created by conf_parse(). */
typedef struct Conf Conf;

/**
 * Parse a NUL-terminated TOML document.
 * @param src    TOML text; need not outlive the result.
 * @param err    buffer receiving a message (with "line N") on failure; may be NULL.
 * @param errlen size of err in bytes.
 * @return a new Conf owned by the caller (release with conf_free()), or NULL
 *         on a syntax error, duplicate key, or allocation failure.
 */
Conf *conf_parse(const char *src, char *err, size_t errlen);

/**
 * Release a Conf and every string previously returned from it.
 * @param t Conf or NULL.
 */
void conf_free(Conf *t);

/**
 * Look up a string value.
 * @param table "" for the top level, else a dotted table name such as "lang.c".
 * @param key   key within that table.
 * @return the string, owned by t (valid until conf_free()); NULL if the table
 *         or key is absent or the value is not a string.
 */
const char *conf_str(const Conf *t, const char *table, const char *key);

/**
 * Look up an integer value.
 * @return the value, or dflt if absent or not an integer.
 */
long conf_int(const Conf *t, const char *table, const char *key, long dflt);

/**
 * Look up a boolean value.
 * @return 1 or 0, or dflt if absent or not a boolean.
 */
int conf_bool(const Conf *t, const char *table, const char *key, int dflt);

/**
 * Read an array of strings.
 * @param out buffer of max pointers; elements are owned by t.
 * @param max capacity of out.
 * @return number of entries stored (at most max); 0 if the key is absent, not
 *         an array, or contains a non-string element.
 */
size_t conf_str_array(const Conf *t, const char *table, const char *key,
                      const char **out, size_t max);

/** Outcome of a status-returning lookup. */
typedef enum ConfStatus {
    CONF_OK = 0,         /**< key present with the requested type; output written */
    CONF_ABSENT = 1,     /**< table or key does not exist; output untouched */
    CONF_WRONG_TYPE = 2  /**< key exists but has another type; output untouched */
} ConfStatus;

/**
 * Look up a string value, telling absent apart from wrong-typed.
 * @param out receives the string (owned by t, valid until conf_free()) on CONF_OK.
 * @return CONF_OK, CONF_ABSENT or CONF_WRONG_TYPE.
 */
ConfStatus conf_get_str(const Conf *t, const char *table, const char *key, const char **out);

/**
 * Look up an integer value, telling absent apart from wrong-typed.
 * @param out receives the value on CONF_OK.
 * @return CONF_OK, CONF_ABSENT or CONF_WRONG_TYPE.
 */
ConfStatus conf_get_int(const Conf *t, const char *table, const char *key, long *out);

/**
 * Look up a boolean value, telling absent apart from wrong-typed.
 * @param out receives 1 or 0 on CONF_OK.
 * @return CONF_OK, CONF_ABSENT or CONF_WRONG_TYPE.
 */
ConfStatus conf_get_bool(const Conf *t, const char *table, const char *key, int *out);

/**
 * Read an array of strings, telling absent apart from wrong-typed.
 * @param out   buffer of max pointers; elements are owned by t.
 * @param max   capacity of out; at most max elements are stored.
 * @param count receives the number stored (min(array length, max)) on CONF_OK;
 *              a result equal to max means the array may be longer.
 * @return CONF_OK; CONF_ABSENT if missing; CONF_WRONG_TYPE if the value is not
 *         an array or any element (even beyond max) is not a string.
 */
ConfStatus conf_get_str_array(const Conf *t, const char *table, const char *key,
                              const char **out, size_t max, size_t *count);

/**
 * List tables whose dotted name starts with prefix.
 * @param prefix e.g. "lang." yields "lang.c", "lang.python"; "" lists all.
 * @param out    buffer of max pointers (may be NULL when max is 0); names are owned by t.
 * @param max    capacity of out.
 * @return number of names stored (at most max).
 */
size_t conf_tables(const Conf *t, const char *prefix, const char **out, size_t max);

#endif
