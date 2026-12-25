// {"kind":"audio.export","from_bar":1,"to_bar":32,"tracks":["t-..","$kick"],"mix":true,"mix_name":"Song","tail_seconds":3,"folder":"D:\\out"}: Cubase's own
// export, a WAV file for each track, all from the same start and equally long. It changes nothing in the project, but Cubase stands
// still meanwhile.
#include <atomic>
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <future>

#include "cunductor/audio_file.h"
#include "cunductor/clean_text.h"
#include "cunductor/host.h"
#include "cunductor/counted.h"
#include "cunductor/mixdown.h"
#include "cunductor/mixer.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "cunductor/transport.h"
#include "levels.h"
#include "list.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

constexpr size_t kNamedInTitle = 3;
constexpr double kMostTail = 600;       // seconds
constexpr size_t kLongestName = 100;
Words working() { return shorter("Exporting. Cubase does not answer until it is done", say("Exporting")); }

struct Exported {
    std::vector<ThingRef> tracks;
    uint64_t output = 0;                // the mix as one more file, 0 = not wanted
    host::Bar first, last;
    std::string name;                   // of the new folder, where the client names none
    host::Mixdown how;                  // without the channels
};

using AllLevels = std::vector<std::optional<Levels>>;

Words shortText(const host::MixdownJob& job, const AllLevels& levels)
{
    size_t silent = 0;
    for (const auto& l : levels) silent += l && l->silent();
    char seconds[32];
    snprintf(seconds, sizeof seconds, "%.1f", job.files.front().seconds);
    const Words files = say("{0} of {1} s", plural((int64_t)job.files.size(), say("audio file")), seconds);
    return silent ? say("{0}, {1} silent", files, silent) : files;
}

class ExportStep final : public edit::Step {
public:
    ExportStep(Exported what, edit::Description shown, std::shared_ptr<Json> found) : what_(std::move(what)), shown_(std::move(shown)), found_(std::move(found)) {}
    ~ExportStep() override { *stop_ = true; }      // the future then waits for its thread

    edit::Description describe() const override { return shown_; }
    edit::Limits limits() const override { return { 100, 30 * 60 * 1000 }; }

    edit::Check check() override
    {
        if (const auto now = host::readTransport(); now && now->recording) return refuses(say("Cubase is recording"));
        if (const Words other = otherBars({ what_.first, what_.last }); !other.empty()) return changed(other);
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
        host::Mixdown how = what_.how;
        for (const ThingRef& t : what_.tracks) {
            if (!atHand(*t)) return { edit::Progress::Status::Nothing, whyNotAtHand(*t, say("the track \"{0}\"", t->name)) };
            how.channels.push_back(host::channelOf(t->handle));
        }
        if (what_.output) how.channels.push_back(what_.output);
        if (how.folder.empty()) how.folder = host::newMixdownFolder(what_.name);
        if (how.folder.empty()) return { edit::Progress::Status::Nothing, say("nothing can be written in the project's folder") };
        folder_ = how.folder;
        host::Outcome refused;
        job_ = host::mixdown(how, refused);
        if (!job_) return { refused.later ? edit::Progress::Status::NotNow : edit::Progress::Status::Nothing, refused.why };
        return { edit::Progress::Status::Working, working() };
    }
    edit::Progress resume() override
    {
        if (!job_->done) return { edit::Progress::Status::Working, working() };
        if (!job_->outcome.ok) return { edit::Progress::Status::Nothing, job_->outcome.why };
        levels_ = std::async(std::launch::async, [job = job_, stop = stop_] {
            AllLevels all;
            for (const host::MixdownFile& f : job->files) all.push_back(measureLevels(f.file, *stop));
            return all;
        });
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        if (!levels_.valid() || levels_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return std::nullopt;
        const AllLevels levels = levels_.get();
        Json files = Json::array();
        for (size_t i = 0; i < job_->files.size(); ++i) {
            const host::MixdownFile& f = job_->files[i];
            Json one = Json::object();
            if (i < what_.tracks.size()) one.set("track", host::trackId(what_.tracks[i]->handle)).set("name", what_.tracks[i]->name);
            else one.set("name", mixName());
            one.set("file", f.file).set("channels", f.channels);
            if (const auto& l = levels[i]) {
                one.set("peak_db", decibels(l->peak)).set("rms_db", decibels(l->rms)).set("silent", l->silent());
                if (!l->silent() && clips(peakDb(*l))) one.set("clipping", kClips);
            } else one.set("level", "could not be read");
            files.push(std::move(one));
        }
        const host::MixdownFile& any = job_->files.front();
        *found_ = Json::object().set("folder", folder_).set("files", std::move(files)).set("seconds", std::round(any.seconds * 1000) / 1000)
                      .set("sample_rate", any.sampleRate).set("bits", any.bits);
        if (what_.how.heard == host::Heard::Groups)
            found_->set("mixer_history", "Cubase may have added a row there for the volume of an output that is not at 0 dB. Nothing has changed: do not undo it.");
        return edit::Reading{ edit::Result::Applied, edit::Value{ shortText(*job_, levels), {} }, {} };
    }

    // Nothing of the project is changed, so there is nothing to take back.
    edit::Check checkPutBack(bool) override { return nothingThere(); }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, {} }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ edit::Result::Applied, std::nullopt, {} }; }

