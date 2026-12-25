#include "cunductor/midi_out.h"

#include <algorithm>

#include "cunductor/own_change.h"
#include "chain_api.h"
#include "internal.h"

namespace cunductor::host {
namespace {

CuTrack trackOfHandle(uint64_t t) { return (CuTrack)(uintptr_t)t; }

MidiPort of(const CuMidiPort& p) { return { p.id, p.nameUtf8 }; }

} // namespace

bool samePort(const MidiPort& a, const MidiPort& b) { return a.name == b.name && (!a.id || !b.id || a.id == b.id); }

std::string midiOutMissing()
{
    if (!C) return chainMissing();
    return CU_SVC_HAS_FN(CuChainApi, C, midiOut) && CU_SVC_HAS_FN(CuChainApi, C, midiPorts) && CU_SVC_HAS_FN(CuChainApi, C, setMidiOut)
        ? "" : "this Cubays core cannot set MIDI outputs";
}

std::optional<MidiOut> readMidiOut(uint64_t track)
{
    CuMidiOut now{ sizeof now };
    if (!midiOutMissing().empty() || !track || C->midiOut(trackOfHandle(track), &now) != CU_CHAIN_OK || (now.flags & CU_MIDI_OUT_FIXED)) return std::nullopt;
    return MidiOut{ of(now.port), now.channel };
}

std::optional<std::vector<MidiPort>> midiPorts(uint64_t track)
{
    const int n = midiOutMissing().empty() && track ? C->midiPorts(trackOfHandle(track), nullptr, 0) : -1;
    if (n < 0) return std::nullopt;
    std::vector<CuMidiPort> all((size_t)n);
    all.resize((size_t)std::clamp(n ? C->midiPorts(trackOfHandle(track), all.data(), n) : 0, 0, n));
    std::vector<MidiPort> out;
    for (const CuMidiPort& p : all) out.push_back(of(p));
    return out;
}

ChainWritten writeMidiOut(uint64_t track, const std::optional<MidiPort>& port, std::optional<int> channel, bool tryOnly)
{
    if (const std::string why = midiOutMissing(); !why.empty()) return { ChainWritten::How::Refused, why };
    CuMidiPort want{};
    if (port) {
        want.id = port->id;
        port->name.copy(want.nameUtf8, sizeof want.nameUtf8 - 1);
    }
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::MidiOut, .channel = channelOf(track) });
    return chainWritten(C->setMidiOut(H, trackOfHandle(track), port ? &want : nullptr, channel.value_or(CU_MIDI_LEAVE), tryOnly ? CU_CHAIN_CHECK_ONLY : 0, nullptr));
}

} // namespace cunductor::host
