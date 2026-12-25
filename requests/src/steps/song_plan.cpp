#include "song_plan.h"

#include <algorithm>
#include <cmath>

#include "../curve_math.h"

namespace cunductor::requests::plan {
namespace {

using curves::kNear;
using curves::kTick;

bool near(double a, double b) { return std::fabs(a - b) < kNear; }
bool before(double a, double b) { return a < b - kNear; }

// How much faster it gets over a quarter note from point `i` on, 0 = not at all.
double rise(const Points& all, size_t i)
{
    const bool ramps = i + 1 < all.size() && all[i + 1].ramp && std::fabs(all[i + 1].bpm - all[i].bpm) > 1e-9;
    return ramps ? (all[i + 1].bpm - all[i].bpm) / (all[i + 1].at - all[i].at) : 0;
}
double lasts(double quarters, double bpm, double by) { return by ? 60 / by * std::log1p(quarters * by / bpm) : quarters * 60 / bpm; }

} // namespace

bool sameBpm(double a, double b) { return std::fabs(a - b) < 5e-4; }
bool same(const host::TempoPoint& a, const host::TempoPoint& b) { return near(a.at, b.at) && sameBpm(a.bpm, b.bpm) && a.ramp == b.ramp; }

double bpmAt(const Points& all, double at)
{
    size_t i = 0;
    while (i + 1 < all.size() && !before(at, all[i + 1].at)) ++i;
    if (i + 1 == all.size() || !all[i + 1].ramp || at <= all[i].at) return all[i].bpm;
    return all[i].bpm + (all[i + 1].bpm - all[i].bpm) * (at - all[i].at) / (all[i + 1].at - all[i].at);
}

double secondsAt(const Points& all, double at)
{
    double seconds = 0;
    for (size_t i = 0; i < all.size() && all[i].at < at; ++i)
        seconds += lasts((i + 1 < all.size() ? std::min(at, all[i + 1].at) : at) - all[i].at, all[i].bpm, rise(all, i));
    return seconds;
}

double placeAt(const Points& all, double seconds)
{
    for (size_t i = 0;; ++i) {
        const double by = rise(all, i);
        const double whole = i + 1 < all.size() ? lasts(all[i + 1].at - all[i].at, all[i].bpm, by) : 0;
        if (i + 1 == all.size() || seconds < whole) return all[i].at + (by ? all[i].bpm / by * std::expm1(seconds * by / 60) : seconds * all[i].bpm / 60);
        seconds -= whole;
    }
}

Points tempo(const Points& old, double from, double to, Points fresh, bool stay, double end)
{
    Points out, behind;
    bool rampsIn = false;                                       // over `from`
    for (const host::TempoPoint& p : old) {
        if (before(p.at, from)) out.push_back(p);
        else {
            if (out.size() && behind.empty() && !rampsIn) rampsIn = p.ramp;
            behind.push_back(p);
        }
    }
    const double was = bpmAt(old, from);
    const bool there = !fresh.empty() && near(fresh[0].at, from);
    if (out.empty()) {
        if (!there) out.push_back(old[0]);
        else fresh[0].ramp = false;
    } else if (rampsIn) {
        // It still arrives where it was going, or a tick before the new tempo.
        if (!there) out.push_back({ from, was, true });
        else if (sameBpm(fresh[0].bpm, was)) fresh[0].ramp = true;
        else {
            if (before(out.back().at, from - kTick)) out.push_back({ from - kTick, bpmAt(old, from - kTick), true });
            fresh[0].ramp = false;
        }
    } else if (there) fresh[0].ramp = false;
    else if (!fresh.empty() && fresh[0].ramp) out.push_back({ from, was, false });

    const bool ends = !fresh.empty() && near(fresh.back().at, to) && before(from, to);
    out.insert(out.end(), fresh.begin(), fresh.end());
    std::erase_if(behind, [&](const host::TempoPoint& p) { return before(p.at, to) || (stay && near(p.at, to) && (ends || !before(from, to))); });
    if (stay) {
        if (!behind.empty() && behind[0].ramp && !sameBpm(out.back().bpm, bpmAt(old, out.back().at))) behind[0].ramp = false;
    } else if (before(to, end)) {
        const double back = bpmAt(old, to);
        const bool begins = !behind.empty() && near(behind[0].at, to);
        if (ends && sameBpm(out.back().bpm, back)) {
            if (begins) behind.erase(behind.begin());
        } else {
            if (ends) out.back().at = to - kTick;
            if (begins) behind[0].ramp = false;
            else if (!sameBpm(out.back().bpm, back) || (!behind.empty() && behind[0].ramp)) behind.insert(behind.begin(), { to, back, false });
        }
    }
    out.insert(out.end(), behind.begin(), behind.end());
    // One that changes nothing: the same tempo before it, and no ramp on either side.
    for (size_t i = 1; i < out.size();)
        if (!out[i].ramp && sameBpm(out[i].bpm, out[i - 1].bpm) && !(i + 1 < out.size() && out[i + 1].ramp) && std::none_of(old.begin(), old.end(), [&](const auto& p) { return same(p, out[i]); })) out.erase(out.begin() + (ptrdiff_t)i);
        else ++i;
    return out;
}

bool same(const host::Signature& a, const host::Signature& b) { return a.bar == b.bar && a.beats == b.beats && a.unit == b.unit; }

const host::Signature& signatureAt(const Signatures& all, int bar)
{
    size_t i = 0;
    while (i + 1 < all.size() && all[i + 1].bar <= bar) ++i;
    return all[i];
}

Signatures merged(const Signatures& all)
{
    Signatures out;
    for (const host::Signature& s : all)
        if (out.empty() || s.beats != out.back().beats || s.unit != out.back().unit) out.push_back(s);
    return out;
}

Signatures signature(const Signatures& old, int bar, int bars, int beats, int unit)
{
    Signatures now;
    const host::Signature back = signatureAt(old, bar + bars);
    for (const host::Signature& s : old)
        if (s.bar < bar) now.push_back(s);
    now.push_back({ bar, beats, unit });
    if (bars) now.push_back({ bar + bars, back.beats, back.unit });
    for (const host::Signature& s : old)
        if (s.bar > bar + bars) now.push_back(s);
    now = merged(now);
    now[0].at = 0;
    for (size_t i = 1; i < now.size(); ++i) now[i].at = now[i - 1].at + (now[i].bar - now[i - 1].bar) * 4.0 * now[i - 1].beats / now[i - 1].unit;
    return now;
}

bool same(const host::Chord& a, const host::Chord& b) { return near(a.at, b.at) && a.notes == b.notes && (!a.notes || (a.root == b.root && a.bass == b.bass)); }

Chords chords(const Chords& old, double from, double to, const Chords& fresh, bool stay, double end)
{
    Chords out;
    const host::Chord* held = nullptr;                          // at `to`, from before
    for (const host::Chord& c : old) {
        if (before(c.at, from)) out.push_back(c);
        if (!before(to, c.at)) held = &c;
    }
    out.insert(out.end(), fresh.begin(), fresh.end());
    const bool begins = held && near(held->at, to);
    if (!stay && !begins && held && before(to, end)) {
        host::Chord back = *held;
        back.at = to;
        host::Chord last = out.empty() ? host::Chord() : out.back();
        last.at = to;
        if (out.empty() || !same(last, back)) out.push_back(std::move(back));
    }
    for (const host::Chord& c : old)
        if (before(to, c.at) || (near(c.at, to) && (fresh.empty() || !near(fresh.back().at, to)))) out.push_back(c);
    return out;
}

} // namespace cunductor::requests::plan
