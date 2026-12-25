// Offline test of the edit piece (no Cubase). It runs after every build of it; a failed check fails the build.
#include "check.h"

int main()
{
    using namespace cunductor::edit::test;
    paramTests();
    paramBackTests();
    taskTests();
    limitTests();
    putBackTests();
    agreedTests();
    stopTests();
    batchTests();
    historyTests();
    takenTests();
    exampleTests();
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
