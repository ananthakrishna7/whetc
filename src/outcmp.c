#include "outcmp.h"

#include <stddef.h>
#include <string.h>

/* Length of s without trailing space, tab, CR or LF characters. */
static size_t trimmed_len(const char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' ||
                     s[n - 1] == '\r' || s[n - 1] == '\n'))
        n--;
    return n;
}

/* Find the line starting at *pos within s[0..end): sets [*ls,*le) to the line
 * without trailing spaces, tabs and CRs, and advances *pos past its newline
 * (to end+1 after the last line). */
static void next_line(const char *s, size_t end, size_t *pos, size_t *ls, size_t *le)
{
    size_t i = *pos;
    while (i < end && s[i] != '\n')
        i++;
    *ls = *pos;
    *le = i;
    while (*le > *ls && (s[*le - 1] == ' ' || s[*le - 1] == '\t' || s[*le - 1] == '\r'))
        (*le)--;
    *pos = i + 1;
}

int output_equal(const char *expected, const char *actual)
{
    if (expected == NULL || actual == NULL)
        return 0;
    size_t ea = trimmed_len(expected);
    size_t eb = trimmed_len(actual);
    size_t pa = 0, pb = 0;
    while (pa <= ea && pb <= eb) {
        size_t as, ae, bs, be;
        next_line(expected, ea, &pa, &as, &ae);
        next_line(actual, eb, &pb, &bs, &be);
        if (ae - as != be - bs || memcmp(expected + as, actual + bs, ae - as) != 0)
            return 0;
    }
    return pa > ea && pb > eb;
}
