// Every kind of track a task can make, where it goes, what the steps after it can do with it, and how it goes again.
#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
using Kind = host::Destination::Kind;

std::string create(const std::string& type, const std::string& name, const std::string& rest = "")
{
    return kindStep("track.create", "'type':'" + type + "','name':'" + name + "','as':'$" + name + "'" + (rest.empty() ? "" : "," + rest));
}

struct Tracks : ChainWorld {
    uint64_t vox = cubase.addTrack(C::kAudio, "Vox"), keys = cubase.addTrack(C::kInstrument, "Keys"), bass = cubase.addTrack(C::kMidi, "Bass");
    std::string on(const std::string& name) { return "'track':'" + track(name) + "'"; }
    // "Vox Keys Drums(Kick Snare)"
    std::string list(uint64_t in = 0) const
    {
        std::string all;
        for (const auto& t : cubase.tracks) {
            if (t.folder != in) continue;
            const std::string inside = t.type == C::kFolder ? '(' + list(t.handle) + ')' : "";
            all += (all.empty() ? "" : " ") + t.name + inside;
        }
        return all;
    }
    bool looks(const char* as) const
    {
        const std::string now = list();
        if (now != as) printf("  it is %s\n", now.c_str());
        return now == as;
    }
    bool done() { return w.windowState() == TaskState::Done; }
    bool back() { return w.windowState() == TaskState::PutBack; }
    std::string why(size_t i) { return step(i)["why"].str(); }
    // The client takes change 1 of the only round back although he has changed it: he has agreed.
    Json overHis()
    {
        w.finish();
        w.desk->goBack(kStudio, "r1", { false, { 1 } });
        w.run();
        return *w.desk->backResult("r1");
    }
};

// "A reverb on an FX track, this vocal into it at -12 dB."
std::string reverb(Tracks& t)
{
    return "[" + create("fx", "Room") + "," + kindStep("insert.add", "'track':'$Room','effect':'Echo'") + "," + kindStep("send.set", t.on("Vox") + ",'to':'$Room','level':'-12 dB'") + "]";
}

void anFxTrackWithItsEffect()
{
    Tracks s;
    s.run(reverb(s));
    CHECK(s.done() && s.looks("Vox Keys Bass FX Tracks(Room)") && s.cubase.track("Room")->type == C::kFx);
    const uint64_t room = s.cubase.track("Room")->handle;
    const host::Send send = s.cubase.channel(s.vox).sends[0];
    CHECK(s.cubase.device(room, 0) && send.to.channel == room && send.to.kind == Kind::Fx && send.on && !send.pre && send.level == -12);
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[0].title == "FX track Room" && shown[0].note.empty() && shown[2].title == "Send 1 on Vox" && shown[2].summary == "empty to Room, -12.00 dB");
    CHECK(s.step(0)["id"].str() == s.track("Room") && s.w.totals().find("1 new FX track") != std::string::npos);
    s.putBack();
    CHECK(s.back() && !s.cubase.track("Room") && s.cubase.channel(s.vox).sends[0].to.kind == Kind::None && !s.cubase.device(room, 0));

    Tracks o;                               // something of his came after it: step by step, without Cubase's Undo
    o.run(reverb(o));
    o.settle();
    o.his();
    o.putBack();
    CHECK(o.back() && o.looks("Vox Keys Bass") && o.cubase.channel(o.vox).sends[0].to.kind == Kind::None);

    Tracks h;                               // he sends another one into it: the track is in use
    h.run(reverb(h));
    h.settle();
    const uint64_t to = h.cubase.track("Room")->handle;
    h.cubase.channel(h.keys).sends[2] = { true, false, -3, 6.02, "", { Kind::Fx, "Room", to, 0 } };
    h.his();
    h.putBack();
    CHECK(h.w.windowState() == TaskState::PutBackPart && h.cubase.track("Room") && h.stepState(0) == "changed_since" && h.why(0) == "Send 3 of Keys goes to it now.");
    CHECK(h.overHis()["overwrote"].items().size() == 1 && !h.cubase.track("Room"));

    Tracks n;                               // without an effect it says so
    n.run("[" + create("fx", "Room") + "]");
    CHECK(n.w.shown.steps[0].note.find("No effect") == 0);
}

