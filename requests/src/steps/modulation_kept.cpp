#include "modulation_kept.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "cunductor/parameter.h"
#include "cunductor/plugin_state.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

using Kind = host::ModulatedValue::Kind;

// false = it is set already, or cannot be set.
bool sets(const host::ModulatedValue& value, double to)
{
    const std::vector<host::ParameterPlace> all = host::parametersOf(value.device);
    const auto p = std::find_if(all.begin(), all.end(), [&](const host::ParameterPlace& x) { return x.param == value.number; });
    const std::optional<double> now = p == all.end() ? std::nullopt : host::readParameter(*p).value;
    if (!now || std::fabs(*now - to) < 1e-5) return false;
    const bool done = host::beginEdit(*p) && host::performEdit(*p, to);
    return host::endEdit(*p) && done;
}

} // namespace

void KeptModulation::keep(uint64_t channel, uint64_t device)
{
    *this = {};
    device_ = device;
    if (!device) return;
    for (const host::Modulation& m : host::modulationsOn(channel))
        if (m.modulator == device || (m.moves.kind == Kind::Parameter && m.moves.device == device)) all_.push_back({ m, m.moves.kind == Kind::Parameter ? host::ownSetting(m.moves) : std::nullopt });
}

bool KeptModulation::write()
{
    if (next_ >= all_.size()) return true;
    One& one = all_[next_];
    if (one.setting && one.of.moves.device == device_ && sets(one.of.moves, *std::exchange(one.setting, std::nullopt))) return false;
    const host::ChainWritten w = host::connectModulation(one.of);
    if (w.how == host::ChainWritten::How::NotNow) return false;
    if (w.how != host::ChainWritten::How::Done) missed_ = one.of.modulator == device_ ? say("what it modulates") : say("its modulators");
    return ++next_ == all_.size();
}

} // namespace cunductor::requests
