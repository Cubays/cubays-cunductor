#include "text.h"

#include <cstdint>

namespace cunductor::panel {
namespace {

constexpr const char* kEllipsis = "\xE2\x80\xA6";
constexpr char32_t kReplacement = 0xFFFD;
constexpr int kMaxMarks = 4;    // combining marks kept on one character

bool in(char32_t c, char32_t lo, char32_t hi) { return c >= lo && c <= hi; }

// The next character of `s` at `i`; an invalid byte gives U+FFFD and moves on by one.
char32_t decode(std::string_view s, size_t& i)
{
    auto byte = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned char b = byte(i);
    if (b < 0x80) { ++i; return b; }
    const int n = (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : 0;
    if (!n || i + n >= s.size()) { ++i; return kReplacement; }
    char32_t c = b & (0x3F >> n);
    for (int k = 1; k <= n; ++k) {
        if ((byte(i + k) & 0xC0) != 0x80) { ++i; return kReplacement; }
        c = (c << 6) | (byte(i + k) & 0x3F);
    }
    static constexpr char32_t kMin[] = { 0, 0x80, 0x800, 0x10000 };
    if (c < kMin[n] || c > 0x10FFFF || in(c, 0xD800, 0xDFFF)) { ++i; return kReplacement; }
    i += n + 1;
    return c;
}

void append(std::string& out, char32_t c)
{
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

bool isBlank(char32_t c)
{
    return c == ' ' || in(c, 0x09, 0x0D) || c == 0x85 || c == 0xA0 || c == 0x1680 || in(c, 0x2000, 0x200A) || c == 0x2028 ||
           c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

// Characters that show nothing or change how others are shown: a reader could not tell they are there.
bool isHidden(char32_t c)
{
    return c < 0x20 || in(c, 0x7F, 0x9F) || c == 0xAD || c == 0x61C || c == 0x115F || c == 0x1160 || in(c, 0x180B, 0x180F) ||
           c == 0x200B || c == 0x200E || c == 0x200F || in(c, 0x202A, 0x202E) || in(c, 0x2060, 0x206F) || c == 0x3164 ||
           c == 0xFEFF || c == 0xFFA0 || in(c, 0xFFF0, 0xFFFB) || in(c, 0x1D173, 0x1D17A) || in(c, 0xE0000, 0xE0FFF);
}

bool isMark(char32_t c)
{
    return in(c, 0x300, 0x36F) || in(c, 0x1AB0, 0x1AFF) || in(c, 0x1DC0, 0x1DFF) || in(c, 0x20D0, 0x20FF) || in(c, 0xFE20, 0xFE2F);
}

bool isWide(char32_t c)     // scripts written without blanks: a line may break beside each character
{
    return in(c, 0x2E80, 0x9FFF) || in(c, 0xAC00, 0xD7AF) || in(c, 0xF900, 0xFAFF) || in(c, 0xFF00, 0xFFEF) || in(c, 0x20000, 0x3FFFF);
}

bool noLineStart(char32_t c)
{
    static constexpr std::u32string_view kClosing = U",.;:!?)]}%\u2019\u201D\u2026\u3001\u3002\u300B\u300D\u300F\u3011\u3015"
                                                    U"\uFF01\uFF05\uFF09\uFF0C\uFF0E\uFF1A\uFF1B\uFF1F\uFF3D\uFF5D";
    return isMark(c) || c == 0x200D || in(c, 0xFE00, 0xFE0F) || kClosing.find(c) != std::u32string_view::npos;
}

std::u32string decodeAll(std::string_view s)
{
    std::u32string out;
    for (size_t i = 0; i < s.size();) out += decode(s, i);
    return out;
}

std::string encode(const std::u32string& s, size_t from, size_t to)
{
    std::string out;
    for (size_t i = from; i < to; ++i) append(out, s[i]);
    return out;
}

bool breakBefore(const std::u32string& s, size_t i)
{
    if (s[i - 1] == ' ') return true;
    return s[i] != ' ' && !noLineStart(s[i]) && (isWide(s[i]) || isWide(s[i - 1]));
}

}  // namespace

std::string cleanText(std::string_view utf8, size_t maxChars)
{
    std::string out;
    size_t count = 0, beforeLast = 0;       // beforeLast: the length of `out` without its last character
    int marks = 0;
    bool blank = false;
    for (size_t i = 0; i < utf8.size();) {
        char32_t c = decode(utf8, i);
        if (isBlank(c)) { blank = count > 0; continue; }
        if (isHidden(c)) continue;
        if ((c & 0xFFFE) == 0xFFFE || in(c, 0xFDD0, 0xFDEF)) c = kReplacement;
        marks = isMark(c) ? marks + 1 : 0;
        if (marks > kMaxMarks || (marks && !count)) continue;
        if (count + (blank ? 2 : 1) > maxChars) {
            if (count >= maxChars) out.resize(beforeLast);
            return out + kEllipsis;
        }
        if (blank) { out += ' '; ++count; blank = false; }
        beforeLast = out.size();
        append(out, c);
        ++count;
    }
    return out;
}

Wrapped wrapText(const std::string& text, float width, size_t maxLines, const Measure& measure)
{
    Wrapped w;
    const std::u32string s = decodeAll(text);
    size_t at = 0;
    while (at < s.size() && w.lines.size() < maxLines) {
        const bool last = w.lines.size() + 1 == maxLines;
        // The longest piece from `at` that fits (a longer piece is never narrower).
        size_t lo = at + 1, hi = s.size();
        while (lo < hi) {
            const size_t mid = (lo + hi + 1) / 2;
            if (measure(encode(s, at, mid)) <= width) lo = mid;
            else hi = mid - 1;
        }
        size_t end = lo;
        if (end < s.size() && last) {
            while (end > at + 1 && measure(encode(s, at, end) + kEllipsis) > width) --end;
            while (end > at + 1 && s[end - 1] == ' ') --end;
            w.lines.push_back(encode(s, at, end) + kEllipsis);
            w.cut = true;
            return w;
        }
        if (end < s.size() && s[end] != ' ') {
            size_t b = end;
            while (b > at && !breakBefore(s, b)) --b;
            if (b > at) end = b;
        }
        size_t stop = end;
        while (stop > at && s[stop - 1] == ' ') --stop;
        w.lines.push_back(encode(s, at, stop));
        at = end;
        while (at < s.size() && s[at] == ' ') ++at;
    }
    return w;
}

}  // namespace cunductor::panel
