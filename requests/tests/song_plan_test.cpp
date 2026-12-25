// What a range of the tempo, the time signatures and the chords becomes, without Cubase.
#include <algorithm>
#include <cmath>

#include "check.h"
#include "steps/song_plan.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

constexpr double kTick = 1.0 / 480;

template <class T>
bool same(const std::vector<T>& a, const std::vector<T>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const T& x, const T& y) { return plan::same(x, y); });
}

void tempos()
{
    using P = plan::Points;
    const P one = { { 0, 120 } }, jump = { { 0, 120 }, { 16, 100 } }, ramp = { { 0, 120 }, { 8, 120 }, { 16, 80, true } };
    CHECK(plan::bpmAt(ramp, 12) == 100 && plan::bpmAt(ramp, 7) == 120 && plan::bpmAt(ramp, 16) == 80 && plan::bpmAt(ramp, 99) == 80);
    // a stretch and back, up to the next change, to the end
    CHECK(same(plan::tempo(one, 8, 12, { { 8, 140 } }, false, 400), P{ { 0, 120 }, { 8, 140 }, { 12, 120 } }));
    CHECK(same(plan::tempo(jump, 8, 16, { { 8, 140 } }, true, 400), P{ { 0, 120 }, { 8, 140 }, { 16, 100 } }));
    CHECK(same(plan::tempo(one, 8, 400, { { 8, 140 } }, false, 400), P{ { 0, 120 }, { 8, 140 } }));
    CHECK(same(plan::tempo(jump, 16, 16, { { 16, 90 } }, true, 400), P{ { 0, 120 }, { 16, 90 } }));
    // a ramp of its own begins where it is asked to, not at the point before
    CHECK(same(plan::tempo(one, 8, 16, { { 8, 120 }, { 16, 90, true } }, true, 400), P{ { 0, 120 }, { 8, 120 }, { 16, 90, true } }));
    // ... and back at its end: a tick before it
    CHECK(same(plan::tempo(one, 8, 16, { { 8, 120 }, { 16, 90, true } }, false, 400), P{ { 0, 120 }, { 8, 120 }, { 16 - kTick, 90, true }, { 16, 120 } }));
    // inside a ramp of his: before and behind the range it goes as it did
    const P cut = plan::tempo(ramp, 10, 12, { { 10, 60 } }, false, 400);
    CHECK(cut.size() == 6 && std::fabs(cut[2].bpm - 110) < 0.02 && cut[2].ramp && plan::same(cut[3], { 10, 60 }) && plan::same(cut[4], { 12, 100 }) && plan::same(cut[5], { 16, 80, true }));
    for (double at : { 9.0, 13.0, 15.0 }) CHECK(std::fabs(plan::bpmAt(cut, at) - plan::bpmAt(ramp, at)) < 1e-6);
    // up to the next change: what was a ramp to it is a jump
    CHECK(same(plan::tempo(ramp, 10, 16, { { 10, 60 } }, true, 400), P{ { 0, 120 }, { 8, 120 }, { 10 - kTick, 110 + 5 * kTick, true }, { 10, 60 }, { 16, 80 } }));
    // cleared, and what changes nothing is left out
    CHECK(same(plan::tempo({ { 0, 120 }, { 8, 90 }, { 12, 120 } }, 8, 12, {}, false, 400), P{ { 0, 120 }, { 12, 120 } }));
    CHECK(same(plan::tempo(one, 8, 12, { { 8, 120 } }, false, 400), one));
    CHECK(same(plan::tempo(one, 0, 8, { { 0, 100 } }, false, 400), P{ { 0, 100 }, { 8, 120 } }));
}

void signatures()
{
    using S = plan::Signatures;
    const S four = { { 1, 4, 4 } }, two = { { 1, 4, 4 }, { 9, 3, 4 } };
    const S odd = plan::signature(four, 17, 1, 7, 8);
    CHECK(same(odd, S{ { 1, 4, 4 }, { 17, 7, 8 }, { 18, 4, 4 } }) && odd[1].at == 64 && odd[2].at == 67.5);
    CHECK(same(plan::signature(two, 5, 0, 6, 8), S{ { 1, 4, 4 }, { 5, 6, 8 }, { 9, 3, 4 } }) && plan::signature(two, 5, 0, 6, 8)[2].at == 28);
    CHECK(same(plan::signature(two, 5, 8, 6, 8), S{ { 1, 4, 4 }, { 5, 6, 8 }, { 13, 3, 4 } }));
    CHECK(same(plan::signature(two, 9, 0, 4, 4), four) && same(plan::signature(two, 1, 0, 3, 4), S{ { 1, 3, 4 } }));
}

void chords()
{
    using C = plan::Chords;
    const host::Chord a{ 0, 9, 9, 0x44 }, f{ 4, 5, 5, 0x48 }, g{ 8, 7, 7, 0x48 };
    const auto at = [](host::Chord c, double place) { return c.at = place, c; };
    CHECK(same(plan::chords({}, 4, 8, { f, g }, true, 400), C{ f, g }));
    CHECK(same(plan::chords({ a }, 4, 8, { f }, false, 400), C{ a, f, at(a, 8) }));                          // the one from before is back
    CHECK(same(plan::chords({ a }, 4, 4, { f }, true, 400), C{ a, f }));
    CHECK(same(plan::chords({ a, at(a, 8) }, 4, 8, { f, g }, true, 400), C{ a, f, g }));                    // the last one takes the place of what is there
    CHECK(same(plan::chords({ a, f, g }, 4, 8, {}, false, 400), C{ a, g }));
    CHECK(same(plan::chords({ a, f }, 4, 8, {}, false, 400), C{ a, at(f, 8) }));
    CHECK(same(plan::chords({ a }, 4, 400, { f }, false, 400), C{ a, f }));
}

// 2 s of 120, then evenly down to 60 over 8 quarter notes: 8 * ln 2 s.
void seconds()
{
    const plan::Points all = { { 0, 120 }, { 4, 120 }, { 12, 60, true }, { 16, 90 } };
    const double end = 2 + 8 * std::log(2.0);
    CHECK(plan::secondsAt(all, 4) == 2 && std::fabs(plan::secondsAt(all, 12) - end) < 1e-9 && std::fabs(plan::secondsAt(all, 16) - end - 4) < 1e-9 && std::fabs(plan::secondsAt(all, 19) - end - 6) < 1e-9);
    for (double at : { 0.0, 3.0, 4.0, 7.5, 12.0, 14.0, 16.0, 99.0 }) CHECK(std::fabs(plan::placeAt(all, plan::secondsAt(all, at)) - at) < 1e-9);
}

} // namespace

void songPlanTests()
{
    tempos();
    seconds();
    signatures();
    chords();
}
