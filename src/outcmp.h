/* outcmp: pure output comparison used by the judge (kept separate so it can be
 * verified in isolation). */
#ifndef WHETC_OUTCMP_H
#define WHETC_OUTCMP_H

/**
 * Compare two outputs after normalisation: trailing spaces, tabs and CRs are
 * stripped from every line (so CRLF equals LF) and trailing blank lines at the
 * end are ignored, so a missing final newline equals having one. Interior
 * blank lines and interior spacing are significant. Pure: no allocation.
 * @param expected NUL-terminated expected output, or NULL.
 * @param actual   NUL-terminated actual output, or NULL.
 * @return 1 if equal after normalisation, 0 otherwise (always 0 if either is NULL).
 */
int output_equal(const char *expected, const char *actual);

#endif
