#include "changes_values.h"

#include <algorithm>
#include <utility>

#include "cunductor/chain.h"
#include "cunductor/expression.h"
#include "cunductor/host.h"
#include "cunductor/midi_out.h"
#include "cunductor/plugin_state.h"
#include "cunductor/slice.h"
#include "cunductor/song_jobs.h"
#include "cunductor/track_names.h"
#include "cunductor/transport.h"
#include "cunductor/what_changed.h"
#include "steps/midi_out_name.h"

namespace cunductor::requests {
namespace {

using host::MixValue;
using What = host::Own::What;

constexpr double kSlowMs = 10;          // a plug-in that takes so long is read twice a minute at most ...
constexpr int64_t kSlowAgainMs = 30'000;
constexpr double kTooSlowMs = 100;      // ... and with this he would feel every time
constexpr size_t kMostState = 64u << 20;
constexpr int64_t kSettlesMs = 2'000;   // a plug-in can go on changing its settings for a moment after it got them

std::string onOff(bool on) { return on ? "On" : "Off"; }

} // namespace

void WatchedValues::note(const char* what, uint64_t channel, std::string old, std::string now, uint64_t device, std::string plugin)
{
    const auto c = channels_.find(channel);
    changes_.push_back({ host::secondNow(), what, channel, device, c == channels_.end() ? "" : c->second.name, std::move(plugin), std::move(old), std::move(now) });
}

void WatchedValues::readSwitches(uint64_t channel)
{
    if (host::songWorks()) return;                      // a render has the solos of its own on; what he does meanwhile shows later
    Channel& c = channels_[channel];
    const auto now = host::readSwitches(channel);
    if (!now) return;
    if (const auto was = std::exchange(c.switches, now)) {
        if (was->mute != now->mute && host::mixAutomation(channel, MixValue::Mute).curve != host::Curve::Holds) note("mute", channel, onOff(was->mute), onOff(now->mute));
        if (was->solo != now->solo && !c.soloOurs) note("solo", channel, onOff(was->solo), onOff(now->solo));
    }
    c.soloOurs = false;
}

void WatchedValues::readFaders(uint64_t channel)
{
    Channel& c = channels_[channel];
    if (!c.midi) c.midi = !host::leavesRow(channel, MixValue::Volume);
    if (!*c.midi) return;
    const auto read = [&](const char* what, MixValue which, std::optional<std::string>& known) {
        host::MixState now;
        if (host::readMix(channel, which, now) != host::MixRead::Ok) return;
        const auto was = std::exchange(known, now.text);
        if (was && *was != now.text && host::mixAutomation(channel, which).curve != host::Curve::Holds) note(what, channel, *was, now.text);
    };
    read("volume", MixValue::Volume, c.volume);
    read("pan", MixValue::Pan, c.pan);
    if (const auto out = host::readMidiOut(host::trackOf(channel))) {
        const std::string now = portName(out->port) + ", channel " + (out->channel ? std::to_string(out->channel) : "Any");
        const auto was = std::exchange(c.output, now);
        if (was && *was != now) note("MIDI output", channel, *was, now);
    }
}

void WatchedValues::readMap(uint64_t channel)
{
    const std::string now = host::mapOfTrack(host::trackOf(channel)).value_or("none");
    const auto was = std::exchange(channels_[channel].map, now);
    if (was && *was != now) note("expression map", channel, *was, now);
}

void WatchedValues::readInstrument(uint64_t channel)
{
    const auto slot = host::readSlot(channel, host::kInstrumentSlot);
    if (!slot) return;
    Channel& c = channels_[channel];
    const auto was = std::exchange(c.instrument, slot->name);
    if (was && *was != slot->name) note("instrument", channel, was->empty() ? "none" : *was, slot->name.empty() ? "none" : slot->name);
    if (!slot->device) return;
    sounds_[slot->device].name = slot->name;
    sounds_[slot->device].channel = channel;
    if (passing_ && met_.insert(slot->device).second) devices_.push_back(slot->device);
}

void WatchedValues::readRack()
{
    std::set<uint64_t> now;
    for (uint64_t device : host::rackInstruments()) {
        now.insert(device);
        Sound& s = sounds_[device];
        s.name = host::pluginName(device);
        if (met_.insert(device).second) devices_.push_back(device);
        if (rack_ && !rack_->contains(device)) note("rack instrument", 0, "none", s.name, device);
    }
    if (rack_)
        for (uint64_t device : *rack_)
            if (!now.contains(device)) note("rack instrument", 0, sounds_[device].name, "none", device);
    rack_ = std::move(now);
}

void WatchedValues::readChannel(uint64_t channel)
{
    channels_[channel].name = host::channelName(channel);
    readSwitches(channel);
    readFaders(channel);
    readMap(channel);
    readInstrument(channel);
}

void WatchedValues::readSound(uint64_t device)
{
    Sound& s = sounds_[device];
    if (!s.untold.empty()) return;
    const int64_t now = steadyMs_();
    if (s.preset && s.ms >= kSlowMs && now - s.readMs < kSlowAgainMs) return;
    const host::ChosenPreset p = host::readPreset(device, kMostState);
    s.ms = p.ms;
    s.readMs = now;
    using Is = host::ChosenPreset::Is;
    if (p.is != Is::Read) s.untold = p.is == Is::TooBig ? "too large to compare" : "it does not give its settings";
    else if (p.ms >= kTooSlowMs) s.untold = "too slow to compare";
    if (!s.untold.empty()) return;
    const std::optional<std::string> was = std::exchange(s.preset, p.name);
    if (s.ours) {
        if (now - *s.ours >= kSettlesMs) s.ours.reset();
    } else if (was && *was != p.name && !p.name.empty()) {
        note("sound", s.channel, *was, p.name, device, s.name);
    }
}

void WatchedValues::begin()
{
    todo_.clear();
    devices_.clear();
    met_.clear();
    waited_ = false;
    std::set<uint64_t> there;
    host::readTogether([&] {
        for (const host::TrackNames::Row& r : host::readTrackNames().rows)
            if (const uint64_t channel = host::channelOf(r.track); channel && there.insert(channel).second) todo_.push_back(channel);
    });
    std::reverse(todo_.begin(), todo_.end());
    std::erase_if(channels_, [&](const auto& c) { return !there.contains(c.first); });
    passing_ = true;
}

bool WatchedValues::turn()
{
    bool over = false;
    host::readTogether([&] { over = readOn(); });
    return over;
}

bool WatchedValues::readOn()
{
    if (!passing_) return true;
    const host::Slice slice;
    while (!todo_.empty()) {
        const uint64_t channel = todo_.back();
        todo_.pop_back();
        readChannel(channel);
        if (todo_.empty()) readRack();
        if (slice.over() || todo_.empty()) return false;
    }
    const auto transport = host::readTransport();
    if (transport && transport->playing && !devices_.empty()) {
        waited_ = true;
        devices_.clear();
    }
    if (!devices_.empty()) {
        const uint64_t device = devices_.back();
        devices_.pop_back();
        readSound(device);
        if (!devices_.empty()) return false;
    }
    std::erase_if(sounds_, [&](const auto& s) { return !met_.contains(s.first) && !(rack_ && rack_->contains(s.first)); });
    passing_ = false;
    passedMs_ = steadyMs_();
    if (!since_) since_ = host::secondNow();
    return true;
}

void WatchedValues::peek()
{
    host::readTogether([&] { peekOn(); });
}

void WatchedValues::peekOn()
{
    const host::Slice slice;
    auto c = channels_.upper_bound(peeked_);
    for (size_t n = channels_.size(); n > 0 && !slice.over(); --n, ++c) {
        if (c == channels_.end()) c = channels_.begin();
        peeked_ = c->first;
        if (!c->second.switches) continue;
        readSwitches(peeked_);
        readInstrument(peeked_);
    }
}

// One of Cubase's own commands can have changed all of them: what is quick to read is read, the rest is taken as it is found next.
void WatchedValues::commandRan()
{
    for (auto& [id, c] : channels_) {
        if (c.switches) readSwitches(id);
        c.volume.reset(), c.pan.reset(), c.output.reset(), c.map.reset(), c.instrument.reset();
    }
    for (auto& [id, s] : sounds_) s.ours = steadyMs_();
    rack_.reset();
}

void WatchedValues::eachOf(const host::Own& own)
{
    std::vector<uint64_t> all = own.others;
    if (own.channel) all.push_back(own.channel);
    if (own.what == What::Undo)                         // Cubase's Undo of a row of ours gives a track its map back
        for (const auto& [channel, is] : channels_)
            if (is.map) all.push_back(channel);
    for (uint64_t channel : all) {
        if (!channels_.contains(channel)) continue;     // never read yet: nothing to compare with
        if (own.what == What::Slot) readInstrument(channel);
        else if (own.what == What::MidiOut) readFaders(channel);
        else if (own.what == What::ExpressionMap || own.what == What::Undo) readMap(channel);
        else if (own.what != What::Mix) continue;
        else if (own.value == MixValue::Mute || own.value == MixValue::Solo) readSwitches(channel);
        else readFaders(channel);
    }
}

void WatchedValues::before(const host::Own& own)
{
    if (own.what == What::Command) return peek();
    eachOf(own);
    if (own.what != What::Parameter && own.what != What::Sound) return;
    const auto s = sounds_.find(own.device);
    const auto transport = host::readTransport();
    if (s != sounds_.end() && s->second.preset && !s->second.ours && s->second.ms < kSlowMs && !(transport && transport->playing)) readSound(own.device);
}

void WatchedValues::after(const host::Own& own)
{
    const size_t his = changes_.size();
    if (own.what == What::Command) commandRan();
    eachOf(own);
    changes_.resize(his);
    if (own.what == What::Mix && own.value == MixValue::Solo)
        for (auto& [id, c] : channels_) c.soloOurs = c.soloOurs || (id != own.channel && c.switches);
    if (const auto s = sounds_.find(own.device); s != sounds_.end()) s->second.ours = steadyMs_();
}

std::vector<std::string> WatchedValues::untold() const
{
    std::vector<std::string> out;
    for (const auto& [id, s] : sounds_)
        if (!s.untold.empty()) out.push_back(s.name + ": " + s.untold);
    return out;
}

} // namespace cunductor::requests