void aGroup()
{
    Tracks s;
    s.run("[" + create("group", "Band") + "," + create("audio", "Guitar", "'width':'mono'") + "," + kindStep("output.set", s.on("Keys") + ",'to':'$Band'") + "," + kindStep("output.set", "'track':'$Guitar','to':'$Band'") + "," +
          kindStep("mix.set", "'track':'$Band','volume':'-6 dB'") + "," + kindStep("track.colour", "'track':'$Band','colour':'red'") + "]");
    const uint64_t band = s.cubase.track("Band")->handle, guitar = s.cubase.track("Guitar")->handle;
    CHECK(s.done() && s.cubase.channel(s.keys).output.channel == band && s.cubase.channel(guitar).output.channel == band && s.cubase.channel(band).volume == -6 && s.cubase.track(band)->color == 0);
    CHECK(s.cubase.channel(guitar).width == 1 && s.w.shown.steps[1].title == "Audio track Guitar" && s.w.shown.steps[2].summary == "Stereo Out to Band");
    s.settle();
    s.his();
    s.putBack();
    CHECK(s.back() && !s.cubase.track("Band") && !s.cubase.track("Guitar") && s.cubase.channel(s.keys).output.name == "Stereo Out");

    Tracks h;                               // he has routed one there
    h.run("[" + create("group", "Band") + "]");
    h.cubase.channel(h.vox).output = { Kind::Group, "Band", h.cubase.track("Band")->handle, 0 };
    h.his();
    h.putBack();
    CHECK(h.cubase.track("Band") && h.stepState(0) == "changed_since" && h.why(0) == "The output of Vox goes to it now.");
}

void aFolder()
{
    Tracks s;
    const std::string task = "[" + create("folder", "Drums") + "," + create("audio", "Kick", "'folder':'$Drums'") + "," + create("audio", "Snare", "'above':'$Kick'") + "," +
                             kindStep("track.move", s.on("Bass") + ",'folder':'$Drums'") + "," + kindStep("track.move", s.on("Keys") + ",'below':'$Snare'") + "]";
    s.run(task);
    CHECK(s.done() && s.looks("Vox Drums(Snare Keys Kick Bass)") && s.cubase.rows.size() == 1);
    CHECK(s.w.shown.steps[0].title == "Folder Drums" && s.w.shown.steps[3].title == "Move track Bass into Drums (new)");
    s.his();
    s.putBack();
    CHECK(s.back() && s.looks("Vox Keys Bass"));

    s.run(task);                            // by Cubase's Undo
    s.putBack();
    CHECK(s.back() && s.looks("Vox Keys Bass"));

    Tracks h;                               // he has put one of his into it: the folder stays, for deleting it would take that one along
    h.run("[" + create("folder", "Drums") + "," + create("audio", "Kick", "'folder':'$Drums'") + "]");
    h.cubase.edit("his", [](C& c) { host::FakeCubase::Track t = *c.track("Vox"); t.folder = c.track("Drums")->handle; c.tracks.erase(c.tracks.begin()); c.tracks.push_back(t); });
    h.putBack();
    CHECK(h.w.windowState() == TaskState::PutBackPart && h.looks("Keys Bass Drums(Vox)") && h.why(0) == "There is a track in the folder that is not from this task: Vox.");
    CHECK(h.overHis()["held_back"].items().size() == 1 && h.looks("Keys Bass Drums(Vox)"));      // agreed or not
}

