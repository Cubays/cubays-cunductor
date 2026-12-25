#include "cunductor/json.h"

#include <charconv>
#include <cmath>

namespace cunductor {
namespace {

constexpr int kMaxDepth = 64;

void appendUtf8(std::string& out, uint32_t cp)
{
    if (cp < 0x80) {
        out += (char)cp;
    } else if (cp < 0x800) {
        out += (char)(0xC0 | cp >> 6);
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char)(0xE0 | cp >> 12);
        out += (char)(0x80 | (cp >> 6 & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | cp >> 18);
        out += (char)(0x80 | (cp >> 12 & 0x3F));
        out += (char)(0x80 | (cp >> 6 & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

// Length of the valid UTF-8 sequence at s[i], 0 when there is none (overlong forms and surrogates included).
size_t utf8Length(std::string_view s, size_t i)
{
    auto at = [&](size_t k) { return k < s.size() ? (unsigned char)s[k] : 0u; };
    auto tail = [&](size_t k) { return (at(k) & 0xC0) == 0x80; };
    unsigned c = at(i);
    if (c < 0x80) return 1;
    if (c >= 0xC2 && c <= 0xDF) return tail(i + 1) ? 2 : 0;
    if (c >= 0xE0 && c <= 0xEF) {
        if (!tail(i + 1) || !tail(i + 2)) return 0;
        if ((c == 0xE0 && at(i + 1) < 0xA0) || (c == 0xED && at(i + 1) > 0x9F)) return 0;
        return 3;
    }
    if (c >= 0xF0 && c <= 0xF4) {
        if (!tail(i + 1) || !tail(i + 2) || !tail(i + 3)) return 0;
        if ((c == 0xF0 && at(i + 1) < 0x90) || (c == 0xF4 && at(i + 1) > 0x8F)) return 0;
        return 4;
    }
    return 0;
}

void writeString(std::string& out, std::string_view s)
{
    static const char hex[] = "0123456789abcdef";
    out += '"';
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 0x80) {
            size_t n = utf8Length(s, i);
            if (n) out.append(s, i, n);
            else out += "\xEF\xBF\xBD";
            i += n ? n : 1;
            continue;
        }
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20 || c == 0x7F) {
                out += "\\u00";
                out += hex[c >> 4];
                out += hex[c & 15];
            } else {
                out += (char)c;
            }
        }
        ++i;
    }
    out += '"';
}

class Parser {
public:
    explicit Parser(std::string_view text) : s_(text) {}

    std::optional<Json> document()
    {
        Json v;
        if (!value(v, 0)) return std::nullopt;
        space();
        if (i_ != s_.size()) { fail("text after the value"); return std::nullopt; }
        return v;
    }
    const std::string& error() const { return error_; }

private:
    bool fail(const char* why)
    {
        if (error_.empty()) error_ = std::string(why) + " at byte " + std::to_string(i_);
        return false;
    }
    void space()
    {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
    }
    bool take(char c)
    {
        if (i_ >= s_.size() || s_[i_] != c) return false;
        ++i_;
        return true;
    }
    bool word(std::string_view w, Json v, Json& out)
    {
        if (s_.substr(i_, w.size()) != w) return fail("unexpected character");
        i_ += w.size();
        out = std::move(v);
        return true;
    }

    bool value(Json& out, int depth)
    {
        if (depth > kMaxDepth) return fail("nested too deep");
        space();
        if (i_ >= s_.size()) return fail("unexpected end");
        switch (s_[i_]) {
        case '{': return object(out, depth);
        case '[': return array(out, depth);
        case '"': {
            std::string s;
            if (!string(s)) return false;
            out = Json(std::move(s));
            return true;
        }
        case 't': return word("true", Json(true), out);
        case 'f': return word("false", Json(false), out);
        case 'n': return word("null", Json(), out);
        default: return number(out);
        }
    }

    bool object(Json& out, int depth)
    {
        ++i_;
        out = Json::object();
        space();
        if (take('}')) return true;
        for (;;) {
            space();
            std::string key;
            if (i_ >= s_.size() || s_[i_] != '"') return fail("expected a key");
            if (!string(key)) return false;
            space();
            if (!take(':')) return fail("expected ':'");
            Json v;
            if (!value(v, depth + 1)) return false;
            out.set(std::move(key), std::move(v));
            space();
            if (take(',')) continue;
            return take('}') || fail("expected ',' or '}'");
        }
    }

