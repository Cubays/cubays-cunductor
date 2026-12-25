// {"kind":"arranger.create","name":"Verse","bar":9,"bars":8}: a section on the Arranger track. {"kind":"arranger.change","section":2,...}
// and {"kind":"arranger.delete","section":2}: its number in cunductor_song.
#include <cmath>

#include "../curve_values.h"
#include "cunductor/arranger.h"
#include "cunductor/clean_text.h"
#include "cunductor/tempo.h"
#include "names.h"
#include "place_step.h"

namespace cunductor::requests {
namespace {

using host::Section;

bool samePlace(const Section& a, const Section& b) { return std::fabs(a.start - b.start) < curves::kTick && std::fabs(a.end - b.end) < curves::kTick; }

struct SectionKind {
    using Item = Section;

    static std::vector<Item> all() { return host::readSections(); }
    // Cubase gives them no number of their own: the one there, or the only one with the name.
    static bool isSame(const Item& a, const Item& b) { return samePlace(a, b) || (!b.name.empty() && a.name == b.name); }
    static bool asLeft(const Item& a, const Item& b) { return a.name == b.name && samePlace(a, b); }
    static host::Outcome add(Item& s) { return host::addSection(s); }
    static host::Outcome change(const Item& now, const Item& to) { return host::changeSection(indexOf(now), to); }
    static host::Outcome remove(const Item& now) { return host::deleteSection(indexOf(now)); }
    static Words what(const Item& s) { return say("the arranger section \"{0}\"", panel::cleanText(s.name, kMaxName)); }
    static Words value(const Item& s)
    {
        host::Bars bars;
        return value(s, bars);
    }
    static Words value(const Item& s, host::Bars& bars)
    {
        const Words place = barsOf(s.start, s.end, bars);
        return s.name.empty() ? place : say(texts::kPair, panel::cleanText(s.name, kMaxName), place);
    }

private:
    static int indexOf(const Item& s)
    {
        const std::vector<Item> now = host::readSections();
        return (int)(std::find_if(now.begin(), now.end(), [&](const Item& x) { return asLeft(x, s); }) - now.begin());
    }
};

// One that was in a chain comes back without its places there: only Cubase's Undo has them.
class SectionStep final : public PlaceStep<SectionKind> {
public:
    SectionStep(std::optional<Section> before, std::optional<Section> after, std::string chains, edit::Description shown, std::shared_ptr<SongEdit> edit)
        : PlaceStep(std::move(before), std::move(after), std::move(shown), std::move(edit)), chains_(std::move(chains)) {}

    std::optional<edit::Reading> readPutBack() override
    {
        std::optional<edit::Reading> r = PlaceStep::readPutBack();
        if (r && r->result == edit::Result::Applied && !chains_.empty())
            r->detail = say("it is not in the arranger chain {0} any more", chains_);
        return r;
    }

private:
    const std::string chains_;
};

std::string unavailable() { return "Arranger sections cannot be written here: " + (host::globalMissing().empty() ? std::string("they cannot be read") : host::globalMissing()) + '.'; }

edit::Description shownAs(edit::Action action, const Section& s, host::Bars& bars)
{
    edit::Description d;
    d.action = action;
    d.noun = say("arranger section");
    const std::string name = panel::cleanText(s.name, kMaxName);
    const Words called = name.empty() ? SectionKind::value(s, bars) : Words('"' + name + '"');
    d.target = { say("Arranger track"), called };
    d.title = say("Arranger section {0}", called);
    return d;
}

std::string find(const Json& args, TaskDraft& draft, Section& out, int& index, const char*& reason)
{
    reason = "bad_step";
    const int64_t number = args["section"].intOr(0);
    if (number < 1) return "It needs \"section\", its number in cunductor_song.";
    const std::vector<Section> all = host::readSections();
    reason = "no_such_section";
    if (number > (int64_t)all.size()) return "There is no arranger section " + std::to_string(number) + '.';
    reason = "twice";
    if (!draft.claim("arranger section " + std::to_string(number))) return "An earlier step of this task changes this section already: put it all into one step.";
    index = (int)number - 1;
    out = all[(size_t)index];
    return {};
}

MadeStep made(std::optional<Section> before, std::optional<Section> after, std::string chains, edit::Description d, TaskDraft& draft)
{
    return { std::make_unique<SectionStep>(std::move(before), std::move(after), std::move(chains), std::move(d), draft.edit()) };
}

} // namespace

MadeStep arrangerCreate(const Json& args, TaskDraft& draft)
{
    if (!host::globalMissing().empty() || !draft.song()) return noStep("unavailable", unavailable());
    if (args["bar"].isNull() || args["bars"].isNull()) return noStep("bad_step", "It needs \"bar\" and \"bars\".");
    Section s;
    s.name = cleanName(args["name"]);
    if (s.name.empty()) return noStep("bad_name", "\"name\" is one line of 1 to 100 characters.");
    if (const std::string why = readStretch(args, draft, s.start, s.end); !why.empty()) return noStep("out_of_range", why + '.');
    edit::Description d = shownAs(edit::Action::Create, s, draft.bars);
    d.wanted.text = barsOf(s.start, s.end, draft.bars);
    return made(std::nullopt, std::move(s), {}, std::move(d), draft);
}

MadeStep arrangerChange(const Json& args, TaskDraft& draft)
{
    if (!host::globalMissing().empty() || !draft.song()) return noStep("unavailable", unavailable());
    Section was;
    int index = 0;
    const char* reason = "";
    if (const std::string why = find(args, draft, was, index, reason); !why.empty()) return noStep(reason, why);
    Section to = was;
    if (!args["name"].isNull()) {
        to.name = cleanName(args["name"]);
        if (to.name.empty()) return noStep("bad_name", "\"name\" is one line of 1 to 100 characters.");
    }
    if (const std::string why = readStretch(args, draft, to.start, to.end); !why.empty()) return noStep("out_of_range", why + '.');
    if (SectionKind::asLeft(to, was)) return noStep("no_change", "The section is like that already.");
    edit::Description d = shownAs(edit::Action::Change, was, draft.bars);
    d.old.text = SectionKind::value(was, draft.bars);
    d.wanted.text = SectionKind::value(to, draft.bars);
    return made(std::move(was), std::move(to), {}, std::move(d), draft);
}

MadeStep arrangerDelete(const Json& args, TaskDraft& draft)
{
    if (!host::globalMissing().empty() || !draft.song()) return noStep("unavailable", unavailable());
    Section was;
    int index = 0;
    const char* reason = "";
    if (const std::string why = find(args, draft, was, index, reason); !why.empty()) return noStep(reason, why);
    std::string chains;
    for (const host::Chain& c : host::readChains())
        if (std::find(c.plays.begin(), c.plays.end(), index) != c.plays.end()) chains += (chains.empty() ? "\"" : ", \"") + panel::cleanText(c.name, 60) + '"';
    edit::Description d = shownAs(edit::Action::Delete, was, draft.bars);
    d.replaces = true;
    d.old.text = SectionKind::value(was, draft.bars);
    if (!chains.empty()) d.note = say("In the arranger chain {0}", chains);
    return made(std::move(was), std::nullopt, std::move(chains), std::move(d), draft);
}

} // namespace cunductor::requests
