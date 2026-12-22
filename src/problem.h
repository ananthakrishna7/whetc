/* problem: loads a problem directory (meta.toml plus tests/NN.in|out pairs).
 * Layout: <dir>/meta.toml, <dir>/tests/01.in, 01.out, 02.in, 02.out, ...
 * The slug is the directory's base name: 2-48 chars of [a-z0-9-], no leading,
 * trailing or doubled hyphen. meta.toml keys: title (required, <=127 chars),
 * difficulty (easy|medium|hard, required), tags (array of up to 8 strings of
 * <=23 chars each), time_ms (100..60000, default 2000), mem_mb (16..4096,
 * default 256), source ("original" default, or "link-only"), source_url,
 * source_licence, attribution. Nothing is ever truncated silently: an
 * over-long or out-of-range value is a load error. */
#ifndef WHETC_PROBLEM_H
#define WHETC_PROBLEM_H

#include <stddef.h>

/** One loaded problem. All strings are NUL-terminated. */
typedef struct Problem {
    char slug[64];            /**< directory base name */
    char title[128];
    char difficulty[16];      /**< "easy", "medium" or "hard" */
    int time_ms;              /**< per-test time limit for user solutions */
    int mem_mb;               /**< memory limit for user solutions */
    char tags[8][24];
    size_t ntags;
    char dir[512];            /**< path as given to problem_load */
    size_t ntests;            /**< number of NN.in/NN.out pairs */
    char source[16];          /**< "original" (default) or "link-only" */
    char source_url[256];
    char source_licence[32];
    char attribution[128];
} Problem;

/**
 * Load and validate one problem directory.
 * @param dir    path to the problem directory (its base name is the slug).
 * @param err    buffer receiving a message naming the problem and the cause on
 *               failure; always NUL-terminated, truncated if too small; may be NULL.
 * @param errlen size of err in bytes.
 * @return a new Problem owned by the caller (release with free()), or NULL on
 *         any error: missing or malformed meta.toml, invalid slug, missing or
 *         invalid fields, value too long or out of range, no tests, an unpaired
 *         .in/.out file, or a gap in the test numbering.
 */
Problem *problem_load(const char *dir, char *err, size_t errlen);

/**
 * Load every problem under root (each immediate subdirectory is one problem).
 * Directories that fail to load are not returned but are counted in *skipped,
 * so callers can report them instead of hiding them. Plain files and dot
 * entries are ignored.
 * @param root    directory containing problem directories.
 * @param n       receives the number of problems returned.
 * @param skipped receives the number of broken directories skipped; may be NULL.
 * @return array of *n Problem pointers sorted by difficulty (easy, medium, hard)
 *         then slug, owned by the caller (release with problems_free()); NULL
 *         with *n == 0 when nothing loaded or root cannot be read.
 */
Problem **problems_list(const char *root, size_t *n, size_t *skipped);

/**
 * Free an array returned by problems_list().
 * @param p array or NULL.
 * @param n number of elements, as reported by problems_list().
 */
void problems_free(Problem **p, size_t n);

/**
 * Build the path of a test file.
 * @param p        problem.
 * @param i        zero-based test index (must be < p->ntests).
 * @param want_out 0 for the input file (NN.in), nonzero for the expected output (NN.out).
 * @param buf      receives "<dir>/tests/NN.in|out" with NN = i+1 zero-padded to
 *                 two digits; always NUL-terminated, truncated if too small.
 * @param n        size of buf in bytes.
 */
void problem_test_path(const Problem *p, size_t i, int want_out, char *buf, size_t n);

#endif
