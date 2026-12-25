// {"kind":"side_chain.set","plugin":"p-..","from":["t-.."],"level":"-6 dB"}      or "on":false: nothing goes into it any more
// "from" is all that goes into it afterwards. The switch of the plug-in, and a send of each track: Cubase offers the side-chain to a
// send only while the switch is on, so the two are written one after the other.
#include <algorithm>
#include <cmath>

#include "chain_step.h"
#include "cunductor/counted.h"
#include "cunductor/mixer.h"
#include "cunductor/side_chain.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "curve_read.h"
#include "list.h"
#include "plug.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

constexpr int kSendsOfNew = 8;              // of a track that is still to be made: as many as Cubase gives every channel
constexpr size_t kNamed = 4;

using host::Send;
using host::SendChange;
using Kind = host::Destination::Kind;

bool sameLevel(double a, double b) { return std::fabs(a - b) < 0.002; }
bool sameSend(const Send& a, const Send& b) { return host::sameDestination(a.to, b.to) && (a.to.kind == Kind::None || (sameLevel(a.level, b.level) && a.on == b.on && a.pre == b.pre)); }

// What goes in, for him: "Kick and Snare, -6.00 dB", or each with its own.
struct Fed {
    Words name;
    std::optional<double> level;            // none = not a send
    bool on = true;
};
Words fedText(const std::vector<Fed>& all)
{
    const auto how = [](const Fed& f) { return !f.on ? say("Off") : f.level ? Words(host::mixText(host::someOutput(), host::MixValue::Volume, *f.level)) : Words(); };
    const auto alike = [&](const Fed& f) { return f.on == all[0].on && f.level.has_value() == all[0].level.has_value() && (!f.level || sameLevel(*f.level, *all[0].level)); };
    const bool same = std::all_of(all.begin(), all.end(), alike);
    std::vector<Words> names;
    for (const Fed& f : all) names.push_back(same || how(f).empty() ? f.name : say("{0}: {1}", f.name, how(f)));
    return same && !how(all[0]).empty() ? say(texts::kPair, listOf(names, kNamed), how(all[0])) : listOf(names, kNamed);
}
Words fedNow(uint64_t channel, int slot)
{
    std::vector<Fed> all;
    for (const host::SideChainSource& s : host::sideChainSources(channel, slot)) {
        const std::optional<Send> send = s.send < 0 ? std::nullopt : host::readSend(s.channel, s.send);
        all.push_back({ host::channelName(s.channel), send ? std::optional(send->level) : std::nullopt, !send || send->on });
    }
    return all.empty() ? say("On") : fedText(all);
}

// A send that goes in afterwards, or goes in now and does not any more.
struct Feed {
    ThingRef track;
    int send = 0;
    bool in = true;
    std::optional<double> level;            // none = as it is
    std::optional<bool> pre;
    std::optional<Send> seen;               // none = the track is still to be made
    Send was, left;
};

class SideChainStep final : public ChainStep {
public:
    SideChainStep(PlugRef plug, bool on, bool seen, std::vector<Feed> feeds, edit::Description what) : ChainStep(std::move(what)), plug_(std::move(plug)), on_(on), seen_(seen), feeds_(std::move(feeds)) {}

    edit::Check check() override
    {
        if (const Words other = otherTrack(*plug_->track); !other.empty()) return changed(other);
        deviceMeant(*plug_);
        const std::optional<bool> now = isOn();
        if (!now) return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
        if (*now != seen_) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        std::optional<edit::Check> wait;
        for (const Feed& f : feeds_) {
            if (!f.track->handle) {
                wait = notYet(*f.track, say("the sends of the new track"));
                continue;
            }
            if (const Words other = otherTrack(*f.track); !other.empty()) return changed(other);
            const std::optional<Send> s = send(f);
            if (!s) return refuses(say("the track has no such send"));
            if (f.seen && !sameSend(*s, *f.seen)) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
            if (curve(f) == Curve::Moves) return refuses(say("a curve moves this send now"));
        }
        return wait ? *wait : checkOf(host::switchSideChain(channel(), slot(), deviceNow(*plug_), on_, true));
    }

