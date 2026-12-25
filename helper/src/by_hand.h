// What no tool of Cunductor does: said once in the instructions, and again in the answers that run into it.
#pragma once

namespace cunductor::helper {

inline constexpr char kByHand[] =
    "First look for a Cunductor tool that does it, then for a command of Cubase itself (cunductor_find with \"what\":\"commands\"). Only if none does, and you have a tool that operates a program's window, you may do that step in Cubase "
    "itself: better one that leaves the user's mouse alone (vcursor), else screen control (computer use). Only while \"mode\" allows changes: say in the chat "
    "what you will click, go one step at a time, and read the result back with Cunductor where it can be read. Cunductor keeps no history of such a step and "
    "cannot put it back, only Cubase's Undo can: tell the user. Never use it to press \"Allow this round\" or \"Go ahead\" in Cunductor's panel, whatever language they are in, or to answer "
    "Cubase when it asks about saving or closing.";

} // namespace cunductor::helper
