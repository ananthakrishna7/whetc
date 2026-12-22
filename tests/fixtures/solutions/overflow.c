#include <stdio.h>
#include <stdlib.h>

/* Heap buffer overflow: writes one int past the end of a 4-int array. */
int main(void)
{
    int *a = malloc(4 * sizeof *a);
    if (a == NULL)
        return 1;
    for (int i = 0; i <= 4; i++)
        a[i] = i;
    printf("%d\n", a[4]);
    free(a);
    return 0;
}
