// The global service of the made-up Cubase. It refuses what the header of the real one says it refuses. Of the ways to write a range
// it knows CU_GLB_AFTER_RAW, the only one Cunductor uses, and of chords the plain ones.
#include <cubays/service_global.h>

#include <cmath>

#include "fake_state.h"

namespace cunductor::host {
namespace {

constexpr double kTick = 1.0 / 480, kSame = kTick / 100;

bool isCycle(const FakeCubase::Marker& m) { return m.end > m.start; }

template <class T, class At>
int listed(const std::vector<T>& all, double from, double to, int cap, At at)
{
    int n = 0;
    for (const T& x : all)
        if (x.at >= from - kSame && x.at < to - kSame) {
            if (n < cap) at(n, x);
            ++n;
        }
    return n;
}

// What both kinds of ranges are refused for. `last`: the last one may lie at the end of the range.
template <class T>
int checkRange(double from, double to, const T* all, int count, int after, bool last)
{
    if (count < 0 || count > CU_GLB_POINTS_MAX || (count && !all) || after != CU_GLB_AFTER_RAW || !std::isfinite(from) || std::isnan(to)) return CU_ARR_BAD_ARG;
    if (from < 0 || from > projectLength() + kSame || to < from) return CU_ARR_OUT_OF_RANGE;
    for (int i = 0; i < count; ++i) {
        if (!std::isfinite(all[i].ppq) || (i && all[i].ppq < all[i - 1].ppq + kSame)) return CU_ARR_BAD_ARG;
        if (all[i].ppq < from - kSame || all[i].ppq > to + kSame || (!last && all[i].ppq > to - kSame) || all[i].ppq > projectLength() + kSame) return CU_ARR_OUT_OF_RANGE;
    }
    return CU_ARR_OK;
}

// ---- tempo

int tempoInfo(CuGlbTempoInfo* out)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    *out = { out->structSize, !F->fixedTempo, F->bpm, (int32_t)F->tempo.size(), 0, 1, 360 };
    return CU_ARR_OK;
}
int tempoList(double from, double to, CuGlbTempoPoint* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    return listed(F->tempo, from, to, out ? cap : 0, [&](int i, const FakeCubase::TempoPoint& p) { out[i] = { p.at, p.bpm * (1 - 8e-8), p.ramp, 0 }; });     // a little off, as the real one
}
int tempoReplace(const CuHost*, double from, double to, const CuGlbTempoPoint* points, int count, int after, CuGlbWritten*)
{
    return editing([&] {
        if (const int s = checkRange(from, to, points, count, after, true)) return s;
        for (int i = 0; i < count; ++i)
            if (!(points[i].bpm >= 1 && points[i].bpm <= 360)) return (int)CU_ARR_OUT_OF_RANGE;
        const double first = F->tempo[0].bpm;
        followTempo([&] {
            std::erase_if(F->tempo, [&](const auto& p) { return (p.at >= from - kSame && p.at < to - kSame) || (count && std::fabs(p.at - points[count - 1].ppq) < kSame); });
            for (int i = 0; i < count; ++i) F->tempo.push_back({ points[i].ppq, points[i].bpm, points[i].ramp != 0 });
            std::sort(F->tempo.begin(), F->tempo.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
            if (F->tempo.empty() || F->tempo[0].at > kSame) F->tempo.insert(F->tempo.begin(), { 0, first });
            F->tempo[0].ramp = false;
        });
        return (int)CU_ARR_OK;
    });
}
int setTempoTrack(const CuHost*, int on, const char*)
{
    return editing([&] { return followTempo([&] { F->fixedTempo = !on; }), CU_ARR_OK; });
}

// ---- time signatures

int signatureList(CuGlbSignature* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    int n = 0, bar = 1;
    double at = 0;
    std::pair<int, int> sig = F->signatures.begin()->second;
    for (const auto& [from, s] : F->signatures) {
        at += (from - bar) * 4.0 * sig.first / sig.second;
        bar = from, sig = s;
        if (out && n < cap) out[n] = { from, s.first, s.second, 0, at };
        ++n;
    }
    return n;
}
double startOf(int bar)
{
    CuArrPosition p{ sizeof p };
    CuArrangeApi a{};
    fakeArrange(a);
    return a.posAtBar(bar, 1, &p) == CU_ARR_OK ? p.barPpq : -1;
}
int signatureSet(const CuHost*, int32_t bar, int32_t bars, int32_t num, int32_t den, CuGlbWritten*)
{
    return editing([&] {
        if (bars < 0) return CU_ARR_BAD_ARG;
        if (bar < 1 || startOf(bar) >= projectLength() || num < 1 || num > 32 || den < 1 || den > 32 || (den & (den - 1))) return CU_ARR_OUT_OF_RANGE;
        const auto held = [&](int b) { return std::prev(F->signatures.upper_bound(b))->second; };
        const auto back = held(bar + bars);
        const auto put = [&](int b, std::pair<int, int> s) {        // one that says what holds already is left out
            F->signatures.erase(b);
            if (b == 1 || held(b) != s) F->signatures[b] = s;
        };
        if (bars) F->signatures.erase(F->signatures.upper_bound(bar), F->signatures.upper_bound(bar + bars));
        put(bar, { num, den });
        if (bars) put(bar + bars, back);
        return CU_ARR_OK;
    });
}
int signatureRemove(const CuHost*, int32_t bar)
{
    return editing([&] { return bar == 1 ? CU_ARR_BAD_ARG : F->signatures.erase(bar) ? CU_ARR_OK : CU_ARR_GONE; });
}

// ---- markers

int markerList(CuSongMarker* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    for (int i = 0; out && i < cap && i < (int)F->markers.size(); ++i) {
        const FakeCubase::Marker& m = F->markers[(size_t)i];
        out[i] = { m.start, m.end, m.number, (m.end > m.start ? CU_SONG_MARKER_CYCLE : 0u) | (m.selected ? CU_SONG_MARKER_SELECTED : 0u) };
        copy(m.name, out[i].nameUtf8, sizeof out[i].nameUtf8);
    }
    return (int)F->markers.size();
}
FakeCubase::Marker* markerWith(bool cycle, int number)
{
    const auto m = std::find_if(F->markers.begin(), F->markers.end(), [&](const auto& x) { return isCycle(x) == cycle && x.number == number; });
    return m == F->markers.end() ? nullptr : &*m;
}
int checkPlace(const CuSongMarker& m)
{
    const bool cycle = (m.flags & CU_SONG_MARKER_CYCLE) != 0;
    return m.startPpq < 0 || m.startPpq > projectLength() + 1e-5 || (cycle && (!(m.endPpq > m.startPpq) || m.endPpq > projectLength() + 1e-5)) ? CU_ARR_OUT_OF_RANGE : CU_ARR_OK;
}
void sortMarkers()
{
    std::stable_sort(F->markers.begin(), F->markers.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
}
int markerAdd(const CuHost*, const CuSongMarker* m, int32_t* number)
{
    return editing([&] {
        const bool cycle = (m->flags & CU_SONG_MARKER_CYCLE) != 0;
        if (const int s = checkPlace(*m)) return s;
        int n = m->number;
        if (n <= 0 || markerWith(cycle, n))
            for (n = 1; markerWith(cycle, n);) ++n;
        F->markers.push_back({ m->startPpq, cycle ? m->endPpq : m->startPpq, n, m->nameUtf8 });
        sortMarkers();
        if (number) *number = n;
        return (int)CU_ARR_OK;
    });
}
FakeCubase::Marker* named(const CuSongMarker* which)
{
    FakeCubase::Marker* m = markerWith((which->flags & CU_SONG_MARKER_CYCLE) != 0, which->number);
    return m && std::fabs(m->start - which->startPpq) <= kTick ? m : nullptr;
}
int markerChange(const CuHost*, const CuSongMarker* which, const CuSongMarker* to)
{
    return editing([&] {
        FakeCubase::Marker* m = named(which);
        if (!m) return (int)CU_ARR_GONE;
        if ((which->flags ^ to->flags) & CU_SONG_MARKER_CYCLE) return (int)CU_ARR_BAD_ARG;
        if (const int s = checkPlace(*to)) return s;
        m->start = to->startPpq;
        m->end = to->flags & CU_SONG_MARKER_CYCLE ? to->endPpq : to->startPpq;
        m->name = to->nameUtf8;
        sortMarkers();
        return (int)CU_ARR_OK;
    });
}
int markerDelete(const CuHost*, const CuSongMarker* which)
{
    return editing([&] {
        FakeCubase::Marker* m = named(which);
        if (!m) return CU_ARR_GONE;
        F->markers.erase(F->markers.begin() + (m - F->markers.data()));
        return CU_ARR_OK;
    });
}

// ---- chords

const char* const kNotes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
struct Kind {
    const char* text;
    unsigned notes;
    const char* shown;      // by Cubase
};
constexpr Kind kKinds[] = { { "maj7", 0x448, "maj7" }, { "m7", 0x244, "m7" }, { "m7b5", 0x224, "\xC3\x98" }, { "7", 0x248, "7" }, { "9", 0x24A, "7/9" }, { "add9", 0x4A, "9" }, { "7add13", 0x348, "7/13" },
                            { "m", 0x44, "m" }, { "sus4", 0x50, "sus4" }, { "dim", 0x24, "dim" }, { "", 0x48, "" } };

int chordInfo(CuGlbChordInfo* out)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    *out = { out->structSize, !F->chords.empty(), (int32_t)F->chords.size() };
    for (const auto& t : F->tracks) out->followers += t.follow != 0;
    return CU_ARR_OK;
}
int chordList(double from, double to, CuGlbChord* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    return listed(F->chords, from, to, out ? cap : 0, [&](int i, const FakeCubase::Chord& c) {
        out[i] = { sizeof(CuGlbChord), c.root, c.bass, c.notes, c.at, {} };
        std::string name;
        for (const Kind& k : kKinds)
            if (c.notes == k.notes) name = (c.root == 10 ? "Bb" : std::string(kNotes[c.root])) + k.shown + (c.bass == c.root ? "" : std::string("/") + kNotes[c.bass]);
        copy(name, out[i].nameUtf8, sizeof out[i].nameUtf8);
    });
}
int noteAt(std::string& text)
{
    const size_t at = text.empty() ? std::string::npos : std::string("C D EF G A B").find(text[0]);
    if (at == std::string::npos || text[0] == ' ') return -1;
    text.erase(0, 1);
    int note = (int)at;
    for (; !text.empty() && (text[0] == '#' || text[0] == 'b'); text.erase(0, 1)) note += text[0] == '#' ? 1 : -1;
    return (note + 12) % 12;
}
int chordParse(const char* text, CuGlbChord* out)
{
    std::string rest = text;
    *out = { sizeof *out };
    if (rest == "N.C.") return CU_ARR_OK;
    out->root = out->bass = noteAt(rest);
    if (out->root < 0) return CU_ARR_BAD_ARG;
    if (const size_t slash = rest.find('/'); slash != std::string::npos) {
        std::string low = rest.substr(slash + 1);
        rest.erase(slash);
        if ((out->bass = noteAt(low)) < 0 || !low.empty()) return CU_ARR_BAD_ARG;
    }
    for (const Kind& k : kKinds)
        if (rest == k.text) return out->notes = k.notes, CU_ARR_OK;
    return CU_ARR_BAD_ARG;
}
int rootAt(const std::vector<FakeCubase::Chord>& chords, double at)
{
    int root = 0;
    for (const auto& c : chords)
        if (c.at <= at + 1e-4 && c.notes) root = c.root;
    return root;
}
int chordsReplace(const CuHost*, double from, double to, const CuGlbChord* chords, int count, int after, CuGlbWritten* out)
{
    return editing([&] {
        if (const int s = checkRange(from, to, chords, count, after, to <= from + kSame)) return s;
        for (int i = 0; i < count; ++i)
            if (chords[i].root < 0 || chords[i].root > 11 || chords[i].bass < 0 || chords[i].bass > 11 || chords[i].notes > 0x7FF) return (int)CU_ARR_OUT_OF_RANGE;
        if (F->chordsLocked) return (int)CU_ARR_LOCKED;
        const std::vector<FakeCubase::Chord> was = F->chords;
        std::erase_if(F->chords, [&](const auto& c) { return c.at >= from - kSame && c.at < to - kSame; });
        for (int i = 0; i < count; ++i) F->chords.push_back({ chords[i].ppq, chords[i].root, chords[i].bass, chords[i].notes });
        std::sort(F->chords.begin(), F->chords.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
        // What follows plays its notes as far above the root as before.
        for (auto& t : F->tracks) {
            bool other = false;
            for (auto& [id, p] : t.parts)
                for (auto& [n, note] : p.notes)
                    if (const int up = rootAt(F->chords, note.start) - rootAt(was, note.start); t.follow && up) note.pitch += up + (F->followsLoosely ? 12 : 0), other = true;
            if (other && out && out->tracksChanged++ < CU_GLB_TRACKS_MAX) out->tracks[out->tracksChanged - 1] = handle(t.handle);
        }
        return (int)CU_ARR_OK;
    });
}
int follows(CuTrack t)
{
    const auto* track = F->track(of(t));
    return !track ? CU_ARR_GONE : track->type == CU_TRACK_MIDI || track->type == CU_TRACK_INSTRUMENT ? track->follow : CU_ARR_WRONG_KIND;
}

// ---- arranger

int sectionList(CuGlbSection* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    for (int i = 0; out && i < cap && i < (int)F->sections.size(); ++i) {
        const FakeCubase::Section& s = F->sections[(size_t)i];
        out[i] = { sizeof(CuGlbSection), 1, 1, 0, s.start, s.end, {} };
        copy(s.name, out[i].nameUtf8, sizeof out[i].nameUtf8);
    }
    return (int)F->sections.size();
}
bool inProject(double start, double end) { return start >= 0 && end > start && end <= projectLength() + 1e-5; }
void sortSections()                         // from the left, and the chains with them
{
    std::vector<size_t> order(F->sections.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [](size_t a, size_t b) { return F->sections[a].start < F->sections[b].start; });
    std::vector<FakeCubase::Section> now;
    for (size_t i : order) now.push_back(F->sections[i]);
    F->sections = now;
    for (auto& c : F->chains)
        for (int& p : c.plays) p = (int)(std::find(order.begin(), order.end(), (size_t)p) - order.begin());
}
int sectionAdd(const CuHost*, const CuGlbSection* s, int32_t*)
{
    return editing([&] {
        if (!inProject(s->startPpq, s->endPpq)) return CU_ARR_OUT_OF_RANGE;
        F->sections.push_back({ s->startPpq, s->endPpq, s->nameUtf8 });
        sortSections();
        return CU_ARR_OK;
    });
}
int sectionChange(const CuHost*, int32_t index, uint32_t fields, const CuGlbSection* to)
{
    return editing([&] {
        if ((fields & ~7u) || ((fields & CU_GLB_SECTION_NAME) && !to->nameUtf8[0])) return CU_ARR_BAD_ARG;
        if (index < 0 || index >= (int)F->sections.size()) return CU_ARR_GONE;
        FakeCubase::Section& s = F->sections[(size_t)index];
        const double start = fields & CU_GLB_SECTION_START ? to->startPpq : s.start, end = fields & CU_GLB_SECTION_END ? to->endPpq : start + s.end - s.start;
        if (!inProject(start, end)) return CU_ARR_OUT_OF_RANGE;
        s.start = start;
        s.end = end;
        if (fields & CU_GLB_SECTION_NAME) s.name = to->nameUtf8;
        sortSections();
        return CU_ARR_OK;
    });
}
int sectionDelete(const CuHost*, int32_t index)
{
    return editing([&] {
        if (index < 0 || index >= (int)F->sections.size()) return CU_ARR_GONE;
        F->sections.erase(F->sections.begin() + index);
        for (auto& c : F->chains) {
            std::erase(c.plays, index);
            for (int& p : c.plays) p -= p > index;
        }
        return CU_ARR_OK;
    });
}
int chainList(CuGlbChain* out, int cap)
{
    if (!F->key) return CU_ARR_NO_PROJECT;
    for (int i = 0; out && i < cap && i < (int)F->chains.size(); ++i) {
        out[i] = { sizeof(CuGlbChain), F->chains[(size_t)i].active, (int32_t)F->chains[(size_t)i].plays.size(), 0, {} };
        copy(F->chains[(size_t)i].name, out[i].nameUtf8, sizeof out[i].nameUtf8);
    }
    return (int)F->chains.size();
}
int chainSteps(int32_t chain, CuGlbChainStep* out, int cap)
{
    if (chain < 0 || chain >= (int)F->chains.size()) return CU_ARR_GONE;
    const std::vector<int>& plays = F->chains[(size_t)chain].plays;
    for (int i = 0; out && i < cap && i < (int)plays.size(); ++i) out[i] = { plays[(size_t)i], i, 1, 1, 1, 1 };
    return (int)plays.size();
}

} // namespace

double FakeCubase::bpmAt(double ppq) const
{
    if (fixedTempo) return bpm;
    size_t i = 0;
    while (i + 1 < tempo.size() && tempo[i + 1].at <= ppq + kSame) ++i;
    if (i + 1 == tempo.size() || !tempo[i + 1].ramp) return tempo[i].bpm;
    return tempo[i].bpm + (tempo[i + 1].bpm - tempo[i].bpm) * (ppq - tempo[i].at) / (tempo[i + 1].at - tempo[i].at);
}

double FakeCubase::secondsAt(double ppq) const
{
    if (fixedTempo) return ppq * 60 / bpm;
    double seconds = 0;
    for (size_t i = 0; i < tempo.size() && tempo[i].at < ppq; ++i) {
        const double to = i + 1 < tempo.size() ? std::min(ppq, tempo[i + 1].at) : ppq;
        const double a = tempo[i].bpm, b = i + 1 < tempo.size() && tempo[i + 1].ramp ? bpmAt(to - 2 * kSame) : a;
        seconds += (to - tempo[i].at) * 60 * (std::fabs(b - a) < 1e-9 ? 1 / a : std::log(b / a) / (b - a));
    }
    return seconds;
}
double FakeCubase::placeAt(double seconds) const
{
    if (fixedTempo) return seconds * bpm / 60;
    double from = 0, to = 1;
    while (secondsAt(to) < seconds) to *= 2;
    for (int i = 0; i < 60; ++i) (secondsAt((from + to) / 2) < seconds ? from : to) = (from + to) / 2;
    return to;
}

void fakeGlobal(CuGlobalApi& a)
{
    a = { CU_GLOBAL_API_VERSION, sizeof a };
    a.tempoInfo = tempoInfo;
    a.tempoList = tempoList;
    a.tempoReplace = tempoReplace;
    a.setTempoTrack = setTempoTrack;
    a.signatureList = signatureList;
    a.signatureSet = signatureSet;
    a.signatureRemove = signatureRemove;
    a.markerAdd = markerAdd;
    a.markerChange = markerChange;
    a.markerDelete = markerDelete;
    a.chordInfo = chordInfo;
    a.chordList = chordList;
    a.chordsReplace = chordsReplace;
    a.chordParse = chordParse;
    a.follows = follows;
    a.sectionList = sectionList;
    a.sectionAdd = sectionAdd;
    a.sectionChange = sectionChange;
    a.sectionDelete = sectionDelete;
    a.chainList = chainList;
    a.chainSteps = chainSteps;
    a.arrangerMode = [] { return F->arrangerOn ? 1 : 0; };
    a.markerList = markerList;
}

} // namespace cunductor::host
