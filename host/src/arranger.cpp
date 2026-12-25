#include "cunductor/arranger.h"

#include <functional>

#include "global_api.h"
#include "internal.h"

namespace cunductor::host {
namespace {

CuGlbSection sectionOf(const Section& s)
{
    CuGlbSection c{ sizeof c };
    c.startPpq = s.start;
    c.endPpq = s.end;
    putName(s.name, c.nameUtf8);
    return c;
}

} // namespace

std::vector<Section> readSections()
{
    std::vector<Section> out;
    if (G)
        for (const CuGlbSection& s : allOf(G->sectionList, CuGlbSection{ sizeof(CuGlbSection) })) out.push_back({ s.nameUtf8, s.startPpq, s.endPpq });
    return out;
}

std::vector<Chain> readChains()
{
    std::vector<Chain> out;
    if (!G) return out;
    for (const CuGlbChain& c : allOf(G->chainList, CuGlbChain{ sizeof(CuGlbChain) })) {
        Chain chain{ c.nameUtf8, c.active != 0, {} };
        for (const CuGlbChainStep& s : allOf(std::bind_front(G->chainSteps, (int32_t)out.size()), CuGlbChainStep{})) chain.plays.push_back(s.section);
        out.push_back(std::move(chain));
    }
    return out;
}

bool arrangerOn() { return G && G->arrangerMode() == 1; }

Outcome addSection(const Section& section)
{
    const CuGlbSection s = sectionOf(section);
    return globalOutcome(G ? G->sectionAdd(H, &s, nullptr) : 0);
}

Outcome changeSection(int index, const Section& to)
{
    const CuGlbSection s = sectionOf(to);
    const uint32_t name = to.name.empty() ? 0u : (uint32_t)CU_GLB_SECTION_NAME;
    return globalOutcome(G ? G->sectionChange(H, index, CU_GLB_SECTION_START | CU_GLB_SECTION_END | name, &s) : 0);
}

Outcome deleteSection(int index) { return globalOutcome(G ? G->sectionDelete(H, index) : 0); }

} // namespace cunductor::host
