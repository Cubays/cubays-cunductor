// The core's arrange and mixer services through this piece, on a made-up Cubase.
#include "cunductor/edit_history.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/project.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/track_names.h"
#include "cunductor/unseen.h"

#include <cubays/cubays.h>

#include <chrono>
#include <cmath>
#include <stdexcept>

#include "check.h"
#include "internal.h"

using namespace cunductor::host;

namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-6; }

void time()
{
    FakeCubase cubase;
    cubase.signatures[5] = { 3, 4 };
    cubase.signatures[7] = { 6, 8 };
    const auto song = readSong();
    CHECK(song && song->firstBar == 1 && song->lastBar == 100 && song->bpm == 120 && song->fixedTempo && song->beats == 4 && song->unit == 4);
    Bars bars;
    const Bar four = *bars.number(4), three = *bars.number(5), six = *bars.number(7);
    CHECK(near(four.at(2.5), 13.5) && four.has(4.999) && !four.has(5) && !four.has(0.99));
    CHECK(near(three.start, 16) && three.has(3.9) && !three.has(4));
    CHECK(near(six.start, 22) && near(six.at(2), 22.5) && six.has(6.5) && !six.has(7) && near(six.beatAt(24), 5));
    CHECK(!bars.number(0));
    CHECK(bars.around(16)->number == 5 && bars.around(15.99999)->number == 5 && bars.around(15.9)->number == 4 && bars.around(-0.00001)->number == 1);
    CHECK(near(bars.around(23.2)->beatAt(23.2), 3.4));
}

void edits()
{
    FakeCubase cubase;
    const uint64_t vox = cubase.addTrack(CU_TRACK_AUDIO, "Vox");
    const uint64_t song = readSong()->id;
    CHECK(cannotEdit(song).empty() && cannotEdit(song + 1) == "another project is active");
    CHECK(holdsParts(vox) == Holds::NoParts && holdsParts(4711) == Holds::Gone);

    uint64_t track = 0, part = 0, row = 0;
    std::vector<Note> notes = { { 0, 0, 1, 36, 100, 0 }, { 0, 1, 0.5, 48, 90, 9 } };
    CHECK(openEdit(song).ok && createTrack(NewTrack::Midi, "Bass", track).ok && createPart(track, 0, 8, "Line", part).ok && addNotes(part, notes).ok);
    CHECK(readTrack(track) && holdsParts(track) == Holds::Parts);
    CHECK(closeEdit("New bass", row).ok && row && cubase.rows.size() == 1 && cubase.rows[0].title == "New bass");
    cubase.turn();
    CHECK(readTrack(track)->name == "Bass" && readTrack(track)->type == std::string("midi") && readTrack(track)->position == 2);
    const auto p = readPart(partsOf(track).at(0));
    CHECK(p && p->track == track && p->start == 0 && p->end == 8 && p->notes == 2 && p->name == "Line" && !p->locked);
    const std::vector<Note> read = notesOf(part);
    CHECK(read.size() == 2 && read[1].id == notes[1].id && read[1].pitch == 48 && read[1].velocity == 90 && read[1].channel == 9);

    uint64_t found = 0;
    CHECK(findTrack(trackId(track), found) == Found::Yes && found == track && findPart(partId(part), found) == Found::Yes && found == part);
    CHECK(findTrack("t-1-1", found) == Found::OldId && findTrack("bass", found) == Found::UnknownId);

    CHECK(newestRow() == row && historyRows().size() == 1 && historyRows()[0].title == "New bass" && historyRows()[0].done);
    uint64_t second = 0;
    CHECK(openEdit(song).ok && createTrack(NewTrack::Midi, "Vox 2", found).ok && closeEdit("Another", second).ok && newestRow() == second);
    CHECK(undoTo(row).ok && !undoTo(row).ok && !undoTo(row).later && holdsParts(track) == Holds::Gone && !readPart(part));
    CHECK(historyRows().size() == 2 && !historyRows()[0].done && historyRows()[0].id == second && !newestRow());
    cubase.redo();
    cubase.redo();
    cubase.edit("Move", [](FakeCubase&) {});
    CHECK(!undoTo(row).ok && !newestRow() && cubase.rows.size() == 3);
    cubase.undo();
    cubase.undo();
    CHECK(readPart(part) && notesOf(part).size() == 2);
    cubase.turn();

    CHECK(openEdit(song).ok && deletePart(part).ok);        // the first refusal takes all of it back
    const Outcome no = deleteTrack(4711);
    CHECK(!no.ok && no.why == "it is not in the project any more" && !deleteTrack(track).ok);
    CHECK(closeEdit("x", row).why == no.why && row == 0 && readPart(part) && cubase.rows.size() == 1);
    CHECK(openEdit(song).ok && deleteTrack(track).ok);
    CHECK(dropEdit() && readPart(part) && cubase.rows.size() == 1);
    cubase.stuck = true;                                    // Cubase cannot take it back
    CHECK(openEdit(song).ok && createTrack(NewTrack::Midi, "Left", found).ok && !dropEdit());
    CHECK(openEdit(song).ok && !deleteTrack(4711).ok);
    const Outcome left = closeEdit("x", row);
    CHECK(!left.ok && left.left && left.why == no.why);
    cubase.stuck = false;

    cubase.busy = true;
    CHECK(cannotEdit(song).empty() && openEdit(song).why == "a menu, a list or a dialog is open in Cubase" && notNow() == "a menu or a list is open in Cubase");
    CHECK(undoTo(1).later && undoTo(1).why == "a menu, a list or a dialog is open in Cubase" && undoNotNow() == undoTo(1).why);
    cubase.busy = false;
    cubase.typing = true;
    CHECK(undoTo(1).later && undoTo(1).why.en().starts_with("a text field is open") && undoNotNow() == undoTo(1).why && notNow().empty());
    cubase.typing = false;
    const size_t rows = cubase.rows.size();
    CHECK(undoNotNow().empty() && cubase.rows.size() == rows);
    cubase.recording = true;
    CHECK(cannotEdit(song) == "Cubase is recording" && notNow().empty());
}