void places()
{
    Tracks s;
    s.run("[" + create("folder", "A") + "]");
    s.run("[" + create("group", "Top", "'folder':'none'") + "," + create("fx", "Echoes", "'below':'" + s.track("Vox") + "'") + "," + create("vca", "All", "'above':'$Echoes'") + "," + create("midi", "In", "'folder':'" + s.track("A") + "'") + "]");
    CHECK(s.done() && s.looks("Vox All Echoes Keys Bass A(In) Top"));
    s.his();
    s.putBack();
    CHECK(s.back() && s.looks("Vox Keys Bass A()"));

    s.run("[" + kindStep("track.move", s.on("Vox") + ",'folder':'" + s.track("A") + "'") + "," + kindStep("track.move", s.on("Keys") + ",'above':'" + s.track("Vox") + "'") + "]");
    CHECK(s.done() && s.looks("Bass A(Keys Vox)"));
    s.run("[" + kindStep("track.move", s.on("A") + ",'above':'" + s.track("Bass") + "'") + "," + kindStep("track.move", s.on("Vox") + ",'folder':'none'") + "]");
    CHECK(s.done() && s.looks("A(Keys) Bass Vox"));
    s.his();
    s.putBack();
    CHECK(s.back() && s.looks("Bass A(Keys Vox)"));
    s.run("[" + kindStep("track.move", s.on("Vox") + ",'folder':'none'") + "]");
    s.cubase.edit("his", [](C& c) { c.addTrack(C::kFolder, "Mine"); std::swap(c.tracks[c.tracks.size() - 2], c.tracks.back()); c.track("Vox")->folder = c.track("Mine")->handle; });
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.why(0) == "The track was moved.");

    Tracks k;                               // out of the folder Cubase has put it into, which nobody knew before
    k.run("[" + create("fx", "Room") + "," + kindStep("track.move", "'track':'$Room','above':'" + k.track("Vox") + "'") + "]");
    CHECK(k.done() && k.looks("Room Vox Keys Bass FX Tracks()"));
    k.his();
    k.putBack();
    CHECK(k.back() && k.looks("Vox Keys Bass"));
    k.run("[" + create("fx", "Room") + "]");        // the folder Cubase has made for it stays when he has put one of his there
    k.cubase.edit("his", [](C& c) { c.track(c.addTrack(C::kFx, "Hall"))->folder = c.track("FX Tracks")->handle; });
    k.putBack();
    CHECK(k.back() && k.looks("Vox Keys Bass FX Tracks(Hall)"));
    k.cubase.tracks.resize(3);

    CHECK(k.refused("[" + create("fx", "Room") + "," + kindStep("track.move", k.on("Vox") + ",'above':'$Room'") + "]").starts_with("own_folder: "));
    CHECK(k.refused("[" + create("fx", "Room") + "," + create("fx", "Hall") + "," + kindStep("track.move", "'track':'$Room'") + "]").starts_with("bad_step: The new track goes to the end"));
    CHECK(k.refused("[" + create("audio", "A", "'above':'" + k.track("Vox") + "','folder':'none'") + "]") == "bad_step: Only one of \"above\", \"below\" and \"folder\" can say the place.");
    CHECK(k.refused("[" + create("audio", "A", "'folder':'" + k.track("Vox") + "'") + "]").starts_with("wrong_kind: \"Vox\" is no folder."));
    CHECK(k.refused("[" + create("folder", "A") + "," + create("folder", "B", "'folder':'$A'") + "," + kindStep("track.move", "'track':'$A','folder':'$B'") + "]") == "bad_step: A folder cannot go into itself.");
    k.cubase.track(k.cubase.addTrack(C::kFolder, "Stack"))->stack = true;
    k.cubase.turn();
    CHECK(k.refused("[" + create("audio", "A", "'folder':'" + k.track("Stack") + "'") + "]").starts_with("wrong_kind: Tracks cannot be put into an instrument stack"));
}

