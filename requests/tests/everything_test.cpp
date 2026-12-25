// "Everything, mine too": Cubase's Undo down to the first row of a round, through rows of his, then what has no row. The project is what
// it was at the start.
#include "chain_world.h"
#include "cunductor/audio_event.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

// A song of his with things in it, and rounds over it as in a whole evening.
struct Evening : ChainWorld {
    uint64_t keys = cubase.addTrack(C::kMidi, "Keys"), vox = cubase.addTrack(C::kAudio, "Vox"), take = cubase.addAudio(vox, 32, 48, "Take");
    uint64_t verse = cubase.addPart(keys, 0, 16, "Verse"), chorus = cubase.addPart(keys, 32, 48, "Chorus");
    int rounds = 0;

    Evening()
    {
        cubase.addNote(verse, { 0, 1, 60, 100, 0 });
        cubase.addNote(chorus, { 32, 1, 64, 90, 0 });
        cubase.channel(vox).volume = -2;
    }
    void round(const std::string& steps)
    {
        run("[" + steps + "]");
        CHECK(w.windowState() == TaskState::Done);
        if (w.windowState() != TaskState::Done) printf("  %s\n", result().dump().c_str());
        w.finish();
        ++rounds;
    }
    std::string id(const char* name) { return "'track':'" + track(name) + "'"; }
    std::string all()
    {
        std::string s = std::to_string(cubase.bpm);
        for (const auto& t : cubase.tracks) {
            const C::Channel& ch = cubase.channel(t.handle);
            s += " | " + t.name + ' ' + std::to_string(ch.volume) + (ch.mute ? " mute" : "") + (ch.solo ? " solo" : "");
            for (const C::Device& d : cubase.devices)
                if (d.channel == t.channel) s += " [" + d.name + ']';
            for (const uint64_t p : host::partsOf(t.handle)) s += ' ' + host::readPart(p)->name + '@' + std::to_string(host::readPart(p)->start) + ':' + std::to_string(host::notesOf(p).size());
            for (const host::AudioEvent& e : host::eventsOf(t.handle)) s += ' ' + e.name + '@' + std::to_string(e.start) + (e.muted ? "m" : "") + std::to_string(e.volume);
        }
        for (const auto& m : cubase.markers) s += " <" + m.name + '>';
        return s;
    }
    Json back(const std::string& round, Agreed agreed)
    {
        const Json first = *w.desk->goBack(kStudio, round, std::move(agreed));
        if (first["state"].str() == "not_taken") return first;
        w.run();
        return *w.desk->backResult(round);
    }
};

// Eleven things one does in a song, in short.
void play(Evening& s)
{
    s.round("{'kind':'tempo.set','bpm':128},{'kind':'marker.create','name':'Verse','bar':1}");
    s.round("{'kind':'track.create','type':'instrument','name':'Lead','as':'$t'},{'kind':'instrument.set','track':'$t','instrument':'Vital'},{'kind':'part.create','track':'$t','bar':1,'bars':4,'as':'$p'},"
            "{'kind':'notes.write','part':'$p','notes':[[60,1,1,1,100],[62,2,1,1,100]]},{'kind':'mix.set','track':'$t','volume':'-6 dB'}");
    s.round("{'kind':'mix.set'," + s.id("Vox") + ",'volume':'-9 dB'},{'kind':'mix.set'," + s.id("Lead") + ",'solo':true}");
    s.cubase.edit("Rename", [](C& c) { c.track("Lead")->name = "Lead 1"; });
    s.round("{'kind':'bars.insert','bar':5,'bars':1}");
    s.round("{'kind':'bars.copy','from_bar':1,'to_bar':4,'bar':6}");
    s.round("{'kind':'insert.add'," + s.id("Lead 1") + ",'effect':'Echo'},{'kind':'insert.add'," + s.id("Vox") + ",'effect':'Plain EQ'}");
    s.round("{'kind':'automation.write'," + s.id("Lead 1") + ",'value':'volume','points':[[1,1,-16],[3,1,-6]]}");
    s.cubase.edit("Unmute Event", [](C& c) { c.track("Vox")->name = "Voice"; });
    s.cubase.edit("Unmute Event", [](C& c) { c.track("Voice")->name = "Vox"; });
}

