// Offline test of the presets piece (no Cubase). It runs after every build of it; a failed check fails the build.
#include "check.h"

int main()
{
    using namespace cunductor::presets::test;
    vitalTests();
    serumTests();
    vstPresetTests();
    compareTests();
    damageTests();
    indexTests();
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
