#include "json_match.h"

#include <algorithm>
#include <cmath>

namespace cunductor::presets {
namespace {

constexpr size_t kMaxListed = 20;

std::string brief(const Json& v)
{
    if (v.isString() && v.str().size() > 40) return "a text of " + std::to_string(v.str().size()) + " bytes";
    if (v.isArray()) return "a list of " + std::to_string(v.items().size());
    if (v.isObject()) return "a group of " + std::to_string(v.members().size());
    return v.dump();
}

void differ(const std::string& name, const std::string& meant, const std::string& found, JsonMatch& out)
{
    ++out.different;
    if (out.differences.size() < kMaxListed) out.differences.push_back(name + ": " + meant + " expected, " + found + " found");
}

bool near(double a, double b)       // a plug-in keeps single precision
{
    return std::abs(a - b) <= 1e-5 * std::max({ 1.0, std::abs(a), std::abs(b) });
}

} // namespace

void matchJson(const Json& meant, const Json& found, const std::string& name, JsonMatch& out, const Harmless& harmless)
{
    if (meant.isObject() && found.isObject()) {
        for (const auto& [key, value] : meant.members()) {
            std::string part = name.empty() ? key : name + "." + key;
            if (found.has(key)) {
                matchJson(value, found[key], part, out, harmless);
            } else {
                ++out.compared;
                differ(part, brief(value), "nothing", out);
            }
        }
        return;
    }
    if (meant.isArray() && found.isArray() && meant.items().size() == found.items().size()) {
        for (size_t i = 0; i < meant.items().size(); ++i)
            matchJson(meant.items()[i], found.items()[i], name + "[" + std::to_string(i + 1) + "]", out, harmless);
        return;
    }
    ++out.compared;
    bool same = meant.isNumber() && found.isNumber() ? near(meant.numberOr(0), found.numberOr(0))
              : meant.type() == found.type() && !meant.isArray() && meant.str() == found.str() && meant.boolOr(false) == found.boolOr(false);
    if (!same && !(harmless && harmless(name, meant, found))) differ(name, brief(meant), brief(found), out);
}

bool sameJson(const Json& a, const Json& b)
{
    if (a.isNumber() && b.isNumber()) return a.numberOr(0) == b.numberOr(0);
    if (a.type() != b.type()) return false;
    if (a.isArray()) return std::equal(a.items().begin(), a.items().end(), b.items().begin(), b.items().end(), sameJson);
    if (a.isObject())
        return a.members().size() == b.members().size()
            && std::all_of(a.members().begin(), a.members().end(), [&](const Json::Member& m) { return b.has(m.first) && sameJson(m.second, b[m.first]); });
    return a.str() == b.str() && a.boolOr(false) == b.boolOr(false);
}

} // namespace cunductor::presets
