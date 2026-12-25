// Text from files and paths: made valid, shortened, lower case for comparing.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace cunductor::presets {

std::wstring wide(std::string_view utf8);
std::string narrow(std::wstring_view utf16);
std::string lower(std::string_view utf8);

// For showing: valid UTF-8, no control characters, no space at the ends, at most `max` bytes.
std::string shown(std::string_view text, size_t max = 200);
// A text field of fixed length that ends at a zero; not UTF-8 = Windows-1252. "" when it holds anything but text.
std::string fieldText(std::span<const uint8_t> field);

// "C:\a\b.vital" -> "b"
std::string fileStem(std::wstring_view path);

} // namespace cunductor::presets
