// Reads files for the piece: shared, bounded, also behind long paths. Nothing here can write.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cunductor::presets {

enum class FileRead { Ok, Failed, TooBig };

// The whole file; more than `max` bytes = TooBig, nothing read.
FileRead readWhole(const std::wstring& path, size_t max, std::vector<uint8_t>& out);
// Its first `count` bytes, fewer when it is shorter.
FileRead readStart(const std::wstring& path, size_t count, std::vector<uint8_t>& out);

// The same path in the form that has no length limit; one that is not absolute is returned as it is.
std::wstring longPath(const std::wstring& path);

} // namespace cunductor::presets
