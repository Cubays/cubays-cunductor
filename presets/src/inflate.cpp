#include "inflate.h"

#include <miniz.h>

#include <algorithm>
#include <climits>
#include <memory>

namespace cunductor::presets {

Unpacked unpack(Bytes input, uint64_t maxSize, size_t keep, Stream& out)
{
    constexpr size_t kBlock = 64 * 1024;
    out = {};
    out.hash = 14695981039346656037ull;     // FNV-1a
    mz_stream z{};
    if (mz_inflateInit(&z) != MZ_OK) return Unpacked::Broken;
    auto block = std::make_unique<uint8_t[]>(kBlock);
    Unpacked result = Unpacked::Broken;
    z.next_in = input.data();
    z.avail_in = (unsigned)std::min<size_t>(input.size(), UINT_MAX);
    for (;;) {
        z.next_out = block.get();
        z.avail_out = (unsigned)kBlock;
        int status = mz_inflate(&z, MZ_NO_FLUSH);
        size_t got = kBlock - z.avail_out;
        if (got > maxSize - out.size) { result = Unpacked::TooBig; break; }
        for (size_t i = 0; i < got; ++i) out.hash = (out.hash ^ block[i]) * 1099511628211ull;
        out.size += got;
        size_t kept = std::min(got, keep - out.bytes.size());
        out.bytes.insert(out.bytes.end(), block.get(), block.get() + kept);
        if (status == MZ_STREAM_END) { result = Unpacked::Whole; break; }
        if (status != MZ_OK && status != MZ_BUF_ERROR) break;
        if (!got && !z.avail_in) { result = Unpacked::CutOff; break; }
    }
    out.packed = (size_t)(z.next_in - input.data());
    mz_inflateEnd(&z);
    return result;
}

} // namespace cunductor::presets
