// {"kind":"audio.render","from_bar":9,"to_bar":16,"tracks":["t-..","$kick"],"file":"D:\\out\\a.wav"}: a range of the song into a
// WAV file, the whole mix where no tracks are named. It changes nothing in the project, but Cubase stands still meanwhile.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/audio_file.h"
#include "cunductor/clean_text.h"
#include "cunductor/mixdown.h"
#include "cunductor/mixer.h"
#include "cunductor/render_folder.h"
#include "cunductor/song_jobs.h"
#include "cunductor/song_track.h"
#include "cunductor/transport.h"
#include "list.h"
#include "levels.h"
#include "../muted.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

constexpr size_t kNamedInTitle = 3;
Words working() { return shorter("Rendering. Cubase does not answer until it is done", say("Rendering")); }

std::string shortText(const host::SongJob& job, const std::optional<Levels>& levels)
{
    char text[96];
    if (!levels) snprintf(text, sizeof text, "%.1f s, its level was not read", job.seconds);
    else if (levels->silent()) snprintf(text, sizeof text, "%.1f s, silent", job.seconds);
    else snprintf(text, sizeof text, "%.1f s, peak %.1f dB", job.seconds, peakDb(*levels));
    return text;
}

struct Rendered {
    std::vector<ThingRef> tracks;       // empty = the whole mix
    host::Bar first, last;
    double end = 0;                     // not past the project's end
    std::string file;                   // of the client, "" = one in our folder
};

class RenderStep final : public edit::Step {
public:
    RenderStep(Rendered what, edit::Description shown, std::shared_ptr<Json> found) : what_(std::move(what)), shown_(std::move(shown)), found_(std::move(found)) {}
    ~RenderStep() override { *stop_ = true; }      // the future then waits for its thread

    edit::Description describe() const override { return shown_; }
    edit::Limits limits() const override { return { 100, 10 * 60 * 1000 }; }

    edit::Check check() override
    {
        if (const auto now = host::readTransport(); now && now->recording) return refuses(say("Cubase is recording"));
        if (const Words other = otherBars({ what_.first, what_.last }); !other.empty()) return changed(other);
        std::error_code ec;
        if (!what_.file.empty() && std::filesystem::exists(pathOf(what_.file), ec)) return changed(say("there is a file of that name by now"));
        Words waits;
        for (const ThingRef& t : what_.tracks) {
            if (t->unsure) return notYet(*t);
            if (!t->handle) waits = say("whether the new track can be heard");
            else if (const Words other = otherTrack(*t); !other.empty()) return changed(other);
        }
        return waits.empty() ? goes() : edit::Check{ edit::Check::Verdict::Later, edit::Refusal::None, waits };
    }
    edit::Progress write() override
    {
        std::vector<uint64_t> tracks;
        for (const ThingRef& t : what_.tracks) {
            if (!atHand(*t)) return { edit::Progress::Status::Nothing, whyNotAtHand(*t, say("the track \"{0}\"", t->name)) };
            tracks.push_back(t->handle);
        }
        muted_ = whatIsMuted(tracks);
        const std::string file = what_.file.empty() ? host::newRenderPath() : what_.file;
        if (file.empty()) return { edit::Progress::Status::Nothing, say("nothing can be written in the project's folder") };
        host::Outcome refused;
        job_ = host::render(what_.first.start, what_.end, tracks, file, refused);
        if (!job_) return { refused.later ? edit::Progress::Status::NotNow : edit::Progress::Status::Nothing, whyNot(refused) };
        return { edit::Progress::Status::Working, working() };
    }
    edit::Progress resume() override
    {
        if (!job_->done) return { edit::Progress::Status::Working, working() };
        if (!job_->outcome.ok) return { edit::Progress::Status::Nothing, whyNot(job_->outcome) };
        levels_ = std::async(std::launch::async, [file = job_->file, stop = stop_] { return measureLevels(file, *stop); });
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        if (!levels_.valid() || levels_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return std::nullopt;
        const std::optional<Levels> levels = levels_.get();
        Json found = Json::object().set("file", job_->file).set("seconds", std::round(job_->seconds * 1000) / 1000)
                         .set("sample_rate", job_->sampleRate).set("channels", job_->channels);
        if (levels) found.set("peak_db", decibels(levels->peak)).set("rms_db", decibels(levels->rms)).set("silent", levels->silent());
        if (levels && levels->silent() && !muted_.empty()) found.set("silent_because", muted_.en());
        if (!levels) found.set("level", "could not be read");
        if (levels && !levels->silent() && clips(peakDb(*levels))) found.set("clipping", kClips);
        if (job_->mutedTracks) found.set("muted_tracks_left_out", job_->mutedTracks);
        if (!job_->others.empty()) found.set("also_heard", alsoHeard(job_->others));
        std::string kept = "The file stays there until it is deleted.";
        if (host::isRender(job_->file)) kept = "This file is in the listening cache. Cunductor removes cached renders older than a week.";
        *found_ = std::move(found.set("kept", std::move(kept)));
        return edit::Reading{ edit::Result::Applied, edit::Value{ shortText(*job_, levels), {} }, {} };
    }

    // Nothing of the project is changed, so there is nothing to take back.
    edit::Check checkPutBack(bool) override { return nothingThere(); }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, {} }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ edit::Result::Applied, std::nullopt, {} }; }

