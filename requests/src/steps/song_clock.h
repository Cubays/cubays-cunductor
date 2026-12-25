// Seconds and quarter notes as the song counts them once the steps so far of the task are written: what lasts so many seconds, as
// audio does, ends somewhere else behind a tempo step.
#pragma once
#include <optional>
#include <vector>

#include "cunductor/tempo.h"
#include "cunductor/words.h"

namespace cunductor::requests {

class TaskDraft;

// From the step at hand on this is what plays, from the left and the first one at the start of the project.
void playsIn(std::vector<host::TempoPoint> tempo, TaskDraft& draft);
std::optional<size_t> tempoStep(TaskDraft& draft);          // the last step that did that

std::optional<double> secondsAt(double place, TaskDraft& draft);
std::optional<double> placeAt(double seconds, TaskDraft& draft);

// Why a step cannot write behind the tempo step: what it works on, an audio event or else a part, is not where it was planned.
Words movedWithTempo(bool audio);

} // namespace cunductor::requests
