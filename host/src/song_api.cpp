#include "song_api.h"

#include "cunductor/texts.h"
#include "cunductor/song_service.h"
#include "internal.h"

namespace cunductor::host {

const CuSongApi* S = nullptr;

namespace {

std::string g_missing = "Cunductor has not started";

} // namespace

void startSong(const CuHost* h)
{
    S = cuGetSongApi(h);
    g_missing.clear();
    if (!S) g_missing = "the Cubays core cannot play, set the tempo or render in this Cubase version";
#define NEED(fn) \
    if (S && !CU_SVC_HAS_FN(CuSongApi, S, fn)) { S = nullptr; g_missing = "the song service of this Cubays core has no " #fn; }
    NEED(transport)
    NEED(play)
    NEED(stop)
    NEED(locate)
    NEED(setLocators)
    NEED(setCycle)
    NEED(tempo)
    NEED(setTempo)
    NEED(setSignature)
    NEED(importAudio)
    NEED(render)
    NEED(working)
#undef NEED
}

std::string songMissing() { return g_missing; }

Outcome songOutcome(int status)
{
    switch (status) {
    case CU_SONG_OK: return { true, {} };
    case CU_SONG_NO_PROJECT:
    case CU_SONG_PROJECT_CHANGED: return { false, say("another project is active") };
    case CU_SONG_GONE: return { false, say("a track is not in the project any more") };
    case CU_SONG_WRONG_KIND: return { false, say("a track has no audio channel that can be soloed, as a MIDI track or a folder") };
    case CU_SONG_OUT_OF_RANGE: return { false, say("a position lies outside the project") };
    case CU_SONG_BUSY: return { false, say("an import or a render runs, or a menu or a dialog is open in Cubase"), false, true };
    case CU_SONG_RECORDING: return { false, say("Cubase is recording"), false, true };
    case CU_SONG_SEVERAL: return { false, say("the song has several tempo events or time signatures") };
    case CU_SONG_MUTED: return { false, say("every named track is muted, there would be nothing to hear") };
    case CU_SONG_FILE: return { false, say("Cubase cannot use the file") };
    case CU_SONG_NOT_RENDERED: return { false, say("there is no file: the render was cancelled, or Cubase could not write it") };
    default: return { false, say("Cubase did not take it ({0})", status) };
    }
}

} // namespace cunductor::host
