// Cubase's own commands, made up by the tests; there from the start are the two that go through the MixConsole History.
#include "fake_state.h"

namespace cunductor::host {
namespace {

std::string idOf(const FakeCubase::Command& c) { return c.category + '/' + c.name; }

const FakeCubase::Command* called(const std::string& id)
{
    for (const auto& c : F->commands)
        if (idOf(c) == id) return &c;
    return nullptr;
}
std::string id(const char* category, const char* name) { return std::string(category) + '/' + name; }

int tell(CuCmdFn fn, void* ctx, const FakeCubase::Command& c, bool withKeys)
{
    const CuCmdInfo i{ sizeof i, !c.steps.empty(), c.category.c_str(), c.name.c_str(), c.categoryShown.c_str(), c.shown.c_str(), withKeys ? c.keys.c_str() : "" };
    return fn(ctx, &i);
}

int list(CuCmdFn fn, void* ctx)
{
    int n = 0;
    for (const auto& c : F->commands) {
        ++n;
        if (tell(fn, ctx, c, true)) break;
    }
    return n;
}
int macroSteps(const char* category, const char* name, CuCmdFn fn, void* ctx)
{
    const FakeCubase::Command* macro = called(id(category, name));
    if (!macro || macro->steps.empty()) return CU_CMD_GONE;
    int n = 0;
    for (const std::string& step : macro->steps)
        if (const FakeCubase::Command* c = called(step)) tell(fn, ctx, *c, false), ++n;
    return n;
}
int canRun(const char* category, const char* name)
{
    const FakeCubase::Command* c = called(id(category, name));
    return !c ? CU_CMD_GONE : c->can;
}
int run(const CuHost*, const char* category, const char* name, int firstRowMs, uint64_t* out)
{
    *out = 0;
    if (F->run.state != CU_CMD_RUN_OVER || F->busy || F->typing) return CU_CMD_BUSY;
    if (!called(id(category, name))) return CU_CMD_GONE;
    F->run = {};
    F->run.id = *out = ++F->next;
    F->run.what = id(category, name);
    F->run.state = CU_CMD_RUN_WAITING;
    F->run.waits = firstRowMs > 0;
    return CU_CMD_OK;
}
int runState(const CuHost*, uint64_t number, CuCmdRun* out)
{
    if (number != F->run.id) return CU_CMD_GONE;
    const bool over = F->run.state == CU_CMD_RUN_OVER;
    *out = { out->structSize, F->run.state, over ? F->run.answer : CU_CMD_ANSWER_NONE, over ? (int)F->run.rows.size() : 0, {} };
    const std::string& title = F->dialog.empty() ? F->window : F->dialog;
    snprintf(out->windowUtf8, sizeof out->windowUtf8, "%s", title.c_str());
    return CU_CMD_OK;
}
int runRows(const CuHost*, uint64_t number, uint64_t* out, int cap)
{
    if (number != F->run.id) return CU_CMD_GONE;
    for (int i = 0; out && i < cap && i < (int)F->run.rows.size(); ++i) out[i] = F->run.rows[(size_t)i];
    return (int)F->run.rows.size();
}

} // namespace

void FakeCubase::commandTurn()
{
    const auto does = [&](const Command& c) {
        const auto it = c.does;
        run.inside = true;                          // an edit is a turn of its own here
        const int took = it();
        run.inside = false;
        return took;
    };
    if (run.inside) return;
    if (run.late && !--run.late)
        if (const Command* c = called(run.what)) does(*c);
    if (run.state == CU_CMD_RUN_WAITING) {
        const Command* c = called(run.what);
        if (busy || !c) {
            run.state = CU_CMD_RUN_OVER;
            run.answer = busy ? CU_CMD_ANSWER_BUSY : CU_CMD_ANSWER_REFUSED;
            return;
        }
        for (const Row& r : rows) run.before.insert(r.id);
        run.state = CU_CMD_RUN_INSIDE;
        ran.push_back(run.what);
        run.late = c->late;
        const int took = run.late ? 1 : does(*c);
        run.answer = took > 0 ? CU_CMD_ANSWER_TAKEN : took ? CU_CMD_ANSWER_REFUSED : CU_CMD_ANSWER_NOBODY;
    } else if (run.state == CU_CMD_RUN_INSIDE && dialog.empty()) {
        std::vector<uint64_t> made;
        for (size_t i = rows.size(); i-- > 0 && !run.before.contains(rows[i].id);) made.push_back(rows[i].id);
        if (made.empty() && run.waits && run.late) return;
        run.state = CU_CMD_RUN_OVER;
        run.rows = std::move(made);
        for (Row& r : rows) r.ours |= std::find(run.rows.begin(), run.rows.end(), r.id) != run.rows.end();
    }
}

void fakeCommands(CuCommandsApi& c)
{
    c = { CU_COMMANDS_API_VERSION, sizeof c };
    c.list = list;
    c.macroSteps = macroSteps;
    c.canRun = canRun;
    c.run = host::run;
    c.runState = runState;
    c.runRows = runRows;
    c.frontWindow = [](char* title, int cap) { return copy(F->front, title, cap), (int)CU_CMD_OK; };
    F->addCommand({ "MixConsole History", "Undo MixConsole Step", "MixConsole 历史", "撤销 MixConsole 操作", "Alt+Z", [] { F->undoMix(); return 1; } });
}

} // namespace cunductor::host