// He has divided the track list. Its upper part lies somewhere in the order of the project, and new tracks go behind it.
void aDividedList()
{
    Tracks s;
    const uint64_t project = s.cubase.addTrack(C::kFolder, "Project");
    s.cubase.track(project)->upper = true;
    s.cubase.track(s.cubase.addTrack(C::kAudio, "Markers"))->folder = project;
    s.cubase.turn();
    s.run("[" + create("midi", "A") + "," + create("midi", "B") + "," + create("midi", "C") + "," + kindStep("track.move", "'track':'$C','above':'$B'") + "]");
    CHECK(s.done() && s.looks("Vox Keys Bass Project(Markers) A C B"));
    s.run("[" + kindStep("track.move", s.on("C")) + "," + kindStep("track.move", s.on("A") + ",'above':'" + s.track("Keys") + "'") + "]");
    CHECK(s.done() && s.looks("Vox A Keys Bass Project(Markers) B C") && s.w.shown.steps[1].title == "Move track A above Keys");
    s.run("[" + kindStep("track.move", s.on("A") + ",'below':'" + s.track("Bass") + "'") + "]");     // the next one he sees below that is B
    CHECK(s.done() && s.looks("Vox Keys Bass Project(Markers) A B C") && s.w.shown.steps[0].title == "Move track A above B");
    s.settle();
    s.his();
    s.putBack();
    CHECK(s.back() && s.looks("Vox A Keys Bass Project(Markers) B C"));
    CHECK(s.refused("[" + kindStep("track.move", s.on("A") + ",'above':'" + s.track("Project") + "'") + "]").starts_with("other_part: The user has divided the track list: \"Project\" is in the upper part, this track"));
    CHECK(s.refused("[" + kindStep("track.move", s.on("Project") + ",'above':'" + s.track("A") + "'") + "]").starts_with("other_part: The user has divided the track list: \"A\" is in the lower part"));
    CHECK(s.refused("[" + create("audio", "D", "'below':'" + s.track("Project") + "'") + "]").starts_with("other_part: "));
    s.run("[" + kindStep("track.move", s.on("A") + ",'folder':'" + s.track("Project") + "'") + "]");   // into a folder up there is his to say
    CHECK(s.done() && s.looks("Vox Keys Bass Project(Markers A) B C"));
}

// What a kind does not have is refused with its name.
void whatAKindCannotDo()
{
    Tracks s;
    const auto after = [&](const std::string& type, const std::string& kind, const std::string& rest) { return s.refused("[" + create(type, "New") + "," + kindStep(kind, "'track':'$New'," + rest) + "]"); };
    CHECK(after("vca", "send.set", "'to':'none'").starts_with("no_sends: A VCA track has no sends") && after("folder", "send.set", "'to':'none'").starts_with("no_sends: A folder has no sends"));
    CHECK(after("vca", "insert.add", "'effect':'Echo'").starts_with("no_slot: A VCA track") && after("folder", "insert.add", "'effect':'Echo'").starts_with("no_slot: A folder"));
    CHECK(after("vca", "output.set", "'to':'Stereo Out'").starts_with("no_output: A VCA track") && after("midi", "output.set", "'to':'Stereo Out'").starts_with("no_output: A MIDI track"));
    CHECK(after("folder", "mix.set", "'volume':'-3 dB'").starts_with("no_channel: A folder has no volume") && after("vca", "mix.set", "'pan':'C'").starts_with("not_there: A VCA track has no pan"));
    CHECK(after("vca", "mix.set", "'volume':'-3 dB'") == "taken" && after("group", "mix.set", "'pan':'L20'") == "taken" && after("audio", "mix.set", "'pan':'L20'") == "taken");
    CHECK(s.refused("[" + create("audio", "New", "'width':'5.1'") + "," + kindStep("mix.set", "'track':'$New','pan':'L20'") + "]").starts_with("other_panner: "));
    for (const char* type : { "audio", "group", "fx", "vca", "folder" }) {
        CHECK(after(type, "part.create", "'bar':1,'bars':4").starts_with("wrong_kind: "));
        CHECK(after(type, "instrument.set", "'instrument':'Vital'").find("no_") == 0 || after(type, "instrument.set", "'instrument':'Vital'").starts_with("wrong_kind: "));
    }
    for (const char* type : { "midi", "audio", "vca", "folder" })
        CHECK(s.refused("[" + create(type, "New") + "," + kindStep("send.set", s.on("Vox") + ",'to':'$New'") + "]").starts_with("no_such_destination: "));
    CHECK(s.refused("[" + create("fx", "New") + "," + kindStep("send.set", s.on("Vox") + ",'to':'$New'") + "," + kindStep("send.set", s.on("Vox") + ",'to':'$New','level':'-6 dB'") + "]").starts_with("twice: "));
    CHECK(s.refused("[" + create("bus", "New") + "]") == "bad_step: \"type\" is \"instrument\", \"midi\", \"audio\", \"sampler\", \"group\", \"fx\", \"vca\" or \"folder\".");
    CHECK(s.refused("[" + create("fx", "New", "'width':'mono'") + "]").starts_with("bad_step: Only an audio track") && s.refused("[" + create("audio", "New", "'width':'quad'") + "]").starts_with("bad_step: \"width\""));
    for (const auto& [width, channels] : { std::pair{ "", 2 }, std::pair{ "'width':'mono'", 1 }, std::pair{ "'width':'5.1'", 6 } }) {
        Tracks a;
        a.run("[" + create("audio", "New", width) + "]");
        CHECK(a.done() && a.cubase.channel(a.cubase.track("New")->handle).width == channels && a.looks("Vox Keys Bass New"));
    }
}

