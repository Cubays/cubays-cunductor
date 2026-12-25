// The only place that calls the core service cubays.exp.plugins: one path for inserts and instruments, by CuDeviceId. UI thread.
#pragma once
#include <cubays/service_plugins.h>

#include <optional>
#include <string>
#include <vector>

#include "cunductor/plugin_state.h"

namespace cunductor::host::plugins {

// "" = the service has everything needed, else what is missing.
std::string start(const CuHost* h);

// One that was loaded again has another number for the core, see came_back.h. All ids here are the known ones; what calls another
// service of the core with one goes through these.
CuDeviceId standing(CuDeviceId id);             // for the core
CuDeviceId known(CuDeviceId id);                // from the core
void isBack(CuDeviceId id, CuDeviceId now);     // now: the core's

CuDeviceId ofInsert(CuInsert insert);           // 0 = none
CuDeviceId instrumentOf(CuTrack track);         // 0 = none
std::vector<CuDeviceId> rackInstruments();      // F11 rack, with and without an active output
CuTrack trackOf(CuDeviceId id);                 // NULL = none, or one Cubays has given no handle
bool alive(CuDeviceId id);
std::string name(CuDeviceId id);
int kind(CuDeviceId id);                        // a CuPluginDeviceKind

bool readState(CuDeviceId id, PluginState& out);                   // false = it does not give it
int statePrint(CuDeviceId id, size_t most, CuPluginPrint& out);     // a CuPluginStateStatus
int writeState(CuDeviceId id, const CuPluginStateView& state);     // a CuPluginStateStatus

int paramCount(CuDeviceId id);                  // 0 when it has none or they cannot be reached
int generation(CuDeviceId id);                  // -1 = cannot be told
bool param(CuDeviceId id, int index, CuPluginParamDesc& out);
std::optional<double> value(CuDeviceId id, uint32_t param);         // as the plug-in has it
std::optional<double> held(CuDeviceId id, uint32_t param);          // as Cubase holds it, single precision
std::string text(CuDeviceId id, uint32_t param, double normalized); // as the plug-in writes it, with or without the unit
std::optional<double> fromText(CuDeviceId id, uint32_t param, const std::string& text);     // may be wrong: compare text()
std::optional<bool> modulated(CuDeviceId id, uint32_t param);
bool hasNames();                                // the next two are there
std::optional<uint32_t> named(CuDeviceId id, const char* name);         // of the EQ and the Pre section, see paramByName
std::optional<double> fromPlain(CuDeviceId id, uint32_t param, double plain);
std::optional<CuPluginAutomation> automation(CuDeviceId id);

// Instruments, strip modules, the EQ and the Pre section only; inserts are edited through CuHost. false = the plug-in or Cubase failed in the call. Any other refusal changes
// nothing and shows when the value is read back.
bool beginEdit(CuDeviceId id, uint32_t param);
bool performEdit(CuDeviceId id, uint32_t param, double normalized);
bool endEdit(CuDeviceId id, uint32_t param);

} // namespace cunductor::host::plugins