void theWholeEvening()
{
    Evening s;
    const std::string was = s.all();
    play(s);
    CHECK(s.all() != was);
    const Json no = s.back("r1", {});
    CHECK(no["reason"].str() == "not_on_top" && no["row"].str() == "Unmute Event" && no["rows"].dump() == "[\"Unmute Event (2)\",\"Rename\"]");

    const Json j = s.back("r1", { true, {} });
    CHECK(s.all() == was && s.cubase.rows.empty());
    if (s.all() != was) printf("  is  %s\n  was %s\n", s.all().c_str(), was.c_str());
    CHECK(j["state"].str() == "put_back" && j["held_back"].items().empty() && j["remarks"].items().empty());
    if (j["state"].str() != "put_back") printf("  %s\n", j.dump().c_str());
    CHECK((int)j["with"].items().size() == s.rounds - 1 && j["went_too"].dump() == "[\"Unmute Event (2)\",\"Rename\"]");
    for (const Json& r : s.w.desk->history()["rounds"].items()) CHECK(r["state"].str() == "put_back");
    s.w.desk->showPanel();
    s.w.desk->open(1);
    CHECK(s.w.view.opened->message.find("Unmute Event (2)") != std::string::npos);
}

// The tracks go first: their plug-ins and values are not put back one by one before that.
void nothingForWhatVanishes()
{
    Evening s;
    s.round("{'kind':'track.create','type':'instrument','name':'Lead','as':'$t'},{'kind':'instrument.set','track':'$t','instrument':'Vital'}");
    s.round("{'kind':'insert.add'," + s.id("Lead") + ",'effect':'Echo'},{'kind':'mix.set'," + s.id("Vox") + ",'volume':'-9 dB'}");
    s.his();
    const size_t rows = s.cubase.mixRows.size();
    const Json j = s.back("r1", { true, {} });
    CHECK(j["state"].str() == "put_back" && s.cubase.mixRows.size() <= rows + 1 && s.cubase.channel(s.vox).volume == -2 && !s.cubase.track("Lead"));
}

// A dialog that comes on the way stops it between two rows, and then it goes on.
void aDialogOnTheWay()
{
    Evening s;
    const std::string was = s.all();
    play(s);
    s.cubase.dialogAfter = 1;
    CHECK(s.back("r1", { true, {} })["state"].str() == "put_back" && s.all() == was && !s.cubase.dialogAfter);
}

// No Undo reaches the inserted bars any more: he hears it before anything is gone, and can have the rest.
void outOfReach()
{
    Evening s;
    const std::string was = s.all();
    s.round("{'kind':'mix.set'," + s.id("Vox") + ",'volume':'-9 dB'}");
    s.round("{'kind':'bars.insert','bar':5,'bars':1}");
    s.cubase.rows.clear();
    const std::string now = s.all();
    const Json j = s.back("r2", { true, {} });
    CHECK(j["reason"].str() == "some_stays" && j["stays"].items().size() == 1 && j["stays"].items()[0]["round"].str() == "r2" && j["stays"].items()[0]["change"].intOr(0) == 1 && !j["stays"].items()[0]["why"].str().empty());
    CHECK(s.all() == now && now != was && !s.w.desk->occupied());
    CHECK(s.back("r1", { true, {} })["state"].str() == "put_back" && s.cubase.channel(s.vox).volume == -2);
}

} // namespace

void everythingTests()
{
    theWholeEvening();
    nothingForWhatVanishes();
    aDialogOnTheWay();
    outOfReach();
}
