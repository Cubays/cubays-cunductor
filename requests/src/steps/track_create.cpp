// {"kind":"track.create","type":"instrument","name":"Bass","as":"$bass"}      also "width":"stereo" of an audio track, and one of "above",
// "below" and "folder"
#include <algorithm>
#include <iterator>
#include <utility>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/project.h"
#include "cunductor/sampler.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/track_names.h"
#include "cunductor/unseen.h"
#include "event_thing.h"
#include "his_on_track.h"
#include "list.h"

namespace cunductor::requests {
namespace {

constexpr int kMaxTracks = 32;          // in one task
constexpr std::pair<const char*, host::NewTrack> kTypes[] = {
    { "instrument", host::NewTrack::Instrument }, { "midi", host::NewTrack::Midi }, { "audio", host::NewTrack::Audio }, { "sampler", host::NewTrack::Sampler }, { "group", host::NewTrack::Group },
    { "fx", host::NewTrack::Fx },                 { "vca", host::NewTrack::Vca },   { "folder", host::NewTrack::Folder },
};
constexpr std::pair<const char*, int> kWidths[] = { { "mono", 1 }, { "stereo", 2 }, { "5.1", 6 } };
bool hasOwnFolder(const std::string& type) { return type == "group" || type == "fx" || type == "vca"; }      // Cubase keeps one for them
Words more() { return say("there is more on the track now, for example automation, a send or EQ"); }

Words titleOf(const std::string& type, const std::string& name)
{
    if (type == "instrument") return say("Instrument track {0}", name);
    if (type == "midi") return say("MIDI track {0}", name);
    if (type == "audio") return say("Audio track {0}", name);
    if (type == "sampler") return say("Sampler Track {0}", name);
    if (type == "group") return say("Group track {0}", name);
    if (type == "fx") return say("FX track {0}", name);
    return type == "vca" ? say("VCA track {0}", name) : say("Folder {0}", name);
}

class NewTrack final : public edit::Step {
public:
    NewTrack(ThingRef track, std::string name, std::string width, TrackPlace place, std::shared_ptr<SongEdit> edit)
        : track_(std::move(track)), name_(std::move(name)), width_(std::move(width)), place_(std::move(place)), edit_(std::move(edit)) {}

    edit::Description describe() const override
    {
        edit::Description d;
        d.action = edit::Action::Create;
        d.noun = kindOf(track_->type)->shown();
        d.target = { track_->label };
        d.title = titleOf(track_->type, track_->name);
        d.wanted.text = wordsFor(place_);
        if (!width_.empty()) d.wanted.text = say(texts::kPair, width_ == "mono" ? say("mono") : width_ == "stereo" ? say("stereo") : Words(width_), d.wanted.text);
        if (track_->type == "instrument" && !track_->instrument) d.note = say("No instrument yet");
        if (track_->type == "sampler" && !track_->sampleStep) d.note = say("No sound yet");
        if (track_->type == "fx" && !track_->effect) d.note = say("No effect yet");
        if (track_->type == "vca") d.note = say("No channels connected yet");
        for (const ThingRef& t : { place_.folder, place_.above })
            if (t && t->made && (d.needs.empty() || d.needs[0] != t->step)) d.needs.push_back(t->step);
        return d;
    }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    bool writesAgain() const override { return true; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        for (const ThingRef& t : { place_.folder, place_.above }) {
            if (t && !t->handle) return notYet(*t);
            if (t && !atHand(*t)) return changed(whyNotAtHand(*t, say("the track \"{0}\"", t->name)));
            if (const Words other = t ? otherTrack(*t) : Words(); !other.empty()) return changed(other);
        }
        return goes();
    }
    edit::Progress write() override
    {
        const auto handle = [](const ThingRef& t) { return t ? t->handle : 0; };
        const host::NewTrackAt at{ handle(place_.above), handle(place_.folder), hasOwnFolder(track_->type) && !place_.in.own, channels() };
        const host::Outcome o = host::createTrack(type(), name_, track_->handle, at, &madeFolder_);
        if (o.ok && (place_.in.own || place_.folder || place_.above)) *track_->rowsMoved = true;
        track_->visit = madeIn_ = host::visit();
        return { o.ok ? edit::Progress::Status::Done : edit::Progress::Status::Nothing, o.why };
    }
    std::optional<edit::Reading> readBack() override
    {
        if (there() != true) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the new track is not in the project") };
        left_ = host::readTrackMix(track_->handle);
        if (track_->type == "sampler" && !track_->soundLeft) track_->soundLeft = host::samplerState(track_->handle);
        const std::optional<host::Track> t = host::readTrack(track_->handle);
        if (t && t->name != name_) {
            name_ = t->name;
            return edit::Reading{ edit::Result::DifferentValue, edit::Value{ say("it is called {0}", name_), {} }, {} };
        }
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    std::vector<Words> alsoGoes() override
    {
        if (there() != true || !atHand(*track_)) return {};
        std::vector<Words> his = hisOnTrack(track_->handle, name_, left_, 0);
        if (track_->soundLeft && host::samplerState(track_->handle) != *track_->soundLeft) his.push_back(say("the sampler settings of {0}", name_));
        return his;
    }
    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        if (!atHand(*track_)) return there_;
        there_ = host::holdsParts(track_->handle) != host::Holds::Gone;
        if (*there_) track_->channel = host::channelOf(track_->handle);
        return there_;
    }

