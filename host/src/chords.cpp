#include "cunductor/chords.h"

#include <algorithm>
#include <bit>
#include <functional>
#include <limits>
#include <utility>

#include "global_api.h"
#include "internal.h"

namespace cunductor::host {

namespace {

bool isCalled(const std::string& text, const CuGlbChord& c)
{
    CuGlbChord is{ sizeof is };
    return G->chordParse(text.c_str(), &is) == CU_ARR_OK && is.root == c.root && is.bass == c.bass && is.notes == c.notes;
}

// The note as Cubase spells it at the start of `shown`: it knows whether the song has flats or sharps.
std::string noteName(int note, const std::string& shown)
{
    static constexpr const char* kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const std::string spelt = shown.substr(0, shown.size() > 1 && (shown[1] == '#' || shown[1] == 'b') ? 2 : 1);
    CuGlbChord is{ sizeof is };
    return !spelt.empty() && G->chordParse(spelt.c_str(), &is) == CU_ARR_OK && is.notes && is.root == note ? spelt : kNames[note % 12];
}

struct Kind {
    const char* text;
    uint32_t notes;
};
// The usual name of the same notes comes first.
const std::vector<Kind>& kinds()
{
    static const std::vector<Kind> all = [] {
        std::vector<Kind> known;
        for (const char* text : { "", "m", "7", "maj7", "m7", "6", "m6", "dim", "dim7", "m7b5", "aug", "sus4", "sus2", "7sus4", "9", "maj9", "m9", "add9", "madd9", "6/9", "m6/9",
                                  "m(maj7)", "m(maj9)", "7(b9)", "7(#9)", "7(#11)", "7(b13)", "7b5", "7#5", "maj7(#11)", "maj7#5", "9sus4", "11", "m11", "13", "m13", "maj13", "5",
                                  "7no5", "maj7no5", "m7no5", "7no3", "no5", "mno5" }) {
            CuGlbChord c{ sizeof c };
            if (G->chordParse((std::string("C") + text).c_str(), &c) == CU_ARR_OK) known.push_back({ text, c.notes });
        }
        return known;
    }();
    return all;
}

// Cubase shows some chords by a name that stands for another one or for none elsewhere: Dadd9 as "D9", D9 as "D7/9", Dm7b5 as "D\xC3\x98".
std::string nameOf(const CuGlbChord& c)
{
    if (!c.notes) return "N.C.";
    const std::string shown = c.nameUtf8;
    const size_t slash = shown.rfind('/');
    const std::string root = noteName(c.root, shown), bass = c.bass == c.root ? std::string() : '/' + noteName(c.bass, slash == std::string::npos ? std::string() : shown.substr(slash + 1));
    static constexpr std::pair<int, const char*> kMore[] = { { 1, "b9" }, { 2, "9" }, { 3, "#9" }, { 5, "11" }, { 6, "#11" }, { 8, "b13" }, { 9, "13" } };
    std::string best = shown;
    int left = 12;                              // notes that the kind does not have
    for (const Kind& k : kinds()) {
        const uint32_t more = c.notes & ~k.notes;
        if ((k.notes & ~c.notes) || std::popcount(more) >= left) continue;
        std::string text = root + k.text;
        for (const auto& [semitones, name] : kMore)
            if (more & 1u << (semitones - 1)) text += std::string("add") + name;
        if (text += bass; isCalled(text, c)) best = std::move(text), left = std::popcount(more);
    }
    return best;
}

} // namespace

std::optional<std::vector<Chord>> readChords()
{
    if (!G || G->chordList(0, std::numeric_limits<double>::max(), nullptr, 0) < 0) return std::nullopt;
    std::vector<Chord> out;
    for (const CuGlbChord& c : allOf(std::bind_front(G->chordList, 0.0, std::numeric_limits<double>::max()), CuGlbChord{ sizeof(CuGlbChord) }))
        out.push_back({ c.ppq, c.root, c.bass, c.notes, nameOf(c) });
    return out;
}

std::optional<Chord> chordCalled(const std::string& text)
{
    CuGlbChord c{ sizeof c };
    if (!G || G->chordParse(text.c_str(), &c) != CU_ARR_OK) return std::nullopt;
    return Chord{ 0, c.root, c.bass, c.notes, text };
}

Outcome writeChords(double from, double to, const std::vector<Chord>& chords, std::vector<uint64_t>& others)
{
    others.clear();
    std::vector<CuGlbChord> all;
    for (const Chord& c : chords) all.push_back({ sizeof(CuGlbChord), c.root, c.bass, c.notes, c.at, {} });
    CuGlbWritten did{ sizeof did };
    const Outcome o = globalOutcome(G ? G->chordsReplace(H, from, to, all.data(), (int)all.size(), CU_GLB_AFTER_RAW, &did) : 0);
    if (o.ok)
        for (int i = 0; i < std::min(did.tracksChanged, CU_GLB_TRACKS_MAX); ++i) others.push_back((uint64_t)(uintptr_t)did.tracks[i]);
    return o;
}

Follow followOf(uint64_t track)
{
    const int how = G ? G->follows((CuTrack)(uintptr_t)track) : 0;
    return how > 0 && how <= CU_GLB_FOLLOW_SINGLE_VOICE ? (Follow)how : Follow::Off;
}

bool anyFollows()
{
    CuGlbChordInfo info{ sizeof info };
    return G && G->chordInfo(&info) == CU_ARR_OK && info.followers > 0;
}

} // namespace cunductor::host