private:
    // Read before Cubase begins, but told only of a silence: automation can take the mute off on the way.
    static Words whatIsMuted(const std::vector<uint64_t>& tracks)
    {
        std::vector<uint64_t> channels;
        for (const uint64_t t : tracks) channels.push_back(host::channelOf(t));
        if (channels.empty())
            if (const std::vector<uint64_t> outputs = host::outputs(); !outputs.empty()) channels = { outputs.front() };
        if (Words output = mutedOutput(channels, true); !output.empty()) return output;
        Words first;
        for (const uint64_t c : channels) {
            Words way = mutedOnTheWay(c);
            if (way.empty()) return {};
            if (first.empty()) first = std::move(way);
        }
        return first;
    }
    // Cubase mutes the tracks of a muted group or output along, and the core sees only them.
    Words whyNot(const host::Outcome& o) const
    {
        return !muted_.empty() && o.why == say("every named track is muted, there would be nothing to hear") ? muted_ : o.why;
    }

    const Rendered what_;
    const edit::Description shown_;
    const std::shared_ptr<Json> found_;
    const std::shared_ptr<std::atomic<bool>> stop_ = std::make_shared<std::atomic<bool>>(false);
    host::SongJobRef job_;
    Words muted_;
    std::future<std::optional<Levels>> levels_;
};

} // namespace

MadeStep audioRender(const Json& args, TaskDraft& draft)
{
    const int64_t from = args["from_bar"].intOr(INT64_MIN), to = args["to_bar"].intOr(INT64_MIN);
    if (!args["from_bar"].isInt() || !args["to_bar"].isInt() || to < from) return noStep("bad_step", "It needs \"from_bar\" and \"to_bar\", the last bar included.");
    if (!draft.song() || !host::songMissing().empty())
        return noStep("unavailable", "Nothing can be rendered here: " + (host::songMissing().empty() ? host::arrangeMissing() : host::songMissing()) + '.');
    const host::Song& song = *draft.song();
    if (from < song.firstBar || to > song.lastBar)
        return noStep("out_of_range", "The project goes from bar " + std::to_string(song.firstBar) + " to bar " + std::to_string(song.lastBar) + '.');
    const std::optional<host::Bar> first = draft.bars.number((int)from), last = draft.bars.number((int)to);
    if (!first || !last) return noStep("out_of_range", "Cubase does not know that bar.");

    Rendered what{ {}, *first, *last, std::min(last->start + last->length, song.length), args["file"].str() };
    std::string names;
    std::vector<size_t> needs;
    for (const Json& j : args["tracks"].items()) {
        const Meant track = trackMeant(j.str(), draft);
        if (!track.thing) return noStep(track.reason, track.why);
        const ThingRef& t = track.thing;
        if ((t->made && !kindOf(t->type)->signal) || t->midi || (t->handle && !host::channelOf(t->handle)))
            return noStep("wrong_kind", '"' + t->name + "\" makes no sound of its own. Name the instrument, audio, group or FX track it is heard through.");
        what.tracks.push_back(t);
        names += (names.empty() ? "" : ", ") + t->name;
        if (t->made) needs.push_back(t->step);
    }
    if (!what.file.empty()) {
        const std::filesystem::path path = pathOf(what.file);
        std::error_code ec;
        const std::string type = path.extension().string();
        if (!path.is_absolute() || _stricmp(type.c_str(), ".wav") || !std::filesystem::is_directory(path.parent_path(), ec) || std::filesystem::exists(path, ec))
            return noStep("bad_file", "\"file\" is the whole path of a new .wav file, in a folder that is there. Cunductor never writes over a file.");
    } else if (!host::projectHasFolder()) {
        return noStep("bad_folder", "The project has no folder yet. Save it first or give the full path of a new WAV file using the file argument.");
    }

    edit::Description d;
    d.action = edit::Action::Create;
    d.noun = say("audio file");
    d.keeps = true;
    d.needs = std::move(needs);
    d.target = { say("Render") };
    const auto seconds = secondsAt(what.end, draft), begins = secondsAt(first->start, draft);
    const Words about = seconds && begins ? say("about {0} s", std::max(1ll, std::llround(*seconds - *begins))) : Words();
    const Words of = what.tracks.empty() ? say("whole mix") : what.tracks.size() > kNamedInTitle ? plural((int64_t)what.tracks.size(), say("track")) : Words(panel::cleanText(names, 120));
    d.title = say("Render {0}, {1}", barRange((int)from, (int)to), about.empty() ? of : say(texts::kPair, of, about));
    d.wanted.text = what.file.empty() ? say("a new file in the project's Audio/Cunductor folder") : say("a new file, {0}", panel::cleanText(what.file, 150));
    d.brief = about;

    auto found = std::make_shared<Json>();
    return { std::make_unique<RenderStep>(std::move(what), std::move(d), found), {}, {}, {}, {}, {}, {}, [found] { return *found; } };
}

} // namespace cunductor::requests
