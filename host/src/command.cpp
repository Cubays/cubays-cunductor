// The only file that calls the core service cubays.exp.commands.
#include "cunductor/command.h"

#include <cubays/service_commands.h>

#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuCommandsApi* C = nullptr;
std::string g_missing = "Cunductor has not started";

int take(void* to, const CuCmdInfo* i)
{
    ((std::vector<Command>*)to)->push_back({ i->category, i->name, i->categoryShown, i->nameShown, i->keys, i->macro != 0 });
    return 0;
}

Outcome notStarted(int status)
{
    switch (status) {
    case CU_CMD_BUSY: return { .why = say("a menu, a list or a dialog is open in Cubase"), .later = true };
    case CU_CMD_GONE: return { .why = say("Cubase has no such command any more") };
    case CU_CMD_NO_PROJECT: return { .why = say("no project is active") };
    default: return { .why = say("Cubase did not take the command") };
    }
}

} // namespace

void startCommands(const CuHost* h)
{
    C = cuGetCommandsApi(h);
    g_missing.clear();
    if (!C) g_missing = "this Cubays core cannot run Cubase's own commands in this Cubase version";
#define NEED(fn) \
    if (C && !CU_SVC_HAS_FN(CuCommandsApi, C, fn)) { C = nullptr; g_missing = "the command service of this Cubays core has no " #fn; }
    NEED(list)
    NEED(macroSteps)
    NEED(canRun)
    NEED(run)
    NEED(runState)
    NEED(runRows)
#undef NEED
}

std::string commandsMissing() { return g_missing; }

std::vector<Command> commands()
{
    std::vector<Command> all;
    if (C) C->list(take, &all);
    return all;
}

std::vector<Command> commandsOf(const Command& macro)
{
    std::vector<Command> all;
    if (C) C->macroSteps(macro.category.c_str(), macro.name.c_str(), take, &all);
    return all;
}

std::optional<bool> canRun(const Command& c)
{
    const int answer = C ? C->canRun(c.category.c_str(), c.name.c_str()) : CU_CMD_UNAVAILABLE;
    return answer < 0 ? std::nullopt : std::optional(answer != 0);
}

std::string frontWindow()
{
    char title[256] = "";
    if (C && CU_SVC_HAS_FN(CuCommandsApi, C, frontWindow)) C->frontWindow(title, sizeof title);
    return title;
}

std::unique_ptr<CommandRun> CommandRun::start(const Command& c, int firstRowMs, Outcome& refused)
{
    std::unique_ptr<CommandRun> run(new CommandRun);
    const int status = C ? C->run(H, c.category.c_str(), c.name.c_str(), firstRowMs, &run->number_) : CU_CMD_UNAVAILABLE;
    if (status == CU_CMD_OK) return run;
    refused = notStarted(status);
    return nullptr;
}

CommandRun::Took CommandRun::ask()
{
    CuCmdRun r{ sizeof r };
    if (took_ != Took::No) return took_;
    if (!C || C->runState(H, number_, &r) != CU_CMD_OK) return took_ = Took::Refused;
    if (r.state != CU_CMD_RUN_OVER) return took_;
    rows_.resize((size_t)r.rows);
    if (r.rows) C->runRows(H, number_, rows_.data(), r.rows);
    took_ = r.answer == CU_CMD_ANSWER_TAKEN ? Took::Yes : r.answer == CU_CMD_ANSWER_NOBODY ? Took::Nobody : r.answer == CU_CMD_ANSWER_BUSY ? Took::Busy : Took::Refused;
    return took_;
}

std::string CommandRun::window() const
{
    CuCmdRun r{ sizeof r };
    return C && C->runState(H, number_, &r) == CU_CMD_OK ? r.windowUtf8 : "";
}

} // namespace cunductor::host