    // Whatever he has put on it makes it his.
    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        if (!atHand(*track_)) return refuses(notFoundAgain(say("the track")));
        const std::optional<host::Track> t = host::readTrack(track_->handle);
        if (!t) return refuses(say("what is on the track cannot be read"));
        Since since;
        over_ = over;
        askAgain_ = false;
        if (t->name != name_) since.was(say("the track was renamed"));
        const host::TrackPlugins plugins = host::pluginsOf(track_->handle);
        if (!plugins.read) since.cannotTell(say("the plug-ins of the track cannot be read"));
        else if ((plugins.instrument && track_->type != "sampler") || !plugins.inserts.empty()) since.was(say("there is a plug-in on the track now"));
        if (track_->type == "sampler" && track_->soundLeft && host::samplerState(track_->handle) != *track_->soundLeft) since.was(say("the sampler settings of the track were changed"));
        const std::vector<uint64_t> parts = host::partsOf(track_->handle);
        if (!std::all_of(parts.begin(), parts.end(), [&](uint64_t part) { return ours(part); })) since.was(say("there is a part on the track that is not from this task"));
        const std::vector<host::AudioEvent> audio = host::eventsOf(track_->handle);
        const bool ourAudio = std::all_of(audio.begin(), audio.end(), [&](const host::AudioEvent& e) { return ours(e); });
        if (!ourAudio) since.was(say("there is audio on the track that is not from this task"));
        if (const auto now = host::readTrackMix(track_->handle); left_ && now && (!moved(host::CurveKind::Volume, now->volume == left_->volume) ||
                                                                                  !moved(host::CurveKind::Pan, samePan(left_->pan, now->pan)) || !moved(host::CurveKind::Mute, now->mute == left_->mute)))
            since.was(say("volume, pan or mute of the track were changed"));
        if (track_->isFolder)               // Cubase would delete them with it; those of this task have gone or go first
            if (const std::string inside = hisInside(); !inside.empty()) return refuses(say("there is a track in the folder that is not from this task: {0}", inside));
        if (const std::vector<Words> from = playsInto(track_->handle); !from.empty()) since.was(say("{0} goes to it now", from[0]));
        switch (host::trackHoldsMore(track_->handle)) {
        case host::Answer::No: break;
        case host::Answer::Yes:
            // Curves and audio of this task count for Cubase too. They go before the track does, and then it is asked again.
            askAgain_ = (track_->curvesLeft.empty() || curvesAsLeft(*track_)) && (!track_->curvesLeft.empty() || !audio.empty());
            if (askAgain_ || !ourAudio) break;
            since.was(more());
            break;
        case host::Answer::Unknown:
            // Cubase's answer is against the track as it was made, and that is kept only until another project becomes active.
            since.cannotTell(madeIn_ != host::visit() ? shorter("it cannot be read whether there is more on the track, because another project was active since it was made", say("it cannot be read whether there is more on the track now, for example automation, a send or EQ"))
                                                      : say("it cannot be read whether there is more on the track now, for example automation, a send or EQ"));
        }
        return since.check(over);
    }
    edit::Progress putBack() override
    {
        if (!over_ && askAgain_ && host::trackHoldsMore(track_->handle) == host::Answer::Yes) return { edit::Progress::Status::Nothing, more() };
        const host::Outcome o = host::deleteTrack(track_->handle);
        if (!o.ok || !madeFolder_) return progressOf(o);
        const std::vector<host::TrackNames::Row> rows = host::readTrackNames().rows;      // with nothing in it the folder goes too
        const bool there = std::any_of(rows.begin(), rows.end(), [&](const auto& r) { return r.track == madeFolder_; });
        const bool inUse = std::any_of(rows.begin(), rows.end(), [&](const auto& r) { return r.folder == madeFolder_; });
        return progressOf(there && !inUse ? host::deleteTrack(madeFolder_) : o);
    }
    std::optional<edit::Reading> readPutBack() override
    {
        return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    host::NewTrack type() const
    {
        return std::find_if(std::begin(kTypes), std::end(kTypes), [&](const auto& t) { return track_->type == t.first; })->second;
    }
    int channels() const
    {
        for (const auto& [name, n] : kWidths)
            if (width_ == name) return n;
        return 0;
    }
    std::string hisInside() const
    {
        for (const host::TrackNames::Row& r : host::readTrackNames().rows) {
            if (r.folder != track_->handle) continue;
            const auto is = [&](const std::weak_ptr<Thing>& in) {
                const ThingRef t = in.lock();
                return t && atHand(*t) && t->handle == r.track;
            };
            if (std::none_of(track_->inside.begin(), track_->inside.end(), is)) return r.name;
        }
        return {};
    }

    // A curve of this task moves the value by itself.
    bool moved(host::CurveKind kind, bool same) const
    {
        return same || std::any_of(track_->curvesLeft.begin(), track_->curvesLeft.end(), [kind](const auto& c) { return c.first.kind == kind; });
    }
    // A track without an instrument has no pan yet; the first one gives it one, in the middle, and it stays without the instrument.
    static bool samePan(const std::string& then, const std::string& now) { return then == now || (then.empty() && now == "C"); }

    bool ours(uint64_t part) const
    {
        return std::any_of(track_->parts.begin(), track_->parts.end(), [&](const std::weak_ptr<Thing>& p) {
            const ThingRef t = p.lock();
            return t && atHand(*t) && t->handle == part;
        });
    }

    bool ours(const host::AudioEvent& event) const
    {
        return std::any_of(track_->events.begin(), track_->events.end(), [&](const std::weak_ptr<Thing>& e) {
            const ThingRef t = e.lock();
            return t && atHand(*t) && t->handle == event.id;
        });
    }

    const ThingRef track_;
    std::string name_;
    const std::string width_;               // of an audio track, a word of kWidths
    const TrackPlace place_;
    const std::shared_ptr<SongEdit> edit_;
    uint64_t madeFolder_ = 0;               // Cubase's own for new tracks of that kind, when there was none before
    uint64_t madeIn_ = 0;                   // the host::visit()
    std::optional<bool> there_;             // as last seen
    std::optional<host::TrackMix> left_;
    bool askAgain_ = false;                 // there is more on it, and that can be all from this task
    bool over_ = false;                     // the put back takes what is his too
};

} // namespace

MadeStep trackCreate(const Json& args, TaskDraft& draft)
{
    const std::string& type = args["type"].str();
    if (std::none_of(std::begin(kTypes), std::end(kTypes), [&](const auto& t) { return type == t.first; }))
        return noStep("bad_step", "\"type\" is \"instrument\", \"midi\", \"audio\", \"sampler\", \"group\", \"fx\", \"vca\" or \"folder\".");
    const std::string width = args["width"].isNull() ? type == "audio" ? "stereo" : "" : args["width"].str();
    if (type != "audio" && !args["width"].isNull()) return noStep("bad_step", "Only an audio track has a \"width\" to choose.");
    if (type == "audio" && std::none_of(std::begin(kWidths), std::end(kWidths), [&](const auto& w) { return width == w.first; }))
        return noStep("bad_step", "\"width\" is \"mono\", \"stereo\" or \"5.1\".");
    const std::string name = cleanName(args["name"]);
    if (name.empty()) return noStep("bad_name", "The track needs a \"name\" of 1 to " + std::to_string(kMaxName) + " characters.");
    if (!draft.song()) return noStep("unavailable", "Tracks cannot be made here: " + host::arrangeMissing() + '.');
    if (++draft.tracksMade > kMaxTracks) return noStep("too_many_tracks", "A task makes at most " + std::to_string(kMaxTracks) + " tracks. Leave the rest to a second task.");

    const bool own = hasOwnFolder(type);
    const PlaceMeant place = placeMeant(args, nullptr, { { 0, nullptr, own }, nullptr, nullptr }, draft);
    if (!place.place) return noStep(place.reason, place.why);
    const bool plain = !own && type != "audio" && type != "folder" && !place.place->folder && !place.place->above;
    if (const std::string why = host::placesMissing(); !plain && !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');

    auto track = std::make_shared<Thing>();
    track->made = true;
    draft.newTracks = true;
    track->step = draft.step;
    track->type = type;
    track->midi = type == "midi";
    track->isFolder = type == "folder";
    track->surround = width == "5.1";
    track->rowsMoved = draft.rowsMoved;
    track->name = name;
    // Not to be taken for one that is there already.
    track->label = draft.claim("new track " + name) ? say("{0} (new)", name) : say("{0} (new, step {1})", name, draft.step + 1);
    if (std::string why = callIt(args["as"], track, draft); !why.empty()) return noStep("bad_name", std::move(why));
    putInOrder(track, *place.place, draft);
    draft.touches(track);
    return { std::make_unique<NewTrack>(track, name, width, *place.place, draft.edit()), {}, [track] { return atHand(*track) ? host::trackId(track->handle) : std::string(); }, {}, {}, {} };
}

} // namespace cunductor::requests
