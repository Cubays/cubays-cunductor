// Put back when he has agreed that what he has changed since goes too.
#include "check.h"
#include "param_bench.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

Check his(const char* text) { return { Check::Verdict::Refuse, Refusal::ValueChanged, {}, Value{ text, {} }, {} }; }
Check over(const char* text, const char* again = "") { return { Check::Verdict::Go, Refusal::None, {}, Value{ text, {} }, [again] { return std::string(again); } }; }

Refusal back(Rig& rig, std::vector<size_t> agreed)
{
    rig.log.clear();
    const Refusal why = rig.book.putBack({ rig.id }, { { rig.id, std::move(agreed) } });
    run(rig.book, rig.host);
    return why;
}

void onlyWhatHeHasAgreedTo()
{
    Rig rig;
    auto all = scripts({ "a", "b", "c" });
    rig.propose(all);
    rig.apply();
    for (int i : { 0, 1 }) all[i]->goBack = his(i ? "-3" : "-9"), all[i]->agreed = over(i ? "-3" : "-9", "{\"x\":1}");
    rig.putBack();
    Receipt r = rig.get();
    CHECK(all[0]->putBack == 0 && all[1]->putBack == 0 && all[2]->putBack == 1);
    CHECK(r.steps[0].back.his->text == "-9" && !r.steps[0].back.over && r.steps[0].back.ifAgreed && r.steps[0].back.hisAgain.empty());

    CHECK(back(rig, { 1 }) == Refusal::None && all[0]->putBack == 0 && all[1]->putBack == 1);
    r = rig.get();
    CHECK(r.steps[1].back.result == Result::Applied && r.steps[1].back.over && r.steps[1].back.his->text == "-3" && r.steps[1].back.hisAgain == "{\"x\":1}");
    CHECK(r.steps[0].inPlace() && r.steps[0].back.ifAgreed);

    all[0]->agreed = Check{ Check::Verdict::Refuse, Refusal::WriteAutomation, {} };
    back(rig, { 0 });
    all[0]->agreed = over("-9");
    rig.putBack();                          // it was good for that one time
    CHECK(all[0]->putBack == 0 && rig.log == "checkBack:a checkOver:a ");
    CHECK(back(rig, { 0 }) == Refusal::None && all[0]->putBack == 1 && !rig.get().canPutBack());
}

void whatStaysAllTheSame()
{
    Rig rig;
    auto all = scripts({ "a", "b" });
    rig.propose(all);
    rig.apply();
    all[0]->goBack = { Check::Verdict::Refuse, Refusal::WriteAutomation, {} };      // nothing he can agree to
    all[1]->goBack = { Check::Verdict::Go, Refusal::None, "1 note stays", Value{ "C3", {} }, {} };
    all[1]->readsBack = Result::Partly;
    rig.putBack();
    CHECK(!rig.get().steps[0].back.ifAgreed && rig.get().steps[1].back.ifAgreed && rig.get().steps[1].back.his->text == "C3");
    back(rig, { 0, 1 });
    CHECK(all[0]->putBack == 0 && rig.get().steps[0].back.refusal == Refusal::WriteAutomation);
}

// What was made on it goes where it goes, and tells the same when it stays.
void whatIsBuiltOnIt()
{
    Rig rig;
    std::vector<std::shared_ptr<Script>> all = { script("track"), script("part", { 0 }), script("notes", { 1 }), script("other") };
    rig.propose(all);
    rig.apply();
    all[2]->goBack = his("moved");
    all[2]->agreed = over("moved");
    all[3]->goBack = his("other");
    all[3]->agreed = over("other");
    rig.putBack();
    CHECK(all[0]->putBack + all[1]->putBack + all[2]->putBack == 0);
    CHECK(rig.get().steps[0].back.refusal == Refusal::Needed && rig.get().steps[0].back.ifAgreed && rig.get().steps[1].back.ifAgreed);
    back(rig, { 0 });
    CHECK(all[0]->putBack == 1 && all[1]->putBack == 1 && all[2]->putBack == 1 && all[3]->putBack == 0);
}

// Whether it can go without Cubase's Undo is asked under the same terms.
void inABatch()
{
    for (const bool can : { true, false }) {
        Rig rig;
        auto all = scripts({ "a" });
        all[0]->batch = std::make_shared<FakeBatch>(&rig.log, rig.host);
        all[0]->alone = false;
        all[0]->aloneIfAgreed = can;
        rig.propose(all);
        rig.apply();
        rig.host.row("His");
        rig.putBack();
        CHECK(all[0]->putBack == 0 && rig.get().steps[0].back.ifAgreed == can);
        back(rig, { 0 });
        CHECK(all[0]->putBack == (can ? 1 : 0));
    }
}

void aParameter()
{
    Bench b;
    b.applyAndRead();
    b.host.value = 0.6;
    CHECK(b.putBack() == Refusal::ValueChanged && b.back().ifAgreed && b.back().his->normalized == 0.6);
    const auto agreed = [&] {
        const Refusal why = b.book.putBack({ b.id }, { { b.id, { 0 } } });
        run(b.book, b.host);
        return why;
    };
    b.host.writeAutomation = true;          // no question of his consent
    CHECK(agreed() == Refusal::None && b.host.value == 0.6 && b.back().refusal == Refusal::WriteAutomation);
    b.host.writeAutomation = false;
    CHECK(agreed() == Refusal::None && b.host.value == 0.25 && b.back().result == Result::Applied && b.back().over && b.back().his->normalized == 0.6);

    Bench stuck;                            // it keeps his value: that is no other value than before
    stuck.applyAndRead();
    stuck.host.value = 0.6;
    stuck.host.stored = [](double) { return 0.6; };
    stuck.book.putBack({ stuck.id }, { { stuck.id, { 0 } } });
    run(stuck.book, stuck.host);
    CHECK(stuck.back().result == Result::NotConfirmed);
}

}  // namespace

void agreedTests()
{
    onlyWhatHeHasAgreedTo();
    whatStaysAllTheSame();
    whatIsBuiltOnIt();
    inABatch();
    aParameter();
}

}  // namespace cunductor::edit::test
