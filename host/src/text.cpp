#include "text.h"

#include <windows.h>

namespace cunductor::host {
namespace {

std::wstring wide(std::string_view s)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

bool contains(const std::wstring& text, const std::wstring& word)
{
    return FindNLSStringEx(LOCALE_NAME_INVARIANT, FIND_FROMSTART | LINGUISTIC_IGNORECASE, text.c_str(), (int)text.size(), word.c_str(),
                           (int)word.size(), nullptr, nullptr, nullptr, 0) >= 0;
}

std::string_view trimmed(std::string_view s)
{
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string_view::npos ? std::string_view() : s.substr(a, b - a + 1);
}

} // namespace

bool hasWords(const std::string& text, const std::string& words)
{
    const std::wstring w = wide(text);
    for (size_t at = 0; (at = words.find_first_not_of(' ', at)) != std::string::npos;) {
        const size_t end = words.find(' ', at);
        if (w.empty() || !contains(w, wide(std::string_view(words).substr(at, end - at)))) return false;
        at = end;
        if (at == std::string::npos) break;
    }
    return true;
}

std::string withUnit(std::string text, std::string_view unit)
{
    const std::string_view t = trimmed(text), u = trimmed(unit);
    // Some call the choices of a switch its unit, and "24 dB/Oct" has it in the middle.
    if (u.empty() || t.empty() || t.find(u) != t.npos || u == "On/Off" || u == "OnOff") return std::string(t);
    return std::string(t) + " " + std::string(u);
}

} // namespace cunductor::host