// What the notes, the parts and the mixer do not show. Whatever is not a clear answer is unknown.
void unseen()
{
    FakeCubase cubase;
    const uint64_t track = cubase.addTrack(CU_TRACK_MIDI, "Keys"), part = cubase.addPart(track, 0, 8, "Line");
    CHECK(partHoldsMore(part) == Answer::No && copiesOf(part) == (Copies{ Answer::No, 1 }) && trackHoldsMore(track) == Answer::No);
    cubase.part(part)->more = cubase.track(track)->more = Answer::Yes;
    cubase.part(part)->copies = { Answer::Yes, 3 };
    cubase.log.clear();
    CHECK(partHoldsMore(part) == Answer::Yes && copiesOf(part) == (Copies{ Answer::Yes, 3 }) && trackHoldsMore(track) == Answer::Yes);
    CHECK(cubase.log == "the part holds more than notes: a controller\nthe track holds more: channel/SendFolder/Slot[0]/Volume/Value\n");
    std::string first;
    CHECK(trackHoldsMore(track, &first) == Answer::Yes && first == "channel/SendFolder/Slot[0]/Volume/Value");
    cubase.part(part)->copies = { Answer::Yes, 0 };
    CHECK(copiesOf(part) == (Copies{ Answer::Yes, 0 }));
    cubase.part(part)->more = cubase.track(track)->more = Answer::Unknown;
    cubase.part(part)->copies = {};
    CHECK(partHoldsMore(part) == Answer::Unknown && copiesOf(part) == Copies() && trackHoldsMore(track) == Answer::Unknown);

    cubase.part(part)->more = cubase.track(track)->more = Answer::No;
    cubase.contentFails = true;
    CHECK(partHoldsMore(part) == Answer::Unknown && copiesOf(part) == Copies() && trackHoldsMore(track) == Answer::Unknown);
    cubase.contentFails = false;
    CHECK(partHoldsMore(4711) == Answer::Unknown && copiesOf(4711) == Copies() && trackHoldsMore(4711) == Answer::Unknown);
    uint64_t made = 0, row = 0;
    CHECK(openEdit(readSong()->id).ok && createTrack(NewTrack::Midi, "New", made).ok && closeEdit("x", row).ok && trackHoldsMore(made) == Answer::Unknown);
    cubase.turn();
    CHECK(trackHoldsMore(made) == Answer::No);

    stop();
    cubase.oldArrange = true;               // a core from before the two
    CHECK(start(table()).empty() && arrangeMissing().empty());
    CHECK(partHoldsMore(part) == Answer::Unknown && copiesOf(part) == Copies() && trackHoldsMore(track) == Answer::Unknown);
}

