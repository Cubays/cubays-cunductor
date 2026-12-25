// A step that does what the test says, and the clock loop that drives a book.
#pragma once

#include "cunductor/task_book.h"
#include "fake_host.h"

#include <memory>
#include <string>
#include <vector>

namespace cunductor::edit::test {

// The test keeps the script; the step that plays it belongs to the book. `log` collects "check:a write:a ..." .
struct Script {
    std::string name;
    Description what;
    Limits      limits;
    Check       go{ Check::Verdict::Go, Refusal::None, {} };
    Check       goBack{ Check::Verdict::Go, Refusal::None, {} };
    std::optional<Check> agreed;     // the answer when he has agreed; empty = the same
    bool        aloneIfAgreed = false;      // onlyByUndo() is "" then
    Progress    writes{ Progress::Status::Done, {} };
    Progress    writesBack{ Progress::Status::Done, {} };
    int         notNow = 0;  // so often write() says this first, -1 = for ever
    bool        again = true;    // writesAgain()
    std::string doing;       // the words of Working
    int         turns = 0;   // resume() calls that still say Working; -1 = for ever
    int         unsure = 0;  // read backs that cannot tell yet; -1 = for ever
    Result      reads = Result::Applied;
    Result      readsBack = Result::Applied;
    std::shared_ptr<Batch> batch;
    bool        alone = true;    // "" from onlyByUndo()
    std::optional<bool> there;
    bool        lost = false;
    bool        keepsSo = false;     // the read back finds that it has changed nothing
    std::function<uint64_t()> row;   // Cubase makes one itself
    std::function<void()> duringWrite, duringBack;
    std::function<void()> duringCheck;
    std::function<void(const std::string&)> inside;  // runs within every call

    std::string* log = nullptr;
    int written = 0;
    int putBack = 0;
    int resumed = 0;
    int undone = 0;
    std::function<bool()> settles;   // settled()
    std::function<Words()> away;     // notBack()

    void note(const char* call)
    {
        if (log) *log += std::string(call) + ':' + name + ' ';
        if (inside) inside(call);
    }
};

class ScriptStep final : public Step {
public:
    explicit ScriptStep(std::shared_ptr<Script> s) : s_(std::move(s)) {}

    Description describe() const override { return s_->what; }
    Limits      limits() const override { return s_->limits; }
    std::shared_ptr<Batch> batch() const override { return s_->batch; }
    bool writesAgain() const override { return s_->again; }
    Words onlyByUndo() override { return s_->alone || (over_ && s_->aloneIfAgreed) ? Words() : undoBringsItBack(); }
    uint64_t row() override { return s_->row ? s_->row() : 0; }
    void undone() override { ++s_->undone; }
    void putBackUndone(bool undone) override { s_->note(undone ? "backUndone" : "backRedone"); }
    bool settled() override
    {
        if (!s_->settles) return false;
        s_->note("settled");
        return s_->settles();
    }
    Words notBack() override { return s_->away ? s_->away() : Words(); }
    std::optional<bool> there() override { return s_->there; }
    bool lost() override { return s_->lost; }

