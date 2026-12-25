// Values of the EQ, the Pre section or a module of the channel strip: set in one step, and read the same way for the reading requests.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/parameter.h"
#include "cunductor/step.h"
#include "list.h"
#include "thing.h"

namespace cunductor::requests {

struct StripValue {
    uint32_t param = 0;
    bool bypass = false;            // the switch of the whole slot: Cubase has a call of its own for it
    Words label;                    // in front of the value; "" = it says itself what it is
    double wanted = 0;              // 0..1
    std::optional<double> seen;     // as the client read it; none = the track or the module is still to be made
    std::string name, text;         // of a module an earlier step loads: as the client wrote them, to be looked up when it is there
};
struct ValuesChange {
    ThingRef track;
    int slot = 0;                   // see strip.h
    std::string module;             // the identity of the strip module they belong to; "" = the EQ or the Pre section
    bool loads = false;             // an earlier step of the task puts it there
    std::vector<StripValue> values;
    std::function<Words(uint64_t channel)> shown;   // what the client and the panel read afterwards; empty = the values one by one
};
std::unique_ptr<edit::Step> valuesStep(ValuesChange change, edit::Description what);

// What a value reads as, "250.0Hz", "On".
Words shownAs(const host::ParameterPlace& place, double value);
// "Low Cut On, 100.0Hz": the wanted values of a change, by the device they are looked up in; a label once for those that follow each other.
Words listed(const std::vector<StripValue>& values, const std::vector<host::ParameterPlace>& of, bool old);

// The EQ or the Pre section of a track, for the step that sets it. The parameters are those of another one while the track is still to be
// made.
struct SectionMeant {
    ThingRef track;
    uint64_t device = 0;            // 0 = the track is still to be made
    std::vector<host::ParameterPlace> values;
    const char* reason = "";        // without a track
    std::string why;
    uint32_t param(const char* name) const;         // by Cubase's name for it, see host::parameterCalled
    const host::ParameterPlace& at(uint32_t param) const;
};
SectionMeant sectionMeant(const Json& args, int slot, TaskDraft& draft);
// One value of it by the client's text. none = `values` has it now.
std::optional<MadeStep> addValue(const SectionMeant& in, const char* cubase, const std::string& name, const std::string& text, Words label, std::vector<StripValue>& values);
void addSwitch(const SectionMeant& in, const char* cubase, bool on, Words label, std::vector<StripValue>& values);

// Any EQ or Pre section, to turn numbers into texts for one that is still to be made.
uint64_t someDevice(int slot, TaskDraft& draft);

// Of the client's text for a value. Without a value: `why`, with a full stop, and what it can be.
struct ValueMeant {
    std::optional<double> value;
    std::string why;
    Json choices;
};
ValueMeant valueMeant(const host::ParameterPlace& place, const std::string& name, const std::string& text);

// What the step makers have in common once the values are known: claims them for the task, looks for curves, notes what each is now and
// takes out what is so already; `values` is empty then = nothing is left to be done. device 0 = still to be made. None = go on.
std::optional<MadeStep> settle(const ThingRef& track, int slot, uint64_t device, const std::vector<host::ParameterPlace>& of, std::vector<StripValue>& values, TaskDraft& draft);

} // namespace cunductor::requests
