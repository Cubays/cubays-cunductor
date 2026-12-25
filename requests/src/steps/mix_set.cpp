// {"kind":"mix.set","track":"$bass","volume":"-8 dB","pan":"L20","mute":true,"solo":true}, one of the four or more: a step for each.
// It changes the track it names. Tracks linked to it stay, and the answer names them. What a VCA fader or the mute of a group
// takes along cannot stay: that is shown before the click and put back with it.
#include <algorithm>
#include <cmath>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/mixer.h"
#include "cunductor/parameter.h"
#include "cunductor/song_track.h"
#include "list.h"
#include "names.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

using host::MixRead;
using host::MixValue;

const char* wordFor(MixValue v) { return v == MixValue::Volume ? "volume" : v == MixValue::Pan ? "pan" : v == MixValue::Mute ? "mute" : "solo"; }
Words nounFor(MixValue v) { return v == MixValue::Volume ? say("volume") : v == MixValue::Pan ? say("pan") : v == MixValue::Mute ? say("mute") : say("solo"); }
Words titleFor(MixValue v) { return v == MixValue::Volume ? say("Volume") : v == MixValue::Pan ? say("Pan") : v == MixValue::Mute ? say("Mute") : say("Solo"); }
// Solo has no curve.
std::optional<host::CurveKind> curveOf(MixValue v)
{
    return v == MixValue::Volume ? std::optional(host::CurveKind::Volume) : v == MixValue::Pan ? std::optional(host::CurveKind::Pan) : v == MixValue::Mute ? std::optional(host::CurveKind::Mute) : std::nullopt;
}
bool isSwitch(MixValue v) { return v == MixValue::Mute || v == MixValue::Solo; }

// Finer than Cubase shows; far down the fader has no finer positions.
bool same(double a, double b) { return std::fabs(a - b) < (std::min(a, b) < -90 ? 0.04 : 0.002); }

Words others() { return say("other channels move along now than the ones shown"); }
constexpr size_t kMostLinked = 12;      // named in one answer

struct Along {
    uint64_t channel;
    Words name, text;
    double value;
};

// A switch is ours to name, a value reads as in Cubase.
Words shownOf(MixValue which, const std::string& text) { return !isSwitch(which) ? Words(text) : text == "On" ? say("On") : text == "Off" ? say("Off") : Words(text); }
Words listed(const std::vector<Words>& all)
{
    Words s;
    for (const Words& w : all) s = s.empty() ? w : say(texts::kComma, s, w);
    return s;
}

class MixStep final : public edit::Step {
public:
    MixStep(ThingRef track, MixValue which, double wanted, edit::Value wantedShown, std::optional<double> seen, edit::Value seenShown, std::vector<Along> along,
            Words warning)
        : track_(std::move(track)), which_(which), wanted_(wanted), seen_(seen), along_(std::move(along))
    {
        what_.noun = nounFor(which);
        what_.count = 1 + (int32_t)along_.size();
        what_.replaces = seen_.has_value();
        what_.target = { track_->label, titleFor(which) };
        what_.old = std::move(seenShown);
        what_.wanted = std::move(wantedShown);
        what_.warning = std::move(warning);
        for (const Along& a : along_) what_.along.push_back({ a.name, { a.text, {} } });
        if (track_->made) what_.needs = { track_->step };
    }

    edit::Description describe() const override { return what_; }

