// The tempo, the time signatures and the chords of a song as they will be when a range of them is written, without Cubase. What
// lies outside the range sounds as before.
#pragma once
#include <vector>

#include "cunductor/chords.h"
#include "cunductor/signatures.h"
#include "cunductor/tempo.h"

namespace cunductor::requests::plan {

constexpr double kWhole = 1e7;              // behind the end of every project, in quarter notes

using Points = std::vector<host::TempoPoint>;
bool sameBpm(double a, double b);           // as Cubase shows them, which it keeps a little off
bool same(const host::TempoPoint& a, const host::TempoPoint& b);
double bpmAt(const Points& all, double at);
double secondsAt(const Points& all, double at);         // from the start of the project
double placeAt(const Points& all, double seconds);
// `fresh` rises, in [from, to]. stay: behind the last one its tempo holds up to the next change; else at `to` the tempo is as before,
// and a point of `fresh` that lies there is where a ramp ends. `end`: of the project.
Points tempo(const Points& old, double from, double to, Points fresh, bool stay, double end);

using Signatures = std::vector<host::Signature>;
bool same(const host::Signature& a, const host::Signature& b);
const host::Signature& signatureAt(const Signatures& all, int bar);
Signatures merged(const Signatures& all);   // without those that say what holds already
// bars 0 = up to the next one, else the one from before is back after them. The places of the later ones are counted anew.
Signatures signature(const Signatures& old, int bar, int bars, int beats, int unit);

using Chords = std::vector<host::Chord>;
bool same(const host::Chord& a, const host::Chord& b);
// `fresh` rises, in [from, to). stay: the last one holds up to the next chord; else at `to` the chord from before begins again.
Chords chords(const Chords& old, double from, double to, const Chords& fresh, bool stay, double end);

} // namespace cunductor::requests::plan