void mixer()
{
    FakeCubase cubase;
    const uint64_t vox = cubase.addTrack(CU_TRACK_AUDIO, "Vox"), midi = cubase.addTrack(CU_TRACK_MIDI, "Keys");
    MixState s;
    CHECK(channelOf(vox) && !channelOf(4711) && someOutput() && channelName(channelOf(vox)) == "Vox");
    CHECK(readMix(channelOf(vox), MixValue::Volume, s) == MixRead::Ok && s.text == "0.00 dB" && !s.midi);
    CHECK(mixFromText(vox, MixValue::Volume, "-8 dB") == -8 && !mixFromText(vox, MixValue::Volume, "loud"));
    CHECK(mixText(vox, MixValue::Volume, -255) == "-oo" && mixText(vox, MixValue::Volume, -8) == "-8.00 dB" && mixText(midi, MixValue::Volume, 100) == "100");
    CHECK(writeMix(vox, MixValue::Volume, -8, false).how == MixWrite::Done && cubase.channel(vox).volume == -8);
    CHECK(writeMix(vox, MixValue::Volume, 40, false).why == "the value is outside what the fader can do" && cubase.channel(vox).volume == -8);
    CHECK(readMix(midi, MixValue::Pan, s) == MixRead::Ok && s.midi && s.min == -64);
    cubase.channel(vox).twoPans = true;
    CHECK(readMix(vox, MixValue::Pan, s) == MixRead::OtherPanner && readMix(4711, MixValue::Pan, s) == MixRead::Gone);

    cubase.channel(midi).solo = true;
    CHECK(soloIsOn(vox) && readMix(vox, MixValue::Mute, s) == MixRead::Ok && s.mutedBySolo && s.value == 0 && s.text == "Off");
    CHECK(writeMix(vox, MixValue::Mute, 1, false).how == MixWrite::Refused);
    cubase.channel(midi).solo = false;
    cubase.links.push_back({ 4, { midi }, vox });           // the mute of a group and what is routed to it
    CHECK(linkedTo(vox, MixValue::Mute) == std::vector<uint64_t>{ midi } && linkedTo(midi, MixValue::Mute).empty());
    CHECK(writeMix(vox, MixValue::Mute, 1, true).how == MixWrite::OnlyWithOthers && writeMix(vox, MixValue::Mute, 1, false).how == MixWrite::Done);
    CHECK(cubase.channel(midi).mute);
    CHECK(trackOf(vox) == vox && !trackOf(someOutput()));

    // Who cannot stay is the core's answer, whatever kind of channel it is about. A link leaves everybody the choice.
    const uint64_t group = cubase.addTrack(CU_TRACK_GROUP, "Voices"), vca = cubase.addTrack(CU_TRACK_VCA, "VCA"), other = cubase.addTrack(CU_TRACK_GROUP, "Drums");
    cubase.links = { { 7, { vox, midi, other } }, { 4, { vox }, group }, { 1, { vox, midi }, vca } };
    CHECK(linkedTo(vox, MixValue::Volume).size() == 2 && takesAlong(vox, MixValue::Volume).empty() && takesAlong(vox, MixValue::Mute).empty() && takesAlong(other, MixValue::Mute).empty());
    CHECK(takesAlong(group, MixValue::Mute) == std::vector<uint64_t>{ vox } && takesAlong(group, MixValue::Volume).empty() && takesAlong(vca, MixValue::Volume).size() == 2);
    // Routed into it and linked with it, both at once; and a group that is only linked.
    cubase.links = { { 7, { vox, group } }, { 4, { vox, midi }, group } };
    CHECK(takesAlong(group, MixValue::Mute).size() == 2 && takesAlong(group, MixValue::Volume).empty() && takesAlong(vox, MixValue::Mute).empty());
    cubase.links = { { 7, { vox, group } } };
    CHECK(linkedTo(group, MixValue::Mute).size() == 1 && takesAlong(group, MixValue::Mute).empty() && takesAlong(4711, MixValue::Mute).empty());
    cubase.channel(vox).holds = -1;
    CHECK(mixAutomation(vox, MixValue::Volume).curve == Curve::Unknown && !mixAutomation(vox, MixValue::Volume).write);
}

