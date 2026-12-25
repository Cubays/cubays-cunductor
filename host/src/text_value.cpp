#include "text_value.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace cunductor::host {
namespace {

constexpr int kMostSteps = 128;
constexpr int kSamples = 64;
constexpr size_t kChoices = 11;

struct Number {
    double value = 0;
    double digit = 1;       // worth of the last digit shown
    std::string unit;       // lower case, without spaces and without the k of kHz
};

std::string plain(const std::string& s)
{
    std::string out;
    for (char c : s)
        if (!isspace((unsigned char)c)) out += (char)tolower((unsigned char)c);
    return out;
}

std::optional<Number> number(const std::string& text)
{
    std::string s = plain(text);
    for (const char* minus : { "\xE2\x88\x92", "\xE2\x80\x93" })            // the typographic ones
        if (size_t at = s.find(minus); at != std::string::npos) s.replace(at, 3, "-");
    size_t at = 0;
    Number n;
    double sign = 1;
    if (at < s.size() && (s[at] == '-' || s[at] == '+')) sign = s[at++] == '-' ? -1 : 1;
    const bool sideways = s.compare(at, 2, "oo") == 0;                      // Cubase and some plug-ins write -oo
    if (sideways || s.compare(at, 3, "inf") == 0 || s.compare(at, 3, "\xE2\x88\x9E") == 0) {
        at += sideways ? 2 : 3;
        n.value = sign * HUGE_VAL;
    } else {
        size_t decimals = 0;
        bool dot = false;
        std::string digits;
        for (; at < s.size() && (isdigit((unsigned char)s[at]) || ((s[at] == '.' || s[at] == ',') && !dot)); ++at) {
            if (isdigit((unsigned char)s[at])) {
                digits += s[at];
                decimals += dot;
            } else {
                dot = true;
                digits += '.';
            }
        }
        if (digits.empty() || digits == ".") return std::nullopt;
        n.value = sign * strtod(digits.c_str(), nullptr);
        n.digit = std::pow(10.0, -(double)decimals);
    }
    n.unit = s.substr(at);
    if (n.unit.size() > 1 && n.unit[0] == 'k' && isalpha((unsigned char)n.unit[1])) {
        n.unit.erase(0, 1);
        n.value *= 1000;
        n.digit *= 1000;
    }
    return n;
}

using Pairs = std::vector<std::pair<double, std::string>>;

Pairs sample(const TextSource& s, int points)
{
    Pairs out;
    for (int i = 0; i <= points; ++i) out.push_back({ (double)i / points, s.shown((double)i / points) });
    return out;
}

// The wanted number lies between two neighbours of the scale: halve the way until the text fits best.
std::optional<double> search(const TextSource& s, const Pairs& scale, const Number& wanted)
{
    for (size_t i = 0; i + 1 < scale.size(); ++i) {
        const auto a = number(scale[i].second), b = number(scale[i + 1].second);
        if (!a || !b || a->unit != b->unit || (!wanted.unit.empty() && a->unit != wanted.unit)) continue;
        if (wanted.value < std::min(a->value, b->value) || wanted.value > std::max(a->value, b->value)) continue;
        const bool up = a->value <= b->value;
        double lo = scale[i].first, hi = scale[i + 1].first;
        for (int k = 0; k < 30; ++k) {
            const double mid = (lo + hi) / 2;
            const auto m = number(s.shown(mid));
            if (!m) return std::nullopt;
            if (m->value == wanted.value) return mid;
            ((m->value < wanted.value) == up ? lo : hi) = mid;
        }
        const auto l = number(s.shown(lo)), h = number(s.shown(hi));
        if (!l || !h) return std::nullopt;
        return std::fabs(l->value - wanted.value) <= std::fabs(h->value - wanted.value) ? lo : hi;
    }
    return std::nullopt;
}

Pairs choices(const Pairs& scale, const std::optional<Number>& wanted)
{
    if (scale.size() <= 2 * kChoices) return scale;
    Pairs out;
    if (!wanted) {
        for (size_t i = 0; i < kChoices; ++i) out.push_back(scale[i * (scale.size() - 1) / (kChoices - 1)]);
        return out;
    }
    // The ones around the number that was asked for.
    size_t best = 0;
    double distance = HUGE_VAL;
    for (size_t i = 0; i < scale.size(); ++i)
        if (const auto n = number(scale[i].second); n && std::fabs(n->value - wanted->value) < distance) {
            distance = std::fabs(n->value - wanted->value);
            best = i;
        }
    const size_t from = std::min(best > kChoices / 2 ? best - kChoices / 2 : 0, scale.size() - kChoices);
    out.assign(scale.begin() + (std::ptrdiff_t)from, scale.begin() + (std::ptrdiff_t)(from + kChoices));
    return out;
}

} // namespace

bool sameText(const std::string& shown, const std::string& wanted)
{
    if (plain(shown).empty()) return false;
    if (plain(shown) == plain(wanted)) return true;
    const auto a = number(shown), b = number(wanted);
    if (!a || !b || (!b->unit.empty() && a->unit != b->unit)) return false;
    return a->value == b->value || std::fabs(a->value - b->value) <= a->digit * 1.0001;
}

static TextValue findWhole(const TextSource& s, const std::string& wanted)
{
    TextValue out;
    if (s.steps > 0 && s.steps <= kMostSteps) {
        const Pairs all = sample(s, s.steps);
        for (const auto& [v, text] : all)
            if (plain(text) == plain(wanted)) return { v, {} };
        for (const auto& [v, text] : all)
            if (sameText(text, wanted)) return { v, {} };
        out.choices = choices(all, number(wanted));
        return out;
    }
    if (const auto v = s.convert(wanted); v && *v >= 0 && *v <= 1 && sameText(s.shown(*v), wanted)) return { v, {} };
    const Pairs scale = sample(s, kSamples);
    for (const auto& [v, text] : scale)
        if (plain(text) == plain(wanted)) return { v, {} };
    const auto n = number(wanted);
    if (n)
        if (const auto v = search(s, scale, *n); v && sameText(s.shown(*v), wanted)) return { v, {} };
    out.choices = choices(scale, n);
    return out;
}

// Serum shows two readings of one value, "50% [-9.0 dB]": either may be asked for.
static std::string reading(const std::string& text, bool inBrackets)
{
    const size_t open = text.find(" ["), close = text.rfind(']');
    if (open == std::string::npos || close != text.size() - 1) return inBrackets ? std::string() : text;
    return inBrackets ? text.substr(open + 2, close - open - 2) : text.substr(0, open);
}

TextValue findValue(const TextSource& s, const std::string& wanted)
{
    TextValue whole = findWhole(s, wanted);
    if (whole.value || reading(s.shown(0.5), true).empty()) return whole;
    const bool both = !reading(wanted, true).empty();
    for (const bool inBrackets : { true, false }) {
        TextSource part = s;
        part.shown = [&](double v) { return reading(s.shown(v), inBrackets); };
        const TextValue v = findWhole(part, both ? reading(wanted, inBrackets) : wanted);
        if (v.value && (!both || sameText(reading(s.shown(*v.value), !inBrackets), reading(wanted, !inBrackets)))) return v;
    }
    return whole;
}

} // namespace cunductor::host
