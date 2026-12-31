#include "sampler_step.h"

#include <algorithm>
#include <functional>
#include <utility>

#include "curve_read.h"
#include "cunductor/counted.h"
#include "cunductor/render_folder.h"
#include "cunductor/texts.h"
#include "in_place.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

using S = edit::Progress::Status;

// Thing::soundLeft is all that is on the track as the steps of this task have left it. Each of them goes on from there; when he has
// changed something in between, it stays as it was, and then every step of the task can tell that he has.
class OnSampler : public edit::Step {
public:
    OnSampler(ThingRef track, edit::Description what, std::shared_ptr<SongEdit> edit) : track_(std::move(track)), what_(std::move(what)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return what_; }
    edit::Limits limits() const override { return { track_->handle ? host::samplerSettleMs(track_->handle) : 100, 60'000 }; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    bool writesAgain() const override { return true; }
    void undone() override { in_.undone(); }
    void putBackUndone(bool undone) override
    {
        in_.putBack(!undone);
        if (atHand(*track_)) track_->soundLeft = host::samplerState(track_->handle);
    }
    // Undo of an older sound takes along what he has set on this one since.
    std::vector<Words> alsoGoes() override
    {
        if (there() != true || !atHand(*track_) || asLeft()) return {};
        return { say("the sampler settings of {0}", track_->name) };
    }

protected:
    std::string state() const { return host::samplerState(track_->handle); }
    bool asLeft() const { return track_->soundLeft && *track_->soundLeft == state(); }
    // What a write before left behind was taken back.
    void startOver()
    {
        if (std::exchange(track_->soundOpened, edit_->opened()) != edit_->opened()) track_->soundLeft.reset();
    }
    edit::Progress change(const std::function<host::Outcome()>& write)
    {
        const bool ours = !track_->soundLeft || asLeft();
        const host::Outcome o = write();
        if (o.ok && ours) track_->soundLeft = state();
        return progressOf(o);
    }

    const ThingRef track_;
    const edit::Description what_;
    const std::shared_ptr<SongEdit> edit_;
    InPlace in_{ edit_ };
};

class SampleStep final : public OnSampler {
public:
    SampleStep(SampleChange c, edit::Description what, std::shared_ptr<SongEdit> edit) : OnSampler(std::move(c.track), std::move(what), std::move(edit)), c_(std::move(c)) {}

    Words onlyByUndo() override { return before_.empty() ? edit::undoBringsItBack() : Words(); }

    edit::Check check() override
    {
        if (const edit::Check c = ready(*track_, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        const std::optional<host::SamplerSound> now = host::samplerSound(track_->handle);
        if (!now) return refuses(say("the sound of the Sampler Track cannot be read"));
        if (now->file != c_.old) return changed(say("the track has another sound now"));
        const std::optional<AudioFile> file = readAudioFile(c_.file);
        if (!file) return changed(say("the file is not there any more"));
        return file->frames == c_.was.frames && file->sampleRate == c_.was.sampleRate ? goes() : changed(say("the file has changed"));
    }
    edit::Progress write() override
    {
        startOver();
        if (plays_.empty()) plays_ = c_.copied ? host::projectCopy(c_.file, true) : c_.file;
        if (plays_.empty()) return { S::Nothing, say("nothing can be written in the project's folder") };
        before_ = state();
        const edit::Progress p = change([&] { return host::loadSampler(track_->handle, plays_); });
        if (p.status == S::Done) in_.written(), left_ = file();
        // Cubase has paused its audio, as it does for a moment after a track was made; it goes on between two turns.
        if (p.status == S::NotNow && ++tries_ >= kTries) return { S::Nothing, p.detail };
        return p;
    }
    std::optional<edit::Reading> readBack() override
    {
        const std::string now = file();
        const bool applied = now == left_ && sameOnDisk(now, plays_);
        if (applied && c_.copied) *c_.copied = plays_;
        return edit::Reading{ applied ? edit::Result::Applied : edit::Result::NotConfirmed, edit::Value{ nameOfFile(now), {} }, {} };
    }
    std::optional<bool> there() override
    {
        if (!atHand(*track_)) return in_.still();
        const std::string now = file();
        return in_.see(now == left_ ? std::optional(true) : now == c_.old ? std::optional(false) : std::nullopt);
    }
    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        if (!atHand(*track_)) return refuses(whyNotAtHand(*track_, say("the track")));
        if (asLeft()) return goes();
        const std::string now = file();
        const Words what = now == left_ ? say("the sampler settings of the track were changed") : say("the track has another sound now");
        return withHis(over ? goes() : refuses(what, edit::Refusal::HasChanged), { nameOfFile(now), {} }, [now] { return Json::object().set("file", now).dump(); });
    }
    edit::Progress putBack() override
    {
        const edit::Progress p = change([&] { return host::setSamplerState(track_->handle, before_); });
        if (p.status == S::Done) in_.putBack();
        return p;
    }
    std::optional<edit::Reading> readPutBack() override
    {
        return edit::Reading{ file() == c_.old ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    std::string file() const
    {
        const std::optional<host::SamplerSound> now = host::samplerSound(track_->handle);
        return now ? now->file : std::string();
    }

    static constexpr int kTries = 10;           // edit::kRetryMs apart

    const SampleChange c_;
    int tries_ = 0;
    std::string plays_;
    std::string before_, left_;     // left_: the file as the plug-in itself writes its path, it is not always the text it was given
};

class SettingsStep final : public OnSampler {
public:
    SettingsStep(ThingRef track, std::vector<SamplerChange> values, edit::Description what, std::shared_ptr<SongEdit> edit)
        : OnSampler(std::move(track), std::move(what), std::move(edit)), values_(std::move(values)) {}

    edit::Check check() override
    {
        if (const edit::Check c = ready(*track_, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        const std::vector<double> now = look();
        if (now.empty()) return { edit::Check::Verdict::Refuse, edit::Refusal::Unreadable, {} };
        for (size_t i = 0; i < now.size(); ++i) {
            if (values_[i].seen && !same(i, now[i], *values_[i].seen)) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
            if (values_[i].curve && curveMoves(*values_[i].curve)) return refuses(say("a curve moves this parameter now"));
        }
        return goes();
    }
    edit::Progress write() override
    {
        startOver();
        was_ = look();
        before_ = state();
        host::SamplerValues to;
        for (const SamplerChange& v : values_) to.push_back({ v.name->control, v.wanted });
        const edit::Progress p = change([&] { return host::setSampler(track_->handle, to); });
        if (p.status != S::Done) return p;
        in_.written();
        left_ = look();
        after_ = state();
        return p;
    }
    std::optional<edit::Reading> readBack() override
    {
        const std::vector<double> now = look();
        if (now.empty()) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        bool all = true;
        for (size_t i = 0; i < now.size(); ++i) all &= same(i, now[i], values_[i].wanted);
        return edit::Reading{ all ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ textOf(now), {} }, {} };
    }
    std::optional<bool> there() override
    {
        const std::vector<double> now = atHand(*track_) ? look() : std::vector<double>();
        if (now.empty() || left_.empty()) return in_.still();
        bool ours = false, away = false;
        for (size_t i = 0; i < now.size(); ++i) {
            const bool isBack = same(i, now[i], was_[i]);
            ours |= !isBack && same(i, now[i], left_[i]);
            away |= !isBack;
        }
        return in_.see(ours ? std::optional(true) : away ? std::nullopt : std::optional(false));
    }
    // What he has moved since stays, the rest goes back; agreed, all goes back.
    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        if (!atHand(*track_)) return refuses(whyNotAtHand(*track_, say("the track")));
        const std::vector<double> now = look();
        if (now.empty()) return refuses(say("the sound of the Sampler Track cannot be read"));
        back_.clear();
        whole_ = state() == after_;
        size_t away = 0, his = 0;
        Words stays, shown;
        for (size_t i = 0; i < now.size(); ++i) {
            const Curve curve = values_[i].curve ? curveAt(*values_[i].curve) : Curve::No;
            if (curve == Curve::Moves) return refuses(underCurve());
            if (same(i, now[i], was_[i])) continue;
            ++away;
            const bool ours = same(i, now[i], left_[i]) || curve == Curve::Rests;
            if (ours || over) back_.push_back({ values_[i].name->control, was_[i] });
            if (ours) continue;
            ++his;
            const Words name = values_[i].name->name, text = name + Words(" ") + samplerText(*values_[i].name, now[i]);
            stays = stays.empty() ? name : say(texts::kComma, stays, name);
            shown = shown.empty() ? text : say(texts::kPair, shown, text);
        }
        if (!away) return nothingThere();
        const auto found = [&](edit::Check c) { return his ? withHis(std::move(c), { shown, {} }) : c; };
        if (!over && his == away) return found({ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} });
        partly_ = his && !over;
        return found(goes(partly_ ? leftAlone(stays, his) : Words()));
    }
    edit::Progress putBack() override
    {
        // The whole state also has the bends of an envelope he has drawn.
        const edit::Progress p = change([&] { return whole_ ? host::setSamplerState(track_->handle, before_) : host::setSampler(track_->handle, back_); });
        if (p.status == S::Done) in_.putBack();
        return p;
    }
    std::optional<edit::Reading> readPutBack() override
    {
        const std::vector<double> now = look();
        if (now.empty()) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        bool all = true;
        for (const auto& [control, value] : back_) {
            const size_t i = (size_t)(std::find_if(values_.begin(), values_.end(), [&, c = control](const SamplerChange& v) { return v.name->control == c; }) - values_.begin());
            all &= same(i, now[i], value);
        }
        return edit::Reading{ !all ? edit::Result::NotConfirmed : partly_ ? edit::Result::Partly : edit::Result::Applied, edit::Value{ textOf(now), {} }, {} };
    }

private:
    bool same(size_t i, double a, double b) const { return sameSampler(*values_[i].name, a, b); }
    // All of them, or none when one cannot be read.
    std::vector<double> look() const
    {
        std::vector<double> all;
        for (const SamplerChange& v : values_) {
            const std::optional<double> now = host::samplerValue(track_->handle, v.name->control);
            if (!now) return {};
            all.push_back(*now);
        }
        return all;
    }
    Words textOf(const std::vector<double>& now) const
    {
        std::vector<SamplerChange> all = values_;
        for (size_t i = 0; i < all.size(); ++i) all[i].wanted = now[i];
        return listed(all, false);
    }

    const std::vector<SamplerChange> values_;
    std::vector<double> was_, left_;                // what the write found, and what it left
    std::string before_, after_;                    // the same of everything
    host::SamplerValues back_;
    bool whole_ = false, partly_ = false;
};

} // namespace

Words listed(const std::vector<SamplerChange>& values, bool old)
{
    Words all;
    for (const SamplerChange& v : values) {
        if (old && !v.seen) continue;
        const Words one = Words(v.name->name) + Words(" ") + samplerText(*v.name, old ? *v.seen : v.wanted);
        all = all.empty() ? one : say(texts::kPair, all, one);
    }
    return all;
}

std::unique_ptr<edit::Step> sampleStep(SampleChange change, edit::Description what, std::shared_ptr<SongEdit> edit) { return std::make_unique<SampleStep>(std::move(change), std::move(what), std::move(edit)); }
std::unique_ptr<edit::Step> samplerStep(ThingRef track, std::vector<SamplerChange> values, edit::Description what, std::shared_ptr<SongEdit> edit)
{
    return std::make_unique<SettingsStep>(std::move(track), std::move(values), std::move(what), std::move(edit));
}

} // namespace cunductor::requests
