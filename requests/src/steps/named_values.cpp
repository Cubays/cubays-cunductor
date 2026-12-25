#include "named_values.h"

#include <algorithm>

#include "cunductor/texts.h"
#include "strip_names.h"

namespace cunductor::requests {

std::string readNamed(const Json& values, NamedValues& out)
{
    for (const Json& v : values.items()) {
        if (v.items().size() != 2 || !v.items()[0].isString() || !v.items()[1].isString()) return "\"values\" is a list of [name, value], both texts: [[\"Drive\", \"2 dB\"]].";
        for (const auto& known : out)
            if (alikeNames(known.first, v.items()[0].str())) return "\"values\" has \"" + known.first + "\" twice.";
        out.emplace_back(v.items()[0].str(), v.items()[1].str());
    }
    return {};
}

std::optional<MadeStep> namedForNew(const StripModule* known, const NamedValues& asked, std::vector<StripValue>& values)
{
    for (const auto& [value, text] : asked) {
        if (const std::string why = known ? whyNot(*known, value, text) : ""; !why.empty()) {
            MadeStep no = noStep("bad_value", why);
            no.choices = valuesOf(*known);
            return no;
        }
        values.push_back({ .label = known ? valueName(*known, value) : value, .name = value, .text = text });
    }
    return std::nullopt;
}

std::optional<MadeStep> namedOf(const std::string& module, const std::vector<host::ParameterPlace>& all, const NamedValues& asked, const Json& bypass, std::vector<StripValue>& values)
{
    const auto settable = [](const host::ParameterPlace& x) { return !x.readOnly && !x.hidden && !x.bypass && !x.paramName.empty(); };
    for (const auto& [value, text] : asked) {
        const auto p = std::find_if(all.begin(), all.end(), [&, value = value](const host::ParameterPlace& x) { return settable(x) && alikeNames(x.paramName, value); });
        if (p == all.end()) {
            MadeStep no = noStep("bad_value", '"' + module + "\" has no value called \"" + value + "\". \"choices\" has those it has.");
            no.choices = Json::array();
            for (const host::ParameterPlace& x : all)
                if (settable(x)) no.choices.push(x.paramName);
            return no;
        }
        const ValueMeant v = valueMeant(*p, p->paramName, text);
        if (!v.value) {
            MadeStep no = noStep("bad_value", v.why);
            no.choices = v.choices;
            return no;
        }
        values.push_back({ .param = p->param, .label = p->paramName, .wanted = *v.value });
    }
    if (bypass.isBool())
        if (const auto p = std::find_if(all.begin(), all.end(), [](const host::ParameterPlace& x) { return x.bypass; }); p != all.end())
            values.push_back({ .param = p->param, .bypass = true, .label = say("Bypass"), .wanted = bypass.boolOr(false) ? 1.0 : 0.0 });
    return std::nullopt;
}

MadeStep namedStep(NamedChange c, const std::vector<host::ParameterPlace>& all, Words noun, std::vector<Words> target, const TaskDraft& draft)
{
    edit::Description d;
    d.replaces = !c.loads;
    d.noun = std::move(noun);
    d.target = std::move(target);
    d.old.text = listed(c.values, all, true);
    d.wanted.text = listed(c.values, all, false);
    if (c.loads) d.needs = { draft.step };
    else if (c.track->made) d.needs = { c.track->step };
    return { valuesStep({ c.track, c.slot, c.identity, c.loads, std::move(c.values) }, std::move(d)) };
}

} // namespace cunductor::requests