void projectReads()
{
    FakeCubase cubase;
    const uint64_t vox = cubase.addTrack(CU_TRACK_AUDIO, "Vox"), midi = cubase.addTrack(CU_TRACK_MIDI, "Keys");
    cubase.addPart(midi, 0, 4, "A");
    cubase.channel(vox).volume = -6;
    cubase.channel(vox).pan = -20;
    ProjectReader reader{ {} };
    CHECK(reader.turn() == Turn::Done);
    const Project& p = reader.result();
    CHECK(p.song && p.song->lastBar == 100 && p.tracks.size() == 2);
    CHECK(p.tracks[0].mix && p.tracks[0].mix->volume == "-6.00 dB" && p.tracks[0].mix->pan == "L20" && !p.tracks[0].mix->mute && p.tracks[0].parts == -1);
    CHECK(p.tracks[1].parts == 1);

    ProjectReader none{ { "no such name", 2, 1 } }, one{ { "vox" } }, past{ { {}, 9 } };
    CHECK(none.turn() == Turn::Done && none.result().tracks.empty() && !none.result().matching && !none.result().nextRow);
    CHECK(none.result().instead.size() == 2 && none.result().instead[0].name == "Vox" && none.result().instead[1].position == 2);
    CHECK(one.turn() == Turn::Done && one.result().tracks.size() == 1 && one.result().instead.empty());
    CHECK(past.turn() == Turn::Done && past.result().tracks.empty() && past.result().instead.empty());
}

void projectReadsInTurns()
{
    FakeCubase cubase;
    for (const char* name : { "Vox", "Keys", "Bass" }) cubase.addTrack(CU_TRACK_AUDIO, name);
    const auto slow = [&](const ProjectTrack&) { cubase.spent += std::chrono::milliseconds(10); };       // a turn for each
    cubase.asked.clear();
    ProjectReader reader{ {}, slow };
    CHECK(reader.turn() == Turn::Again && reader.turn() == Turn::Again && reader.turn() == Turn::Done);
    CHECK(reader.result().tracks.size() == 3 && cubase.asked["trackListAll"] == 2);       // at the beginning and at the end, not in each turn
    ProjectReader shorter{ {}, slow }, other{ {}, slow };
    CHECK(shorter.turn() == Turn::Again && other.turn() == Turn::Again);
    cubase.tracks.erase(cubase.tracks.begin());      // its row is read already
    CHECK(shorter.turn() == Turn::Again && shorter.turn() == Turn::Changed);
    cubase.addTrack(CU_TRACK_AUDIO, "Vox");          // as many as before
    CHECK(other.turn() == Turn::Again && other.turn() == Turn::Changed);
}