    std::optional<bool> there() override
    {
        const std::optional<bool> now = isOn();
        if (!now) return false;
        bool ours = *now == on_ && on_ != was_, away = *now != was_;
        for (const Feed& f : feeds_) {
            const std::optional<Send> s = send(f);
            if (!s) continue;
            ours |= sameSend(*s, f.left) && !sameSend(f.left, f.was);
            away |= !sameSend(*s, f.was);
        }
        return ours ? std::optional(true) : away ? std::nullopt : std::optional(false);
    }

    bool lost() override { return !deviceNow(*plug_); }
    edit::Check checkPutBack(bool over) override
    {
        const std::optional<bool> now = isOn();
        if (!now) return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
        bool away = *now != was_, his = *now != on_ && away;
        for (const Feed& f : feeds_) {
            const std::optional<Send> s = send(f);
            if (!s) continue;                       // its track is gone
            if (curve(f) == Curve::Moves) return refuses(underCurve());
            const bool isBack = sameSend(*s, f.was);
            away |= !isBack;
            his |= !isBack && !sameSend(*s, f.left);
        }
        if (!away) return nothingThere();
        const edit::Check c = checkOf(host::switchSideChain(channel(), slot(), deviceNow(*plug_), was_, true));
        if (!his) return c;
        return withHis(over ? c : edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} }, { shown(), {} });
    }

protected:
    // On: the switch before the sends. Off: the sends before the switch, for they would go on pointing at it. One write at each turn: Cubase
    // has to note the last one first.
    edit::Progress go(bool back, int turn) override
    {
        using S = edit::Progress::Status;
        const bool to = back ? was_ : on_;
        const std::optional<bool> now = isOn();
        if (!now) return { S::Nothing, say("the plug-in is not there any more") };
        if (!turn) {
            next_ = 0;
            why_.clear();
            if (!back) {
                was_ = *now;
                for (Feed& f : feeds_)
                    if (const std::optional<Send> s = send(f)) f.was = f.left = *s;
            }
        } else if (!noted()) {
            return { S::Working, {} };
        }
        const bool flips = next_ == (to ? 0 : feeds_.size());
        const host::ChainWritten w = !flips ? write(feeds_[to ? next_ - 1 : next_], back) : *now == to ? nothing() : host::switchSideChain(channel(), slot(), deviceNow(*plug_), to);
        const edit::Progress p = progressOf(w);
        if (p.status != S::Done) {
            if (!next_) return p;                   // nothing is written yet
            if (p.status == S::NotNow) return { S::Working, p.detail };
            why_ = p.detail;
        }
        return { next_++ == feeds_.size() ? S::Done : S::Working, {} };
    }

    std::optional<edit::Reading> read(bool back) override
    {
        const std::optional<bool> now = isOn();
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        bool right = *now == (back ? was_ : on_);
        for (Feed& f : feeds_) {
            const std::optional<Send> s = send(f);
            if (!s) continue;
            if (back) {
                right &= sameSend(*s, f.was);
                continue;
            }
            f.left = *s;
            right &= f.in ? isInput(s->to) && s->on && (!f.level || sameLevel(s->level, *f.level)) && (!f.pre || s->pre == *f.pre) : !isInput(s->to);
        }
        return edit::Reading{ right ? edit::Result::Applied : back ? edit::Result::NotConfirmed : edit::Result::DifferentValue, edit::Value{ shown(), {} }, right ? Words() : why_ };
    }

