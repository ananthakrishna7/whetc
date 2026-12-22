/* utest.h plus integer comparison that is safe across signed/unsigned types.
 * EXPECT_EQ(size_t, int) trips -Wsign-compare under -Werror; these widen both
 * sides to long long first (the same semantics the old T_EQ_INT had). */
#ifndef WHETC_UTEST_INT_H
#define WHETC_UTEST_INT_H

#include "utest.h"

#define EXPECT_EQ_INT(a, b) EXPECT_EQ((long long)(a), (long long)(b))
#define ASSERT_EQ_INT(a, b) ASSERT_EQ((long long)(a), (long long)(b))

#endif
