// {"kind":"midi_out.set","track":"t-..","to":"02. Serum 2 - Event Input","channel":2}      "to":"none", "channel":"any"
// Cubase has it in none of its histories: put back is what the track played before.
#include <algorithm>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "chain_step.h"
#include "cunductor/clean_text.h"
#include "cunductor/midi_out.h"
#include "list.h"
#include "midi_out_name.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostChoices = 64;

bool sameName(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return tolower(x) == tolower(y); });
}
bool holds(const host::MidiOut& now, const host::MidiOut& of, bool port, bool channel)
{
    return (!port || host::samePort(now.port, of.port)) && (!channel || now.channel == of.channel);
}
Words channelText(int channel) { return channel ? say("channel {0}", channel) : say("any channel"); }
Words textOf(const host::MidiOut& out) { return say(texts::kPair, out.port.id ? Words(out.port.name) : say("none"), channelText(out.channel)); }

// The port of the list with that name; "none" = not connected.
struct PortMeant {
    std::optional<host::MidiPort> port;
    const char* reason = "";
    Words why;
    Json choices;
};
PortMeant portMeant(uint64_t track, const std::string& name)
{
    const std::optional<std::vector<host::MidiPort>> offered = host::midiPorts(track);
    if (!offered) return { std::nullopt, "busy", shorter("A menu or a list is open in Cubase, so its MIDI outputs cannot be asked. Try again in a moment.", say("a menu or a list is open in Cubase")), {} };
    std::vector<host::MidiPort> named;
    for (const host::MidiPort& p : *offered)
        if (sameName(name, "none") ? !p.id : p.id && sameName(p.name, name)) named.push_back(p);
    if (named.size() == 1) return { named[0], {}, {}, {} };
    PortMeant none{ std::nullopt, "no_such_midi_output",
                    named.empty() ? shorter("Cubase offers no MIDI output called \"" + name + "\". \"choices\" has what it offers.", say("Cubase offers no MIDI output called \"{0}\"", name))
                                  : say("More than one MIDI output is called \"{0}\"", name) + ".", Json::array() };
    for (const host::MidiPort& p : *offered)
        if (none.choices.items().size() < kMostChoices) none.choices.push(portName(p));
    return none;
}

class MidiOutStep final : public ChainStep {
public:
    MidiOutStep(ThingRef track, std::string to, std::optional<host::MidiPort> port, std::optional<int> channel, std::optional<host::MidiOut> seen, edit::Description what)
        : ChainStep(std::move(what)), track_(std::move(track)), to_(std::move(to)), port_(std::move(port)), channel_(channel), seen_(std::move(seen)) {}

    edit::Check check() override
    {
        if (!track_->handle) return notYet(*track_, say("the MIDI output of the new track"));
        if (const Words other = otherTrack(*track_); !other.empty()) return changed(other);
        const std::optional<host::MidiOut> now = playing();
        if (!now) return refuses(say("the track has no MIDI output that can be read now"));
        if (seen_ && !holds(*now, *seen_, !to_.empty(), channel_.has_value())) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        return port_ || to_.empty() ? checkOf(host::writeMidiOut(track_->handle, port_, channel_, true)) : goes();
    }
    std::optional<bool> there() override
    {
        const std::optional<host::MidiOut> now = playing();
        if (!now) return false;
        if (same(*now, left_)) return true;
        return same(*now, was_) ? std::optional(false) : std::nullopt;
    }
    edit::Check checkPutBack(bool over) override
    {
        const std::optional<host::MidiOut> now = playing();
        if (!now || same(*now, was_)) return nothingThere();
        if (same(*now, left_)) return checkOf(host::writeMidiOut(track_->handle, portBack(), channelBack(), true));
        return withHis(!over ? edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} } : checkOf(host::writeMidiOut(track_->handle, portBack(), channelBack(), true)), { textOf(*now), {} });
    }

