// The export of the made-up Cubase: one short file for each channel, `jobTurns` turns after it began.
#include <filesystem>

#include "fake_state.h"

namespace cunductor::host {
namespace {

std::string g_why;

int refuse(int status, std::string why = {})
{
    g_why = std::move(why);
    return status;
}

int start(const CuHost*, const CuMixdownWant* want, CuMixdownDoneFn done, void* ctx, uint32_t* jobOut)
{
    if (!F->key) return refuse(CU_MIXDOWN_NO_PROJECT);
    if (F->recording) return refuse(CU_MIXDOWN_RECORDING);
    if (F->job || F->open) return refuse(CU_MIXDOWN_BUSY);
    if (F->exportRefused) return refuse(std::exchange(F->exportRefused, 0), F->exportWhy);
    if (want->channelCount < 1 || !(want->endPpq > want->startPpq)) return refuse(CU_MIXDOWN_BAD_ARG);
    FakeCubase::Export asked{ {}, want->startPpq, want->endPpq, want->tailSeconds, want->bits, (int)want->sampleRate, want->effects, want->folderUtf8 };
    std::vector<std::string> names;
    for (int i = 0; i < want->channelCount; ++i) {
        const uint64_t c = want->channels[i].channel;
        const auto t = std::find_if(F->tracks.begin(), F->tracks.end(), [&](const FakeCubase::Track& x) { return x.channel == c; });
        if (t == F->tracks.end() && c != 1) return refuse(CU_MIXDOWN_GONE);
        std::string name = t == F->tracks.end() ? "Stereo Out" : t->name;
        if (want->channels[i].nameUtf8) name = want->channels[i].nameUtf8;
        if (std::find(names.begin(), names.end(), name) != names.end()) name += " (2)";
        asked.channels.push_back(c);
        names.push_back(std::move(name));
    }
    std::error_code ec;
    const std::filesystem::path folder(std::u8string(asked.folder.begin(), asked.folder.end()));
    if (!folder.is_absolute() || !std::filesystem::is_directory(folder.parent_path(), ec)) return refuse(CU_MIXDOWN_FOLDER);
    for (const std::string& n : names)
        if (std::filesystem::exists(folder / (n + ".wav"), ec)) return refuse(CU_MIXDOWN_EXISTS);
    const uint32_t number = ++F->jobs;
    if (jobOut) *jobOut = number;
    F->exports.push_back(asked);
    F->playing = false;
    F->jobLeft = F->jobTurns;
    F->job = [done, ctx, number, names, asked, folder] {
        CuMixdownResult r{};
        r.structSize = sizeof r;
        r.status = std::exchange(F->jobFails, 0);
        r.job = number;
        r.textUtf8 = r.status ? F->exportWhy.c_str() : "";
        std::vector<std::string> paths;
        std::vector<CuMixdownFile> files;
        if (!r.status) {
            std::filesystem::create_directory(folder);
            for (const std::string& n : names) {
                writeWav(folder / (n + ".wav"), F->renderLevel);
                paths.push_back(asked.folder + "\\" + n + ".wav");
            }
            for (size_t i = 0; i < paths.size(); ++i)
                files.push_back({ asked.channels[i], (int64_t)(44100 * (F->secondsAt(asked.end) - F->secondsAt(asked.start) + asked.tail)), 44100, 2, asked.bits, 0, paths[i].c_str() });
        }
        r.fileCount = (int32_t)files.size();
        r.files = files.empty() ? nullptr : files.data();
        done(ctx, &r);
    };
    return refuse(CU_MIXDOWN_OK);
}

int why(const CuHost*, char* buf, int cap) { return copy(g_why, buf, cap); }
int state(const CuHost*, uint32_t job, CuMixdownState* out)
{
    if (!F->job || job != F->jobs) return CU_MIXDOWN_GONE;
    out->begun = 1;
    out->part = 0;
    return CU_MIXDOWN_OK;
}
int cancel(const CuHost*, uint32_t job) { return F->job && job == F->jobs ? CU_MIXDOWN_OK : CU_MIXDOWN_GONE; }

} // namespace

void fakeMixdown(CuMixdownApi& a) { a = { CU_MIXDOWN_API_VERSION, sizeof a, 0, 0, start, why, state, cancel }; }

} // namespace cunductor::host