private:
    std::string mixName() const { return what_.how.lastName.empty() ? host::channelName(what_.output) : what_.how.lastName; }

    const Exported what_;
    const edit::Description shown_;
    const std::shared_ptr<Json> found_;
    const std::shared_ptr<std::atomic<bool>> stop_ = std::make_shared<std::atomic<bool>>(false);
    std::string folder_;
    host::MixdownRef job_;
    std::future<AllLevels> levels_;
};

// Of the client's own a file can be made as it is; the project's gets one that can.
bool badInName(char c) { return (unsigned char)c < 32 || strchr("<>:\"/\\|?*", c); }
bool goodName(const std::string& s)
{
    return !s.empty() && s.size() <= kLongestName && std::none_of(s.begin(), s.end(), badInName) && s.front() != ' ' && s.back() != ' ' && s.back() != '.';
}
std::string nameOfMix()
{
    std::string s = panel::cleanText(host::projectName(), kLongestName - 4);
    std::replace_if(s.begin(), s.end(), badInName, '_');
    return goodName(s) ? s : std::string();
}

std::optional<host::Heard> heardAs(const std::string& name)
{
    if (name.empty() || name == "channel") return host::Heard::Channel;
    if (name == "dry") return host::Heard::Dry;
    if (name == "groups") return host::Heard::Groups;
    if (name == "output") return host::Heard::Mix;
    return std::nullopt;
}

} // namespace

