// Smallest possible test frame: CASE registers, CHECK counts. An exe runs all cases, or those whose name starts with argv[1].
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <vector>

struct Case { const char* name; void (*run)(); };
inline std::vector<Case>& cases() { static std::vector<Case> c; return c; }
inline int g_checks = 0, g_failed = 0;
struct AddCase { AddCase(const char* n, void (*f)()) { cases().push_back({ n, f }); } };

#define CASE(name) static void name(); static const AddCase add_##name(#name, name); static void name()
#define CHECK(cond, ...) do { ++g_checks; if (!(cond)) { ++g_failed; printf("  FAILED %s:%d  %s   ", __FILE__, __LINE__, #cond); \
    printf("" __VA_ARGS__); printf("\n"); } } while (0)
#define CHECK_NEAR(value, wanted, tol) do { const double v_ = (value), w_ = (wanted); CHECK(std::abs(v_ - w_) <= (tol), "%s = %.6f, wanted %.6f", #value, v_, w_); } while (0)

inline int runCases(const char* prefix)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    int ran = 0;
    for (const Case& c : cases()) {
        if (prefix && strncmp(c.name, prefix, strlen(prefix)) != 0)
            continue;
        const int before = g_failed;
        c.run();
        printf("%s %s\n", g_failed == before ? "ok    " : "FAILED", c.name);
        ++ran;
    }
    printf("%d cases, %d checks, %d failed\n", ran, g_checks, g_failed);
    return g_failed || !ran ? 1 : 0;
}