void deletions()
{
    Tracks s;
    s.run("[" + create("fx", "Room") + "," + create("group", "Band", "'folder':'none'") + "," + create("vca", "All", "'folder':'none'") + "," + create("folder", "Empty") + "," +
          kindStep("insert.add", "'track':'$Room','effect':'Echo'") + "," + kindStep("send.set", s.on("Vox") + ",'to':'$Room'") + "," + kindStep("output.set", s.on("Keys") + ",'to':'$Band'") + "]");
    CHECK(s.done());
    const auto del = [&](const std::string& name) { return kindStep("track.delete", s.on(name)); };
    const uint64_t all = s.cubase.track("All")->handle;
    s.cubase.links.push_back({ 1, { s.vox, s.keys }, all });
    s.cubase.turn();
    CHECK(s.refused("[" + del("FX Tracks") + "]") == "not_empty: There are tracks in this folder: Room. Move them out first (track.move with \"folder\": \"none\"), or delete them with steps before this one.");
    CHECK(s.refused("[" + del("Keys") + "," + del("Band") + "]").starts_with("wrong_order: \"Keys\", which an earlier step deletes, plays into this track."));

    const std::string task = "[" + del("Room") + "," + del("FX Tracks") + "," + del("Band") + "," + del("All") + "," + del("Empty") + "]";
    s.run(task);
    CHECK(s.done() && s.looks("Vox Keys Bass"));
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[0].rows[0].oldValue->text == "FX track, Echo" && shown[0].warning == "Without this send then: Vox." && shown[1].title == "Delete folder FX Tracks" && shown[1].rows[0].oldValue->text == "folder");
    CHECK(shown[2].warning == "Without an output then: Keys." && shown[3].warning == "No longer moved by this VCA: Vox and Keys." && shown[4].warning.empty());
    CHECK(s.step(0)["was_sent_from"].dump() == "[{\"name\":\"Vox\",\"id\":\"" + s.track("Vox") + "\",\"send\":1}]" && s.step(2)["was_output_of"].items().size() == 1 && s.step(3)["moved_channels"].items().size() == 2);
    s.putBack();
    CHECK(s.back() && s.looks("Vox Keys Bass FX Tracks(Room) Band All Empty()") && s.cubase.channel(s.keys).output.name == "Band");

    // Sent elsewhere first: nothing to warn of.
    s.run("[" + kindStep("output.set", s.on("Keys") + ",'to':'Stereo Out'") + "," + del("Band") + "]");
    CHECK(s.done() && s.w.shown.steps[1].warning.empty() && s.step(1)["was_output_of"].isNull());
}

} // namespace

void trackKindsTests()
{
    anFxTrackWithItsEffect();
    aGroup();
    aFolder();
    places();
    aDividedList();
    whatAKindCannotDo();
    deletions();
}
