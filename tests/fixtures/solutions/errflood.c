#include <unistd.h>

/* Floods stderr forever; the judge must stop it at the time limit. */
int main(void)
{
    static char buf[65536];
    for (size_t i = 0; i < sizeof buf; i++)
        buf[i] = 'e';
    for (;;) {
        if (write(2, buf, sizeof buf) < 0)
            return 1;
    }
}
