#include <stdio.h>

/* Echoes stdin, then an embedded NUL byte: must not be accepted as AC. */
int main(void)
{
    int c;
    while ((c = getchar()) != EOF)
        putchar(c);
    putchar(0);
    return 0;
}
