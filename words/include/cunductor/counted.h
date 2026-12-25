// Numbers and lists in words.
#pragma once
#include <algorithm>

#include "cunductor/words.h"

namespace cunductor {

namespace texts {
inline constexpr Text kCount{ "{0} {1}", "{0} 个{1}", "{0} 個{1}", "{1} {0} 個" };
inline constexpr Text kComma{ "{0}, {1}", "{0}、{1}", "{0}、{1}", "{0}、{1}" };
inline constexpr Text kAnd{ "{0} and {1}", "{0}、{1}", "{0}、{1}", "{0}、{1}" };
inline constexpr Text kAndMore{ "{0} and {1} more", "{0} 等 {1} 个", "{0} 等 {1} 個", "{0} ほか {1} 個" };
inline constexpr Text kPair{ "{0}, {1}", "{0}，{1}", "{0}，{1}", "{0}、{1}" };       // two things about one
inline constexpr Text kBecomes{ "{0} to {1}", "{0} → {1}", "{0} → {1}", "{0} → {1}" };     // an old and a new value
}  // namespace texts

// "note" and "notes"; a noun of ours has the plural with an s, other languages have none.
inline Words nounFor(int64_t n, const Words& noun)
{
    return n == 1 ? noun : Words(noun.en() + 's', speaksEnglish() ? noun.shown() + 's' : noun.shown());
}
inline Words plural(int64_t n, const Words& noun) { return say(texts::kCount, n, nounFor(n, noun)); }

// "a", "a and b", "a, b and 3 more": at most `named` of them.
inline Words listOf(const std::vector<Words>& all, size_t named)
{
    Words s;
    const size_t said = std::min(all.size(), named);
    for (size_t i = 0; i < said; ++i) s = i == 0 ? all[i] : say(i + 1 == all.size() ? texts::kAnd : texts::kComma, s, all[i]);
    return all.size() > said ? say(texts::kAndMore, s, all.size() - said) : s;
}

}  // namespace cunductor
