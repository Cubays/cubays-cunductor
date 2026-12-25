// The core service cubays.exp.global, for the sources of this piece only. UI thread.
#pragma once
#include <cubays/service_global.h>

#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

extern const CuGlobalApi* G;            // NULL = not on this build, see globalMissing()

// Of a writing call: what the service itself refused, in words for him.
Outcome globalOutcome(int status);

// Everything a list function has, read again when it has grown meanwhile.
template <class T, class List>
std::vector<T> allOf(List list, T blank)
{
    int n = list(nullptr, 0);
    std::vector<T> all;
    while (n > (int)all.size()) {
        all.assign((size_t)n, blank);
        n = list(all.data(), (int)all.size());
    }
    all.resize((size_t)(n < 0 ? 0 : n));
    return all;
}

// Cut at a character.
template <size_t N> void putName(const std::string& name, char (&out)[N])
{
    size_t n = name.size() < N ? name.size() : N - 1;
    while (n < name.size() && n && ((unsigned char)name[n] & 0xC0) == 0x80) --n;
    name.copy(out, n);
    out[n] = 0;
}

} // namespace cunductor::host
