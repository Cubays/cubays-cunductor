// {"kind":"audio.import","file":"D:\\Loops\\kick.wav","bar":5,"name":"Kick","musical_mode":false,"as":"$kick","event_as":"$hit"}: onto a new audio track,
// or with "track":"t-.." for "name" onto that one.
// Cubase brings it in by itself, with a row of its own in the Edit History.
#include <cmath>
#include <cstdio>
#include <set>

#include "cunductor/texts.h"
#include "cunductor/audio_event.h"
#include "cunductor/audio_file.h"
#include "cunductor/clean_text.h"
#include "cunductor/edit_history.h"
#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/project.h"
#include "cunductor/routing.h"
#include "cunductor/song_jobs.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/track_version.h"
#include "cunductor/unseen.h"
#include "event_import.h"
#include "event_pieces.h"
#include "his_on_track.h"
#include "list.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMaxShownPath = 200;       // bytes

std::string lengthText(double seconds)
{
    char text[32];
    if (seconds < 60) snprintf(text, sizeof text, "%.1f s", seconds);
    else snprintf(text, sizeof text, "%d min %d s", (int)seconds / 60, (int)seconds % 60);
    return text;
}

// The end of a path says more than its beginning.
std::string tailOf(const std::string& path)
{
    if (path.size() <= kMaxShownPath) return path;
    size_t from = path.size() - kMaxShownPath;
    while (from < path.size() && (path[from] & 0xC0) == 0x80) ++from;
    return "..." + path.substr(from);
}

// Where the track goes to: its output and the sends that are in use.
std::string routing(uint64_t channel)
{
    const auto place = [](const host::Destination& d) { return d.name + ':' + std::to_string(d.bus) + ';'; };
    const std::optional<host::Destination> output = host::outputOf(channel);
    std::string all = output ? place(*output) : std::string(";");
    for (int i = 0; i < host::sendCount(channel); ++i)
        if (const std::optional<host::Send> send = host::readSend(channel, i); send && (send->on || !send->to.name.empty()))
            all += std::to_string(i) + (send->on ? '+' : '-') + place(send->to);
    return all;
}

struct Imported {
    ThingRef track, event;
    std::string file, name;         // the whole path, and the track's name
    AudioFile was;                  // as he was told
    host::Bar bar;
    std::optional<bool> follows;    // the tempo, as the client asks; none = nothing asked
    host::FileTempo tempo() const
    {
        return follows ? (*follows ? host::FileTempo::Follows : host::FileTempo::OwnLength) : was.oneShot ? host::FileTempo::OwnLength : host::FileTempo::AsCubase;
    }
};

std::optional<host::AudioEvent> eventOn(Thing& track)
{
    const std::vector<host::AudioEvent> on = atHand(track) ? host::eventsOf(track.handle) : std::vector<host::AudioEvent>();
    return on.empty() ? std::nullopt : std::optional(on[0]);
}

// What is there afterwards, for the client.
Json whatCame(const Imported& what)
{
    const std::optional<host::AudioEvent> event = readNow(*what.event);
    if (!event) return Json::object();
    const auto rounded = [](double v, double steps) { return std::round(v * steps) / steps; };
    Json j = Json::object().set("event", host::eventId(event->id)).set("seconds", rounded(event->seconds(), 1e3));
    const std::optional<host::AudioClip> clip = host::clipOf(event->id);
    if (!clip) return j;
    j.set("file_seconds", rounded(clip->seconds, 1e3)).set("musical_mode", clip->musical);
    if (!clip->file.empty()) {
        std::error_code ec;
        const bool same = std::filesystem::equivalent(pathOf(clip->file), pathOf(what.file), ec);
        j.set("file", clip->file);
        if (!ec) j.set("copied", !same);
    }
    if (clip->musical && clip->bpm > 0) j.set("bpm", rounded(clip->bpm, 1e2));
    if (what.follows) return j;
    if (clip->musical)
        j.set("about_tempo", "As with an import by hand Cubase has put the file into Musical Mode: it is stretched from its own tempo to that of the project. That suits a loop. Is it a single hit, "
                             "switch it off with {\"kind\":\"audio_clip.set\",\"event\":...,\"musical_mode\":false}.");
    else if (what.was.oneShot)
        j.set("about_tempo", "The file says it is a one-shot, so it keeps its own length. Imported by hand, Cubase would put it into Musical Mode and stretch it to the tempo; \"musical_mode\":true does that.");
    return j;
}

