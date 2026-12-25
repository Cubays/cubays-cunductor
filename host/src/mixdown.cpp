#include "cunductor/mixdown.h"

#include <cubays/service_mixdown.h>

#include <filesystem>

#include "cunductor/host.h"
#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuMixdownApi* X = nullptr;
std::string g_missing = "Cunductor has not started";
std::shared_ptr<MixdownJob> g_job;  // the last one we started
uint32_t g_tickets = 0;

// What the core has in quotes in its text: the name of the channel.
std::string quoted(const std::string& text)
{
    const size_t from = text.find('"'), to = text.rfind('"');
    return to != std::string::npos && to > from ? text.substr(from + 1, to - from - 1) : std::string();
}

// text: the core's or Cubase's own words, "" = the status says it all.
Outcome outcomeOf(int status, const std::string& text)
{
    switch (status) {
    case CU_MIXDOWN_OK: return { true, {} };
    case CU_MIXDOWN_NO_PROJECT:
    case CU_MIXDOWN_PROJECT_CHANGED: return { false, say("another project is active") };
    case CU_MIXDOWN_BUSY: return { false, say("an import or a render runs, or a menu or a dialog is open in Cubase"), false, true };
    case CU_MIXDOWN_RECORDING: return { false, say("Cubase is recording"), false, true };
    case CU_MIXDOWN_GONE: return { false, say("a track is not in the project any more") };
    case CU_MIXDOWN_WRONG_KIND: return { false, say("Cubase does not export the channel \"{0}\"", quoted(text)) };
    case CU_MIXDOWN_OUT_OF_RANGE: return { false, say("a position lies outside the project") };
    case CU_MIXDOWN_FOLDER: return { false, say("nothing can be written in that folder") };
    case CU_MIXDOWN_EXISTS: return { false, say("there is a file of that name in the folder") };
    case CU_MIXDOWN_LOCKED: return { false, say("a file in the folder is in use or write-protected") };
    case CU_MIXDOWN_CANCELLED: return { false, say("the export was cancelled in Cubase") };
    case CU_MIXDOWN_FAILED: return { false, text.empty() ? say("Cubase did not make the files") : say("Cubase did not make the files: {0}", text) };
    case CU_MIXDOWN_NO_WIDTH: return { false, say("Cubase would hang: \"{0}\", or the group it goes to, has no audio channels", quoted(text)) };
    default: return { false, say("Cubase did not take it ({0})", status) };
    }
}

// The core does not call a build of the mod that has been unloaded, so `ticket` only tells two jobs apart.
void finished(void* ticket, const CuMixdownResult* r)
{
    if (!g_job || g_job->ticket != (uint32_t)(uintptr_t)ticket) return;
    MixdownJob& j = *g_job;
    j.done = true;
    j.outcome = outcomeOf(r->status, r->textUtf8 ? r->textUtf8 : "");
    j.outcome.later = false;        // it has run: nothing is waited for
    for (int i = 0; i < r->fileCount; ++i) {
        const CuMixdownFile& f = r->files[i];
        j.files.push_back({ f.channel, f.fileUtf8, f.sampleRate > 0 ? (double)f.frames / f.sampleRate : 0, f.sampleRate, f.channels, f.bits });
    }
}

} // namespace

void startMixdown(const CuHost* h)
{
    X = cuGetMixdownApi(h);
    g_missing = X ? "" : "the Cubays core cannot export in this Cubase version";
}
void stopMixdown() { g_job = nullptr; }

std::string mixdownMissing() { return g_missing; }

MixdownRef mixdown(const Mixdown& what, Outcome& refused)
{
    if (!X) {
        refused = { false, mixdownMissing() };
        return nullptr;
    }
    std::vector<CuMixdownChannel> channels;
    for (const uint64_t c : what.channels) channels.push_back({ c, nullptr });
    if (!what.lastName.empty() && !channels.empty()) channels.back().nameUtf8 = what.lastName.c_str();
    CuMixdownWant w{};
    w.structSize = sizeof w;
    w.channels = channels.data();
    w.channelCount = (int32_t)channels.size();
    w.bits = what.bits;
    w.startPpq = what.start;
    w.endPpq = what.end;
    w.sampleRate = what.sampleRate;
    w.tailSeconds = what.tail;
    w.effects = (int32_t)what.heard;
    w.folderUtf8 = what.folder.c_str();

    auto job = std::make_shared<MixdownJob>();
    job->ticket = ++g_tickets;
    const std::shared_ptr<MixdownJob> before = std::exchange(g_job, job);
    const int status = X->start(H, &w, finished, (void*)(uintptr_t)job->ticket, &job->number);
    if (status == CU_MIXDOWN_OK) return job;
    g_job = before;
    char why[600]{};
    X->why(H, why, sizeof why);
    if (*why) log(std::string("export refused: ") + why);
    refused = outcomeOf(status, why);
    return nullptr;
}

bool ownMixdownRuns()
{
    CuMixdownState state{};
    state.structSize = sizeof state;
    return X && g_job && !g_job->done && X->state(H, g_job->number, &state) == CU_MIXDOWN_OK;
}

bool projectHasFolder()
{
    char dir[2048]{};
    return H->projectDir(dir, sizeof dir) > 0;
}

std::string newMixdownFolder(const std::string& name)
{
    namespace fs = std::filesystem;
    char dir[2048]{};
    if (H->projectDir(dir, sizeof dir) <= 0) return {};
    const auto pathOf = [](const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); };
    std::error_code ec;
    fs::path in = pathOf(dir) / L"Mixdown";
    if (!in.is_absolute()) return {};
    fs::create_directory(in, ec);
    if (!fs::is_directory(in, ec)) return {};
    fs::path out = in / pathOf(name);
    for (int n = 2; fs::exists(out, ec); ++n) out = in / pathOf(name + " (" + std::to_string(n) + ")");
    const std::u8string s = out.make_preferred().u8string();
    return std::string(s.begin(), s.end());
}

} // namespace cunductor::host
