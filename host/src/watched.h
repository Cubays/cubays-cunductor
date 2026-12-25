// The inserts of a track through CuHost, which reads those of a track that is not selected only while it is watched.
#pragma once
#include "internal.h"
#include "plugins_api.h"

namespace cunductor::host {

// Watches the track while it lives.
struct Watched {
    explicit Watched(CuTrack t) : track(t), on(t != H->activeTrack() && H->trackWatch(t, 1) > 0) {}
    ~Watched() { if (on) H->trackWatch(track, 0); }
    Watched(const Watched&) = delete;
    Watched& operator=(const Watched&) = delete;
    const CuTrack track;
    const bool on;
};

// `slot` gets where it sits, from 1.
inline CuInsert insertOf(CuTrack track, CuDeviceId device, int* slot = nullptr)
{
    const int slots = H->insertCount(track);
    for (int i = 0; i < slots; ++i)
        if (CuInsert ins = H->insertAt(track, i); ins && plugins::ofInsert(ins) == device) {
            if (slot) *slot = i + 1;
            return ins;
        }
    return nullptr;
}

} // namespace cunductor::host
