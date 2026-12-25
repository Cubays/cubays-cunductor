// cunductor-requests-test --marks: the tests run with Language::Marked, where every text of ours stands between two marks. What
// the panel is given and is English without them has gone past say(), so he would read it in English in any language.
#pragma once
#include <set>
#include <string>

#include "cunductor/panel.h"

namespace cunductor::requests {

inline std::set<std::string> g_unmarked;
inline size_t g_looked = 0;

void lookForMarks(const PanelView& v);          // adds to g_unmarked

} // namespace cunductor::requests
