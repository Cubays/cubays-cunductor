// The step that writes points into the curve of one value, and what of that value a step's keys name.
#include "new_curve.h"

#include <algorithm>

#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/messages.h"
#include "cunductor/mixer.h"
#include "cunductor/routing.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "curve_args.h"
#include "names.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

using host::CurveKind;
using host::CurvePoint;
using host::CurveTarget;

double songLength()
{
    const std::optional<host::Song> song = host::readSong();
    return song ? song->length : 0;
}
// The track has notes and none sounds from `at` on. Of a track without notes (audio, group, FX) nobody can tell.
bool notesEndBefore(uint64_t track, double at)
{
    bool any = false;
    for (const uint64_t id : host::partsOf(track)) {
        const std::optional<host::Part> part = host::readPart(id);
        for (const host::Note& n : host::notesOf(id)) {
            if (part && n.start > at - curves::kNear && n.start < part->end) return false;
            any = true;
        }
    }
    return any;
}

class NewCurve final : public edit::Step {
public:
    NewCurve(CurveWrite what, edit::Description shown, std::shared_ptr<SongEdit> edit) : what_(std::move(what)), shown_(std::move(shown)), edit_(std::move(edit)), under_(what_.value.parameter) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        const ThingRef& track = what_.track;
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (const Words other = otherBars(what_.used); !other.empty()) return changed(other);
        if (track && !track->handle) return notYet(*track);
        if (track)
            if (const Words other = otherTrack(*track); !other.empty()) return changed(other);
        Words why;
        const std::optional<host::Lane> lane = host::readLane(target(), &why);
        if (!lane) return refuses(why);
        if (!lane->locked.empty()) return refuses(lane->locked);
        if (!(track && track->made) && !curves::samePoints(wholeCurve(target()), what_.seen)) return changed(say("the curve was changed"));
        if (what_.sourceChanged && what_.sourceChanged()) return changed(say("the curve was changed"));
        return goes();
    }
    edit::Progress write() override
    {
        using S = edit::Progress::Status;
        const CurveTarget t = target();
        std::vector<CurvePoint> points = what_.copied ? what_.copied() : what_.points;
        if (what_.copied && points.empty()) return { S::Nothing, say("no points there") };
        for (CurvePoint& p : points) {
            if (what_.asKept) break;
            const std::optional<double> norm = what_.value.toNorm(t, p.value);
            if (!norm) return { S::Nothing, say("Cubase does not say where on the fader {0} is", what_.value.text(p.value)) };
            p.value = *norm;
        }
        const std::optional<host::Lane> lane = host::readLane(t);
        const std::vector<CurvePoint> old = wholeCurve(t);
        under_.note(t);
        double from = what_.from, to = what_.to;
        const bool stay = !points.empty() && what_.stay.value_or(what_.fade && !curves::goesOn(old, to) && notesEndBefore(t.track, to));
        host::After after = stay ? host::After::Hold : host::After::Keep;
        if (points.empty() && curves::nothingElse(old, from, to, lane && lane->stepped)) {
            from = 0, to = songLength(), after = host::After::Nothing;
        } else if (what_.moved && from < curves::kNear && to > songLength() - curves::kNear) {
            after = host::After::Nothing;
        } else if (const auto until = stay ? curves::holdsPast(old, to) : std::nullopt) {
            points.push_back({ to = *until, points.back().value, host::Go::Line });
            after = host::After::Keep;
        } else if (const auto left = stay ? curves::leftBehind(old, to) : std::nullopt) {
            points.push_back({ to = *left, points.back().value, host::Go::Line });      // else the old value is back there
        }
        host::Written written;
        if (const host::Outcome o = host::replacePoints(t, from, to, points, after, written); !o.ok) return { S::Nothing, o.why };
        const std::vector<CurvePoint> now = wholeCurve(t);
        lo_ = written.from;
        hi_ = written.to;
        before_ = within(old, lo_, hi_);
        left_ = within(now, lo_, hi_);
        readWasOff_ = lane && !lane->readOn && !points.empty();
        readSet_ = false;
        if (!points.empty() && !what_.moved) what_.said->set("after", stay ? "stay" : "back");
        under_.wrote(t, old, now);
        gone_ = points.empty() && now.empty() && !old.empty();
        if (gone_) under_.emptied(t, old);
        if (what_.track) {
            auto& list = what_.track->curvesLeft;
            std::erase_if(list, [&](const auto& c) { return host::sameCurve(c.first, t); });
            list.emplace_back(t, now);
        }
        return { S::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        if (what_.track && !atHand(*what_.track)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, notFoundAgain(say("the track")) };
        if (!curves::samePoints(now(), left_)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the curve cannot be read back as written") };
        // Only now: an edit that is dropped leaves the switches as they are.
        if (const std::optional<host::Lane> lane = readWasOff_ ? host::readLane(target()) : std::nullopt; lane && !lane->readOn) {
            readSet_ = host::setRead(target(), true);
            if (!readSet_) return edit::Reading{ edit::Result::Partly, std::nullopt, say("the curve is written, but Read could not be switched on") };
        }
        if (gone_) sayLeft();
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    std::optional<bool> there() override
    {
        if (what_.track && !atHand(*what_.track)) return std::nullopt;
        if (lost()) return false;
        const std::vector<CurvePoint> points = now();
        if (curves::samePoints(points, left_)) return true;
        if (curves::samePoints(points, before_)) return false;
        return std::nullopt;
    }

    bool lost() override { return what_.value.target.kind == CurveKind::Parameter && !host::pluginThere(what_.value.target.device); }

    std::vector<Words> alsoGoes() override
    {
        if (!what_.track || atHand(*what_.track)) under_.look(target());
        return {};
    }
    // Cubase keeps the switches in no history.
    void undone() override
    {
        if (what_.track && !atHand(*what_.track)) return;
        if (const std::optional<host::Lane> lane = readSet_ ? host::readLane(target()) : std::nullopt; lane && lane->readOn && !lane->writeOn)
            host::setRead(target(), false);
        readSet_ = false;
    }
    bool settled() override { return (!what_.track || atHand(*what_.track)) && under_.settle(target()); }
    edit::Check checkPutBack(bool over) override
    {
        if (what_.track && !atHand(*what_.track)) return refuses(whyNotAtHand(*what_.track, say("the track")));
        if (lost()) return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
        const std::optional<host::Lane> lane = host::readLane(target());
        const std::vector<CurvePoint> points = now();
        if (!lane || curves::samePoints(points, before_)) return nothingThere();
        if (!lane->locked.empty()) return refuses(lane->locked);
        if (curves::samePoints(points, left_)) return goes();
        return withHis(over ? goes() : refuses(say("the curve was changed there"), edit::Refusal::HasChanged),
                       { points.empty() ? say("no points there") : curves::inShort(what_.value.shown(points, target())), {} }, [this] {
            host::Bars bars;
            const CurveValue& v = what_.value;
            return curveRecord(wholeCurve(target()), lo_, hi_, bars, [&](double norm) { return v.json(v.fromNorm(target(), norm)); }).dump();
        });
    }
    edit::Progress putBack() override
    {
        host::Written written;
        under_.look(target());
        return progressOf(host::replacePoints(target(), lo_, hi_, before_, host::After::Nothing, written));
    }
    std::optional<edit::Reading> readPutBack() override
    {
        if (what_.track && !atHand(*what_.track)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, notFoundAgain(say("the track")) };
        if (!curves::samePoints(now(), before_)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        undone();
        if (settled()) return std::nullopt;         // read in a moment
        return edit::Reading{ edit::Result::Applied, std::nullopt, notBack() };
    }
    // Cubase sets a VCA fader alone back in no way, and with Write on nothing is set.
    Words notBack() override
    {
        if (what_.track && !atHand(*what_.track)) return {};
        const CurveTarget t = target();
        const std::optional<double> to = under_.offFrom(t);
        if (!to) return {};
        const std::optional<host::Lane> lane = host::readLane(t);
        if (!lane) return say("the curve is gone, but the value stands where the curve had it");
        return say("the curve is gone, but the value stands at {0} instead of {1}", what_.value.text(what_.value.fromNorm(t, lane->value)), what_.value.text(*to));
    }

private:
    // No point is left: where the value is now.
    void sayLeft()
    {
        if (*what_.setLater) return;
        const CurveTarget t = target();
        const bool back = under_.comeBack(t);
        if (const std::optional<host::Lane> lane = host::readLane(t))
            what_.said->set(back ? "value_back" : "value_left_at", what_.value.text(what_.value.fromNorm(t, lane->value)).en());
    }
    CurveTarget target() const
    {
        CurveTarget t = what_.value.target;
        if (what_.track) t.track = what_.track->handle;
        return t;
    }
    std::vector<CurvePoint> now() const { return within(wholeCurve(target()), lo_, hi_); }

    const CurveWrite what_;
    const edit::Description shown_;
    const std::shared_ptr<SongEdit> edit_;
    double lo_ = 0, hi_ = 0;                    // every point that was written or taken away lies in here
    std::vector<CurvePoint> before_, left_;     // ... these were there, and these are
    bool readWasOff_ = false, readSet_ = false;
    bool gone_ = false;                         // the step has taken the last point
    UnderCurve under_;
};

Words wordFor(CurveKind k, int64_t send)
{
    switch (k) {
    case CurveKind::Volume: return say("Volume");
    case CurveKind::Pan: return say("Pan");
    case CurveKind::Mute: return say("Mute");
    case CurveKind::SendLevel: return say("Send {0}", send);
    default: return say("Send {0} on/off", send);
    }
}

} // namespace

std::vector<CurvePoint> wholeCurve(const CurveTarget& t) { return host::curvePoints(t, 0, songLength()); }
std::vector<CurvePoint> within(const std::vector<CurvePoint>& curve, double from, double to)
{
    std::vector<CurvePoint> out;
    for (const CurvePoint& p : curve)
        if (p.at >= from - curves::kNear && p.at <= to + curves::kNear) out.push_back(p);
    return out;
}

bool curvesAsLeft(const Thing& track)
{
    int others = 0;
    const std::vector<CurveTarget> now = host::curvesOf(track.handle, &others);
    return !others && std::all_of(now.begin(), now.end(), [&](const CurveTarget& t) {
        return std::any_of(track.curvesLeft.begin(), track.curvesLeft.end(), [&](const auto& c) { return host::sameCurve(c.first, t) && curves::samePoints(wholeCurve(t), c.second); });
    });
}

CurveTarget CurveMeant::target() const
{
    CurveTarget t = value.target;
    if (track) t.track = track->handle;
    return t;
}

CurveMeant curveMeant(const Json& args, TaskDraft& draft)
{
    CurveMeant out;
    const auto no = [&out](const char* reason, std::string why) {
        out.reason = reason;
        out.why = std::move(why);
        return out;
    };
    const std::string& on = args["track"].str();
    const std::string& word = args["value"].str();
    const std::string& plugin = args["plugin"].str();
    const Json& param = args["parameter"];
    const bool ofPlugin = !plugin.empty();
    if (ofPlugin ? !param.isInt() || param.intOr(-1) < 0 || param.intOr(-1) > UINT32_MAX || !on.empty() || !word.empty() : on.empty() || word.empty())
        return no("bad_step", "It needs \"track\" and \"value\", or \"plugin\" and \"parameter\". One value per step.");
    if (!draft.song()) return no("unavailable", "Automation cannot be written here: " + host::arrangeMissing() + '.');
    if (const std::string why = host::automationMissing(); !why.empty()) return no("unavailable", "Automation cannot be written here: " + why + '.');

    CurveValue& v = out.value;
    Words &name = out.name, &where = out.where, &device = out.device;
    device = say("track");
    if (ofPlugin) {
        if (plugin.starts_with('$'))
            return draft.named(plugin) ? no("no_plugin_yet", '"' + plugin + "\" is made by this task, so its plug-ins have no id yet. Automate them in a second task.")
                                       : no("unknown_name", "No earlier step of this task makes something with \"as\": \"" + plugin + "\".");
        host::ParameterPlace p;
        switch (host::findParameter(plugin, (uint32_t)param.intOr(0), p)) {
        case host::Found::Yes: break;
        case host::Found::UnknownId: return no(code::unknownId, "There is no plug-in with that id.");
        case host::Found::OldId: return no(code::oldId, "The plug-in's id is from before a project switch or a reload.");
        case host::Found::Gone: return no(code::gone, "The plug-in was removed or replaced.");
        case host::Found::NoParam: return no("no_such_parameter", "This plug-in has no parameter with that id.");
        }
        if (p.readOnly) return no("read_only", "The plug-in only shows this value, it cannot be automated.");
        v.target.kind = CurveKind::Parameter;
        v.target.device = p.plugin;
        v.target.param = p.param;
        name = p.paramName;
        where = p.track ? say("{0} on {1}", pluginLabel(p), trackLabel(p.trackName, draft.tracks().spot(p.track))) : pluginLabel(p);
        device = say("plug-in");
        v.parameter = std::move(p);
    } else {
        static constexpr std::pair<const char*, CurveKind> kValues[] = {
            { "volume", CurveKind::Volume }, { "pan", CurveKind::Pan }, { "mute", CurveKind::Mute }, { "send", CurveKind::SendLevel }, { "send_on", CurveKind::SendOn },
        };
        const auto found = std::find_if(std::begin(kValues), std::end(kValues), [&](const auto& k) { return word == k.first; });
        if (found == std::end(kValues)) return no("bad_step", "\"value\" is \"volume\", \"pan\", \"mute\", \"send\" or \"send_on\".");
        v.target.kind = found->second;
        const bool send = v.target.kind == CurveKind::SendLevel || v.target.kind == CurveKind::SendOn;
        const int64_t number = args["send"].isNull() ? 1 : args["send"].intOr(0);
        if (send && (number < 1 || number > 16)) return no("bad_step", "\"send\" counts from 1.");
        const Meant track = trackMeant(on, draft);
        if (!track.thing) return no(track.reason, track.why);
        const Thing& t = *(out.track = track.thing);
        v.midi = t.midi;
        if (send && t.midi) return no("no_such_value", "The sends of a MIDI track cannot be automated.");
        if (t.made && !kindOf(t.type)->fader) return no("no_channel", lacks(t, "volume, pan, mute or sends"));
        if (t.made && (send || v.target.kind == CurveKind::Pan) && t.type == "vca") return no("no_such_value", lacks(t, "pan and no sends"));
        if (send) v.target.send = (int)number - 1;
        v.target.track = t.made ? 0 : t.handle;
        const uint64_t channel = t.made ? 0 : host::channelOf(t.handle);
        if (!t.made && !channel) return no("no_channel", whyNoChannel(t, "volume, pan, mute or sends"));
        v.speaks = channel ? channel : host::someOutput();
        name = wordFor(v.target.kind, number);
        where = t.label;
        if (host::MixState fader; v.target.kind == CurveKind::Volume && !t.midi && host::readMix(v.speaks, host::MixValue::Volume, fader) == host::MixRead::Ok) v.max = fader.max;
        if (send && !t.made) {
            const std::optional<host::Send> s = host::readSend(channel, v.target.send);
            if (!s || s->to.kind == host::Destination::Kind::None)
                return no("no_such_send", "Send " + std::to_string(number) + " of this track goes nowhere. send.set chooses where.");
            v.max = s->max;
            device = say("send");
        }
    }

    out.key = ofPlugin ? valueKey(v.target.device, v.target.param) : valueKey(out.track, v.target.kind, v.target.send);
    // With these in the result, old_curve can be written back later.
    if (ofPlugin) out.ids = [id = plugin, number = param.intOr(0)] { return Json::object().set("plugin", id).set("parameter", number); };
    else out.ids = [thing = out.track]() -> Json { return atHand(*thing) ? Json::object().set("track", host::trackId(thing->handle)) : Json::object(); };
    return out;
}

std::optional<MadeStep> unwritable(const CurveMeant& meant, std::optional<host::Lane>& lane)
{
    if (meant.track && meant.track->made) return std::nullopt;
    Words why;
    lane = host::readLane(meant.value.target, &why);
    if (!lane) return noStep("cannot_automate", "This cannot be automated: " + why.en() + '.');
    if (!lane->locked.empty()) return noStep("locked", "It cannot be written: " + lane->locked.en() + '.');
    return std::nullopt;
}

MadeStep curveStep(CurveWrite what, const CurveMeant& meant, edit::Description d, const std::optional<host::Lane>& lane, bool open, TaskDraft& draft)
{
    const CurveValue& v = meant.value;
    const bool made = what.track && what.track->made, ofPlugin = !what.track;
    const bool clears = !what.copied && what.points.empty();
    what.said = std::make_shared<Json>(Json::object());
    what.setLater = draft.wantedLater(meant.key);
    if (!clears) draft.claim("curve " + meant.key);
    std::vector<CurvePoint> old;
    if (!made) {
        what.seen = wholeCurve(v.target);
        old = within(what.seen, what.from, what.to);
        if (what.moved && old.empty()) old = curves::stretch(what.seen, what.from, what.to);
    }

    d.noun = say("automation curve");
    const Words range = rangeText(what.from, what.to, draft.bars, open);
    d.target = { ofPlugin ? meant.where : what.track->label, say("{0} automation", meant.name) };
    d.title = ofPlugin ? say("{0} automation, {1} of {2}", meant.name, range, meant.where) : say("{0} automation, {1} on {2}", meant.name, range, meant.where);
    d.old.text = curves::inShort(v.shown(old, v.target));
    if (!made) d.oldCurve = curveRecord(what.seen, what.from, what.to, draft.bars, [&](double norm) { return v.json(v.fromNorm(v.target, norm)); }).dump();
    if (clears) {
        d.action = edit::Action::Delete;
        d.wanted.text = say("cleared");
        d.noun = say("automation point");
        d.count = (int32_t)old.size();
        d.replaces = true;
    } else if (old.empty()) {
        d.action = edit::Action::Create;
    } else {
        d.replaces = d.overwrites = true;
        d.brief = d.wanted.text;
    }
    if (!clears) {
        if (made || !lane->readOn) d.note = say("Read switched on: {0}", meant.device);
        if (lane && lane->muted) d.note = d.note.empty() ? say("The lane is muted") : say(texts::kPair, d.note, say("The lane is muted"));
    }
    if (made) d.needs.push_back(what.track->step);
    if (const std::optional<size_t> set = draft.setBefore(meant.key)) d.needs.push_back(*set);

    for (double at : { what.from, what.to })
        if (const std::optional<host::Bar> b = draft.bars.around(at)) what.used.push_back(*b);
    const auto found = [ids = meant.ids, said = what.said] {
        Json out = ids();
        for (const Json::Member& m : said->members()) out.set(m.first, m.second);
        return out;
    };
    ofPlugin ? draft.touchesPlugin(v.target.device) : draft.touches(what.track);
    return { std::make_unique<NewCurve>(std::move(what), std::move(d), draft.edit()), {}, {}, {}, {}, {}, {}, found };
}

} // namespace cunductor::requests
