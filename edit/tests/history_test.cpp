// Cubase's own Undo for what a click takes back, over several tasks, and what lies on top of one.
#include "check.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

struct Listed : Rig {
    std::shared_ptr<FakeBatch> batch = std::make_shared<FakeBatch>(&log, host);
    std::shared_ptr<Script> in(const std::string& name, std::vector<size_t> needs = {})
    {
        auto s = script(name, std::move(needs));
        s->batch = batch;
        return s;
    }
    std::string add(const std::vector<std::shared_ptr<Script>>& all)
    {
        propose(all);
        apply();
        return id;
    }
    Refusal back(const std::vector<std::string>& ids)
    {
        log.clear();
        const Refusal why = book.putBack(ids);
        run(book, host);
        return why;
    }
    bool gone(const std::string& task) { return book.peek(task)->state == State::PutBack && !book.peek(task)->canPutBack(); }
};

// What has no row goes back by itself, and Undo takes the rest as far as it can each time.
void aRoundAtOnce()
{
    Listed rig;
    const std::string first = rig.add({ rig.in("track"), script("volume", { 0 }) });
    const std::string second = rig.add({ rig.in("part") });
    const std::string third = rig.add({ rig.in("notes"), rig.in("delete") });
    const std::string fourth = rig.add({ script("mute") });
    CHECK(rig.back({ fourth, third, second, first }) == Refusal::None && rig.host.history.empty());
    CHECK(rig.log == "checkBack:mute back:mute readBack:mute undo checkBack:volume back:volume readBack:volume undo ");
    for (const std::string& id : { first, second, third, fourth }) CHECK(rig.gone(id));
}

void ownRowOfCubase()
{
    Listed rig;
    std::vector all{ script("tempo"), rig.in("track") };
    all[0]->row = [&, row = uint64_t{ 0 }]() mutable { return row ? row : row = rig.host.row("Tempo"); };
    rig.add(all);
    CHECK(rig.back({ rig.id }) == Refusal::None && rig.log == "undo " && rig.gone(rig.id));
    CHECK(all[0]->putBack == 0 && all[0]->undone == 1 && all[1]->undone == 1 && rig.host.undoneTo == 1);
}

void whatLiesOnTop()
{
    Listed rig;
    const std::string first = rig.add({ rig.in("track") });
    const std::string second = rig.add({ script("mute"), rig.in("part") });
    CHECK(rig.book.above(first).tasks == std::vector{ second } && rig.book.above(first).inTheWay.empty());
    CHECK(rig.book.above(second).tasks.empty() && rig.book.above(second).inTheWay.empty());
    rig.host.his("Move");
    rig.host.his("Rename");
    const std::string third = rig.add({ rig.in("notes") });
    CHECK(rig.book.above(first).tasks == (std::vector{ third, second }) && rig.book.above(first).inTheWay == "Rename" && rig.book.above(third).inTheWay.empty());

    // The one above his goes with Undo, those below by themselves.
    CHECK(rig.back({ third, second }) == Refusal::None && rig.gone(second) && rig.gone(third) && rig.host.undoneTo == 3);
    CHECK(rig.log == "undo checkBack:part open back:part [Put back: A task] readBack:part checkBack:mute back:mute readBack:mute ");
    CHECK(rig.book.above(first).tasks.empty() && rig.book.above(first).inTheWay == "Rename");

    rig.host.history.clear();       // Cubase keeps no more rows than he has set: it goes back by itself
    const std::string fifth = rig.add({ rig.in("other") });
    CHECK(rig.book.above(first).tasks.empty() && rig.book.above(first).inTheWay.empty() && rig.book.above(fifth).inTheWay.empty());
}

// He does it again with Redo, or a newer task makes the same change: then it is that one's.
void sameChangeAnew()
{
    Listed rig;
    const std::shared_ptr<Script> old = script("volume");
    const std::string first = rig.add({ old });
    CHECK(rig.back({ first }) == Refusal::None);
    old->there = true;
    CHECK(rig.book.look(first) && rig.book.peek(first)->canPutBack());
    const std::shared_ptr<Script> anew = script("volume");
    anew->there = true;
    const std::string second = rig.add({ anew });
    rig.book.look(first);
    CHECK(!rig.book.peek(first)->canPutBack() && rig.book.peek(second)->canPutBack());
    anew->there = false;
    CHECK(rig.book.look(first) && rig.book.peek(first)->canPutBack());

    const std::string third = rig.add({ script("volume") });        // one that still stands is not touched by that
    anew->there = true;
    rig.book.look(second);
    CHECK(rig.book.peek(second)->canPutBack() && rig.book.peek(third)->canPutBack());
}

