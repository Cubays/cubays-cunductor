#include "cunductor/own_change.h"

#include <cubays/service_mixer_history.h>

#include <utility>

#include "cunductor/parameter.h"
#include "cunductor/what_changed.h"
#include "internal.h"

namespace cunductor::host {
namespace {

OwnListener* g_listener = nullptr;

bool inMixer(Own::What w) { return w != Own::What::Edit && w != Own::What::Undo && w != Own::What::MidiOut && w != Own::What::ExpressionMap; }

// Cubase makes one row of what moves the same value within ten seconds: his next move there gets a row of its own.
void keepApart()
{
    const CuMixerHistoryApi* api = cuGetMixerHistoryApi(H);
    if (api && CU_SVC_HAS_FN(CuMixerHistoryApi, api, keepApart)) api->keepApart();
}

} // namespace

void listenToOwn(OwnListener* listener) { g_listener = listener; }

OwnChange::OwnChange(Own o) : own(std::move(o))
{
    own.began = secondNow();
    if (g_listener) g_listener->before(own);
    if (inMixer(own.what)) resetMergeWindow();
}

OwnChange::~OwnChange()
{
    if (dropped_) return;
    if (inMixer(own.what)) keepApart();
    own.ended = secondNow();
    if (g_listener) g_listener->after(own);
}

} // namespace cunductor::host
