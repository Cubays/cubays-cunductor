// The test's counters and the parts it is made of.
#pragma once
#include <cstdio>

namespace cunductor::presets::test {

inline int g_failed = 0;
inline int g_passed = 0;

inline void check(bool cond, const char* expr, const char* file, int line)
{
    if (cond) {
        ++g_passed;
    } else {
        ++g_failed;
        std::fprintf(stderr, "FAIL %s line %d: %s\n", file, line, expr);
    }
}

void vitalTests();
void serumTests();
void vstPresetTests();
void compareTests();
void damageTests();
void indexTests();

} // namespace cunductor::presets::test

#define CHECK(expr) ::cunductor::presets::test::check((expr), #expr, __FILE__, __LINE__)