// A deleted part that is absent because what it lay in has gone since is not deleted again.
void itsPlaceIsGone()
{
    Listed rig;
    const std::shared_ptr<Script> deletion = rig.in("delete");
    const std::string first = rig.add({ rig.in("track") });
    const std::string second = rig.add({ deletion });
    const uint64_t row = rig.host.nextRow;
    CHECK(rig.back({ second }) == Refusal::None);
    deletion->there = true;
    rig.book.look(second);
    CHECK(!rig.book.peek(second)->canPutBack());
    rig.host.history.push_back({ row, "A task" });          // Redo
    rig.book.look(second);
    CHECK(rig.book.peek(second)->canPutBack());

    rig.host.his("Move");               // now it goes by itself, with a row of its own above
    CHECK(rig.back({ second }) == Refusal::None && rig.host.history.size() == 4);
    rig.book.look(second);
    CHECK(!rig.book.peek(second)->canPutBack());
    rig.host.history.pop_back();
    rig.book.look(second);
    CHECK(rig.book.peek(second)->canPutBack());
}

// He undoes a put back that was written by itself: the task is as it was before that. And with Redo it is not.
void aPutBackIsUndone()
{
    Listed rig;
    const std::shared_ptr<Script> track = rig.in("track"), part = rig.in("part");
    const std::string first = rig.add({ track, part });
    track->there = part->there = true;
    rig.host.his("Move");
    CHECK(rig.back({ first }) == Refusal::None);
    track->there = part->there = false;
    rig.book.look(first);
    CHECK(rig.gone(first) && rig.host.history.size() == 3);
    const FakeHost::Kept back = rig.host.history.back();
    rig.log.clear();
    rig.host.history.pop_back();
    track->there = part->there = true;
    CHECK(rig.book.look(first) && rig.book.peek(first)->state == State::Done && rig.book.peek(first)->canPutBack() && rig.log == "backUndone:track backUndone:part ");
    CHECK(rig.book.peek(first)->steps[0].back.result == Result::None && !rig.book.look(first));
    rig.log.clear();
    rig.host.history.push_back(back);
    track->there = part->there = false;
    CHECK(rig.book.look(first) && rig.gone(first) && rig.log == "backRedone:part backRedone:track " && !rig.book.look(first));

    rig.host.history = {};              // with its own row gone too nothing of it is there
    rig.log.clear();
    CHECK(!rig.book.look(first) && rig.log.empty() && rig.gone(first));
}

// A round and its put back by itself, both on top: Undo goes through both or neither.
void throughBoth()
{
    Listed rig;
    const std::string first = rig.add({ rig.in("track") }), second = rig.add({ rig.in("part") });
    rig.host.his("Move");
    rig.back({ second });
    CHECK(rig.book.above(first).inTheWay == "Move");
    rig.host.history.erase(rig.host.history.begin() + 2);
    CHECK(rig.book.above(first).inTheWay.empty() && rig.book.above(first).tasks.empty());
    CHECK(rig.back({ first }) == Refusal::None && rig.log == "undo " && rig.host.history.empty() && rig.gone(first) && rig.gone(second));

    Listed older;                       // the older one's put back lies on top: Undo would bring its change back
    const std::string a = older.add({ older.in("track") }), b = older.add({ older.in("part") }), c = older.add({ older.in("notes") });
    older.host.his("Move");
    older.back({ a });
    older.host.history.erase(older.host.history.begin() + 3);
    CHECK(older.book.above(b).inTheWay.empty() && older.book.above(b).tasks.empty());
    CHECK(older.back({ b }) == Refusal::None && older.log.find("undo") == std::string::npos && older.gone(b) && older.host.history.size() == 5);

    Listed split;                       // his row between a round and its put back
    const std::string d = split.add({ split.in("track") }), e = split.add({ split.in("part") });
    split.host.his("Move");
    const std::string f = split.add({ split.in("notes") });
    split.back({ e });
    CHECK(split.back({ f, d }) == Refusal::None && split.log.find("undo") == std::string::npos && split.gone(d) && split.gone(e) && split.gone(f));

    Listed over;                        // a newer one that stands goes along, though the one between them has gone back
    const std::string g = over.add({ over.in("track") }), h = over.add({ over.in("part") }), i = over.add({ over.in("notes") });
    over.host.his("Move");
    over.back({ h });
    over.host.history.erase(over.host.history.begin() + 3);
    CHECK(over.book.above(g).inTheWay.empty() && over.book.above(g).tasks == std::vector{ i });
    CHECK(over.back({ i, g }) == Refusal::None && over.log == "undo " && over.host.history.empty());
}