// A track that is back at the end as it was, while its row was read without it.
void projectReadsWhatHeUndoes()
{
    FakeCubase cubase;
    const auto slow = [&](const ProjectTrack&) { cubase.spent += std::chrono::milliseconds(10); };       // a turn for each
    for (const char* name : { "Vox", "Keys", "Bass" }) cubase.addTrack(CU_TRACK_AUDIO, name);
    ProjectReader reader{ {}, slow };
    CHECK(reader.turn() == Turn::Again);
    const FakeCubase::Track keys = cubase.tracks[1];
    cubase.tracks.erase(cubase.tracks.begin() + 1);
    CHECK(reader.turn() == Turn::Changed);
    cubase.tracks.insert(cubase.tracks.begin() + 1, keys);
    ProjectReader again{ {}, slow };
    CHECK(again.turn() == Turn::Again && again.turn() == Turn::Again && again.turn() == Turn::Done && again.result().tracks[1].mix);

    // Switched on on the way: its row says off and has no inserts.
    cubase.tracks[0].disabled = true;
    ProjectReader on{ {}, slow };
    CHECK(on.turn() == Turn::Again);
    cubase.tracks[0].disabled = false;
    CHECK(on.turn() == Turn::Again && on.turn() == Turn::Changed);
    // Off only while its row was read, on only while its row was read.
    for (const bool off : { false, true }) {
        cubase.tracks[1].disabled = off;
        ProjectReader both{ {}, slow };
        CHECK(both.turn() == Turn::Again);
        cubase.tracks[1].disabled = !off;
        CHECK(both.turn() == Turn::Changed);
        cubase.tracks[1].disabled = off;
        ProjectReader left{ {}, slow };
        CHECK(left.turn() == Turn::Again && left.turn() == Turn::Again && left.turn() == Turn::Done && left.result().tracks[1].mix.has_value() == !off);
    }
    cubase.tracks[1].disabled = false;
    // What a row does not depend on may change.
    ProjectReader selected{ {}, slow };
    CHECK(selected.turn() == Turn::Again);
    cubase.tracks[0].selected = true;
    CHECK(selected.turn() == Turn::Again && selected.turn() == Turn::Done);
}

void together()
{
    FakeCubase cubase;
    cubase.addTrack(CU_TRACK_AUDIO, "Vox");
    size_t rows = 0;
    readTogether([&] { rows = cubase.together ? readTrackNames().rows.size() : 0; });
    CHECK(rows == 1 && !cubase.together);
    bool thrown = false;
    try {
        readTogether([] { throw std::runtime_error("x"); });
    } catch (const std::runtime_error&) {
        thrown = true;
    }
    CHECK(thrown && !cubase.together);
}
void togetherOnAnOlderCore()
{
    FakeCubase old;
    old.oldArrange = true;
    CHECK(start(table()).empty());
    bool ran = false;
    readTogether([&] { ran = !old.together; });
    CHECK(ran);
}

