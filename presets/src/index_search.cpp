#include "index_search.h"

#include <algorithm>
#include <map>
#include <numeric>

#include "index_entry.h"
#include "text.h"

namespace cunductor::presets {
namespace {

constexpr size_t kMaxPage = 200, kMaxWords = 16, kMaxQueryText = 400, kMaxCounts = 12;

std::vector<std::string> words(const std::string& text)
{
    std::vector<std::string> out;
    std::string low = lower(shown(text, kMaxQueryText));
    for (size_t at = 0; out.size() < kMaxWords;) {
        size_t from = low.find_first_not_of(' ', at);
        if (from == std::string::npos) break;
        at = std::min(low.find(' ', from), low.size());
        out.push_back(low.substr(from, at - from));
    }
    return out;
}

Counts mostFirst(const std::map<std::string, size_t>& counts)
{
    Counts out(counts.begin(), counts.end());
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (out.size() > kMaxCounts) out.resize(kMaxCounts);
    return out;
}

} // namespace

Catalog::Catalog(std::vector<Entry> entries, uint64_t revision) : revision_(revision)
{
    std::vector<std::string> keys;
    keys.reserve(entries.size());
    for (const Entry& e : entries) keys.push_back(lower(e.name));
    std::vector<size_t> order(entries.size());
    std::iota(order.begin(), order.end(), (size_t)0);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return keys[a] != keys[b] ? keys[a] < keys[b] : entries[a].path < entries[b].path; });

    entries_.reserve(order.size());
    fields_.reserve(order.size());
    for (size_t i : order) {
        if (!entries_.empty() && entries_.back().path == entries[i].path) continue;     // one preset folder lies inside another
        Entry& e = entries_.emplace_back(std::move(entries[i]));
        Fields& f = fields_.emplace_back(Fields{ std::move(keys[i]), lower(e.author), lower(e.style), lower(e.plugin), lower(e.folder), {} });
        for (const std::string* part : { &f.name, &f.author, &f.style, &f.plugin, &f.folder }) (f.all += *part) += '\n';
        f.all += lower(e.tags);
        byId_.emplace(e.id, entries_.size() - 1);
    }
}

Page Catalog::search(const Query& query) const
{
    const std::vector<std::string> all = words(query.words);
    const std::string plugin = lower(shown(query.plugin)), style = lower(shown(query.style));
    const std::string author = lower(shown(query.author)), folder = lower(shown(query.folder));
    auto holds = [](const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; };

    std::vector<size_t> named, others;      // both stay in the order of the names
    for (size_t i = 0; i < fields_.size(); ++i) {
        const Fields& f = fields_[i];
        if ((!plugin.empty() && f.plugin != plugin) || (!style.empty() && f.style != style)) continue;
        if (!holds(f.author, author) || !holds(f.folder, folder)) continue;
        if (!std::all_of(all.begin(), all.end(), [&](const std::string& w) { return holds(f.all, w); })) continue;
        bool inName = std::all_of(all.begin(), all.end(), [&](const std::string& w) { return holds(f.name, w); });
        (inName ? named : others).push_back(i);
    }
    named.insert(named.end(), others.begin(), others.end());

    Page page;
    page.total = named.size();
    page.revision = revision_;
    page.moved = query.revision != 0 && query.revision != revision_;
    const size_t max = std::clamp<size_t>(query.max, 1, kMaxPage);
    const size_t from = std::min(query.first, named.size()), to = from + std::min(max, named.size() - from);
    for (size_t i = from; i < to; ++i) page.entries.push_back(entries_[named[i]]);
    page.next = to < named.size() ? to : 0;

    std::map<std::string, size_t> plugins, styles, authors;
    for (size_t i : named) {
        const Entry& e = entries_[i];
        for (auto [counts, value] : { std::pair{ &plugins, &e.plugin }, std::pair{ &styles, &e.style }, std::pair{ &authors, &e.author } })
            if (!value->empty()) ++(*counts)[*value];
    }
    page.plugins = mostFirst(plugins);
    page.styles = mostFirst(styles);
    page.authors = mostFirst(authors);
    return page;
}

const Entry* Catalog::find(uint64_t id) const
{
    auto it = byId_.find(id);
    return it == byId_.end() ? nullptr : &entries_[it->second];
}

const Entry* Catalog::findPath(const std::wstring& path) const
{
    const Entry* e = find(idOf(path));
    return e && e->path == path ? e : nullptr;
}

} // namespace cunductor::presets