    edit::Check check() override
    {
        if (!track_->handle) return notYet(*track_, say("the mixer channel of the new track"));
        if (const Words other = otherTrack(*track_); !other.empty()) return changed(other);
        const uint64_t channel = host::channelOf(track_->handle);
        host::MixState now;
        if (!channel || host::readMix(channel, which_, now) != MixRead::Ok) return refuses(say("the track has no {0} that can be read now", nounFor(which_)));
        if (seen_ && !same(now.value, *seen_)) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        if (which_ == MixValue::Mute && host::soloIsOn(channel)) return refuses(say("something is soloed in Cubase, and then a mute does not stay"));
        const host::MixAutomation a = host::mixAutomation(channel, which_);
        if (a.write) return { edit::Check::Verdict::Refuse, edit::Refusal::WriteAutomation, {} };
        if (a.curve == host::Curve::Holds) return refuses(say("automation controls this value"));

        const std::vector<uint64_t> along = host::takesAlong(channel, which_);
        std::vector<Was> was = { { channel, now.value, now.value, {} } };
        for (size_t i = 0; i < along.size(); ++i) {
            host::MixState other;
            const bool known = i < along_.size() && along_[i].channel == along[i] && host::readMix(along[i], which_, other) == MixRead::Ok && same(other.value, along_[i].value);
            if (!known) return refuses(others());
            was.push_back({ along[i], other.value, other.value, along_[i].name });
        }
        if (along.size() != along_.size()) return refuses(others());
        was_ = std::move(was);
        return goes();
    }
    edit::Progress write() override
    {
        host::resetMergeWindow();
        const uint64_t channel = was_[0].channel;
        host::MixWritten w = host::writeMix(channel, which_, wanted_, along_.empty());
        // Nobody moves whom he has not read about, whatever was linked since.
        if (w.how == host::MixWrite::OnlyWithOthers) {
            if (host::linkedTo(channel, which_).empty()) w = host::writeMix(channel, which_, wanted_, false);
            else w.why = along_.empty() ? say("Cubase changes it only together with other channels, and those were not shown") : others();
        }
        return { w.how == host::MixWrite::Done ? edit::Progress::Status::Done : edit::Progress::Status::Nothing, w.why };
    }
    std::optional<edit::Reading> readBack() override
    {
        for (Was& w : was_) w.left = value(w.channel).value_or(w.before);
        host::MixState now;
        if (host::readMix(was_[0].channel, which_, now) != MixRead::Ok) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        edit::Reading r{ edit::Result::Applied, edit::Value{ shownOf(which_, now.text), now.place }, {} };
        if (same(now.value, wanted_)) return r;
        if (same(now.value, was_[0].before)) r.result = edit::Result::TakenBack, r.detail = say("Cubase has set it back, most likely automation");
        else r.result = edit::Result::DifferentValue;
        return r;
    }

    std::optional<bool> there() override
    {
        const std::optional<double> now = was_.empty() ? std::nullopt : value(was_[0].channel);
        if (!now) return false;
        if (same(*now, was_[0].left)) return true;
        if (curve(was_[0].channel) != Curve::No) return std::nullopt;
        for (const Was& w : was_)           // what moved along may still be where it went
            if (const auto v = value(w.channel); v && !same(*v, w.before)) return std::nullopt;
        return false;
    }

