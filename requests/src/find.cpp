// "find": what can be loaded: installed plug-ins, or the presets on this computer.
//   args {"what":"instruments","words":"..","first":1,"max":25}      or "effects"
//        {"what":"sounds","words":"..","plugin":"Vital","style":"..","author":"..","folder":"..","first":1,"max":25,"revision":7}
//        {"what":"destinations","track":"t-.."}                          see destinations.h
//        {"what":"commands","words":"..","first":1,"max":25}             Cubase's own, see commands.h
//        {"what":"strip"}, {"what":"modulators"}                          the modules of the channel strip, or the modulators, with what can be set in them
#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <sstream>

#include "cunductor/chain.h"
#include "commands.h"
#include "cunductor/modulation.h"
#include "cunductor/host.h"
#include "destinations.h"
#include "list.h"
#include "sounds.h"
#include "steps/modulator_kinds.h"
#include "steps/plug.h"
#include "steps/strip_modules.h"
#include "steps/strip_names.h"

namespace cunductor::requests {
namespace {

constexpr auto kPatience = std::chrono::seconds(7);     // for the first reading of the folders; the helper waits a little longer

struct Asked {
    int64_t first, max;
};
Asked pageOf(const Json& args) { return { std::clamp<int64_t>(args["first"].intOr(1), 1, 1000000), std::clamp<int64_t>(args["max"].intOr(25), 1, 100) }; }

std::string lower(std::string s)            // categories are plain ASCII
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// Every word is in the name, the maker or the category ("Fx|Reverb"). Those with a word in the category come first, and of them
// those that are little else: of "reverb" a reverb, then a guitar amp that has one too, then what takes one away.
std::vector<host::InstalledPlugin> withWords(const std::string& text, bool instruments)
{
    std::vector<host::InstalledPlugin> all = host::findInstalled("", instruments);
    std::set<std::string> kind;             // by their identity
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        std::set<std::string> named;
        for (const host::InstalledPlugin& p : host::findInstalled(word, instruments)) named.insert(p.identity);
        std::erase_if(all, [&](const host::InstalledPlugin& p) {
            const bool isKind = lower(p.category).find(lower(word)) != std::string::npos;
            if (isKind) kind.insert(p.identity);
            return !isKind && !named.contains(p.identity);
        });
    }
    const auto place = [&](const host::InstalledPlugin& p) { return kind.contains(p.identity) ? std::count(p.category.begin(), p.category.end(), '|') : PTRDIFF_MAX; };
    if (!kind.empty()) std::stable_sort(all.begin(), all.end(), [&](const auto& a, const auto& b) { return place(a) < place(b); });
    return all;
}

Json plugins(const Json& args, bool instruments)
{
    const auto [first, max] = pageOf(args);
    const std::vector<host::InstalledPlugin> all = withWords(args["words"].str(), instruments);
    Json list = Json::array();
    for (int64_t i = first - 1; i < (int64_t)all.size() && i < first - 1 + max; ++i) {
        const host::InstalledPlugin& p = all[(size_t)i];
        Json j = Json::object().set("id", installedId(p.identity)).set("name", p.name).set("maker", p.maker).set("category", p.category);
        if (p.off) j.set("switched_off", true);
        list.push(std::move(j));
    }
    Json out = Json::object().set("total", (int64_t)all.size());
    out.set("next", first - 1 + max < (int64_t)all.size() ? Json(first + max) : Json());
    return out.set("plugins", std::move(list));
}

Json stripModules()
{
    Json list = Json::array();
    for (const int slot : { host::kGateSlot, host::kCompressorSlot, host::kToolsSlot, host::kSaturatorSlot, host::kLimiterSlot })
        for (const host::InstalledPlugin& p : host::stripModules(slot)) {
            Json j = Json::object().set("place", placeAt(slot)->word).set("module", p.name);
            if (const StripModule* known = moduleCalled(p.name)) j.set("values", valuesOf(*known));
            list.push(std::move(j));
        }
    return Json::object().set("total", (int64_t)list.items().size()).set("modules", std::move(list));
}

Json modulators()
{
    Json list = Json::array();
    for (const host::InstalledPlugin& p : host::modulatorKinds()) {
        Json j = Json::object().set("modulator", p.name);
        if (const StripModule* known = modulatorCalled(p.name)) j.set("values", valuesOf(*known));
        if (const char* window = onlyInWindow(p.name)) j.set("in_window", window);
        list.push(std::move(j));
    }
    return Json::object().set("total", (int64_t)list.items().size()).set("modulators", std::move(list));
}

// A preset names its plug-in by the plain name only, and more than one can have it: as VST 2 and as VST 3.
bool isInstalled(const std::string& plugin, std::map<std::string, bool>& known)
{
    const auto [at, fresh] = known.try_emplace(plugin);
    if (fresh)
        for (bool instrument : { true, false }) {
            const PluginMeant m = pluginMeant(plugin, instrument);
            at->second |= m.plugin || std::string_view(m.reason) == "ambiguous";
        }
    return at->second;
}

Json counts(const presets::Counts& c)
{
    Json out = Json::object();
    for (const auto& [name, n] : c) out.set(name, (int64_t)n);
    return out;
}

Json soundList(const Json& args)
{
    const auto [first, max] = pageOf(args);
    presets::Query q;
    q.words = args["words"].str();
    q.plugin = args["plugin"].str();
    q.style = args["style"].str();
    q.author = args["author"].str();
    q.folder = args["folder"].str();
    q.first = (size_t)first - 1;
    q.max = (size_t)max;
    q.revision = (uint64_t)std::max<int64_t>(args["revision"].intOr(0), 0);
    const presets::Page page = sounds().search(q);

    std::map<std::string, bool> known;
    Json list = Json::array();
    for (const presets::Entry& e : page.entries) {
        const std::string* refused = whySoundRefused(e.id);
        const char* why = !e.headerRead ? "the file is damaged or locked" : e.format == presets::Format::Serum2 ? "presets of Serum 2 cannot be loaded yet"
                        : e.noState ? e.noState : refused ? refused->c_str()
                        : !e.plugin.empty() && !isInstalled(e.plugin, known) ? "no plug-in of that name is installed" : nullptr;
        Json j = Json::object().set("id", soundId(e.id)).set("name", e.name).set("plugin", e.plugin);
        if (!e.style.empty()) j.set("style", e.style);
        if (e.styleGuessed) j.set("style_guessed", true);
        if (!e.author.empty()) j.set("author", e.author);
        if (!e.tags.empty()) j.set("tags", e.tags);
        if (!e.folder.empty()) j.set("folder", e.folder);
        j.set("loadable", !why);
        if (why) j.set("why_not", why);
        list.push(std::move(j));
    }
    Json out = Json::object().set("total", (int64_t)page.total).set("next", page.next ? Json((int64_t)page.next + 1) : Json()).set("revision", (int64_t)page.revision);
    if (page.moved) out.set("moved", true);
    if (first == 1) out.set("plugins", counts(page.plugins)).set("styles", counts(page.styles)).set("authors", counts(page.authors));
    return out.set("sounds", std::move(list));
}

} // namespace