MadeStep audioExport(const Json& args, TaskDraft& draft)
{
    const int64_t from = args["from_bar"].intOr(INT64_MIN), to = args["to_bar"].intOr(INT64_MIN);
    if (!args["from_bar"].isInt() || !args["to_bar"].isInt() || to < from) return noStep("bad_step", "It needs \"from_bar\" and \"to_bar\", the last bar included.");
    for (const std::string& missing : { draft.song() ? std::string() : host::arrangeMissing(), host::songMissing(), host::mixdownMissing() })
        if (!missing.empty()) return noStep("unavailable", "Nothing can be exported here: " + missing + '.');
    const host::Song& song = *draft.song();
    if (from < song.firstBar || to > song.lastBar)
        return noStep("out_of_range", "The project goes from bar " + std::to_string(song.firstBar) + " to bar " + std::to_string(song.lastBar) + '.');
    const std::optional<host::Bar> first = draft.bars.number((int)from), last = draft.bars.number((int)to);
    if (!first || !last) return noStep("out_of_range", "Cubase does not know that bar.");

    Exported what{ {}, 0, *first, *last, {}, {} };
    std::string names;
    std::vector<size_t> needs;
    for (const Json& j : args["tracks"].items()) {
        const Meant track = trackMeant(j.str(), draft);
        if (!track.thing) return noStep(track.reason, track.why);
        const ThingRef& t = track.thing;
        if ((t->made && !kindOf(t->type)->signal) || t->midi || (t->handle && !host::channelOf(t->handle)))
            return noStep("wrong_kind", '"' + t->name + "\" makes no sound of its own. Name the instrument, audio, group or FX track it is heard through.");
        if (std::find(what.tracks.begin(), what.tracks.end(), t) != what.tracks.end()) return noStep("twice", '"' + t->name + "\" is there twice.");
        what.tracks.push_back(t);
        names += (names.empty() ? "" : ", ") + t->name;
        if (t->made) needs.push_back(t->step);
    }
    if (args["mix"].boolOr(false)) {
        const std::vector<uint64_t> outputs = host::outputs();
        if (outputs.empty()) return noStep("wrong_kind", "The project has no output.");
        what.output = outputs.front();
        std::string& name = what.how.lastName;
        name = args["mix_name"].str();
        if (name.empty()) name = nameOfMix();
        else if (!goodName(name)) return noStep("bad_step", "\"mix_name\" is the name of a file without \".wav\" and without a folder, at most 100 characters and none of <>:\"/\\|?*.");
        names += (names.empty() ? "" : ", ") + (name.empty() ? host::channelName(what.output) : name);
    }
    const size_t count = what.tracks.size() + (what.output != 0);
    if (!count) return noStep("bad_step", "It needs \"tracks\", or \"mix\": true for the whole mix.");

    host::Mixdown& how = what.how;
    how.start = first->start;
    how.end = std::min(last->start + last->length, song.length);
    how.tail = args["tail_seconds"].numberOr(0);
    how.bits = (int)args["bits"].intOr(24);
    how.sampleRate = (int)args["sample_rate"].intOr(0);
    const std::optional<host::Heard> heard = heardAs(args["effects"].str());
    if (!heard) return noStep("bad_step", "\"effects\" is one of: channel, dry, groups, output.");
    how.heard = *heard;
    if (!(how.tail >= 0 && how.tail <= kMostTail)) return noStep("bad_step", "\"tail_seconds\" is from 0 to 600.");
    if (how.bits != 16 && how.bits != 24 && how.bits != 32) return noStep("bad_step", "\"bits\" is 16, 24 or 32.");
    if (how.sampleRate && (how.sampleRate < 8000 || how.sampleRate > 384000)) return noStep("bad_step", "\"sample_rate\" is from 8000 to 384000.");

    what.name = "Stems bars " + std::to_string(from) + "-" + std::to_string(to);
    how.folder = args["folder"].str();
    std::error_code ec;
    if (!how.folder.empty()) {
        const std::filesystem::path path = pathOf(how.folder);
        if (!path.is_absolute() || !(std::filesystem::is_directory(path, ec) || std::filesystem::is_directory(path.parent_path(), ec)))
            return noStep("bad_folder", "\"folder\" is the whole path of a folder, or of a new one inside a folder that is there.");
    } else if (!host::projectHasFolder()) return noStep("bad_folder", "The project has no folder yet, so \"folder\" is needed: the whole path of where the files go.");

    edit::Description d;
    d.action = edit::Action::Create;
    d.noun = say("audio file");
    d.count = (int32_t)count;
    d.keeps = true;
    d.needs = std::move(needs);
    d.target = { say("Export") };
    const auto seconds = secondsAt(how.end, draft), begins = secondsAt(first->start, draft);
    const Words about = seconds && begins ? say("about {0} s", std::max(1ll, std::llround(*seconds - *begins + how.tail))) : Words();
    const Words of = count > kNamedInTitle ? plural((int64_t)count, say("audio file")) : Words(panel::cleanText(names, 120));
    d.title = say("Export {0}, {1}", barRange((int)from, (int)to), about.empty() ? of : say(texts::kPair, of, about));
    d.wanted.text = how.folder.empty() ? say("a new folder in \"Mixdown\" of the project") : say("new files in {0}", panel::cleanText(how.folder, 150));
    d.brief = about;

    auto found = std::make_shared<Json>();
    return { std::make_unique<ExportStep>(std::move(what), std::move(d), found), {}, {}, {}, {}, {}, {}, [found] { return *found; } };
}

} // namespace cunductor::requests
