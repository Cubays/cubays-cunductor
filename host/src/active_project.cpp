// The only file that calls the core service cubays.exp.project.
#include <cubays/service_project.h>

#include "cunductor/context.h"
#include "cunductor/host.h"
#include "internal.h"
#include "tracks.h"

namespace cunductor::host {
namespace {

// Of a number that is ours, because Cubays gives none: the project cannot be told again after it was away.
constexpr uint64_t kThisVisitOnly = 1ull << 63;

const CuProjectApi* P = nullptr;
std::string g_name;                         // the last that could be read, and whose it is
uint64_t g_nameOf = 0;

bool between(int status) { return status == CU_PROJECT_NO_PROJECT || status == CU_PROJECT_BUSY; }

std::string projectFolder()
{
    char buf[2048]{};
    H->projectDir(buf, sizeof buf);
    const std::string dir = buf;
    return dir.substr(dir.find_last_of("\\/") + 1);
}

} // namespace

void startProject(const CuHost* h)
{
    P = cuGetProjectApi(h);
    if (P && !(CU_SVC_HAS_FN(CuProjectApi, P, activation) && CU_SVC_HAS_FN(CuProjectApi, P, key) && CU_SVC_HAS_FN(CuProjectApi, P, name))) P = nullptr;
    if (!P) log("the Cubays core cannot tell projects apart: a task ends when another project is opened");
    g_name.clear();
    g_nameOf = 0;
}

uint64_t project()
{
    uint64_t key = 0;
    const int status = P ? P->key(&key) : CU_PROJECT_UNAVAILABLE;
    if (status == CU_PROJECT_OK) return key;
    if (between(status)) return 0;
    return projectFolder().empty() && listTracks().empty() ? 0 : kThisVisitOnly | session();
}

bool comesBack(uint64_t project) { return project && !(project & kThisVisitOnly); }

uint64_t visit()
{
    uint64_t number = 0;
    const int status = P ? P->activation(&number) : CU_PROJECT_UNAVAILABLE;
    if (status == CU_PROJECT_OK) return number;
    return between(status) ? 0 : kThisVisitOnly | session();
}

std::string projectName()
{
    char buf[4096]{};                       // more than the longest one it gives
    uint32_t required = 0;
    const int status = P ? P->name(buf, sizeof buf, &required) : CU_PROJECT_UNAVAILABLE;
    if (status == CU_PROJECT_OK) {
        g_nameOf = project();
        return g_name = buf;
    }
    if (status == CU_PROJECT_NO_PROJECT) return {};
    if (status == CU_PROJECT_BUSY) return g_nameOf && g_nameOf == project() ? g_name : std::string();      // being saved
    return projectFolder();
}

std::string projectFile()
{
    char buf[4096]{};
    uint32_t required = 0;
    return P && CU_SVC_HAS_FN(CuProjectApi, P, activeFile) && P->activeFile(buf, sizeof buf, &required) == CU_PROJECT_OK ? buf : "";
}

} // namespace cunductor::host
