// "show" from the client's JSON to what is selected and in sight. Nothing of the project may change.
#include "chain_world.h"
#include "cunductor/requests.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

// Eight bars of 4/4 on an instrument track, three notes.
struct Melody : ChainWorld {
    uint64_t lead, part, low, mid, high;
    std::string track, id;
    Melody()
        : lead(cubase.addTrack(C::kInstrument, "Lead")), part(cubase.addPart(lead, 0, 32, "Line")), low(cubase.addNote(part, { 0, 1, 48, 90, 0 })),
          mid(cubase.addNote(part, { 4, 1, 60, 90, 0 })), high(cubase.addNote(part, { 8, 1, 72, 90, 0 })), track(host::trackId(lead)), id(host::partId(part)) {}
    bool chosen(uint64_t note) { return cubase.part(part)->notes.at(note).selected; }
    Json show(std::string args)
    {
        std::replace(args.begin(), args.end(), '\'', '"');
        Request r;
        r.op = "show";
        r.args = Json::parse(args).value_or(Json());
        const Work work = answer(r);
        for (int i = 0; i < 100; ++i)
            if (const auto reply = work()) return reply->ok ? reply->result : Json::object().set("code", reply->code);
        return {};
    }
    std::string did(const std::string& args) { return show(args)["did"].str(); }
};

void shows()
{
    Melody s;
    host::setGoesAhead(false);                              // "Read only": it works all the same
    CHECK(s.did("{'track':'" + s.track + "','from_bar':3,'to_bar':4}") == "shown");
    CHECK(s.cubase.chosenTracks == std::vector<uint64_t>{ s.lead } && s.cubase.scrolledTo == s.lead && s.cubase.zoomedTo == std::make_pair(8.0, 16.0));
    CHECK(s.cubase.armedTracks == std::vector<uint64_t>{ s.lead });             // as a click on it
    CHECK(s.did("{'from_bar':2}") == "shown" && s.cubase.zoomedTo == std::make_pair(4.0, 8.0));

    CHECK(s.did("{'part':'" + s.id + "'}") == "shown" && s.cubase.part(s.part)->selected && !s.cubase.editorPart);
    const Json notes = s.show("{'part':'" + s.id + "','select_notes':{'lowest':60}}");
    CHECK(notes["did"].str() == "shown" && notes["notes"].intOr(0) == 2 && !s.chosen(s.low) && s.chosen(s.mid) && s.chosen(s.high) && s.cubase.editorPart == s.part);
    s.cubase.editorPart = 0;
    CHECK(s.did("{'part':'" + s.id + "','select_notes':{},'editor':false}") == "shown" && s.chosen(s.low) && !s.cubase.editorPart);
    CHECK(s.did("{'part':'" + s.id + "','editor':true}") == "shown" && s.cubase.editorPart == s.part);
    CHECK(s.cubase.rows.empty() && !s.w.desk->occupied() && !s.cubase.writes);      // no change, no history
}

void busyAndRefused()
{
    Melody s;
    const std::string track = "{'track':'" + s.track + "'}";
    s.cubase.typing = true;                                 // he types: nothing is touched
    CHECK(s.did(track) == "busy" && s.cubase.chosenTracks.empty());
    s.cubase.typing = false;
    s.cubase.busy = true;
    CHECK(s.did(track) == "busy" && s.cubase.chosenTracks.empty());
    s.cubase.busy = false;
    for (const auto& [status, did] : { std::pair{ C::kViewTyping, "busy" }, std::pair{ C::kViewBusy, "busy" }, std::pair{ C::kViewUnknown, "failed" },
                                       std::pair{ C::kViewNotSeen, "not_seen" } }) {
        s.cubase.viewAnswer = status;
        CHECK(s.did(track) == did);
    }
    s.cubase.viewAnswer = C::kViewKeeps;
    CHECK(s.did("{'part':'" + s.id + "','select_notes':{}}") == "editor_kept" && s.chosen(s.low) == false);
    s.cubase.viewAnswer = 0;

    CHECK(s.did("{}") == "bad_request" && s.did("{'track':'" + s.track + "','select_notes':{}}") == "bad_request");
    CHECK(s.did("{'from_bar':9999}") == "bad_request" && s.did("{'from_bar':3,'to_bar':2}") == "bad_request");
    CHECK(s.did("{'part':'" + s.id + "','select_notes':{'lowest':100}}") == "bad_request");
    CHECK(s.show("{'part':'m-999'}")["code"].isString() && s.show("{'track':'t-999'}")["code"].isString());
}

// A core that cannot select as a click does: the track is selected, and no record enable follows.
void olderCore()
{
    Melody s;
    s.cubase.oldView = true;
    CHECK(s.did("{'track':'" + s.track + "'}") == "shown" && s.cubase.chosenTracks == std::vector<uint64_t>{ s.lead } && s.cubase.armedTracks.empty());
    s.cubase.visible = { 100, 148 };                                            // ... and it zooms where it cannot scroll
    CHECK(s.did("{'part':'" + s.id + "'}") == "shown" && s.cubase.zoomedTo == std::make_pair(0.0, 48.0) && s.cubase.scrolledAlong == -1);
}

// A part asked for without bars: the window goes there along the time, the zoom as it is, and only where it is out of sight.
void reachesThePart()
{
    Melody s;                                               // the part: quarters 0 to 32
    const std::string part = "{'part':'" + s.id + "'}";
    const double stays = -1;
    const auto after = [&](double from, double to, const std::string& args) {      // the quarter it scrolled to
        s.cubase.visible = { from, to };
        s.cubase.zoomedTo = {};
        s.cubase.scrolledAlong = stays;
        CHECK(s.did(args) == "shown");
        return s.cubase.scrolledAlong;
    };
    const std::pair<double, double> unzoomed{};
    CHECK(after(0, 40, part) == stays && after(8, 16, part) == stays && after(0, 16, part) == stays);       // whole, fills it, begins in it
    CHECK(after(100, 148, part) == 0 && s.cubase.zoomedTo == unzoomed);                                     // not before the project's start
    CHECK(after(64, 80, part) == 0);                                                                        // longer than the window: its beginning
    s.cubase.part(s.part)->start = 8;
    s.cubase.part(s.part)->end = 64;
    CHECK(after(0, 16, part) == stays);                                                                     // longer, and it begins in the window
    s.cubase.part(s.part)->start = 64;
    s.cubase.part(s.part)->end = 72;
    CHECK(after(0, 40, part) == 48 && s.cubase.zoomedTo == unzoomed);                                       // in the middle
    CHECK(after(0, 40, "{'part':'" + s.id + "','from_bar':2}") == stays && s.cubase.zoomedTo == std::make_pair(4.0, 8.0));    // the bars asked for
    CHECK(after(0, 40, "{'track':'" + s.track + "'}") == stays);
}

} // namespace

void showTests()
{
    shows();
    busyAndRefused();
    reachesThePart();
    olderCore();
}
