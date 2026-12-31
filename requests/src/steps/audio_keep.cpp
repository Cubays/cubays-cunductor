// audio.keep saves a preview after approval, without rendering the current bars again.
#include "cunductor/audio_file.h"
#include "cunductor/mixdown.h"
#include "cunductor/render_folder.h"
#include "cunductor/texts.h"
#include "../listening.h"
#include "list.h"

namespace cunductor::requests {
namespace {

class KeepStep final : public edit::Step {
public:
    KeepStep(std::string id, std::shared_ptr<Json> found) : id_(std::move(id)), found_(std::move(found)) {}

    edit::Description describe() const override
    {
        edit::Description d;
        d.action = edit::Action::Create;
        d.noun = say("audio file");
        d.keeps = true;
        d.target = { say("Render") };
        d.title = say("Keep preview {0}", id_);
        d.wanted.text = say("a new file in the project's Audio/Cunductor folder");
        return d;
    }
    edit::Check check() override
    {
        return readAudioFile(listeningFile(id_)) ? goes() : changed(say("the file is not there any more"));
    }
    edit::Progress write() override
    {
        const std::string file = listeningFile(id_);
        if (file.empty()) return { edit::Progress::Status::Nothing, say("the file is not there any more") };
        saved_ = host::keepListening(file, id_);
        if (saved_.empty()) return { edit::Progress::Status::Nothing, say("nothing can be written in the project's folder") };
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        const auto audio = readAudioFile(saved_);
        if (!audio) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        *found_ = Json::object().set("file", saved_).set("listen_id", id_).set("seconds", audio->seconds());
        return edit::Reading{ edit::Result::Applied, edit::Value{ pathOf(saved_).filename().string(), {} }, {} };
    }

    edit::Check checkPutBack(bool) override { return nothingThere(); }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, {} }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ edit::Result::Applied, std::nullopt, {} }; }

private:
    const std::string id_;
    const std::shared_ptr<Json> found_;
    std::string saved_;
};

} // namespace

MadeStep audioKeep(const Json& args, TaskDraft&)
{
    const std::string id = args["listen_id"].str();
    const std::string file = listeningFile(id);
    if (file.empty() || !readAudioFile(file))
        return noStep("bad_listening", "Use a completed listen_id from this project session. If the preview is gone, listen again.");
    if (!host::projectHasFolder()) return noStep("bad_folder", "Save the project before keeping a listening.");
    auto found = std::make_shared<Json>();
    return { std::make_unique<KeepStep>(id, found), {}, {}, {}, {}, {}, {}, [found] { return *found; } };
}

} // namespace cunductor::requests
