// Numbers and ids in byte blocks. The caller has checked the bounds.
#pragma once
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace cunductor::presets {

using Bytes = std::span<const uint8_t>;

inline uint32_t be32(Bytes b, size_t at)
{
    return (uint32_t)b[at] << 24 | (uint32_t)b[at + 1] << 16 | (uint32_t)b[at + 2] << 8 | b[at + 3];
}
inline uint32_t le32(Bytes b, size_t at)
{
    return (uint32_t)b[at + 3] << 24 | (uint32_t)b[at + 2] << 16 | (uint32_t)b[at + 1] << 8 | b[at];
}
inline uint64_t le64(Bytes b, size_t at)
{
    return (uint64_t)le32(b, at + 4) << 32 | le32(b, at);
}
inline void putBe32(uint8_t* to, uint32_t v)
{
    to[0] = (uint8_t)(v >> 24), to[1] = (uint8_t)(v >> 16), to[2] = (uint8_t)(v >> 8), to[3] = (uint8_t)v;
}
inline bool startsWith(Bytes b, std::string_view magic, size_t at = 0)
{
    return b.size() >= at && b.size() - at >= magic.size() && std::memcmp(b.data() + at, magic.data(), magic.size()) == 0;
}
inline std::string_view asText(Bytes b)
{
    return { reinterpret_cast<const char*>(b.data()), b.size() };
}

} // namespace cunductor::presets
