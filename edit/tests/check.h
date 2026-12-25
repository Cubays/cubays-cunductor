// The test's counters and the parts it is made of.
#pragma once

#include <cstdio>

namespace cunductor::edit::test {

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

void paramTests();
void paramBackTests();
void taskTests();
void limitTests();
void putBackTests();
void agreedTests();
void stopTests();
void batchTests();
void historyTests();
void takenTests();
void exampleTests();

}  // namespace cunductor::edit::test

#define CHECK(expr) ::cunductor::edit::test::check((expr), #expr, __FILE__, __LINE__)
