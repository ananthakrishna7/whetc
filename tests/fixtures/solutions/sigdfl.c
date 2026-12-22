#include <signal.h>
#include <stdio.h>

/* Echoes stdin only if SIGPIPE, SIGXCPU and SIGCHLD have default dispositions
 * and SIGUSR1 is unblocked; otherwise prints BAD. */
static int dfl(int sig)
{
    struct sigaction sa;
    return sigaction(sig, NULL, &sa) == 0 && sa.sa_handler == SIG_DFL;
}

int main(void)
{
    sigset_t cur;
    sigprocmask(SIG_BLOCK, NULL, &cur);
    if (!dfl(SIGPIPE) || !dfl(SIGXCPU) || !dfl(SIGCHLD) || sigismember(&cur, SIGUSR1)) {
        puts("BAD");
        return 0;
    }
    int c;
    while ((c = getchar()) != EOF)
        putchar(c);
    return 0;
}
