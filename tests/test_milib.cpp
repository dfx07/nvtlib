#include "vntlib/vntlib.h"
#include <cstdio>

#define TEST_ASSERT(expr)                                           \
    do {                                                            \
        if (!(expr)) {                                              \
            std::fprintf(stderr, "FAIL: %s (line %d)\n",           \
                         #expr, __LINE__);                          \
            return 1;                                               \
        }                                                           \
    } while (0)

int main()
{
    TEST_ASSERT(vntlib::version() != nullptr);

    TEST_ASSERT(vntlib::add(2, 3) == 5);
    TEST_ASSERT(vntlib::add(-1, 1) == 0);
    TEST_ASSERT(vntlib::add(0, 0) == 0);

    std::printf("All tests passed.\n");
    return 0;
}