// Agreed: through his rows, all rows before what has none, and only what is still there of that.
void throughHis()
{
    Listed rig;
    const auto mute = script("mute"), volume = script("volume", {}), notes = rig.in("notes");
    mute->there = volume->there = true;
    const std::string first = rig.add({ rig.in("track"), mute }), second = rig.add({ volume, notes });
    rig.host.his("Move");
    rig.host.his("Rename");
    CHECK(rig.book.above(first).his == (std::vector<std::string>{ "Rename", "Move" }));
    const std::string third = rig.add({ rig.in("part") });
    rig.host.his("Glue");
    rig.log.clear();
    rig.host.duringUndo = [&] { mute->there = false; };         // it was on the track
    CHECK(rig.book.putBack({ third, second, first }, {}, true) == Refusal::None);
    run(rig.book, rig.host);
    CHECK(rig.host.history.empty() && rig.log == "undo checkBack:volume back:volume readBack:volume " && mute->putBack == 0);
    CHECK(rig.gone(first) && rig.gone(second) && rig.gone(third) && rig.book.peek(third)->undoneHis == (std::vector<std::string>{ "Glue", "Rename", "Move" }));
    CHECK(rig.book.peek(first)->steps[1].back.result == Result::NothingThere);

    Listed stops;                       // after one row of his: it goes on from there
    const std::string a = stops.add({ stops.in("track") });
    stops.host.his("Move");
    const std::string b = stops.add({ stops.in("part") });
    stops.host.his("Glue");
    stops.host.his("Glue");
    stops.host.stopsAfter = 1;
    stops.log.clear();
    CHECK(stops.book.putBack({ b, a }, {}, true) == Refusal::None);
    run(stops.book, stops.host);
    CHECK(stops.gone(a) && stops.gone(b) && stops.host.history.empty() && stops.log == "stops undo ");
    CHECK(stops.book.peek(b)->undoneHis.size() + stops.book.peek(a)->undoneHis.size() == 3);

    Listed plug;                        // the plug-in of an older row is away: it comes back by itself first
    const auto curve = plug.in("curve"), away = script("away");
    const std::string c = plug.add({ curve }), d = plug.add({ away });
    plug.host.his("Move");
    curve->lost = true, curve->there = false;
    away->duringBack = [&] { curve->lost = false, curve->there = true; };
    plug.log.clear();
    CHECK(plug.book.putBack({ d, c }, {}, true) == Refusal::None);
    run(plug.book, plug.host);
    CHECK(plug.log == "checkBack:away back:away readBack:away undo " && plug.gone(c) && plug.gone(d));

    Listed far;                         // out of the history: told before
    const auto bars = far.in("bars");
    bars->alone = false;
    const std::string e = far.add({ bars });
    far.host.his("Move");
    CHECK(far.book.wouldStay({ e }).empty());
    far.host.history.erase(far.host.history.begin());
    CHECK(far.book.wouldStay({ e }).size() == 1 && far.book.wouldStay({ e })[0].step == 0 && bars->putBack == 0);
}

// A step that has taken long ends the UI turn: Cubase has its Idle before the next one, both ways.
void oneTurnEach()
{
    Rig rig;
    const auto first = script("load"), second = script("mute");
    first->duringWrite = [&] { rig.host.steady += kTurnMs; };
    second->duringBack = first->duringWrite;
    rig.propose({ first, second });
    rig.log.clear();
    CHECK(rig.book.apply(rig.id) == Refusal::None && rig.log.find("write:load") != std::string::npos && rig.log.find("write:mute") == std::string::npos);
    CHECK(!rig.book.pump() && rig.log.find("write:mute") != std::string::npos);      // and that was all
    rig.log.clear();
    CHECK(rig.book.putBack(rig.id) == Refusal::None);
    CHECK(rig.log.find("back:mute") != std::string::npos && rig.log.find("back:load") == std::string::npos);
    run(rig.book, rig.host);
    CHECK(rig.get().state == State::PutBack);
}

}  // namespace

void historyTests()
{
    oneTurnEach();
    throughHis();
    aRoundAtOnce();
    ownRowOfCubase();
    whatLiesOnTop();
    sameChangeAnew();
    itsPlaceIsGone();
    aPutBackIsUndone();
    throughBoth();
}

}  // namespace cunductor::edit::test