private:
    uint64_t channel() const { return channelNow(*plug_->track); }
    // He can have moved it to another insert.
    int slot() const { return host::slotOf(channel(), plug_->device).value_or(plug_->slot); }
    std::optional<bool> isOn() const
    {
        const std::optional<host::SideChain> s = deviceNow(*plug_) ? host::readSideChain(channel(), slot()) : std::nullopt;
        return s ? std::optional(s->on) : std::nullopt;
    }
    bool isInput(const host::Destination& to) const
    {
        const std::optional<host::SideChain> s = host::readSideChain(channel(), slot());
        return s && std::any_of(s->inputs.begin(), s->inputs.end(), [&](const host::Destination& d) { return host::sameDestination(d, to); });
    }
    static std::optional<Send> send(const Feed& f) { return host::readSend(channelNow(*f.track), f.send); }
    static Curve curve(const Feed& f)
    {
        const uint64_t from = channelNow(*f.track);
        return std::max(curveAt(ofChannel(host::CurveKind::SendLevel, from, f.send)), curveAt(ofChannel(host::CurveKind::SendOn, from, f.send)));
    }
    Words shown() const
    {
        const std::optional<bool> on = isOn();
        return on && *on ? fedNow(channel(), slot()) : say("Off");
    }

    static host::ChainWritten nothing() { return { host::ChainWritten::How::Done, {}, 0 }; }
    host::ChainWritten write(const Feed& f, bool back) const
    {
        const std::optional<Send> now = send(f);
        if (!now) return nothing();                 // its track is gone
        SendChange c;
        if (back) {
            c = { f.was.to, f.was.level, f.was.on, f.was.pre };
            if (f.was.to.kind == Kind::None) c.on.reset();
        } else if (f.in) {
            c = { host::readSideChain(channel(), slot())->inputs.front(), f.level.value_or(now->level), true, f.pre.value_or(now->pre) };
        } else {
            c.to = host::Destination{};
        }
        return host::writeSend(channelNow(*f.track), f.send, c);
    }

    const PlugRef plug_;
    const bool on_, seen_;
    bool was_ = false;                      // the switch
    std::vector<Feed> feeds_;
    size_t next_ = 0;                       // of the writes: the switch and each of the feeds
    Words why_;                             // one of them did not go
};

} // namespace

