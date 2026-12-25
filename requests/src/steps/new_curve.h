// What automation.write, automation.copy and automation.change have in common: which value a step names, and the step that
// writes points into its curve.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../curve_values.h"
#include "cunductor/json.h"
#include "list.h"

namespace cunductor::requests {

// The value of a track, or the plug-in parameter, that the keys "track", "value", "send" or "plugin", "parameter" name.
struct CurveMeant {
    std::string reason, why;            // set = it is none
    CurveValue value;
    ThingRef track;                     // none: of a plug-in parameter
    Words name, where, device;          // "Volume", on what, and what has Read
    std::string key;                    // see valueKey
    std::function<Json()> ids;          // the keys that name it again, for the result
    host::CurveTarget target() const;   // with the handle of a track that the task has made since
};
CurveMeant curveMeant(const Json& args, TaskDraft& draft);
// "" = the lane of the value can be written, or its track is still to be made; else reason and sentence are in the step.
// `lane` then says how it is.
std::optional<MadeStep> unwritable(const CurveMeant& meant, std::optional<host::Lane>& lane);

std::vector<host::CurvePoint> wholeCurve(const host::CurveTarget& t);
std::vector<host::CurvePoint> within(const std::vector<host::CurvePoint>& curve, double from, double to);

struct CurveWrite {
    ThingRef track;                             // none: of a plug-in parameter
    CurveValue value;
    std::vector<host::CurvePoint> points;       // in his units, as they are written
    double from = 0, to = 0;
    std::optional<bool> stay;                   // the last value behind the range; none = only after a fade into the end
    bool fade = false;                          // ... it goes down to silence
    // Of a copy: the points come from another curve when the step writes, not from `points`.
    std::function<std::vector<host::CurvePoint>()> copied;
    std::function<bool()> sourceChanged;        // none = an earlier step of this task writes that curve
    bool asKept = false;                        // they are 0..1, as Cubase keeps them
    // The points are the curve itself, higher or lower: with the range of the whole song they are all there is of it.
    bool moved = false;
    // Set by curveStep.
    std::shared_ptr<Json> said;                 // for the result: which of the two "after" it was, what the value is left at
    std::shared_ptr<bool> setLater;             // a later step of the task says what the value is to be
    std::vector<host::Bar> used;
    std::vector<host::CurvePoint> seen;         // the whole curve when the window came up
};
// The step: `d` has its "wanted" and "newCurve" from the caller; the rest of what he sees of it is made here.
MadeStep curveStep(CurveWrite what, const CurveMeant& meant, edit::Description d, const std::optional<host::Lane>& lane, bool open, TaskDraft& draft);

} // namespace cunductor::requests
