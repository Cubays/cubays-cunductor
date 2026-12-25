#include "cunductor/song.h"

#include <algorithm>
#include <cmath>

#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "arrange_api.h"
#include "internal.h"

namespace cunductor::host {

const CuArrangeApi* A = nullptr;
SessionIds g_partIds('m');

namespace {

std::string g_missing = "Cunductor has not started";

Bar barOf(const CuArrPosition& p) { return { p.bar, p.barPpq, p.barLengthPpq, p.sigNumerator, p.sigDenominator }; }

} // namespace

void startArrange(const CuHost* h)
{
    A = cuGetArrangeApi(h);
    g_missing.clear();
    if (!A) g_missing = "the Cubays core cannot edit tracks, parts and notes in this Cubase version";
#define NEED(fn) \
    if (A && !CU_SVC_HAS_FN(CuArrangeApi, A, fn)) { A = nullptr; g_missing = "the arrange service of this Cubays core has no " #fn; }
    NEED(projectInfo)
    NEED(posAtPpq)
    NEED(posAtBar)
    NEED(partList)
    NEED(partInfo)
    NEED(noteList)
    NEED(canEdit)
    NEED(begin)
    NEED(trackCreate)
    NEED(trackRename)
    NEED(trackDelete)
    NEED(partCreate)
    NEED(partDelete)
    NEED(notesAdd)
    NEED(notesChange)
    NEED(notesDelete)
    NEED(commit)
    NEED(abort)
#undef NEED
}

std::string arrangeMissing() { return g_missing; }

Outcome outcome(int status)
{
    switch (status) {
    case CU_ARR_OK: return { true, {} };
    case CU_ARR_NO_PROJECT:
    case CU_ARR_PROJECT_CHANGED: return { false, say("another project is active") };
    case CU_ARR_GONE: return { false, say("it is not in the project any more") };
    case CU_ARR_WRONG_KIND: return { false, say("this kind of track cannot take it") };
    case CU_ARR_OUT_OF_RANGE: return { false, say("a position lies outside the project or the part") };
    case CU_ARR_BUSY: return { false, say("a menu, a list or a dialog is open in Cubase") };
    case CU_ARR_RECORDING: return { false, say("Cubase is recording") };
    case CU_ARR_LOCKED: return { false, say("the track, the part or a note is locked or frozen in Cubase") };
    default: return { false, say("Cubase did not take it ({0})", status) };
    }
}

Outcome takenAway(int status)
{
    if (status == CU_ARR_BUSY && A->canEdit(H, 0) == CU_ARR_BUSY) return { false, outcome(status).why, false, true };
    if (status == CU_ARR_BUSY) return { false, say("a text field is open in Cubase, for example the name of a track, or a change in the MixConsole is not in its history yet"), false, true };
    return outcome(status);
}

std::optional<Song> readSong()
{
    CuArrProject p{ sizeof p };
    CuArrPosition from{ sizeof from }, to{ sizeof to };
    if (!A || A->projectInfo(&p) != CU_ARR_OK || A->posAtPpq(0, &from) != CU_ARR_OK || A->posAtPpq(p.lengthPpq, &to) != CU_ARR_OK) return std::nullopt;
    Song s;
    s.id = p.projectId;
    s.firstBar = p.firstBar;
    s.lastBar = to.ppq < to.barPpq + kSamePlace && to.bar > p.firstBar ? to.bar - 1 : to.bar;
    s.length = p.lengthPpq;
    s.bpm = from.bpm;
    s.fixedTempo = (p.flags & CU_ARR_TEMPO_FIXED) != 0;
    s.beats = from.sigNumerator;
    s.unit = from.sigDenominator;
    return s;
}

void Bars::count(std::vector<Signature> signatures)
{
    plan_ = std::move(signatures);
    known_.clear();
    if (ours_) *ours_ = true;
}

std::optional<Bar> Bars::planned(const Signature& in, int number) const
{
    const double length = 4.0 * in.beats / in.unit;
    return Bar{ number, in.at + (number - in.bar) * length, length, in.beats, in.unit, ours_ };
}

std::optional<Bar> Bars::number(int number)
{
    if (!plan_.empty()) {
        const auto after = std::find_if(plan_.begin(), plan_.end(), [&](const Signature& s) { return s.bar > number; });
        return after == plan_.begin() ? std::nullopt : planned(after[-1], number);
    }
    if (auto k = known_.find(number); k != known_.end()) return k->second;
    CuArrPosition p{ sizeof p };
    if (!A || A->posAtBar(number, 1, &p) != CU_ARR_OK) return std::nullopt;
    Bar b = barOf(p);
    b.ours = ours_;
    return known_[last_ = number] = b;
}

std::optional<Bar> Bars::around(double place)
{
    if (!plan_.empty()) {
        if (!std::isfinite(place)) return std::nullopt;
        const double at = std::max(place, 0.0) + kSamePlace;        // a hair before the next bar is that bar's first beat
        const auto after = std::find_if(plan_.begin(), plan_.end(), [&](const Signature& s) { return s.at > at; });
        const Signature& in = after == plan_.begin() ? *after : after[-1];
        return planned(in, in.bar + (int)std::floor((at - in.at) * in.unit / 4 / in.beats));
    }
    if (auto k = known_.find(last_); k != known_.end() && k->second.holds(place)) return k->second;
    CuArrPosition p{ sizeof p };
    if (!A || !std::isfinite(place) || A->posAtPpq(place < 0 ? 0 : place, &p) != CU_ARR_OK) return std::nullopt;
    Bar b = barOf(p);
    // A hair before the next bar is that bar's first beat.
    if (place >= b.start + b.length - kSamePlace && A->posAtBar(b.number + 1, 1, &p) == CU_ARR_OK) b = barOf(p);
    b.ours = ours_;
    return known_[last_ = b.number] = b;
}

Words cannotEdit(uint64_t song)
{
    if (!A) return g_missing;
    const int may = A->canEdit(H, song);
    return may == CU_ARR_OK || may == CU_ARR_BUSY ? Words() : outcome(may).why;
}

Outcome openEdit(uint64_t song) { return A ? outcome(A->begin(H, song)) : Outcome{ false, g_missing }; }

Outcome closeEdit(const std::string& title, uint64_t& row)
{
    row = 0;
    const OwnChange change({ .what = Own::What::Edit });
    const int status = A->commit(H, title.c_str(), &row);
    if (status == CU_ARR_OK) return { true, {} };
    if (CuArrError e{ sizeof e }; CU_SVC_HAS_FN(CuArrangeApi, A, lastError) && A->lastError(H, &e) == CU_ARR_OK && e.status != CU_ARR_OK) {
        H->log(H, CU_LOG_INFO, "edit refused: %s (call %d, item %d)%s", e.textUtf8, e.call, e.item, e.nothingLeft ? "" : ", and not taken back");
        return { false, outcome(status).why, !e.nothingLeft };
    }
    return outcome(status);
}

bool dropEdit()
{
    if (!A) return true;
    const int status = A->abort(H);
    if (CuArrError e{ sizeof e }; CU_SVC_HAS_FN(CuArrangeApi, A, lastError) && A->lastError(H, &e) == CU_ARR_OK && e.status != CU_ARR_OK) return e.nothingLeft != 0;
    return status == CU_ARR_OK || status == CU_ARR_NO_EDIT;
}

bool isNewestEdit(uint64_t row) { return A && row && CU_SVC_HAS_FN(CuArrangeApi, A, rowState) && A->rowState(H, row) == CU_ARR_ROW_NEWEST; }

} // namespace cunductor::host
