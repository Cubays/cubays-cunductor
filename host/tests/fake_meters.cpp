// The meters of the made-up Cubase: they show what a test has put there.
#include "fake_state.h"

namespace cunductor::host {
namespace {

int levelStatus(uint64_t channel)
{
    const auto c = F->channels.find(channel);
    if (channel != 1 && !(channel == 2 && F->secondOutput) && c == F->channels.end()) return CU_METERS_GONE;
    return c != F->channels.end() && (c->second.midi || c->second.vca) ? CU_METERS_NO_LEVEL : CU_METERS_OK;
}

} // namespace

void fakeMeters(CuMetersApi& m)
{
    m = { CU_METERS_API_VERSION, sizeof m };
    m.read = [](CuDeviceId channel, CuMeterLevels* out) {
        if (const int s = levelStatus(channel)) return s;
        out->position = F->meters[channel].beforeFader ? CU_METERS_INPUT : CU_METERS_POST_PANNER;
        return (int)CU_METERS_OK;
    };
    m.watch = [](const CuHost*, const CuDeviceId* channels, int count, double seconds) {
        std::vector<uint64_t> all;
        for (int i = 0; i < count; ++i)
            if (levelStatus(channels[i]) == CU_METERS_OK) all.push_back(channels[i]);
        if (all.empty()) return (int)CU_METERS_NO_LEVEL;
        F->watched = std::move(all), F->watchState = CU_METERS_RUNNING, F->watchLimit = seconds;
        return (int)F->watched.size();
    };
    m.result = [](const CuHost*, CuMeterWatch* out) {
        if (!F->watchState) return (int)CU_METERS_NO_WATCH;
        out->state = F->watchState, out->seconds = 61.6, out->limitSeconds = F->watchLimit, out->channels = (int)F->watched.size();
        return (int)CU_METERS_OK;
    };
    m.watched = [](const CuHost*, int, CuDeviceId* out, int cap) {
        for (int i = 0; out && i < cap && i < (int)F->watched.size(); ++i) out[i] = F->watched[(size_t)i];
        return (int)F->watched.size();
    };
    m.channel = [](const CuHost*, CuDeviceId channel, CuMeterChannel* c, CuMeterOver* overs, int cap) {
        if (std::find(F->watched.begin(), F->watched.end(), channel) == F->watched.end()) return (int)CU_METERS_GONE;
        const FakeCubase::Meter& is = F->meters[channel];
        // Even a muted stereo channel reports two sides after the first silent block.
        c->sides = 2;
        c->highest[0] = is.highest > CU_METERS_SILENCE_DB ? is.highest - 1 : is.highest;
        c->highest[1] = is.highest;
        c->stretches = (int)is.overs.size() + is.dropped;
        for (int i = 0; i < cap && i < (int)is.overs.size(); ++i) {
            const Over& o = is.overs[(size_t)i];
            overs[i] = { o.from, o.to, 0, 0, o.db, o.times, 1, o.playing ? 0u : (uint32_t)CU_METERS_NOT_PLAYING };
        }
        return (int)is.overs.size();
    };
    m.stop = [](const CuHost*) {
        if (F->watchState == CU_METERS_RUNNING) F->watchState = CU_METERS_STOPPED;
        return (int)CU_METERS_OK;
    };
}

} // namespace cunductor::host
