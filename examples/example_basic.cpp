#include "vntlib/vntlib.h"
#include <cstdio>

int main()
{
    std::printf("vntlib version: %s\n", vntlib::version());
    std::printf("2 + 3 = %d\n", vntlib::add(2, 3));
    return 0;
}