    bool array(Json& out, int depth)
    {
        ++i_;
        out = Json::array();
        space();
        if (take(']')) return true;
        for (;;) {
            Json v;
            if (!value(v, depth + 1)) return false;
            out.push(std::move(v));
            space();
            if (take(',')) continue;
            return take(']') || fail("expected ',' or ']'");
        }
    }

    bool hex4(uint32_t& out)
    {
        if (i_ + 4 > s_.size()) return fail("bad \\u escape");
        auto r = std::from_chars(s_.data() + i_, s_.data() + i_ + 4, out, 16);
        if (r.ec != std::errc() || r.ptr != s_.data() + i_ + 4) return fail("bad \\u escape");
        i_ += 4;
        return true;
    }

    bool string(std::string& out)
    {
        ++i_;
        while (i_ < s_.size()) {
            unsigned char c = (unsigned char)s_[i_];
            if (c == '"') { ++i_; return true; }
            if (c < 0x20) return fail("control character in a string");
            if (c != '\\') {
                size_t n = utf8Length(s_, i_);
                if (!n) return fail("bad UTF-8");
                out.append(s_, i_, n);
                i_ += n;
                continue;
            }
            if (++i_ >= s_.size()) break;
            char e = s_[i_++];
            switch (e) {
            case '"': case '\\': case '/': out += e; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                uint32_t cp = 0;
                if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    uint32_t low = 0;
                    if (s_.substr(i_, 2) != "\\u") return fail("lone surrogate");
                    i_ += 2;
                    if (!hex4(low)) return false;
                    if (low < 0xDC00 || low > 0xDFFF) return fail("lone surrogate");
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return fail("lone surrogate");
                }
                appendUtf8(out, cp);
                break;
            }
            default: return fail("bad escape");
            }
        }
        return fail("unterminated string");
    }

    bool digits()
    {
        size_t from = i_;
        while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') ++i_;
        return i_ > from;
    }

    bool number(Json& out)
    {
        size_t from = i_;
        bool whole = true;
        take('-');
        if (!take('0') && !digits()) return fail("unexpected character");
        if (take('.')) {
            whole = false;
            if (!digits()) return fail("bad number");
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            whole = false;
            ++i_;
            if (!take('+')) take('-');
            if (!digits()) return fail("bad number");
        }
        const char* a = s_.data() + from;
        const char* b = s_.data() + i_;
        if (whole) {
            int64_t n = 0;
            if (std::from_chars(a, b, n).ec == std::errc()) { out = Json(n); return true; }
        }
        double d = 0;
        if (std::from_chars(a, b, d).ec != std::errc()) return fail("number out of range");
        out = Json(d);
        return true;
    }

    std::string_view s_;
    size_t i_ = 0;
    std::string error_;
};

} // namespace

const Json& Json::operator[](std::string_view key) const
{
    static const Json none;
    for (const Member& m : members_)
        if (m.first == key) return m.second;
    return none;
}

bool Json::has(std::string_view key) const
{
    for (const Member& m : members_)
        if (m.first == key) return true;
    return false;
}

Json& Json::set(std::string key, Json value)
{
    for (Member& m : members_)
        if (m.first == key) { m.second = std::move(value); return *this; }
    members_.emplace_back(std::move(key), std::move(value));
    return *this;
}

Json& Json::push(Json value)
{
    items_.push_back(std::move(value));
    return *this;
}

void Json::write(std::string& out) const
{
    switch (type_) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += bool_ ? "true" : "false"; break;
    case Type::Int: out += std::to_string(int_); break;
    case Type::Double: {
        char buf[40];
        auto r = std::to_chars(buf, buf + sizeof buf, double_);
        if (std::isfinite(double_)) out.append(buf, r.ptr);
        else out += "null";
        break;
    }
    case Type::String: writeString(out, string_); break;
    case Type::Array: {
        out += '[';
        for (size_t i = 0; i < items_.size(); ++i) {
            if (i) out += ',';
            items_[i].write(out);
        }
        out += ']';
        break;
    }
    case Type::Object: {
        out += '{';
        for (size_t i = 0; i < members_.size(); ++i) {
            if (i) out += ',';
            writeString(out, members_[i].first);
            out += ':';
            members_[i].second.write(out);
        }
        out += '}';
        break;
    }
    }
}

std::string Json::dump() const
{
    std::string out;
    write(out);
    return out;
}

std::optional<Json> Json::parse(std::string_view text, std::string* error)
{
    Parser p(text);
    auto v = p.document();
    if (!v && error) *error = p.error();
    return v;
}

} // namespace cunductor
