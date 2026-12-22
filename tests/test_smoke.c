#include "t.h"

static void arithmetic_works(void)
{
    T_EQ_INT(1 + 1, 2);
}

int main(void)
{
    T_RUN(arithmetic_works);
    return t_summary();
}
