// He reads his language, the client reads English: one task from the check to the Edit History.
#include <algorithm>

#include "check.h"
#include "cunductor/words.h"
#include "song_world.h"

namespace cunductor::requests {
namespace {

struct Speaks {
    const Language before = spoken();
    explicit Speaks(Language l) { speak(l); }
    ~Speaks() { speak(before); }
};

void inHisLanguage()
{
    const Speaks chinese(Language::SimplifiedChinese);
    SongWorld s;
    const uint64_t keys = s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
    const uint64_t part = s.cubase.addPart(keys, 0, 8, "Line");
    s.run("[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[60,1,1,1,100],[62,1,2,1,100]]}]");
    CHECK(s.w.shown.steps[0].title == "写入音符：Line（Keys）" && s.w.heading() == "完成" && s.w.totals() == "新建 2 个音符");
    CHECK(s.w.view.opened->line.about.find("，1 个改动，Studio") != std::string::npos);
    CHECK(s.step(0)["what"].str() == "Notes in Line on Keys" && s.stepState(0) == "done");

    s.run("[{'kind':'track.rename','track':'" + s.track("Keys") + "','name':'Piano'}]");
    CHECK(s.w.shown.steps[0].title == "重命名轨道 Keys");
    s.his();
    s.putBack();
    CHECK(s.cubase.rows.back().title == "撤回：Add a bass");

    // A refusal: his words in the panel, English in the answer.
    s.propose("[{'kind':'part.move','part':'" + host::partId(part) + "','bar':3}]");
    s.cubase.part(part)->locked = true;
    s.w.click();
    CHECK(s.w.stepMessage(0).find("在 Cubase 中已锁定") != std::string::npos && s.w.stepMessage(0).ends_with("。"));
    const std::string answer = s.result().dump();
    CHECK(answer.find("locked") != std::string::npos && std::all_of(answer.begin(), answer.end(), [](unsigned char c) { return c < 0x80; }));
}

// The answer that sends him to the button calls it what he sees.
void buttonByItsName()
{
    for (const auto& [language, name] : { std::pair(Language::English, "Allow this round"), std::pair(Language::SimplifiedChinese, "放行这一轮"),
                                          std::pair(Language::TraditionalChinese, "放行這一輪"), std::pair(Language::Japanese, "この回を許可") }) {
        const Speaks his(language);
        World w;
        w.ahead = false;
        w.desk->modeChanged();
        CHECK(w.desk->propose(w.dialsAsk("a"))["button"].str() == name);
    }
}

// A client without a name has one in his language.
void nameless()
{
    const Speaks japanese(Language::Japanese);
    World w;
    w.desk->propose(w.dialsAsk("a", { 0 }, 7, Client{ 1, "" }));
    w.run();
    w.desk->showPanel();
    CHECK(w.view.rounds.at(0).about.find("AI クライアント") != std::string::npos);
}

} // namespace
} // namespace cunductor::requests

void languageTests()
{
    using namespace cunductor::requests;
    inHisLanguage();
    buttonByItsName();
    nameless();
}