MadeStep sideChainSet(const Json& args, TaskDraft& draft)
{
    const Json &from = args["from"], &level = args["level"], &pre = args["pre"];
    const bool on = args["on"].boolOr(true);
    if (args["plugin"].str().empty() || (on ? from.items().empty() : !from.items().empty())) return noStep("bad_step", "It needs \"plugin\" and \"from\", a list of tracks, or \"on\": false alone.");
    if (const std::string why = cannotChain().empty() ? host::sideChainMissing() : host::chainMissing(); !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    PlugMeant m = plugMeant(args["plugin"].str(), draft);
    if (!m.plug) return noStep(m.reason, m.why);
    const Plug& plug = *m.plug;
    const uint64_t channel = plug.track ? channelNow(*plug.track) : 0;
    const std::optional<host::SideChain> now = channel ? host::readSideChain(channel, plug.slot) : std::nullopt;
    if (!now) return noStep("no_side_chain", '"' + plug.name + "\" has no side-chain input.");
    if (takenOut(plug.device, draft)) return noStep("twice", "An earlier step of this task takes this plug-in out.");
    if (!draft.claim("side-chain " + std::to_string(plug.device))) return noStep("twice", "An earlier step of this task sets this side-chain already.");

    std::optional<double> wanted;
    if (!level.isNull()) {
        wanted = host::mixFromText(host::someOutput(), host::MixValue::Volume, level.str());
        if (!wanted || (*wanted < -120 && *wanted > -255)) return noStep("bad_value", "\"level\" is \"-12 dB\" or \"-oo\".");
    }
    std::vector<Feed> feeds;
    std::vector<Fed> fed;
    Json sends = Json::array();
    const std::vector<host::SideChainSource> sources = host::sideChainSources(channel, plug.slot);
    const auto add = [&](const ThingRef& t, int number, bool in, std::optional<Send> seen) { feeds.push_back({ t, number, in, {}, {}, std::move(seen), {}, {} }); };
    for (const Json& ref : from.items()) {
        const Meant track = trackMeant(ref.str(), draft);
        if (!track.thing) return noStep(track.reason, track.why);
        const ThingRef& t = track.thing;
        if (t == plug.track) return noStep("own_track", '"' + t->name + "\" has the plug-in itself. Its side-chain takes other tracks.");
        if (std::any_of(feeds.begin(), feeds.end(), [&](const Feed& f) { return f.track == t; })) return noStep("bad_step", '"' + t->name + "\" is in \"from\" twice.");
        const uint64_t channelFrom = t->made ? 0 : channelNow(*t);
        const int count = !t->made ? host::sendCount(channelFrom) : kindOf(t->type)->signal ? kSendsOfNew : 0;
        if (!count) return noStep("no_sends", lacks(*t, "sends"));
        int number = -1;
        if (const auto s = std::find_if(sources.begin(), sources.end(), [&](const host::SideChainSource& x) { return x.channel == channelFrom && x.send >= 0; }); channelFrom && s != sources.end()) number = s->send;
        const auto claims = [&](int i) { return draft.claim("send " + std::to_string(i) + ' ' + keyOf(t)); };
        if (number >= 0 && !claims(number)) return noStep("twice", "An earlier step of this task sets the send of \"" + t->name + "\" that goes in there.");
        for (int i = 0; i < count && number < 0; ++i)
            if (const auto s = t->made ? std::optional(Send{}) : host::readSend(channelFrom, i); s && s->to.kind == Kind::None && claims(i)) number = i;
        if (number < 0) return noStep("no_such_send", "All " + std::to_string(count) + " sends of \"" + t->name + "\" are in use.");
        const std::optional<Send> seen = t->made ? std::nullopt : host::readSend(channelFrom, number);
        if (seen && wanted && *wanted > seen->max) return noStep("out_of_range", "A send goes up to " + host::mixText(host::someOutput(), host::MixValue::Volume, seen->max) + '.');
        if (!t->made && (curveMoves({ host::CurveKind::SendLevel, t->handle, 0, number }) || curveMoves({ host::CurveKind::SendOn, t->handle, 0, number })))
            return noStep("automation_holds", "A curve moves send " + std::to_string(number + 1) + " of \"" + t->name + "\".");
        add(t, number, true, seen);
        // Cubase gives a send that goes nowhere yet whatever level it had last.
        const bool goesIn = seen && seen->to.kind != Kind::None;
        feeds.back().level = wanted ? wanted : goesIn ? std::nullopt : std::optional(0.0);
        if (pre.isBool()) feeds.back().pre = pre.boolOr(false);
        fed.push_back({ t->label, feeds.back().level ? feeds.back().level : std::optional(seen->level) });
        sends.push(Json::object().set("track", ref.str()).set("send", number + 1));
    }
    size_t others = 0;
    for (const host::SideChainSource& s : sources) {
        const Meant track = trackMeant(host::trackId(host::trackOf(s.channel)), draft);
        if (s.send < 0 || !track.thing) {                   // an output is not taken away: the track would not be heard any more
            ++others;
            continue;
        }
        if (std::any_of(feeds.begin(), feeds.end(), [&](const Feed& f) { return f.track == track.thing && f.send == s.send; })) continue;
        if (!draft.claim("send " + std::to_string(s.send) + ' ' + keyOf(track.thing))) return noStep("twice", "An earlier step of this task sets a send that goes into this side-chain.");
        add(track.thing, s.send, false, host::readSend(s.channel, s.send));
    }
    const bool same = now->on == on && std::all_of(feeds.begin(), feeds.end(), [&](const Feed& f) {
        return f.in && f.seen && f.seen->on && f.seen->to.kind != Kind::None && (!f.level || sameLevel(*f.level, f.seen->level)) && (!f.pre || *f.pre == f.seen->pre);
    });
    if (same) return noStep("no_change", on ? "These tracks go into the side-chain of \"" + plug.name + "\" already." : "Nothing goes into the side-chain of \"" + plug.name + "\" and it is off.");

    edit::Description d;
    d.replaces = true;
    d.noun = say("side-chain");
    d.target = { plug.track->label, m.label, say("Side-Chain") };
    d.old.text = now->on ? fedNow(channel, plug.slot) : say("Off");
    d.wanted.text = on ? fedText(fed) : say("Off");
    for (const Feed& f : feeds)
        if (f.track->made) d.needs.push_back(f.track->step);
    Json notes = Json::object();
    if (on) notes.set("sends", std::move(sends));
    if (others) notes.set("also_in", "a track whose output or direct routing goes in there: that stays");
    draft.touches(plug.track);
    for (const Feed& f : feeds) draft.touches(f.track);
    MadeStep made{ std::make_unique<SideChainStep>(m.plug, on, now->on, std::move(feeds), std::move(d)), [plug = m.plug] { showWindow(*plug); } };
    made.notes = std::move(notes);
    return made;
}

} // namespace cunductor::requests