// A closed folder with an open one in it, a stack, hidden tracks, and the folder Cubase keeps for the outputs.
void whatHeDoesNotSee()
{
    FakeCubase cubase;
    const uint64_t io = cubase.addTrack(CU_TRACK_FOLDER, "Input/Output"), out = cubase.addTrack(CU_TRACK_GROUP, "Stereo Out");
    const uint64_t drums = cubase.addTrack(CU_TRACK_FOLDER, "Drums"), kick = cubase.addTrack(CU_TRACK_AUDIO, "Kick");
    const uint64_t cymbals = cubase.addTrack(CU_TRACK_FOLDER, "Cymbals"), ride = cubase.addTrack(CU_TRACK_AUDIO, "Ride");
    const uint64_t stack = cubase.addTrack(CU_TRACK_FOLDER, "Stack"), one = cubase.addTrack(CU_TRACK_INSTRUMENT, "Serum 1");
    const uint64_t vocal = cubase.addTrack(CU_TRACK_AUDIO, "In the stack"), two = cubase.addTrack(CU_TRACK_INSTRUMENT, "Serum 2");
    const uint64_t vox = cubase.addTrack(CU_TRACK_AUDIO, "Vox");
    const auto t = [&](uint64_t h) -> FakeCubase::Track& { return *cubase.track(h); };
    t(io).system = t(io).hidden = t(out).system = true;
    t(out).folder = io;
    t(drums).closed = t(stack).closed = t(stack).stack = true;
    t(kick).folder = t(cymbals).folder = drums;
    t(ride).folder = cymbals;
    t(one).folder = t(vocal).folder = t(two).folder = stack;
    t(one).number = 12, t(two).number = 13, t(vox).number = 28;
    t(two).layerOff = t(vox).hidden = true;
    cubase.addPart(stack, 0, 4, "Chords");
    cubase.turn();

    CHECK(readTrack(io)->hidden && readTrack(io)->holds == 1 && readTrack(out)->hidden && readTrack(out)->folder == trackId(io));
    const auto d = readTrack(drums), c = readTrack(cymbals), k = readTrack(kick), r = readTrack(ride), s = readTrack(stack), v = readTrack(vox);
    CHECK(d && d->type == std::string("folder") && d->position == 3 && d->isFolder && d->closed && d->holds == 2 && d->folder.empty() && !d->inClosedFolder && !d->number);
    CHECK(c && c->folder == trackId(drums) && c->holds == 1 && !c->closed && c->inClosedFolder);
    CHECK(k && k->folder == trackId(drums) && k->inClosedFolder && !k->hidden && !k->isFolder && r && r->folder == trackId(cymbals) && r->inClosedFolder);
    CHECK(s && s->type == std::string("instrument_stack") && s->isFolder && s->closed && s->holds == 3 && s->plays.size() == 2);
    CHECK(s->plays[0].id == trackId(one) && s->plays[0].on && s->plays[1].name == "Serum 2" && !s->plays[1].on);
    CHECK(v && v->hidden && !v->inClosedFolder && v->number == 28 && v->position == 11 && v->enabled);
    CHECK(holdsParts(stack) == Holds::Parts && partsOf(stack).size() == 1 && holdsParts(drums) == Holds::NoParts);
    uint64_t found = 0;
    CHECK(findTrack(trackId(ride), found) == Found::Yes && found == ride && pluginsOf(ride).read && readTrackNames().folderOf(ride) == cymbals);

    ProjectReader all{ {} }, find{ { "ride" } };
    CHECK(all.turn() == Turn::Done && all.result().listedTracks == 11 && all.result().outOfSight == 9 && all.result().tracks.size() == 11 && all.result().folders.empty());
    CHECK(find.turn() == Turn::Done && find.result().tracks.size() == 1 && find.result().folders.size() == 2 && find.result().folders[1].id == trackId(cymbals));

    t(kick).selected = true;
    cubase.turn();
    const Context now = readContext();
    CHECK(now.selection == Selection::Track && now.selected.size() == 1 && now.selected[0].id == trackId(kick) && now.selected[0].inClosedFolder);

    t(io).hidden = false;                   // he has it in the list, open
    cubase.turn();
    CHECK(!readTrack(out)->hidden && !readTrack(io)->hidden);
    cubase.tracks.erase(cubase.tracks.begin() + 5);
    cubase.turn();
    CHECK(findTrack(trackId(ride), found) == Found::Gone);
}

void withoutTheServices()
{
    FakeCubase cubase;
    stop();
    cubase.noServices = true;
    CHECK(start(table()).empty());
    CHECK(arrangeMissing().starts_with("the Cubays core cannot") && mixerMissing().starts_with("the Cubays core cannot"));
    CHECK(!readSong() && cannotEdit(1) == arrangeMissing() && !openEdit(1).ok && partHoldsMore(5) == Answer::Unknown && !channelOf(5) && linkedTo(5, MixValue::Volume).empty() && notNow().empty());
}

void theMode()
{
    FakeCubase cubase;
    CHECK(!goesAhead());                // never set
    setGoesAhead(true);
    CHECK(goesAhead() && sharing());
    setGoesAhead(false);
    CHECK(!goesAhead());

    CHECK(watchesHim());                // never set
    static int heard;
    heard = 0;
    onWatchChanged([] { ++heard; });
    table()->settingSetBool(table(), "watchMyChanges", 0);
    settingChanged("watchMyChanges");
    settingChanged("mode");
    CHECK(!watchesHim() && heard == 1 && sharing());
    onWatchChanged(nullptr);
    table()->settingSetBool(table(), "watchMyChanges", 1);
}

} // namespace

void songTests()
{
    time();
    edits();
    unseen();
    mixer();
    projectReads();
    projectReadsInTurns();
    projectReadsWhatHeUndoes();
    together();
    togetherOnAnOlderCore();
    whatHeDoesNotSee();
    withoutTheServices();
    theMode();
}
