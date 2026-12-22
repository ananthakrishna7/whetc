/* Deliberately failing test. Built and run only by tests/test_junit.sh to
 * prove a failing check gives a non-zero exit and a <failure> in the XML.
 * Not part of `make test`. */
#include "utest.h"

UTEST(fixture, deliberate_failure)
{
    EXPECT_EQ(1, 2);
}

UTEST_MAIN();