protected:
    edit::Progress go(bool back, int) override
    {
        if (!atHand(*track_)) return { edit::Progress::Status::Nothing, say("the track is not there any more") };
        if (back) return progressOf(host::writeMidiOut(track_->handle, portBack(), channelBack(), false));
        const std::optional<host::MidiOut> now = playing();
        if (!now) return { edit::Progress::Status::Nothing, say("the track has no MIDI output that can be read now") };
        if (!to_.empty() && !port_) {       // a track of this task: its list is asked only now
            const PortMeant meant = portMeant(track_->handle, to_);
            if (!meant.port) return { edit::Progress::Status::Nothing, meant.why };
            port_ = meant.port;
        }
        was_ = left_ = *now;
        return progressOf(host::writeMidiOut(track_->handle, port_, channel_, false));
    }
    std::optional<edit::Reading> read(bool back) override
    {
        const std::optional<host::MidiOut> now = playing();
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        const edit::Value shown{ textOf(*now), {} };
        if (back) return edit::Reading{ same(*now, was_) ? edit::Result::Applied : edit::Result::DifferentValue, shown, {} };
        left_ = *now;
        const bool asked = (!port_ || host::samePort(now->port, *port_)) && (!channel_ || now->channel == *channel_);
        return edit::Reading{ asked ? edit::Result::Applied : edit::Result::DifferentValue, shown, {} };
    }

private:
    std::optional<host::MidiOut> playing() { return atHand(*track_) ? host::readMidiOut(track_->handle) : std::nullopt; }
    // Only what this step sets is compared and set back.
    bool same(const host::MidiOut& a, const host::MidiOut& b) const { return holds(a, b, !to_.empty(), channel_.has_value()); }
    std::optional<host::MidiPort> portBack() const { return to_.empty() ? std::nullopt : std::optional(was_.port); }
    std::optional<int> channelBack() const { return channel_ ? std::optional(was_.channel) : std::nullopt; }

    const ThingRef track_;
    const std::string to_;                      // "" = the output stays
    std::optional<host::MidiPort> port_;
    const std::optional<int> channel_;
    const std::optional<host::MidiOut> seen_;
    host::MidiOut was_, left_;
};

} // namespace

MadeStep midiOutSet(const Json& args, TaskDraft& draft)
{
    const std::string &on = args["track"].str(), &to = args["to"].str();
    const Json& number = args["channel"];
    std::optional<int> channel;
    if (number.str() == "any") channel = 0;
    else if (number.isInt() && number.intOr(0) >= 1 && number.intOr(0) <= 16) channel = (int)number.intOr(1);
    if (on.empty() || (to.empty() && number.isNull()) || (!number.isNull() && !channel))
        return noStep("bad_step", "It needs \"track\" and at least one of \"to\" and \"channel\"; \"channel\" is a number from 1 to 16 or \"any\".");
    if (const std::string why = host::midiOutMissing(); !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    const auto now = t->made || !atHand(*t) ? std::nullopt : host::readMidiOut(t->handle);
    if (t->made ? !t->midi : !now)
        return noStep("no_midi_output", "Only a MIDI track has a MIDI output to choose. An instrument track plays its own instrument and has none.");

    std::optional<host::MidiPort> port;
    if (!to.empty() && !t->made) {
        PortMeant meant = portMeant(t->handle, to);
        if (!meant.port) {
            MadeStep none = noStep(meant.reason, meant.why);
            none.choices = std::move(meant.choices);
            return none;
        }
        port = std::move(meant.port);
    }
    if (!draft.claim("midi output " + keyOf(t))) return noStep("twice", "An earlier step of this task sets the MIDI output of this track already: put both values into one step.");
    if (now && (!port || host::samePort(now->port, *port)) && (!channel || now->channel == *channel))
        return noStep("no_change", "The track plays there already: " + textOf(*now).en() + '.');

    edit::Description d;
    d.replaces = !t->made;
    d.noun = say("MIDI output");
    d.target = { t->label, say("MIDI output") };
    if (now) d.old.text = textOf(*now);
    host::MidiOut after = now.value_or(host::MidiOut{});
    if (port) after.port = *port;
    if (channel) after.channel = *channel;
    if (now) d.wanted.text = textOf(after);
    else {
        d.wanted.text = to.empty() ? std::string() : panel::cleanText(to, kMaxName);
        if (channel) d.wanted.text = d.wanted.text.empty() ? channelText(*channel) : say(texts::kPair, d.wanted.text, channelText(*channel));
    }
    if (t->made) d.needs = { t->step };
    draft.touches(t);
    return { std::make_unique<MidiOutStep>(t, to, std::move(port), channel, now, std::move(d)), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
