#include <stdio.h>
#include <unistd.h>

/* Closes stdin without reading it, prints the wrong thing and exits 0. */
int main(void)
{
    close(0);
    puts("partial");
    return 0;
}
