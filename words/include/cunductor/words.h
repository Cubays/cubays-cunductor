// A text he reads on the screen, in the language of his Cubase, and the same in English for the client.
//   Text    one text of ours in every language, in one of the *_texts.h beside this
//   say()   makes Words of it, with names and numbers in their places
//   Words   what is carried around: en() goes to the client, shown() to the screen
// A std::string that becomes Words is the same in both: a name, a value of a plug-in, what a client wrote.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace cunductor {

enum class Language {
    English,                    // also for every language without texts of ours
    SimplifiedChinese,
    TraditionalChinese,
    Japanese,
    Marked,                     // for the tests: English, and what comes from a Text stands between kBegin and kEnd
};
inline constexpr size_t kLanguages = 4;
inline constexpr char kBegin = '\x02', kEnd = '\x03';

namespace words {

inline Language g_language = Language::English;

constexpr uint32_t placesIn(std::string_view s)         // a bit for each "{n}"
{
    uint32_t bits = 0;
    for (size_t i = 0; i + 2 < s.size(); ++i)
        if (s[i] == '{' && s[i + 1] >= '0' && s[i + 1] <= '9' && s[i + 2] == '}') bits |= 1u << (s[i + 1] - '0');
    return bits;
}
// There in every language, with the same places.
constexpr bool complete(std::initializer_list<std::string_view> all)
{
    for (const std::string_view s : all)
        if (s.empty() || placesIn(s) != placesIn(*all.begin())) return false;
    return true;
}

}  // namespace words

inline void speak(Language l) { words::g_language = l; }       // one for the whole mod, UI thread
inline Language spoken() { return words::g_language; }
inline bool speaksEnglish() { return spoken() == Language::English || spoken() == Language::Marked; }

struct Text {
    const char* in[kLanguages];
    // English is the source. A text that misses a language does not compile.
    consteval Text(const char* en, const char* zhCn, const char* zhTw, const char* ja) : in{ en, zhCn, zhTw, ja }
    {
        if (!words::complete({ en, zhCn, zhTw, ja })) throw "a language or a place is missing";
    }
};

class Words {
public:
    Words() = default;
    Words(std::string same) : en_(same), shown_(std::move(same)) {}
    Words(const char* same) : Words(std::string(same)) {}
    Words(std::string en, std::string shown) : en_(std::move(en)), shown_(std::move(shown)) {}

    const std::string& en() const { return en_; }
    const std::string& shown() const { return shown_; }
    operator const std::string&() const { return en_; }
    bool empty() const { return en_.empty(); }
    size_t size() const { return en_.size() > shown_.size() ? en_.size() : shown_.size(); }
    void clear() { en_.clear(), shown_.clear(); }

    Words& operator+=(const Words& w) { return en_ += w.en_, shown_ += w.shown_, *this; }
    friend Words operator+(Words a, const Words& b) { return a += b; }
    friend bool operator==(const Words& a, const Words& b) { return a.en_ == b.en_; }

private:
    std::string en_, shown_;
};

namespace words {

inline Words part(const Words& w) { return w; }
template <class N> requires std::is_integral_v<N> Words part(N n) { return std::to_string(n); }

inline std::string fill(std::string_view t, const std::vector<Words>& in, bool english, bool marked)
{
    std::string s, own;
    const auto put = [&] {
        if (!own.empty()) s += marked ? kBegin + own + kEnd : own;
        own.clear();
    };
    for (size_t i = 0; i < t.size(); ++i) {
        const size_t n = t[i] == '{' && i + 2 < t.size() && t[i + 2] == '}' ? (size_t)(t[i + 1] - '0') : in.size();
        if (n >= in.size()) {
            own += t[i];
            continue;
        }
        put();
        s += english ? in[n].en() : in[n].shown();
        i += 2;
    }
    put();
    return s;
}

}  // namespace words

template <class... A> Words say(const Text& t, const A&... with)
{
    const std::vector<Words> in{ words::part(with)... };
    const Language l = spoken();
    return { words::fill(t.in[0], in, true, false), words::fill(t.in[l == Language::Marked ? 0 : (size_t)l], in, false, l == Language::Marked) };
}

// Where he sees less of it than the client is told.
inline Words shorter(const std::string& client, const Words& screen) { return { client, screen.shown() }; }

// The next sentence.
inline void follow(Words& all, const Words& next)
{
    if (next.empty()) return;
    if (!all.empty()) all += Words(" ", speaksEnglish() ? " " : "");
    all += next;
}

// A sentence of a text without a capital and a full stop.
inline Words sentence(Words w)
{
    const auto end = [](std::string s, const char* stop, bool capital) {
        if (capital && !s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] -= 'a' - 'A';
        size_t last = s.size();
        while (last && s[last - 1] == kEnd) --last;
        const std::string_view all = std::string_view(s).substr(0, last);
        return s.empty() || all.ends_with('.') || all.ends_with("。") ? s : s + stop;
    };
    return { end(w.en(), ".", true), end(w.shown(), speaksEnglish() ? "." : "。", speaksEnglish()) };
}

}  // namespace cunductor
