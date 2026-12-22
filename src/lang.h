/* lang: language definitions (compile/run command templates) read from
 * languages.toml via conf. */
#ifndef WHETC_LANG_H
#define WHETC_LANG_H

#include <stddef.h>
#include "conf.h"

/** One language: how to compile and run a solution. compile and
 *  debug_compile are "" when the language needs no compile step. */
typedef struct Lang {
    char name[24];            /**< language name, [a-z0-9+-]{1,23} */
    char ext[8];              /**< source extension without dot, 1-7 of [a-z0-9+] */
    char compile[256];        /**< compile command template, or "" */
    char run[256];            /**< run command template (required) */
    char debug_compile[256];  /**< debug compile command template, or "" */
    char debug_run[256];      /**< debug run template; equals run when not configured */
} Lang;

/**
 * Load language "name" from table "lang.<name>".
 * Required keys: ext, run. Optional: compile, debug_compile, debug_run
 * (debug_run defaults to run). Every key is type-checked, every string must
 * fit its buffer (including NUL) and every template must have valid
 * placeholders; nothing is truncated or defaulted silently.
 * @param t      parsed languages config.
 * @param name   language name.
 * @param out    receives the language on success; unspecified on failure.
 * @param err    receives a human-readable reason on failure; may be NULL.
 * @param errlen size of err.
 * @return 0 on success, -1 on failure (unknown language: "unknown language 'x'").
 */
int lang_load(const Conf *t, const char *name, Lang *out, char *err, size_t errlen);

/**
 * Expand a command template, replacing {src} and {out}. "{{" yields "{" and
 * "}}" yields "}". Any other {...} placeholder, an unterminated "{" or a lone
 * "}" is an error. NO quoting is applied: the caller must pass paths that are
 * already shell-quoted (see lang_shell_quote()).
 * @param tmpl template.
 * @param src  text substituted for {src}.
 * @param out  text substituted for {out}.
 * @param buf  destination; always NUL-terminated when n > 0.
 * @param n    size of buf.
 * @return 0 on success, -1 on bad template or if the result does not fit.
 */
int lang_expand(const char *tmpl, const char *src, const char *out, char *buf, size_t n);

/**
 * Quote a path as one word for POSIX sh: wrap in single quotes, writing each
 * embedded single quote as '\''.
 * @param path string to quote.
 * @param buf  destination; always NUL-terminated when n > 0.
 * @param n    size of buf.
 * @return 0 on success, -1 if the result (with NUL) does not fit.
 */
int lang_shell_quote(const char *path, char *buf, size_t n);

/**
 * List the configured language names (tables "lang.<name>").
 * @param t   parsed languages config.
 * @param out buffer of max pointers (may be NULL if max is 0); names are
 *            owned by t.
 * @param max capacity of out.
 * @return the TOTAL number of languages, which may exceed max (then only the
 *         first max are stored). Returns 0 if memory for counting runs out.
 */
size_t lang_names(const Conf *t, const char **out, size_t max);

#endif
