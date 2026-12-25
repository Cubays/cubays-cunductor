#include "plugins_api.h"

#include <cmath>
#include <map>

#include "came_back.h"
#include "cunductor/host.h"
#include "internal.h"

namespace cunductor::host::plugins {
namespace {

const CuPluginsApi* P = nullptr;
constexpr size_t kMostState = 512u << 20;      // samplers with their samples inside

std::map<uint64_t, CameBack> g_back;            // by project: a number is good while its project is open
CameBack& back()
{
    static uint64_t last = 0;                   // none can be read while it is being saved
    if (const uint64_t now = project()) last = now;
    return g_back[last];
}

template <class Read>
std::string readText(Read read)
{
    const int size = read(nullptr, 0);
    if (size <= 0) return {};
    std::string s((size_t)size + 1, '\0');
    const int got = read(s.data(), size + 1);
    s.resize(got > 0 ? (size_t)(got < size ? got : size) : 0);
    return s;
}

} // namespace

std::string start(const CuHost* h)
{
    P = cuGetPluginsApi(h);
    g_back.clear();
    if (!P) return "the plug-in service of the Cubays core is not available for this Cubase build";
#define NEED(fn) \
    if (!CU_SVC_HAS_FN(CuPluginsApi, P, fn)) return "the plug-in service of this Cubays core has no " #fn
    NEED(exists);
    NEED(readState);
    NEED(writeState);
    NEED(list);
    NEED(deviceIdOfInsert);
    NEED(instrumentOfTrack);
    NEED(trackOfDevice);
    NEED(deviceName);
    NEED(paramCount);
    NEED(paramInfo);
    NEED(paramGeneration);
    NEED(paramGet);
    NEED(paramToText);
    NEED(paramFromText);
    NEED(paramModulated);
    NEED(automationState);
    NEED(paramBeginEdit);
    NEED(paramPerformEdit);
    NEED(paramEndEdit);
    NEED(paramHostValue);
#undef NEED
    return {};
}

CuDeviceId standing(CuDeviceId id)
{
    return g_back.empty() ? id : back().standing(id, [](uint64_t n) { return P->exists(n) != 0; });
}
CuDeviceId known(CuDeviceId id) { return g_back.empty() ? id : back().first(id); }
void isBack(CuDeviceId id, CuDeviceId now) { back().add(id, now); }

CuDeviceId ofInsert(CuInsert insert) { return known(P->deviceIdOfInsert(insert)); }
CuDeviceId instrumentOf(CuTrack track) { return known(P->instrumentOfTrack(track)); }
CuTrack trackOf(CuDeviceId id) { return P->trackOfDevice(standing(id)); }
bool alive(CuDeviceId id) { return P->exists(standing(id)) != 0; }

std::vector<CuDeviceId> rackInstruments()
{
    const uint32_t which = CU_PLIST_RACK_INSTRUMENTS | CU_PLIST_UNBOUND_RACK;
    std::vector<CuPluginListEntry> list(P->list(which, nullptr, 0));
    const size_t n = list.empty() ? 0 : P->list(which, list.data(), list.size());
    std::vector<CuDeviceId> out;
    for (size_t i = 0; i < n && i < list.size(); ++i) out.push_back(known(list[i].id));
    return out;
}

std::string name(CuDeviceId id)
{
    return readText([&](char* buf, int cap) { return P->deviceName(standing(id), buf, cap); });
}

int kind(CuDeviceId id)
{
    CuPluginDeviceInfo info{};
    info.structSize = sizeof info;
    return P->describe(standing(id), &info) ? info.kind : (int)CU_PDEV_NONE;
}

bool readState(CuDeviceId id, PluginState& out)
{
    const auto take = [](void* to, const CuPluginStateView* v) -> int {
        auto& s = *static_cast<PluginState*>(to);
        const auto bytes = [](const void* data, size_t size) { return std::vector<uint8_t>((const uint8_t*)data, (const uint8_t*)data + size); };
        s.classId = v->classId;
        s.named = v->hasPresetName && v->presetNameUtf8;
        if (s.named) s.presetName = v->presetNameUtf8;
        s.component = bytes(v->compData, v->compSize);
        s.controller = bytes(v->ctrlData, v->ctrlSize);
        return 0;
    };
    return P->readState(standing(id), kMostState, take, &out, nullptr) == CU_PSTATE_OK;
}

int statePrint(CuDeviceId id, size_t most, CuPluginPrint& out)
{
    return CU_SVC_HAS_FN(CuPluginsApi, P, statePrint) ? P->statePrint(standing(id), most, &out) : (int)CU_PSTATE_FAILED;
}

int writeState(CuDeviceId id, const CuPluginStateView& state) { return P->writeState(standing(id), &state, nullptr, nullptr, nullptr); }

int paramCount(CuDeviceId id)
{
    const int n = P->paramCount(standing(id));
    return n > 0 ? n : 0;
}

int generation(CuDeviceId id)
{
    const int g = P->paramGeneration(standing(id));
    return g > 0 ? g : -1;
}

bool param(CuDeviceId id, int index, CuPluginParamDesc& out)
{
    out = {};
    out.structSize = sizeof out;
    return P->paramInfo(standing(id), index, &out) == CU_PPARAM_OK;
}

std::optional<double> value(CuDeviceId id, uint32_t param)
{
    double v = 0;
    if (P->paramGet(standing(id), param, &v) != CU_PPARAM_OK || std::isnan(v)) return std::nullopt;
    return v;
}

std::optional<double> held(CuDeviceId id, uint32_t param)
{
    double v = 0;
    if (P->paramHostValue(standing(id), param, &v) != CU_PPARAM_OK || std::isnan(v)) return std::nullopt;
    return v;
}

std::string text(CuDeviceId id, uint32_t param, double normalized)
{
    return readText([&](char* buf, int cap) { return P->paramToText(standing(id), param, normalized, buf, cap); });
}

std::optional<double> fromText(CuDeviceId id, uint32_t param, const std::string& text)
{
    double v = 0;
    if (P->paramFromText(standing(id), param, text.c_str(), &v) != CU_PPARAM_OK) return std::nullopt;
    return v;
}

std::optional<bool> modulated(CuDeviceId id, uint32_t param)
{
    const int r = P->paramModulated(standing(id), param, nullptr);
    if (r < 0) return std::nullopt;
    return r == 1;
}

bool hasNames() { return P && CU_SVC_HAS_FN(CuPluginsApi, P, paramByName) && CU_SVC_HAS_FN(CuPluginsApi, P, paramFromPlain); }

std::optional<uint32_t> named(CuDeviceId id, const char* name)
{
    uint32_t param = 0;
    if (!hasNames() || P->paramByName(standing(id), name, &param) != CU_PPARAM_OK) return std::nullopt;
    return param;
}

std::optional<double> fromPlain(CuDeviceId id, uint32_t param, double plain)
{
    double v = 0;
    if (!hasNames() || P->paramFromPlain(standing(id), param, plain, &v) != CU_PPARAM_OK || std::isnan(v)) return std::nullopt;
    return v;
}

std::optional<CuPluginAutomation> automation(CuDeviceId id)
{
    CuPluginAutomation a{};
    a.structSize = sizeof a;
    if (P->automationState(standing(id), &a) != CU_PPARAM_OK) return std::nullopt;
    return a;
}

bool beginEdit(CuDeviceId id, uint32_t param) { return P->paramBeginEdit(H, standing(id), param) != CU_PPARAM_FAULT; }
bool performEdit(CuDeviceId id, uint32_t param, double normalized) { return P->paramPerformEdit(H, standing(id), param, normalized) != CU_PPARAM_FAULT; }
bool endEdit(CuDeviceId id, uint32_t param) { return P->paramEndEdit(H, standing(id), param) != CU_PPARAM_FAULT; }

} // namespace cunductor::host::plugins