    Check check() override
    {
        s_->note("check");
        const Check now = s_->go;
        if (s_->duringCheck) s_->duringCheck();
        return now;
    }
    Progress write() override
    {
        s_->note("write");
        ++s_->written;
        left_ = s_->turns;
        unsure_ = s_->unsure;
        if (s_->duringWrite) s_->duringWrite();
        if (s_->notNow) return s_->notNow -= s_->notNow > 0, Progress{ Progress::Status::NotNow, "the audio is paused" };
        return left_ ? Progress{ Progress::Status::Working, s_->doing } : s_->writes;
    }
    Progress resume() override
    {
        s_->note("resume");
        ++s_->resumed;
        if (left_ < 0 || --left_ > 0) return { Progress::Status::Working, s_->doing };
        return backwards_ ? s_->writesBack : s_->writes;
    }
    std::optional<Reading> readBack() override { return read("read", s_->reads); }
    Check checkPutBack(bool over) override
    {
        s_->note(over ? "checkOver" : "checkBack");
        over_ = over;
        return over && s_->agreed ? *s_->agreed : s_->goBack;
    }
    Progress putBack() override
    {
        s_->note("back");
        ++s_->putBack;
        if (s_->duringBack) s_->duringBack();
        backwards_ = true;
        left_ = s_->turns;
        unsure_ = s_->unsure;
        return left_ ? Progress{ Progress::Status::Working, {} } : s_->writesBack;
    }
    std::optional<Reading> readPutBack() override { return read("readBack", s_->readsBack); }

private:
    std::optional<Reading> read(const char* call, Result result)
    {
        s_->note(call);
        if (unsure_ > 0) return --unsure_, std::nullopt;
        if (unsure_ < 0) return std::nullopt;
        return Reading{ result, Value{ s_->name, {} }, {}, s_->keepsSo };
    }

    std::shared_ptr<Script> s_;
    int  left_ = 0;
    int  unsure_ = 0;
    bool backwards_ = false;
    bool over_ = false;
};

// A script that creates something in one turn.
inline std::shared_ptr<Script> script(const std::string& name, std::vector<size_t> needs = {})
{
    auto s = std::make_shared<Script>();
    s->name = name;
    s->what.action = Action::Create;
    s->what.noun = "track";
    s->what.target = { name };
    s->what.needs = std::move(needs);
    s->limits.settleMs = 0;
    return s;
}

inline std::vector<std::shared_ptr<Script>> scripts(std::initializer_list<const char*> names)
{
    std::vector<std::shared_ptr<Script>> all;
    for (const char* name : names) all.push_back(script(name));
    return all;
}

// Writes what happens to it into the log of the scripts.
struct FakeBatch final : Batch {
    std::string* log;
    Check opens{ Check::Verdict::Go, Refusal::None, {} };
    Check closes{ Check::Verdict::Go, Refusal::None, {} };
    bool  aborts = true;
    int   notNow = 0;                   // so many times it cannot be opened yet
    FakeHost& host;
    FakeBatch(std::string* l, FakeHost& h) : log(l), host(h) {}

    Check open() override
    {
        *log += "open ";
        if (notNow && notNow-- > 0) return { Check::Verdict::Later, Refusal::None, Words("the mixer is busy") };
        return opens;
    }
    Check close(const Words& name, uint64_t& row) override
    {
        *log += '[' + name.en() + "] ";
        if (closes.verdict == Check::Verdict::Go) row = host.row(name);
        return closes;
    }
    bool abort() override
    {
        *log += "abort ";
        return aborts;
    }
};

// Calls pump() as the mod would, moving the clock by what it asks for. Returns the number of turns.
inline int run(TaskBook& book, FakeHost& host)
{
    int turns = 0;
    for (auto wait = book.pump(); wait && turns < 100000; wait = book.pump()) {
        host.steady += *wait;
        ++turns;
    }
    return turns;
}

struct Rig {
    FakeHost    host;
    TaskBook    book{ host };
    std::string log;
    std::string id;

    Task task(const std::vector<std::shared_ptr<Script>>& all)
    {
        Task t;
        t.title = "A task";
        t.project = host.project;
        for (const auto& s : all) {
            s->log = &log;
            t.steps.push_back(std::make_unique<ScriptStep>(s));
        }
        return t;
    }
    Rig() { host.log = &log; }
    Proposed propose(const std::vector<std::shared_ptr<Script>>& all)
    {
        const Proposed p = book.propose(task(all));
        id = p.id;
        return p;
    }
    Refusal apply()
    {
        log.clear();
        const Refusal why = book.apply(id);
        run(book, host);
        return why;
    }
    Refusal putBack()
    {
        log.clear();
        const Refusal why = book.putBack(id);
        run(book, host);
        return why;
    }
    Receipt get() { return *book.receipt(id); }
};

}  // namespace cunductor::edit::test
