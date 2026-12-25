// A track that is moved into a folder with a group channel is sent there by Cubase, and on the way back to Stereo Out. Put back,
// it plays where it did before.
#include <algorithm>

#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
using Kind = host::Destination::Kind;

// Vox plays into the group Bus; what lies in the folder Drums plays into the folder's group channel.
struct Routed : ChainWorld {
    uint64_t bus = cubase.addTrack(C::kGroup, "Bus"), other = cubase.addTrack(C::kGroup, "Other"), folder = cubase.addTrack(C::kFolder, "Drums"),
             plain = cubase.addTrack(C::kFolder, "Keys"), outer = cubase.addTrack(C::kFolder, "Outer"), own = cubase.addTrack(C::kGroup, "Drum Bus"), vox = cubase.addTrack(C::kAudio, "Vox");

    Routed()
    {
        cubase.channel(vox).output = group("Bus", bus);
        cubase.folderBus[folder] = group("Drum Bus", own);
    }
    host::Destination group(const char* name, uint64_t track) { return { Kind::Group, name, cubase.channelOf(track), 0 }; }
    std::string output() { return cubase.channel(vox).output.name; }
    void move(uint64_t track, uint64_t into)
    {
        run("[" + kindStep("track.move", "'track':'" + host::trackId(track) + "','folder':'" + host::trackId(into) + "'") + "]");
        w.finish();
        later();
    }
    Json back()
    {
        w.desk->goBack(kStudio, "r1");
        w.run();
        for (int i = 0; i < 50 && !(*w.desk->backResult("r1"))["over"].boolOr(false); ++i) w.run(), later();
        return *w.desk->backResult("r1");
    }
};

void comesBackWhereItPlayed()
{
    Routed s;                                           // by Cubase's Undo
    s.move(s.vox, s.folder);
    CHECK(s.output() == "Drum Bus");
    const Json j = s.back();
    CHECK(s.cubase.track("Vox")->folder == 0 && s.output() == "Bus" && j["state"].str() == "put_back" && !j.has("remarks"));

    Routed u;                                           // moved back, with something of his on top
    u.move(u.vox, u.folder);
    u.his();
    u.putBack();
    CHECK(u.cubase.track("Vox")->folder == 0 && u.output() == "Bus" && u.w.windowState() == TaskState::PutBack && !u.step(0).has("why"));

    Routed f;                                           // of a folder that is moved, what is in it
    f.move(f.vox, f.plain);
    f.move(f.plain, f.outer);                           // ... also in a folder of that one
    f.move(f.outer, f.folder);
    CHECK(f.output() == "Drum Bus");
    f.his();
    f.putBack();
    CHECK(f.output() == "Bus" && f.cubase.track("Outer")->folder == 0);
}

void whatHeSetStays()
{
    Routed s;                                           // he sends it elsewhere after the move, and it is moved back
    s.move(s.vox, s.folder);
    s.cubase.channel(s.vox).output = s.group("Other", s.other);
    s.his();
    s.putBack();
    CHECK(s.cubase.track("Vox")->folder == 0 && s.output() == "Other");

    Routed p;                                           // the move changed no output: nothing is noted to be set again
    p.move(p.vox, p.plain);
    p.cubase.channel(p.vox).output = p.group("Other", p.other);
    p.back();
    CHECK(p.cubase.track("Vox")->folder == 0 && p.output() == "Other");
}

void saysWhereItCannot()
{
    for (const bool under : { false, true }) {
        Routed s;
        s.cubase.channel(s.vox).output = { Kind::Group, "Old Bus", 0, 0 };          // one Cubase does not offer any more
        s.move(s.vox, s.folder);
        if (under) {
            s.his();
            s.putBack();
            CHECK(s.step(0)["why"].str() == "the output of Vox did not come back");
        } else {
            const Json j = s.back();
            CHECK(j["state"].str() == "put_back" && j["remarks"].items().size() == 1 && j["remarks"].items()[0]["why"].str() == "the output of Vox did not come back");
        }
        CHECK(s.cubase.track("Vox")->folder == 0 && s.output() == "Stereo Out");
    }
}

} // namespace

void moveOutputTests()
{
    comesBackWhereItPlayed();
    whatHeSetStays();
    saysWhereItCannot();
}
