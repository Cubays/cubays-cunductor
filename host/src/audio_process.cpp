#include "cunductor/audio_process.h"

#include <algorithm>
#include <cstdio>

#include "arrange_api.h"
#include "audio_api.h"
#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {
namespace {

using Kind = SoundProcess::Kind;

static_assert((int)Kind::Reverse == CU_AUDIO_PROCESS_REVERSE && (int)Kind::Silence == CU_AUDIO_PROCESS_SILENCE && (int)Kind::StereoFlip == CU_AUDIO_PROCESS_FLIP &&
              (int)Kind::Envelope == CU_AUDIO_PROCESS_ENVELOPE && (int)Kind::PitchShift == CU_AUDIO_PROCESS_PITCH);
static_assert((int)SoundProcess::Side::Right == CU_AUDIO_PHASE_RIGHT && (int)SoundProcess::Flip::Subtract == CU_AUDIO_FLIP_SUBTRACT);

struct Way { FadeShape::Way way; int kind; } constexpr kWays[] = {
    { FadeShape::Way::Lines, CU_AUDIO_SHAPE_LINES }, { FadeShape::Way::Spline, CU_AUDIO_SHAPE_SPLINE }, { FadeShape::Way::Damped, CU_AUDIO_SHAPE_DAMPED },
};

bool isDrawn(Kind k) { return k == Kind::FadeIn || k == Kind::FadeOut || k == Kind::Envelope; }

std::vector<CuAudioEventId> inCore(const std::vector<uint64_t>& events)
{
    std::vector<CuAudioEventId> ids;
    for (const uint64_t e : events) ids.push_back(eventNow(e));
    return ids;
}

// What the core has refused, in words that fit a process.
Outcome refused(int status, const std::vector<SoundProcess>& with = {})
{
    if (status == CU_ARR_OK) return { true, {} };
    bool nothingLeft = true;
    if (CuArrError e{ sizeof e }; CU_SVC_HAS_FN(CuArrangeApi, A, lastError) && A->lastError(H, &e) == CU_ARR_OK && e.status != CU_ARR_OK) {
        H->log(H, CU_LOG_INFO, "process refused: %s (item %d)%s", e.textUtf8, e.item, e.nothingLeft ? "" : ", and not taken back");
        nothingLeft = e.nothingLeft != 0;
    }
    const auto has = [&](Kind k) { return std::any_of(with.begin(), with.end(), [&](const SoundProcess& p) { return p.kind == k; }); };
    if (status == CU_ARR_BUSY) return { false, A->canEdit(H, 0) == CU_ARR_BUSY ? outcome(status).why : say("Cubase still computes another process"), false, true };
    if (status == CU_ARR_WRONG_KIND) return { false, has(Kind::StereoFlip) ? say("only stereo audio can be flipped") : say("Cubase cannot use this process here") };
    return { false, audioOutcome(status).why, !nothingLeft };
}

} // namespace

std::string processesMissing()
{
    if (const std::string why = audioMissing(); !why.empty()) return why;
    if (!CU_SVC_HAS_FN(CuAudioApi, E, processState)) return kOlderCore;
    const int n = E->processAlgorithm(0, nullptr, 0);
    return n >= 0 || n == CU_ARR_NO_PROJECT || n == CU_ARR_BUSY ? std::string() : "the Cubays core cannot process audio in this Cubase version";
}