// What comes from the file, whichever track it goes onto.
class ImportStep : public edit::Step {
public:
    ImportStep(Imported what, edit::Description shown, std::shared_ptr<std::vector<ThingRef>> events, std::shared_ptr<SongEdit> edit)
        : what_(std::move(what)), shown_(std::move(shown)), edit_(std::move(edit)), events_(std::move(events)) {}

    edit::Description describe() const override { return shown_; }
    edit::Limits limits() const override { return { 100, 10 * 60 * 1000 }; }    // a long file may have to be converted

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (const Words other = otherBars({ what_.bar }); !other.empty()) return changed(other);
        const std::optional<AudioFile> now = readAudioFile(what_.file);
        if (!now) return changed(say("the file is not there any more"));
        return now->frames == what_.was.frames && now->sampleRate == what_.was.sampleRate ? goes() : changed(say("the file has changed"));
    }
    edit::Progress write() override
    {
        host::Outcome refused;
        job_ = host::importAudio(what_.file, onto(), what_.name, what_.bar.start, what_.tempo(), refused);
        if (!job_) return { refused.later ? edit::Progress::Status::NotNow : edit::Progress::Status::Nothing, refused.why };
        return { edit::Progress::Status::Working, say("Cubase is bringing the file in") };
    }
    edit::Progress resume() override
    {
        if (!job_->done) return { edit::Progress::Status::Working, say("Cubase is bringing the file in") };
        if (!job_->outcome.ok) return { edit::Progress::Status::Nothing, job_->outcome.why };
        came(job_->track);
        return { edit::Progress::Status::Done, {} };
    }
    uint64_t row() override { return row_; }

protected:
    virtual uint64_t onto() const = 0;              // 0 = a new track
    virtual void came(uint64_t track) = 0;
    void eventCame(const std::optional<host::AudioEvent>& now)
    {
        row_ = host::newestRow();
        if (!now) return;
        what_.event->handle = now->id;
        what_.event->visit = host::visit();
        settle(*events_, *what_.event, *now);
        arrive(*what_.event, (int)what_.event->step, true);
    }
    edit::Reading readEvent()
    {
        const std::optional<host::AudioEvent> event = readNow(*what_.event);
        if (!event) return { edit::Result::Applied, std::nullopt, {} };
        remember(*what_.event);
        const std::string length = lengthText(event->seconds());
        const edit::Value now{ event->musical ? say("{0} long, Follow Tempo", length) : say("{0} long", length), {} };
        return { event->musical == what_.follows.value_or(event->musical) ? edit::Result::Applied : edit::Result::DifferentValue, now, {} };
    }

    Imported what_;
    const edit::Description shown_;
    const std::shared_ptr<SongEdit> edit_;
    uint64_t row_ = 0;
    std::optional<bool> there_;             // as last seen

private:
    const std::shared_ptr<std::vector<ThingRef>> events_;
    host::SongJobRef job_;
};

class OntoTrack final : public ImportStep {
public:
    using ImportStep::ImportStep;

    edit::Check check() override
    {
        const edit::Check track = ready(*what_.track, *edit_);
        if (track.verdict == edit::Check::Verdict::Refuse) return track;
        const edit::Check file = ImportStep::check();
        return file.verdict == edit::Check::Verdict::Go ? track : file;
    }
    edit::Progress write() override
    {
        before_.clear();
        for (const host::AudioEvent& e : host::eventsOf(what_.track->handle)) before_.insert(e.id);
        return ImportStep::write();
    }
    std::optional<edit::Reading> readBack() override
    {
        if (!readNow(*what_.event)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("{0} is not in the project any more", say("the audio")) };
        return readEvent();
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        Thing& event = *what_.event;
        if (atHand(event)) there_ = host::readEvent(event.handle) || !piecesOf(event).empty() || (there_ == true && deletedByUs(event));
        return there_;
    }
    edit::Check checkPutBack(bool) override { return there() == false ? nothingThere() : goes(); }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, edit::undoBringsItBack() }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} }; }

private:
    uint64_t onto() const override { return what_.track->handle; }
    void came(uint64_t track) override
    {
        std::optional<host::AudioEvent> now;
        for (const host::AudioEvent& e : host::eventsOf(track))
            if (!before_.contains(e.id) && std::fabs(e.start - what_.bar.start) < host::kSamePlace) now = e;
        eventCame(now);
        there_ = now.has_value();
    }

    std::set<uint64_t> before_;             // the events that were on the track
};

class OntoNewTrack final : public ImportStep {
public:
    using ImportStep::ImportStep;

