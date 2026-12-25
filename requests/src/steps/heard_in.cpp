#include "heard_in.h"

#include "cunductor/texts.h"

namespace cunductor::requests {

using host::Answer;

Words otherCopies() { return say("shared copies of the part were made or removed"); }

HeardIn::HeardIn(const Thing& part)
{
    if (!part.made) then_ = host::copiesOf(part.handle);
}

Words HeardIn::warning(const Words& what) const
{
    if (then_.shared == Answer::No) return {};
    if (then_.shared == Answer::Unknown) return say("it cannot be read whether the part has shared copies. If it has, {0} in all of them", what);
    return then_.places > 1 ? say("the part has shared copies: {0} in {1} places", what, then_.places) : say("the part has shared copies: {0} in all of them", what);
}

edit::Check HeardIn::putBack(const Thing& part, const Words& them) const
{
    const host::Copies now = host::copiesOf(part.handle);
    if (now.shared == Answer::Yes && (then_.shared == Answer::No || (then_.shared == Answer::Yes && now.places > then_.places)))
        return refuses(say("the part has shared copies now, and they {0}", them), edit::Refusal::HasChanged);
    if (now.shared == Answer::Unknown && then_.shared != Answer::Unknown) return refuses(say("it cannot be read whether the part has shared copies now, which {0}", them));
    return goes();
}

} // namespace cunductor::requests