    edit::Check checkPutBack(bool over) override
    {
        const std::optional<double> now = value(was_[0].channel);
        if (!now) return nothingThere();
        if (curve(was_[0].channel) == Curve::Moves) return refuses(underCurve());
        back_.clear();
        std::vector<Words> stay, his;
        size_t staying = 0, away = 0;
        for (const Was& w : was_) {
            const std::optional<double> v = value(w.channel);
            const Curve moved = curve(w.channel);
            if (moved == Curve::Moves) continue;        // it moved along, and has a curve of its own since
            const bool isBack = !v || same(*v, w.before), ours = v && (same(*v, w.left) || moved == Curve::Rests);
            away += !isBack;
            if (v) back_.push_back({ w.channel, ours || isBack || over ? w.before : *v });
            if (isBack || ours) continue;
            ++staying;
            const Words& name = w.name.empty() ? track_->label : w.name;
            his.push_back(along_.empty() ? text(w.channel) : say("{0} at {1}", name, text(w.channel)));
            stay.push_back(name);
        }
        if (!away) return nothingThere();
        const auto found = [&](edit::Check c) { return staying ? withHis(std::move(c), { listed(his), {} }) : c; };
        const bool main = same(*now, was_[0].left) || same(*now, was_[0].before) || curve(was_[0].channel) == Curve::Rests;
        if (!over && (!main || staying == away)) return found({ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} });
        if (which_ == MixValue::Mute && host::soloIsOn(was_[0].channel)) return refuses(say("something is soloed in Cubase, and then a mute does not stay"));
        const host::MixAutomation a = host::mixAutomation(was_[0].channel, which_);
        if (a.write) return { edit::Check::Verdict::Refuse, edit::Refusal::WriteAutomation, {} };
        if (a.curve == host::Curve::Holds) return refuses(say("automation controls this value now"));
        partly_ = staying > 0 && !over;
        return found(goes(partly_ ? leftAlone(listed(stay), staying) : Words()));
    }
    // Each channel by itself. A VCA fader and the mute of a group cannot do that: the others follow it once more, some a turn
    // later, and are set again after it.
    edit::Progress putBack() override
    {
        host::resetMergeWindow();
        again_ = false;
        for (size_t i = 0; i < back_.size(); ++i) {
            host::MixWritten w = host::writeMix(back_[i].channel, which_, back_[i].to, true);
            if (w.how == host::MixWrite::OnlyWithOthers) {
                again_ = true;
                // Also whoever moves along only since then: back to where he has it.
                for (uint64_t other : host::linkedTo(back_[i].channel, which_)) {
                    const bool known = std::any_of(back_.begin(), back_.end(), [&](const Back& b) { return b.channel == other; });
                    if (const auto v = known || curve(other) == Curve::Moves ? std::nullopt : value(other)) back_.push_back({ other, *v });
                }
                w = host::writeMix(back_[i].channel, which_, back_[i].to, false);
            }
            if (w.how == host::MixWrite::Refused && !i) return { edit::Progress::Status::Nothing, w.why };
        }
        return { again_ ? edit::Progress::Status::Working : edit::Progress::Status::Done, {} };
    }
    edit::Progress resume() override
    {
        for (const Back& b : back_) host::writeMix(b.channel, which_, b.to, true);      // one that is right already is left alone
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readPutBack() override
    {
        host::MixState now;
        if (host::readMix(was_[0].channel, which_, now) != MixRead::Ok) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        edit::Reading r{ partly_ ? edit::Result::Partly : edit::Result::Applied, edit::Value{ shownOf(which_, now.text), now.place }, {} };
        for (const Back& b : back_)
            if (const auto v = value(b.channel); !v || !same(*v, b.to)) {
                r.result = edit::Result::NotConfirmed;
                r.detail = say("\"{0}\" did not go back", host::channelName(b.channel));
            }
        return r;
    }

private:
    struct Was {
        uint64_t channel;
        double before, left;            // left: by us, read back
        Words name;                     // empty = the step's own track
    };
    struct Back {
        uint64_t channel;
        double to;
    };
    Curve curve(uint64_t channel) const
    {
        const std::optional<host::CurveKind> kind = curveOf(which_);
        return kind ? curveAt(ofChannel(*kind, channel)) : Curve::No;
    }
    Words text(uint64_t channel) const
    {
        host::MixState s;
        return host::readMix(channel, which_, s) == MixRead::Ok ? shownOf(which_, s.text) : Words();
    }
    std::optional<double> value(uint64_t channel) const
    {
        host::MixState s;
        return host::readMix(channel, which_, s) == MixRead::Ok ? std::optional(s.value) : std::nullopt;
    }

    const ThingRef track_;
    const MixValue which_;
    const double wanted_;
    const std::optional<double> seen_;
    const std::vector<Along> along_;
    edit::Description what_;
    std::vector<Was> was_;              // this channel first, then what moves along
    std::vector<Back> back_;
    bool again_ = false, partly_ = false;
};

constexpr char kVolumeForms[] = "A volume is \"-8 dB\" or \"-oo\".";
constexpr char kPanForms[] = "A pan is \"L20\", \"C\" or \"R20\", up to 100.";
constexpr char kMidiForms[] = "This is a MIDI track: its volume is \"0\" to \"127\" or \"off\", its pan \"-63\" to \"63\", there is no dB.";

// The mixer of a track that is still to be made, for texts: any channel of that kind does. Of MIDI there may be none.
std::optional<double> midiNumber(const std::string& text, MixValue which)
{
    if (text == "off" || text == "Off") return which == MixValue::Volume ? -1 : -64;
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    return end != text.c_str() && !*end && v == std::floor(v) ? std::optional(v) : std::nullopt;
}