std::vector<SoundProcess> processesOf(uint64_t event)
{
    if (!E || !CU_SVC_HAS_FN(CuAudioApi, E, processState)) return {};
    const CuAudioEventId now = eventNow(event);
    std::vector<CuAudioProcess> all((size_t)std::max(0, E->processList(now, nullptr, 0)));
    if (all.empty()) return {};
    all[0].structSize = sizeof(CuAudioProcess);
    all.resize((size_t)std::clamp(E->processList(now, all.data(), (int)all.size()), 0, (int)all.size()));
    std::vector<SoundProcess> out;
    for (const CuAudioProcess& c : all) {
        SoundProcess p;
        if (c.kind > CU_AUDIO_PROCESS_OTHER && c.kind <= CU_AUDIO_PROCESS_PITCH) p.kind = (Kind)c.kind;
        p.value = c.value;
        p.loudness = p.kind == Kind::Normalize && c.mode == CU_AUDIO_NORMALIZE_LOUDNESS;
        if (p.kind == Kind::InvertPhase) p.side = (SoundProcess::Side)c.mode;
        if (p.kind == Kind::StereoFlip) p.flip = (SoundProcess::Flip)c.mode;
        p.algorithm = c.algorithmUtf8;
        p.name = c.nameUtf8;
        p.plugin = (c.flags & CU_AUDIO_PROCESS_PLUGIN) != 0;
        p.off = (c.flags & CU_AUDIO_PROCESS_OFF) != 0;
        p.notDone = (c.flags & CU_AUDIO_PROCESS_NOT_DONE) != 0;
        if (isDrawn(p.kind)) {
            const int index = (int)out.size();
            int kind = 0;
            std::vector<CuAudioShapePoint> points((size_t)std::max(0, E->processShape(now, index, nullptr, nullptr, 0)));
            if (!points.empty()) points.resize((size_t)std::clamp(E->processShape(now, index, &kind, points.data(), (int)points.size()), 0, (int)points.size()));
            p.shape.way = FadeShape::Way::Other;
            for (const Way& w : kWays)
                if (w.kind == kind) p.shape.way = w.way;
            for (const CuAudioShapePoint& q : points) p.shape.points.emplace_back(q.x, q.y);
        }
        out.push_back(std::move(p));
    }
    return out;
}

const std::vector<std::string>& stretchAlgorithms()
{
    static std::vector<std::string> all;
    char name[64];
    const int n = all.empty() && processesMissing().empty() ? E->processAlgorithm(0, nullptr, 0) : 0;
    for (int i = 0; i < n; ++i)
        if (E->processAlgorithm(i, name, sizeof name) > 0) all.push_back(name);
    return all;
}

Outcome process(const std::vector<uint64_t>& events, const std::vector<SoundProcess>& with, const std::string& title)
{
    std::vector<CuAudioProcess> all;
    std::vector<std::vector<CuAudioShapePoint>> shapes(with.size());
    for (size_t i = 0; i < with.size(); ++i) {
        const SoundProcess& p = with[i];
        CuAudioProcess c{ sizeof c };
        c.kind = (int)p.kind;
        c.value = p.value;
        c.mode = p.kind == Kind::Normalize ? (p.loudness ? CU_AUDIO_NORMALIZE_LOUDNESS : CU_AUDIO_NORMALIZE_PEAK) : p.kind == Kind::InvertPhase ? (int)p.side : p.kind == Kind::StereoFlip ? (int)p.flip : 0;
        if (isDrawn(p.kind)) {
            for (const Way& w : kWays)
                if (w.way == p.shape.way) c.mode = w.kind;
            for (const auto& [x, y] : p.shape.points) shapes[i].push_back({ x, y });
            c.points = shapes[i].data(), c.pointCount = (int)shapes[i].size();
        }
        snprintf(c.algorithmUtf8, sizeof c.algorithmUtf8, "%s", p.algorithm.c_str());
        all.push_back(c);
    }
    const std::vector<CuAudioEventId> ids = inCore(events);
    return refused(E->processRun(H, ids.data(), (int)ids.size(), all.data(), (int)all.size(), title.c_str()), with);
}

Outcome unprocess(const std::vector<uint64_t>& events, const std::vector<int>& which, const std::string& title)
{
    std::vector<CuAudioProcessAt> all;
    for (const CuAudioEventId id : inCore(events))
        for (const int i : which) all.push_back({ id, i });
    return refused(E->processDrop(H, all.data(), (int)all.size(), title.c_str()));
}

std::optional<Outcome> processesDone(uint64_t& row)
{
    OwnChange change({ .what = Own::What::Edit });
    const int status = E ? E->processState(H, &row) : CU_ARR_NO_EDIT;
    if (status == CU_AUDIO_WORKING) return change.drop(), std::nullopt;
    Outcome o = refused(status);
    o.later = false;                    // it has run
    if (status == CU_ARR_FAILED) o.why = say("Cubase did not finish the process");
    return o;
}

} // namespace cunductor::host
