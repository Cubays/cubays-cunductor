// A host, a book and one proposed parameter change, shared by the parameter step's tests.
#pragma once

#include "cunductor/param_step.h"
#include "cunductor/task_book.h"
#include "fake_host.h"

#include <memory>

namespace cunductor::edit::test {

inline constexpr int64_t kSettle = 400;

inline ParamRequest request(const FakeHost& host, double wanted = 0.75)
{
    ParamRequest r;
    r.target = { host.project, host.selectedTrack, host.plugin, 2, 7, host.generation };
    r.track = "Bass";
    r.plugin = "EQ";
    r.param = "High gain";
    r.seen = host.value;
    r.wanted = wanted;
    return r;
}

inline Task task(FakeHost& host, const ParamRequest& r)
{
    Task t;
    t.title = "Brighter bass";
    t.project = r.target.project;
    t.steps.push_back(std::make_unique<ParamStep>(host, r));
    return t;
}

inline Proposed propose(TaskBook& book, FakeHost& host, const ParamRequest& r) { return book.propose(task(host, r)); }
inline Proposed propose(TaskBook& book, FakeHost& host, double wanted = 0.75)
{
    return propose(book, host, request(host, wanted));
}

// A fresh host and book with one open task (0.25 -> 0.75).
struct Bench {
    FakeHost    host;
    TaskBook    book{ host };
    std::string id = propose(book, host).id;

    Receipt get() { return *book.receipt(id); }
    Attempt applied() { return get().steps[0].apply; }
    Attempt back() { return get().steps[0].back; }
    void read()
    {
        host.steady += kSettle;
        book.pump();
    }
    void applyAndRead()
    {
        book.apply(id);
        read();
    }
    // What putBack() said: at once, or in the step's record.
    Refusal putBack()
    {
        const Refusal at = book.putBack(id);
        return at != Refusal::None ? at : back().refusal;
    }
};

}  // namespace cunductor::edit::test