MadeStep setOne(const ThingRef& t, MixValue which, const Json& given, TaskDraft& draft)
{
    const uint64_t channel = t->made ? 0 : host::channelOf(t->handle);
    const uint64_t speaks = channel ? channel : host::someOutput();     // turns numbers into text
    host::MixState now;
    if (!t->made) {
        switch (channel ? host::readMix(channel, which, now) : MixRead::Gone) {
        case MixRead::Ok: break;
        case MixRead::Gone: return noStep("no_channel", whyNoChannel(*t, "volume, pan, mute or solo"));
        case MixRead::NoValue: return noStep("not_there", std::string("The mixer channel of this track has no ") + wordFor(which) + '.');
        case MixRead::OtherPanner: return noStep("other_panner", "The pan of this channel is not one number: its panner has two handles, is a surround panner, or there is none (mono into mono, or an instrument track that has no instrument yet). The user has to set it.");
        case MixRead::Failed: return noStep("unreadable", "Cubase does not say what the value is now.");
        }
    } else {
        if (!kindOf(t->type)->fader) return noStep("no_channel", lacks(*t, "volume, pan, mute or solo"));
        if (which == MixValue::Pan && t->type == "vca") return noStep("not_there", lacks(*t, "pan"));
        if (which == MixValue::Pan && t->surround) return noStep("other_panner", "The pan of a 5.1 track is not one number: it has a surround panner. The user has to set it.");
        if (which == MixValue::Pan && t->type == "instrument" && !t->instrument) return noStep("not_there", "A new instrument track has no pan before it has an instrument: put its instrument.set first.");
        now.midi = t->midi;
        now.min = which == MixValue::Volume ? (t->midi ? -1 : -255) : which == MixValue::Pan ? (t->midi ? -64 : -100) : 0;
        now.max = which == MixValue::Volume ? (t->midi ? 127 : 0) : which == MixValue::Pan ? (t->midi ? 63 : 100) : 1;
        host::MixState output;
        if (which == MixValue::Volume && !t->midi && host::readMix(speaks, which, output) == MixRead::Ok) now.max = output.max;      // by Preferences
    }

    std::optional<double> wanted;
    const std::string& text = given.str();
    if (isSwitch(which)) wanted = given.isBool() ? std::optional(given.boolOr(false) ? 1.0 : 0.0) : std::nullopt;
    else if (t->made && t->midi) wanted = midiNumber(text, which);
    else if (!text.empty()) wanted = host::mixFromText(speaks, which, text);
    const std::string forms = isSwitch(which) ? '"' + std::string(wordFor(which)) + "\" is true or false." : now.midi ? kMidiForms : which == MixValue::Volume ? kVolumeForms : kPanForms;
    if (!wanted) return noStep("bad_value", '"' + std::string(wordFor(which)) + "\" is not a value of this channel. " + forms);
    const bool belowFader = which == MixValue::Volume && !now.midi && *wanted < -120 && *wanted > -255;
    const auto shown = [&](double v) -> Words {
        if (isSwitch(which)) return v != 0 ? say("On") : say("Off");
        if (t->made && t->midi) return v < (which == MixValue::Volume ? 0 : -63) ? say("Off") : Words(std::to_string((int)v));
        return host::mixText(speaks, which, v);
    };
    if (!(*wanted >= now.min && *wanted <= now.max) || belowFader)
        return noStep("out_of_range", "The value goes from " + shown(now.min).en() + " to " + shown(now.max).en() + ". " + forms);

    std::vector<Along> along;
    Words warning;
    Json notes;
    // As the client and he read it everywhere else; an output has only its channel's name.
    const auto nameOf = [&](uint64_t id) {
        const uint64_t handle = host::trackOf(id);
        const std::optional<host::Track> other = host::readTrack(handle);
        return other ? trackLabel(other->name, draft.tracks().spot(handle)) : Words(host::channelName(id));
    };
    const auto kind = curveOf(which);
    const std::string held = kind ? valueKey(t, *kind) : std::string();
    // Before the "already" below: that one reads the value as it is now, and an earlier step may set another.
    if (!draft.claim(std::string(wordFor(which)) + ' ' + (channel ? std::to_string(channel) : t->label.en())))
        return noStep("twice", "An earlier step of this task sets the " + std::string(wordFor(which)) + " of this track already, or moves it along.");
    if (!t->made) {
        if (same(now.value, *wanted)) {
            if (auto no = curveBefore(draft, held)) return std::move(*no);
            draft.wants(held);
            return noStep("no_change", std::string("The ") + wordFor(which) + " of that track is " + now.text + " already.");
        }
        if (which == MixValue::Mute && host::soloIsOn(channel)) return noStep("solo_active", "Something is soloed in Cubase, and then a mute does not stay.");
        const host::MixAutomation a = host::mixAutomation(channel, which);
        if (a.write) return noStep("automation_write", "Automation Write is on for this track.");
        if (a.curve == host::Curve::Holds) return noStep("automation_holds", heldBy(draft, held, "Automation controls this value: Cubase would set it back at once."));
        if (a.curve == host::Curve::Unknown) warning = say("Whether automation sets it back cannot be read.");
        for (uint64_t id : host::takesAlong(channel, which)) {
            host::MixState s;
            if (host::readMix(id, which, s) != MixRead::Ok) return noStep("unreadable", "Another channel moves along, and Cubase does not say what its value is now.");
            along.push_back({ id, nameOf(id), shownOf(which, s.text), s.value });
            if (host::mixAutomation(id, which).curve == host::Curve::Holds) warning = say("Automation controls \"{0}\", which moves along: it will not stay there.", along.back().name);
        }
        if (const std::vector<uint64_t> linked = along.empty() ? host::linkedTo(channel, which) : std::vector<uint64_t>(); !linked.empty()) {
            Json list = Json::array();
            for (size_t i = 0; i < linked.size() && i < kMostLinked; ++i) {
                Json one = Json::object().set("name", nameOf(linked[i]).en());
                if (const uint64_t handle = host::trackOf(linked[i])) one.set("id", host::trackId(handle));
                list.push(std::move(one));
            }
            notes = Json::object().set("linked", std::move(list));
            if (linked.size() > kMostLinked) notes.set("linked_total", (int64_t)linked.size());
        }
        for (const Along& a2 : along)
            if (!draft.claim(std::string(wordFor(which)) + ' ' + std::to_string(a2.channel)))
                return noStep("twice", "An earlier step of this task sets the " + std::string(wordFor(which)) + " of \"" + a2.name.en() + "\", which this one moves along. Set one of the two.");
    }
    if (kind) draft.sets(held);
    edit::Value old, to{ shown(*wanted), {} };
    if (!t->made) old.text = shownOf(which, now.text);
    if (!t->made && !isSwitch(which)) {
        old.normalized = now.place;
        to.normalized = host::mixPlace(channel, which, *wanted);
    }
    draft.touches(t);
    for (const Along& a2 : along)
        draft.touches([channel = a2.channel](host::Marked& all) {
            if (const uint64_t track = host::trackOf(channel)) all.tracks.push_back(track);
        });
    return { std::make_unique<MixStep>(t, which, *wanted, std::move(to), t->made ? std::nullopt : std::optional(now.value), std::move(old), std::move(along), std::move(warning)),
             {}, {}, {}, {}, {}, std::move(notes) };
}

} // namespace