Work find(const Request& r)
{
    const std::string what = r.args["what"].str();
    if (what == "instruments" || what == "effects") {
        if (!host::chainMissing().empty()) return inOneTurn(Reply::good(Json::object().set("unavailable", host::chainMissing())));
        return inOneTurn(Reply::good(plugins(r.args, what == "instruments")));
    }
    if (what == "commands") return inOneTurn(Reply::good(host::commandsMissing().empty() ? commandList(r.args) : Json::object().set("what", what).set("unavailable", host::commandsMissing())));
    if (what == "strip") return inOneTurn(Reply::good(host::stripMissing().empty() ? stripModules() : Json::object().set("unavailable", host::stripMissing())));
    if (what == "modulators") return inOneTurn(Reply::good(host::modulatorsMissing().empty() ? modulators() : Json::object().set("unavailable", host::modulatorsMissing())));
    if (what == "destinations") return inOneTurn(destinationsOf(r.args));
    if (what != "sounds") return inOneTurn(Reply::refused(code::badRequest));
    return [args = r.args, began = std::optional<std::chrono::steady_clock::time_point>()]() mutable -> std::optional<Reply> {
        if (!began) {
            began = std::chrono::steady_clock::now();
            refreshSounds();
        }
        if (!soundsRead()) {
            if (std::chrono::steady_clock::now() - *began < kPatience) return std::nullopt;
            return Reply::good(Json::object().set("reading", true).set("files_so_far", (int64_t)sounds().progress().seen));
        }
        return Reply::good(soundList(args));
    };
}

} // namespace cunductor::requests
