#include "command_trace.h"

#include <utility>

#include "changes_lines.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostLines = 40;

std::set<uint64_t> rowsNow(host::History which)
{
    std::set<uint64_t> all;
    for (const host::ChangeRow& r : host::changeRows(which).value_or(std::vector<host::ChangeRow>())) all.insert(r.row);
    return all;
}

CommandTrace::Rows sorted(host::History which, const host::HistoryPointRef& point, const std::set<uint64_t>& before)
{
    CommandTrace::Rows out;
    if (!point) return out;
    for (host::ChangeRow& r : host::changeRows(which, point).value_or(std::vector<host::ChangeRow>()))
        (!r.done ? out.undone : before.contains(r.row) ? out.redone : out.made).push_back(std::move(r));
    return out;
}

Json titlesOf(const std::vector<host::ChangeRow>& edit, const std::vector<host::ChangeRow>& mixer)
{
    Json all = Json::array();
    for (const auto* rows : { &edit, &mixer })
        for (const host::ChangeRow& r : *rows) all.push(r.title);
    return all;
}

} // namespace

CommandTrace::CommandTrace() : point_(host::historyPoint()), editBefore_(rowsNow(host::History::Edit)), mixerBefore_(rowsNow(host::History::Mixer)) {}

void CommandTrace::read()
{
    edit_ = sorted(host::History::Edit, point_, editBefore_);
    mixer_ = sorted(host::History::Mixer, point_, mixerBefore_);
}

std::vector<uint64_t> CommandTrace::mixerRows() const
{
    std::vector<uint64_t> all;
    for (const host::ChangeRow& r : mixer_.made) all.push_back(r.row);
    return all;
}

std::string CommandTrace::titles() const
{
    std::string all;
    for (const auto* rows : { &edit_.made, &mixer_.made })
        for (const host::ChangeRow& r : *rows) all = r.title + (all.empty() ? "" : ", ") + all;
    return all;
}

std::vector<uint64_t> CommandTrace::tracks() const
{
    std::set<uint64_t> all;
    for (const host::ChangeRow& r : edit_.made)
        for (const host::EditItem& i : host::editItems(r.row).value_or(std::vector<host::EditItem>())) all.insert(i.track);
    for (const host::ChangeRow& r : mixer_.made)
        for (const host::MixChange& m : host::mixChanges(r.row).value_or(std::vector<host::MixChange>())) all.insert(m.track);
    all.erase(0);
    return { all.begin(), all.end() };
}

Json CommandTrace::told() const
{
    Changes c;
    for (auto r = mixer_.made.rbegin(); r != mixer_.made.rend(); ++r) {
        HistoryRows::Row row{ *r };
        for (host::MixChange& m : host::mixChanges(r->row).value_or(std::vector<host::MixChange>())) row.moves.push_back({ std::move(m) });
        c.mixer.push_back(std::move(row));
    }
    for (auto r = edit_.made.rbegin(); r != edit_.made.rend(); ++r) c.edit.push_back({ *r, false, {}, host::editItems(r->row).value_or(std::vector<host::EditItem>()) });
    const std::vector<Json> lines = changeLines(c, host::secondNow());

    Json out = Json::object(), changed = Json::array();
    for (size_t i = 0; i < lines.size() && i < kMostLines; ++i) changed.push(lines[i]);
    if (!none()) out.set("changed", std::move(changed));
    if (lines.size() > kMostLines) out.set("more", (int64_t)(lines.size() - kMostLines));
    if (Json undid = titlesOf(edit_.undone, mixer_.undone); !undid.items().empty()) out.set("undid", std::move(undid));
    if (Json redid = titlesOf(edit_.redone, mixer_.redone); !redid.items().empty()) out.set("redid", std::move(redid));
    if (!point_) out.set("entry", "not known: Cubase's histories could not be read");
    else if (none()) out.set("entry", "none: it left nothing in Cubase's Edit History or MixConsole History, so it cannot be put back. Most such commands change only what is shown or selected, but a mute, for example, leaves no entry either");
    return out;
}

} // namespace cunductor::requests
