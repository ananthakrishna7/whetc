/* judge: compile and run a solution against a problem's tests with limits. */
#ifndef WHETC_JUDGE_H
#define WHETC_JUDGE_H

#include <stddef.h>
#include <stdio.h>
#include "lang.h"
#include "problem.h"

/** Outcome of judging a solution. */
typedef enum Verdict {
    V_AC,   /**< all tests passed */
    V_WA,   /**< wrong answer */
    V_TLE,  /**< time limit exceeded */
    V_RE,   /**< runtime error (signal or nonzero exit; also internal I/O errors) */
    V_CE,   /**< compile error, or solution file missing */
    V_OLE   /**< output over 16 MiB */
} Verdict;

/** Result of judge_run(). */
typedef struct JudgeResult {
    Verdict verdict;
    size_t failed_test;   /**< 0-based index of the first non-AC test; meaningless for V_AC and V_CE */
    int ms;               /**< MAXIMUM wall-clock milliseconds over the tests actually run (compile excluded) */
    char detail[2048];    /**< compiler output (CE) or message plus stderr excerpt; always NUL-terminated */
} JudgeResult;

/**
 * Judge one solution. Compiles it if the language has a compile command
 * (30 s limit), then runs each test in order through /bin/sh -c in its own
 * process group with cwd = workdir, stdin from the test input, a wall-clock
 * limit of p->time_ms, RLIMIT_CPU of ceil(time_ms/1000)+1 s, RLIMIT_AS of
 * p->mem_mb (best effort), no core dumps and a 16 MiB output cap. On timeout
 * or output overflow the whole group is SIGKILLed; the group is always killed
 * and reaped before returning. Stops at the first non-AC test.
 * @param p             problem (tests read from its directory).
 * @param l             language.
 * @param solution_path solution source file; resolved with realpath().
 * @param workdir       existing writable directory; the compiled binary is
 *                      written to <workdir>/solution.bin.
 * @return the verdict; see JudgeResult.
 */
JudgeResult judge_run(const Problem *p, const Lang *l, const char *solution_path,
                      const char *workdir);

/**
 * Rebuild a solution for debugging and run one test, writing everything it
 * printed to out. Compiles with l->debug_compile (falling back to l->compile
 * when that is empty), then runs test test_index with l->debug_run through the
 * same runner and limits as judge_run (wall-clock limit, 16 MiB stdout cap,
 * process-group kill) except RLIMIT_AS, which is not applied because
 * AddressSanitizer needs a large address space. The test input is fed on stdin.
 * Output written to out: "== stdout ==" and the captured stdout, "== stderr =="
 * and the captured stderr (sanitizer reports and Python tracebacks are there),
 * then a final "== exit: ... ==" line (exit code, signal, timeout or overflow).
 * A nonzero exit or a crash is NOT an error. If the build fails, its output is
 * written to out and -1 is returned.
 * @param p             problem.
 * @param l             language.
 * @param solution_path solution source file; resolved with realpath().
 * @param test_index    0-based test number; must be < p->ntests.
 * @param workdir       existing writable directory; the binary is written to
 *                      <workdir>/solution.bin.
 * @param out           stream receiving the report; must not be NULL.
 * @return 0 if the solution ran (whatever its outcome); -1 if the build failed,
 *         test_index is out of range or an internal error occurred (a one-line
 *         explanation or the build output is written to out).
 */
int judge_debug(const Problem *p, const Lang *l, const char *solution_path, size_t test_index,
                const char *workdir, FILE *out);

/**
 * Short name of a verdict.
 * @param v verdict.
 * @return "AC", "WA", "TLE", "RE", "CE" or "OLE" ("?" for an invalid value).
 */
const char *verdict_str(Verdict v);

#endif
