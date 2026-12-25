#include <windows.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#include "bounded_json.h"
#include "check.h"
#include "cunductor/preset_index.h"
#include "index_entry.h"
#include "index_search.h"
#include "cunductor/made_presets.h"

namespace cunductor::presets::test {
namespace {

namespace fs = std::filesystem;

// A folder of its own under the temporary folder, removed at the end.
struct Room {
    fs::path path = fs::temp_directory_path() / (L"cunductor-presets-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    Room() { fs::create_directories(path); }
    ~Room() { std::error_code ignored; fs::remove_all(path, ignored); }
    void put(const fs::path& below, const Block& data) const
    {
        fs::create_directories((path / below).parent_path());
        std::ofstream(path / below, std::ios::binary).write((const char*)data.data(), (std::streamsize)data.size());
    }
};

Block vitalFile(const std::string& name, const std::string& author, const std::string& style)
{
    return bytes(vitalDocument(name).set("author", author).set("preset_style", style).dump());
}

bool finish(PresetIndex& index) { return index.wait(60'000); }

void folders()
{
    Room room;
    Places places{ (room.path / "Docs").wstring(), (room.path / "Roaming").wstring(), (room.path / "Data").wstring() };
    CHECK(knownFolders(places).empty() && knownFolders({}).empty());
    for (const char* below : { "Docs/Vital", "Docs/Xfer/Serum Presets/Presets", "Docs/VST3 Presets", "Data/VST3 Presets", "Elsewhere/My Vital", "Elsewhere/Serum/Presets" })
        fs::create_directories(room.path / below);
    auto found = knownFolders(places);
    CHECK(found.size() == 4 && found[0].of == "Vital" && !found[0].fromSettings && found[1].path.ends_with(L"\\Serum Presets\\Presets"));

    // The plug-ins' own settings come first; one that names a folder that is gone does not.
    auto settings = [&](const char* key, const fs::path& folder) { return bytes(Json::object().set(key, folder.string()).dump()); };
    room.put("Roaming/vital/Vital.config", settings("data_directory", room.path / "Elsewhere" / "My Vital"));
    room.put("Roaming/Xfer/Serum/SerumPrefs.json", settings("Serum Presets Path", room.path / "Elsewhere" / "Serum" / ""));
    found = knownFolders(places);
    CHECK(found.size() == 4 && found[0].fromSettings && found[0].path.ends_with(L"My Vital") && found[1].path.ends_with(L"Elsewhere\\Serum\\Presets"));
    room.put("Roaming/vital/Vital.config", settings("data_directory", room.path / "Gone"));
    room.put("Roaming/Xfer/Serum/SerumPrefs.json", bytes("{broken"));
    found = knownFolders(places);
    CHECK(found.size() == 4 && !found[0].fromSettings && !found[1].fromSettings);
}

void entries()
{
    Room room;
    room.put("V/Pack One/Presets/a.vital", vitalFile("Glass Harp", "Anna", "Keys"));
    room.put("V/Pack One/Presets/b.vital", vitalFile("", "Anna", ""));
    room.put("V/Pack One/broken.vital", bytes("{\"author\":\"x\""));
    room.put("V/Pack One/empty.vital", {});
    room.put("V/Pack One/settings first.vital", bytes("{\"settings\":{},\"author\":\"Late\",\"preset_name\":\"Turned Around\"}"));
    room.put("V/readme.txt", bytes("no preset"));
    room.put("S/BA Growl.fxp", fxp(serumChunk({ .name = "BA Growl", .author = "Bob" })));
    room.put("S/Pads/Night.fxp", fxp(serumChunk({ .name = "" }), "Night"));
    room.put("S/cut.fxp", fxp(Block(5, 'x')));
    room.put("S/other.fxp", fxp(serumChunk({}), "Other", "Nr8v"));
    room.put("S/two.SerumPreset", serum2File(R"({"presetName":"Rust","presetAuthor":"Cleo","tags":["Poly"]})"));
    room.put("P/Maker/Thing/Room.vstpreset", vstPreset("0123456789ABCDEF0123456789ABCDEF", { { "Comp", bytes("c") } }));

    PresetIndex index({ { "Vital", (room.path / "V").wstring() }, { "Serum", (room.path / "S").wstring() }, { "VST3 presets", (room.path / "P").wstring() },
                        { "Serum", (room.path / "S" / "Pads").wstring() }, { "Vital", (room.path / "V").wstring() }, { "Vital", (room.path / "none").wstring() } });
    CHECK(index.search({}).total == 0 && index.search({}).revision == 0);
    index.refresh();
    CHECK(finish(index));
    Progress p = index.progress();
    CHECK(!p.running && p.complete && p.otherPlugin == 1 && p.unreadable == 3 && p.kept == 0);
    Page all = index.search({ .max = 200 });
    CHECK(all.total == 10 && all.entries.size() == 10 && all.next == 0 && all.revision == 1);     // each file once
    auto one = [&](const char* words) {
        Page page = index.search({ .words = words });
        return page.total == 1 ? page.entries[0] : Entry{};
    };
    Entry glass = one("glass");
    CHECK(glass.name == "Glass Harp" && glass.author == "Anna" && glass.style == "Keys" && !glass.styleGuessed && glass.folder == "Pack One/Presets" && glass.plugin == "Vital");
    CHECK(glass.path == (room.path / "V" / "Pack One" / "Presets" / "a.vital").wstring() && index.find(glass.id) && index.find(glass.id)->path == glass.path);
    CHECK(!index.find(0) && !index.find(glass.id + 1));
    CHECK(one("broken").name == "broken" && !one("broken").headerRead && !one("empty").headerRead);
    CHECK(one("turned").author == "Late");
    CHECK(one("growl").style == "Bass" && one("growl").styleGuessed && one("growl").author == "Bob" && one("growl").plugin == "Serum");
    CHECK(one("night").style == "Pad" && one("program").name == "Program" && !one("program").headerRead);
    CHECK(one("rust").tags == "Poly" && one("rust").plugin == "Serum 2" && one("rust").format == Format::Serum2);
    CHECK(one("room").plugin == "Thing" && one("room").format == Format::VstPreset);

    // (Night lies in two of the folders.) An idle refresh opens nothing but what it could not read, and the pages stay valid.
    index.refresh();
    CHECK(finish(index));
    p = index.progress();
    CHECK(p.kept == 8 && p.read == 4 && index.search({ .revision = 1 }).revision == 1 && !index.search({ .revision = 1 }).moved);

    // New, changed and deleted files.
    room.put("V/Pack One/Presets/c.vital", vitalFile("New One", "Dora", "Pad"));
    room.put("V/Pack One/Presets/a.vital", vitalFile("Glass Harp Two", "Anna", "Keys"));
    fs::remove(room.path / "S/BA Growl.fxp");
    index.refresh();
    CHECK(finish(index));
    Page page = index.search({ .words = "glass", .revision = 1 });
    CHECK(page.total == 1 && page.moved && page.revision == 2 && page.entries[0].name == "Glass Harp Two" && page.entries[0].id == glass.id);
    CHECK(index.search({ .words = "growl" }).total == 0 && index.search({ .words = "dora" }).total == 1);
    fs::remove_all(room.path / "V");
    index.refresh();
    CHECK(finish(index) && index.search({ .plugin = "Vital" }).total == 0);
}

Entry entry(const std::string& name, const std::string& author, const std::string& style, const std::string& plugin, const std::string& folder)
{
    Entry e;
    e.name = name, e.author = author, e.style = style, e.plugin = plugin, e.folder = folder;
    e.path = L"C:\\" + std::wstring(folder.begin(), folder.end()) + L"\\" + std::wstring(name.begin(), name.end());
    e.id = idOf(e.path);
    return e;
}

void search()
{
    std::vector<Entry> list{ entry("Warm Lead", "Anna", "Lead", "Vital", "Kawaii/A"), entry("Zither", "Warm Studio", "Keys", "Vital", "B"),
                             entry("Cold Lead", "Bob", "Lead", "Serum", "Kawaii/B"), entry("warm Bass", "Bob", "Bass", "Serum 2", "C") };
    list.push_back(entry("\xC3\x89toile", "Anna", "Pad", "Vital", "D"));
    list.back().path = L"C:\\star";
    list.push_back(list[0]);       // the same file twice
    const Catalog catalog(list, 3);
    auto names = [&](const Query& q) {
        std::string out;
        for (const Entry& e : catalog.search(q).entries) out += e.name + "|";
        return out;
    };
    CHECK(catalog.search({}).total == 5);
    CHECK(names({ .words = "WARM" }) == "warm Bass|Warm Lead|Zither|");         // hits in the name first
    CHECK(names({ .words = "lead kawaii" }) == "Cold Lead|Warm Lead|");
    CHECK(names({ .words = "lead nothing" }).empty());
    CHECK(names({ .words = "\xC3\xA9toile" }) == "\xC3\x89toile|");
    CHECK(names({ .plugin = "serum" }) == "Cold Lead|");                        // not Serum 2
    CHECK(names({ .style = "LEAD", .author = "ann" }) == "Warm Lead|");
    CHECK(names({ .folder = "kawaii/" }) == "Cold Lead|Warm Lead|");
    CHECK(catalog.search({ .words = std::string(100'000, 'x') }).total == 0);

    std::string paged;
    size_t first = 0, pages = 0;
    do {
        Page page = catalog.search({ .first = first, .max = 2, .revision = 3 });
        for (const Entry& e : page.entries) paged += e.name + "|";
        CHECK(page.total == 5 && !page.moved);
        first = page.next;
    } while (first && ++pages < 10);
    CHECK(paged == names({}) && pages == 2);
    CHECK(catalog.search({ .first = 99 }).entries.empty() && catalog.search({ .first = 99 }).next == 0 && catalog.search({ .max = 0 }).entries.size() == 1);

    Page counts = catalog.search({});
    CHECK(counts.plugins.size() == 3 && counts.plugins[0].first == "Vital" && counts.plugins[0].second == 3);
    CHECK(counts.styles[0].second == 2 && counts.authors.size() == 3);
}

void styles()
{
    CHECK(guessStyle("BA Growl", "") == "Bass" && guessStyle("[LD] Rusty", "") == "Lead" && guessStyle("PL_Soft", "") == "Pluck" && guessStyle("Lead - Luco", "") == "Lead");
    CHECK(guessStyle("Subbass deep", "") == "Bass" && guessStyle("Rusty", "Pack/Pads") == "Pad");
    CHECK(guessStyle("At-Home", "").empty() && guessStyle("St. Elmo", "").empty() && guessStyle("Bassoon", "").empty() && guessStyle("", "").empty() && guessStyle("BA", "").empty());
}

void head()
{
    const std::string text = "{ \"author\" : \"A, \\\"settings\\\" {\", \"x\":{\"settings\":1,\"y\":[1,2]}, \"settings\":{\"a\":";
    auto json = parseUntil(text, "settings");
    CHECK(json && json->members().size() == 2 && (*json)["author"].str() == "A, \"settings\" {" && (*json)["x"]["y"].items().size() == 2);
    json = parseUntil("{\"settings\":{", "settings");
    CHECK(json && json->members().empty());
    CHECK(!parseUntil("{\"author\":\"settings\"", "settings") && !parseUntil("", "settings") && !parseUntil("[\"settings\"", "settings"));
}

void stopping()
{
    Room room;
    const Block file = vitalFile("Many", "Anna", "Keys");
    for (int i = 0; i < 400; ++i) room.put("V/" + std::to_string(i) + ".vital", file);
    // A junction back to the top: each folder once, no endless walk.
    std::error_code ignored;
    fs::create_directory_symlink(room.path / "V", room.path / "V" / "again", ignored);     // needs a right the user may not have
    const std::vector<Folder> folders{ { "Vital", (room.path / "V").wstring() } };
    PresetIndex index(folders);
    index.refresh();
    CHECK(finish(index) && index.progress().complete && index.search({}).total == 400);

    // Stopping a later run keeps what was known.
    for (int i = 0; i < 400; ++i) room.put("V/" + std::to_string(i) + ".vital", vitalFile("Changed " + std::to_string(i), "Anna", "Keys"));
    const auto began = std::chrono::steady_clock::now();
    index.refresh();
    index.refresh();                // one at a time
    index.stop();
    CHECK(finish(index) && std::chrono::steady_clock::now() - began < std::chrono::seconds(2));
    CHECK(!index.progress().complete && index.search({}).total == 400);
    index.refresh();
    CHECK(finish(index) && index.progress().complete && index.search({ .words = "changed" }).total == 400);

    // Destroyed in the middle of a run; searched from other threads during one.
    {
        PresetIndex brief(folders);
        brief.refresh();
    }
    PresetIndex busy(folders);
    std::jthread reader([&](std::stop_token stop) {
        while (!stop.stop_requested()) {
            Page page = busy.search({ .words = "changed" });
            if (!page.entries.empty()) busy.find(page.entries[0].id);
        }
    });
    for (int i = 0; i < 5; ++i) {
        busy.refresh();
        CHECK(finish(busy));
    }
    reader.request_stop();
}

} // namespace

void indexTests()
{
    folders();
    entries();
    search();
    styles();
    head();
    stopping();
}

} // namespace cunductor::presets::test
