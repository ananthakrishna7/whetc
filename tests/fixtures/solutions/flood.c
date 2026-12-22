#include <stdio.h>
#include <string.h>

int main(void)
{
    static char buf[65536];
    memset(buf, 'x', sizeof buf);
    while (fwrite(buf, 1, sizeof buf, stdout) == sizeof buf)
        ;
    return 0;
}
