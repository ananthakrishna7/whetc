#include <stdio.h>
#include <unistd.h>

/* Records its pid and its child's pid in ./loop.pid, then both spin forever.
 * The test uses the file to check the whole process group was killed. */
int main(void)
{
    pid_t kid = fork();
    if (kid > 0) {
        FILE *f = fopen("loop.pid", "w");
        if (f != NULL) {
            fprintf(f, "%d\n%d\n", (int)getpid(), (int)kid);
            fclose(f);
        }
    }
    volatile unsigned long n = 0;
    for (;;)
        n++;
}
