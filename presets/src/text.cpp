#include "text.h"

#include <windows.h>

#include <algorithm>

namespace cunductor::presets {
namespace {

std::wstring decode(UINT page, std::string_view text)
{
    if (text.empty() || text.size() > INT_MAX) return {};
    int n = MultiByteToWideChar(page, 0, text.data(), (int)text.size(), nullptr, 0);
    std::wstring out((size_t)std::max(n, 0), L'\0');
    if (n > 0) MultiByteToWideChar(page, 0, text.data(), (int)text.size(), out.data(), n);
    return out;
}

} // namespace

std::wstring wide(std::string_view utf8)
{
    return decode(CP_UTF8, utf8);
}

std::string narrow(std::wstring_view utf16)
{
    if (utf16.empty() || utf16.size() > INT_MAX / 4) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, utf16.data(), (int)utf16.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)std::max(n, 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, utf16.data(), (int)utf16.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::string lower(std::string_view utf8)
{
    if (std::all_of(utf8.begin(), utf8.end(), [](char c) { return (unsigned char)c < 0x80; })) {
        std::string out(utf8);
        for (char& c : out)
            if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        return out;
    }
    std::wstring w = wide(utf8);
    if (!w.empty()) {
        std::wstring low(w.size(), L'\0');
        if (LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, w.data(), (int)w.size(), low.data(), (int)low.size(), nullptr, nullptr, 0))
            w = std::move(low);
    }
    return narrow(w);
}

std::string shown(std::string_view text, size_t max)
{
    std::string out = narrow(wide(text.substr(0, max * 4)));    // through UTF-16: invalid bytes become U+FFFD
    for (char& c : out)
        if ((unsigned char)c < 0x20 || c == 0x7F) c = ' ';
    if (out.size() > max) {
        size_t cut = max;
        while (cut && ((unsigned char)out[cut] & 0xC0) == 0x80) --cut;
        out.resize(cut);
    }
    size_t from = out.find_first_not_of(' ');
    if (from == std::string::npos) return {};
    return out.substr(from, out.find_last_not_of(' ') - from + 1);
}

std::string fieldText(std::span<const uint8_t> field)
{
    auto end = std::find(field.begin(), field.end(), (uint8_t)0);
    std::string raw(field.begin(), end);
    if (std::any_of(raw.begin(), raw.end(), [](char c) { return (unsigned char)c < 0x20 || c == 0x7F; })) return {};
    if (!raw.empty() && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(), (int)raw.size(), nullptr, 0))
        raw = narrow(decode(1252, raw));
    return shown(raw);
}

std::string fileStem(std::wstring_view path)
{
    if (size_t slash = path.find_last_of(L"\\/"); slash != path.npos) path.remove_prefix(slash + 1);
    if (size_t dot = path.rfind(L'.'); dot != path.npos && dot > 0) path = path.substr(0, dot);
    return shown(narrow(path));
}

} // namespace cunductor::presets