    std::optional<edit::Reading> readBack() override
    {
        if (what_.track->unsure) return edit::Reading{ edit::Result::Applied, edit::Value{ shorter("the file is in the project, but which track it is on is not certain: another audio track came in at the same moment", say("it is not certain which track the file is on")), {} }, {} };
        if (there() != true) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the new track is not in the project") };
        // As it came: with what his default settings put on a new track.
        left_ = host::readTrackMix(what_.track->handle);
        inserts_ = host::pluginsOf(what_.track->handle).inserts.size();
        routed_ = routing(what_.track->channel);
        print_ = host::printOfTrack(what_.track->handle);
        const std::optional<host::Track> t = host::readTrack(what_.track->handle);
        if (t && t->name != what_.name) {
            what_.name = what_.track->name = t->name;
            return edit::Reading{ edit::Result::DifferentValue, edit::Value{ say("the track is called {0}", what_.name), {} }, {} };
        }
        return readEvent();
    }

    std::vector<Words> alsoGoes() override
    {
        return there() == true && atHand(*what_.track) ? hisOnTrack(what_.track->handle, what_.name, left_, inserts_) : std::vector<Words>();
    }
    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        Thing& track = *what_.track;
        if (!atHand(track)) return there_;
        there_ = host::holdsParts(track.handle) != host::Holds::Gone;
        if (*there_) track.channel = host::channelOf(track.handle);
        return there_;
    }

    // Whatever he has put on it makes it his.
    edit::Check checkPutBack(bool over) override
    {
        Thing& track = *what_.track;
        if (there() == false) return nothingThere();
        if (!atHand(track)) return refuses(whyNotAtHand(track, say("the track")));
        const std::optional<host::Track> t = host::readTrack(track.handle);
        if (!t) return refuses(say("the track is hidden in the track list, so what is on it cannot be seen"));
        Since since;
        if (t->name != what_.name) since.was(say("the track was renamed"));
        const host::TrackPlugins plugins = host::pluginsOf(track.handle);
        if (!plugins.read) since.cannotTell(say("the plug-ins of the track cannot be read"));
        else if (plugins.inserts.size() > inserts_) since.was(say("there is a plug-in on the track now"));
        if (const auto now = host::readTrackMix(track.handle); left_ && now && (now->volume != left_->volume || now->pan != left_->pan || now->mute != left_->mute))
            since.was(say("volume, pan or mute of the track were changed"));
        if (routing(track.channel) != routed_) since.was(say("sends or the output of the track were changed"));
        if (host::versionsOf(track.handle).size() > 1) since.was(say("the track has another version now"));
        const std::optional<uint64_t> print = host::printOfTrack(track.handle);      // all that lies on it
        if (!print_ || !print) since.cannotTell(say("it cannot be read whether there is more on the track now, for example another audio event"));
        else if (*print != *print_) since.was(say("there is more on the track now, or its audio was moved or changed"));
        // Automation and EQ: the core answers only where it knows the track as it was.
        if (host::trackHoldsMore(track.handle) == host::Answer::Yes) since.was(say("there is automation or EQ on the track now"));
        return since.check(over);
    }
    edit::Progress putBack() override
    {
        if (const edit::Check c = edit_->open(); c.verdict != edit::Check::Verdict::Go) return { edit::Progress::Status::Nothing, c.detail };
        const host::Outcome gone = host::deleteTrack(what_.track->handle);
        uint64_t row = 0;
        const edit::Check closed = edit_->close(say("Put back: {0}", shown_.title), row);
        if (!gone.ok) return progressOf(gone);
        return { closed.verdict == edit::Check::Verdict::Go ? edit::Progress::Status::Done : edit::Progress::Status::Nothing, closed.detail };
    }
    std::optional<edit::Reading> readPutBack() override
    {
        return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    uint64_t onto() const override { return 0; }
    void came(uint64_t handle) override
    {
        Thing& track = *what_.track;
        track.handle = handle;
        track.visit = host::visit();
        track.unsure = what_.event->unsure = !handle;
        if (track.unsure) there_ = true;
        else eventCame(eventOn(track));
    }

    std::optional<host::TrackMix> left_;
    size_t inserts_ = 0;
    std::string routed_;
    std::optional<uint64_t> print_;
};

ThingRef newTrack(const std::string& name, TaskDraft& draft)
{
    auto track = std::make_shared<Thing>();
    track->made = true;
    draft.newTracks = true;
    track->type = "audio";
    track->step = draft.step;
    track->name = name;
    track->label = draft.claim("new track " + name) ? say("{0} (new)", name) : say("{0} (new, step {1})", name, draft.step + 1);
    return track;
}

} // namespace

