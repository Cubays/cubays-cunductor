#include "global_api.h"

#include "arrange_api.h"
#include "cunductor/tempo.h"
#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {

const CuGlobalApi* G = nullptr;

namespace {

std::string g_missing = "Cunductor has not started";

} // namespace

void startGlobal(const CuHost* h)
{
    G = cuGetGlobalApi(h);
    g_missing.clear();
    if (!G) g_missing = "the Cubays core cannot read or write tempo changes, markers, chords and arranger sections in this Cubase version";
#define NEED(fn) \
    if (G && !CU_SVC_HAS_FN(CuGlobalApi, G, fn)) { G = nullptr; g_missing = "the global service of this Cubays core has no " #fn; }
    NEED(tempoInfo)
    NEED(tempoList)
    NEED(tempoReplace)
    NEED(setTempoTrack)
    NEED(signatureList)
    NEED(signatureSet)
    NEED(signatureRemove)
    NEED(markerAdd)
    NEED(markerChange)
    NEED(markerDelete)
    NEED(chordInfo)
    NEED(chordList)
    NEED(chordsReplace)
    NEED(chordParse)
    NEED(follows)
    NEED(sectionList)
    NEED(sectionAdd)
    NEED(sectionChange)
    NEED(sectionDelete)
    NEED(chainList)
    NEED(chainSteps)
    NEED(arrangerMode)
    NEED(markerList)
#undef NEED
}

std::string globalMissing() { return g_missing; }

Outcome globalOutcome(int status)
{
    if (!G) return { false, globalMissing() };
    if (status == CU_ARR_LOCKED) return { false, say("it is locked in Cubase") };
    if (status == CU_ARR_OUT_OF_RANGE) return { false, say("a position lies outside the project") };
    return outcome(status);
}

} // namespace cunductor::host