MadeStep mixSet(const Json& args, TaskDraft& draft)
{
    const std::string& on = args["track"].str();
    std::vector<MixValue> given;
    for (const MixValue v : { MixValue::Volume, MixValue::Pan, MixValue::Mute, MixValue::Solo })        // a mute does not stay once something is soloed
        if (!args[wordFor(v)].isNull()) given.push_back(v);
    if (on.empty() || given.empty()) return noStep("bad_step", "It needs \"track\" and at least one of \"volume\", \"pan\", \"mute\" and \"solo\".");
    if (!host::mixerMissing().empty()) return noStep("unavailable", "The mixer cannot be set here: " + host::mixerMissing() + '.');
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);

    std::vector<MadeStep> all;
    std::vector<std::string> already;
    for (const MixValue v : given) {
        std::set<std::string> claims = draft.claims();
        MadeStep one = setOne(track.thing, v, args[wordFor(v)], draft);
        if (one.step) {
            all.push_back(std::move(one));
        } else if (std::string_view(one.reason) == "no_change") {
            draft.claimsAs(std::move(claims));
            already.push_back(std::move(one.why));
        } else {
            return one;
        }
    }
    if (all.empty()) {
        std::string why;
        for (const std::string& w : already) why += (why.empty() ? "" : " ") + w;
        return noStep("no_change", std::move(why));
    }
    MadeStep made = std::move(all.front());
    all.erase(all.begin());
    made.rest = std::move(all);
    if (!already.empty()) {
        Json list = Json::array();
        for (std::string& w : already) list.push(std::move(w));
        if (made.notes.isNull()) made.notes = Json::object();
        made.notes.set("already_so", std::move(list));
    }
    return made;
}

} // namespace cunductor::requests