MadeStep audioImport(const Json& args, TaskDraft& draft)
{
    const std::string& file = args["file"].str();
    if (file.empty() || !args["bar"].isInt()) return noStep("bad_step", "It needs \"file\" and \"bar\".");
    if (!args["musical_mode"].isNull() && !args["musical_mode"].isBool()) return noStep("bad_step", "\"musical_mode\" is true or false.");
    if (!draft.song()) return noStep("unavailable", "Tracks cannot be made here: " + host::arrangeMissing() + '.');
    if (!host::songMissing().empty()) return noStep("unavailable", "Audio cannot be brought in here: " + host::songMissing() + '.');
    const std::filesystem::path path = pathOf(file);
    if (!path.is_absolute()) return noStep("bad_file", "\"file\" is the whole path of a WAV or AIFF file on this computer.");
    const std::optional<AudioFile> header = readAudioFile(file);
    if (!header) return noStep("bad_file", "There is no WAV or AIFF file that can be read at that path.");

    const host::Song& song = *draft.song();
    const int64_t bar = args["bar"].intOr(INT64_MIN);
    const std::optional<host::Bar> start = bar >= song.firstBar && bar <= song.lastBar ? draft.bars.number((int)bar) : std::nullopt;
    if (!start || start->start > song.length - host::kSamePlace)
        return noStep("out_of_range", "The project goes from bar " + std::to_string(song.firstBar) + " to bar " + std::to_string(song.lastBar) +
                                          ". The user can make it longer in Project Setup.");
    const auto text = [](const std::filesystem::path& p) {
        const std::u8string s = p.u8string();
        return std::string(s.begin(), s.end());
    };
    const std::string fileName = panel::cleanText(text(path.filename()), kMaxName);
    const bool onto = !args["track"].isNull();
    if (onto && !args["name"].isNull()) return noStep("bad_step", "\"name\" is the name of a new track: leave it out, or leave out \"track\".");
    const Meant there = onto ? trackMeant(args["track"].str(), draft) : Meant{};
    if (onto && !there.thing) return noStep(there.reason, there.why);
    if (onto && there.thing->type != "audio") return noStep("wrong_kind", "An audio file goes on an audio track. " + typeOf(*there.thing) + '.');
    std::string name = args["name"].isNull() ? panel::cleanText(text(path.stem()), kMaxName) : cleanName(args["name"]);
    if (name.empty()) return noStep("bad_name", "The track's \"name\" has 1 to " + std::to_string(kMaxName) + " characters.");

    const ThingRef track = onto ? there.thing : newTrack(name, draft);
    if (std::string why = callIt(args["as"], track, draft); !why.empty()) return noStep("bad_name", std::move(why));
    if (!onto) putInOrder(track, {}, draft);
    Imported what{ track, nullptr, file, name, *header, *start, args["musical_mode"].isNull() ? std::nullopt : std::optional(args["musical_mode"].boolOr(false)) };
    what.event = importedEvent(track, file, start->start, header->seconds(), what.tempo() != host::FileTempo::OwnLength, draft);
    if (std::string why = callIt(args["event_as"], what.event, draft); !why.empty()) return noStep("bad_name", std::move(why));

    edit::Description d;
    d.action = edit::Action::Create;
    d.noun = onto ? say("audio event") : say("audio track");
    d.target = { track->label };
    d.title = onto ? say("Import {0} onto {1} at bar {2}", fileName, track->label, bar) : say("Import {0} onto a new track at bar {1}", fileName, bar);
    if (onto && track->made) d.needs = { track->step };
    d.wanted.text = what.follows.value_or(false) ? say("Follow Tempo") : say("{0} long", lengthText(header->seconds()));
    d.note = say("From {0}", panel::cleanText(tailOf(text(path.parent_path())), 450));
    draft.touches(track);
    draft.touches(what.event);
    std::unique_ptr<edit::Step> step;
    if (onto) step = std::make_unique<OntoTrack>(what, std::move(d), draft.events, draft.edit());
    else step = std::make_unique<OntoNewTrack>(what, std::move(d), draft.events, draft.edit());
    return { std::move(step), {}, [track] { return atHand(*track) ? host::trackId(track->handle) : std::string(); }, {}, {}, {}, {},
             [what] { return whatCame(what); } };
}

} // namespace cunductor::requests
