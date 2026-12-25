// A made-up Cubase with plug-ins installed and sounds on the disk.
#pragma once
#include <windows.h>

#include <filesystem>
#include <fstream>

#include "cunductor/chain.h"
#include "cunductor/made_presets.h"
#include "cunductor/routing.h"
#include "song_world.h"
#include "sounds.h"

namespace cunductor::requests {

struct ChainWorld : SongWorld {
    using C = host::FakeCubase;
    std::filesystem::path folder = std::filesystem::temp_directory_path() / ("cunductor-sounds-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++made()));

    ChainWorld()
    {
        const auto add = [&](const char* id, const char* name, bool instrument) { cubase.installed.push_back({ id, name, "Maker", instrument ? "Synth" : "Fx", instrument }); };
        add(presets::test::kVitalClass.c_str(), "Vital", true);
        add("ID Retro", "Retrologue", true);
        add("ID Echo", "Echo", false);
        add("ID EQ", "Plain EQ", false);
        kind("Vital").starts = vital("Init", 60);
        sound("Pack/Warm Bass.vital", presets::test::vitalDocument("Warm Bass", "1.5.5", 40).set("author", "Anna").set("preset_style", "Bass").dump());
        sound("Pack/Glass.vital", presets::test::vitalDocument("Glass", "1.5.5", 90).set("author", "Ben").set("preset_style", "Keys").dump());
        useSoundFolders({ { "Vital", folder.wstring() } });
        read();
    }
    ~ChainWorld()
    {
        useSoundFolders({});
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }
    static int& made() { static int n = 0; return n; }

    C::Installed& kind(const std::string& name) { return *std::find_if(cubase.installed.begin(), cubase.installed.end(), [&](const C::Installed& i) { return i.name == name; }); }
    static std::string vital(const std::string& name, double cutoff)
    {
        const presets::State s = presets::test::vitalNow(presets::test::vitalDocument(name, "1.5.5", cutoff));
        return { s.component.begin(), s.component.end() };
    }
    void sound(const std::string& below, const std::string& data)
    {
        std::filesystem::create_directories((folder / below).parent_path());
        std::ofstream(folder / below, std::ios::binary) << data;
    }
    void read()
    {
        sounds().refresh();
        CHECK(sounds().wait(60'000) && soundsRead());
    }
    std::string soundIdOf(const std::string& name)
    {
        const auto page = sounds().search({ .words = name });
        return page.entries.empty() ? "none" : soundId(page.entries[0].id);
    }
    std::string pluginIdOf(uint64_t track, int slot = host::kInstrumentSlot) { return host::pluginId(host::readSlot(cubase.track(track)->channel, slot)->device); }
    // An instrument that is there, with a patch of his.
    uint64_t instrument(const std::string& track, const std::string& name, const std::string& state, const std::string& preset = "")
    {
        const uint64_t t = cubase.addTrack(C::kInstrument, track);
        cubase.addInstrument(t, name, 0.5);
        C::Device& d = *cubase.device(t);
        d.identity = kind(name).identity;
        d.state = state;
        d.preset = preset;
        return t;
    }
    // It begins, and runs until the panel says that.
    bool until(const std::string& message)
    {
        CHECK(w.press("Apply"));
        for (int i = 0; i < 200 && w.due >= 0; ++i) {
            if (w.message() == message) return true;
            tick();
        }
        printf("  the panel says \"%s\"\n", w.message().c_str());
        return false;
    }
    void tick()
    {
        w.now += std::exchange(w.due, -1);
        cubase.turn();
        w.desk->tick();
    }
    void settle()                       // Cubase has noted the last change
    {
        for (int i = 0; i < 8; ++i) cubase.turn();
    }
};

inline std::string kindStep(const std::string& kind, const std::string& rest) { return "{'kind':'" + kind + "'," + rest + "}"; }

} // namespace cunductor::requests
